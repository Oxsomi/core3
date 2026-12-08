/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
*  This is called dual licensing.
*/

//graphics/d3d12/generic/dx_swapchain.c

#include "graphics/generic/swapchain.h"
#include "graphics/generic/device.h"
#include "graphics/generic/instance.h"
#include "graphics/d3d12/dx_swapchain.h"
#include "graphics/d3d12/dx_device.h"
#include "platforms/window.h"
#include "platforms/platform.h"
#include "types/container/ref_ptr.h"
#include "platforms/logx.h"

UnifiedTexture *TextureRef_getUnifiedTextureIntern(TextureRef *tex, DeviceResourceVersion *version);

//dxCheck reports only the HRESULT, and the three DXGI calls below fail with the same one (DXGI_ERROR_INVALID_CALL)
// for unrelated reasons, so a failure also names the call that returned it.

static Bool dxCheckSwapchain(HRESULT hr, const C8 *call, Error *e_rr) {

	if(FAILED(hr))
		Log_errorLnx("D3D12GraphicsDeviceRef_createSwapchain() %s failed with 0x%08" PRIX32, call, (U32) hr);

	return dxCheck(hr, e_rr);
}

Bool DX_WRAP_FUNC(GraphicsDeviceRef_createSwapchain)(GraphicsDeviceRef *deviceRef, SwapchainRef *swapchainRef, Error *e_rr) {

	Bool s_uccess = true;

	Swapchain *swapchain = SwapchainRef_ptr(swapchainRef);
	SwapchainInfo *info = &swapchain->info;

	//Prepare temporary free-ables and extended data.

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxSwapchain *swapchainExt = TextureRef_getImplExtT(DxSwapchain, swapchainRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);
	DxGraphicsInstance *instance = GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Dx);

	const Window *window = info->window;

	ESwapchainPresentMode mode = ESwapchainPresentMode_Count;

	for (U64 i = 0; i < ESwapchainPresentMode_Count - 1; ++i) {

		ESwapchainPresentMode modei = info->presentModePriorities[i];

		if(!modei)
			break;

		switch (modei) {

			default:
				break;

			case ESwapchainPresentMode_Fifo:
				mode = modei;
				break;

			//Tearing, which DXGI refuses with DXGI_ERROR_INVALID_CALL where it isn't supported

			case ESwapchainPresentMode_Immediate:

				if(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_AllowTearing)
					mode = modei;

				break;
		}

		if(mode != ESwapchainPresentMode_Count)
			break;
	}

	if(mode == ESwapchainPresentMode_Count)
		retError(clean, Error_unsupportedOperation(
			1, "D3D12GraphicsDeviceRef_createSwapchain() D3D12 doesn't support the current write mode"
		));

	if(swapchain->base.resource.flags & EGraphicsResourceFlag_ShaderWrite)
		retError(clean, Error_unsupportedOperation(
			1, "D3D12GraphicsDeviceRef_createSwapchain() D3D12 doesn't support writable swapchains"
		));

	//A resize keeps the mode the swapchain was CREATED with, since ResizeBuffers must get the creation flags back

	if(swapchainExt->swapchain)
		mode = swapchain->presentMode;

	DXGI_SWAP_CHAIN_FLAG flags = mode == ESwapchainPresentMode_Immediate ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

	if(!swapchainExt->swapchain) {

		DXGI_USAGE usage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT;

		DXGI_FORMAT format = 0;

		switch(window->format) {

			default:                           format = DXGI_FORMAT_B8G8R8A8_UNORM;        break;
			case EWindowFormat_RGBA16f:        format = DXGI_FORMAT_R16G16B16A16_FLOAT;    break;
			case EWindowFormat_BGR10A2:        format = DXGI_FORMAT_R10G10B10A2_UNORM;     break;

			case EWindowFormat_RGBA32f:
				retError(clean, Error_unsupportedOperation(
					1, "D3D12GraphicsDeviceRef_createSwapchain() RGBA32f isn't supported"
				));
		}

		DXGI_SWAP_CHAIN_DESC1 desc1 = (DXGI_SWAP_CHAIN_DESC1) {
			.Format = format,
			.SampleDesc = (DXGI_SAMPLE_DESC) { .Count = 1 },
			.BufferUsage = usage,
			.BufferCount = 3,
			.Scaling = DXGI_SCALING_NONE,
			.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
			.AlphaMode = DXGI_ALPHA_MODE_IGNORE,
			.Flags = flags
		};

		gotoIfError3(clean, dxCheckSwapchain(instance->factory->lpVtbl->CreateSwapChainForHwnd(
			instance->factory,
			(IUnknown*) deviceExt->queues[EDxCommandQueue_Graphics].queue,
			window->nativeHandle,
			&desc1,
			NULL,
			NULL,
			&swapchainExt->swapchain
		), "CreateSwapChainForHwnd", e_rr));

		swapchain->requiresManualComposite = false;
		swapchain->presentMode = mode;
	}

	else {

		//ResizeBuffers recreates the back buffers IN PLACE, so there is nothing to retire and the resources
		//released below may still be executing. The wait is the API's requirement, paid here rather than by
		//every caller, and only on the frame that last presented THIS swapchain: a submit already known done,
		//or a swapchain that never presented, returns without waiting.

		gotoIfError3(clean, DxGraphicsDevice_waitSubmit(deviceRef, swapchainExt->lastSubmitId, e_rr));

		for(U8 i = 0; i < swapchain->base.images; ++i) {

			UnifiedTexture *unifiedTexture = TextureRef_getUnifiedTextureIntern(swapchainRef, NULL);
			unifiedTexture->currentImageId = 0;

			DxUnifiedTexture *managedImage = TextureRef_getImgExtT(swapchainRef, Dx, 0, i);

			//ResizeBuffers hands back buffers whose contents are undefined, so the slot starts never
			// initialised, like a new texture; the first barrier after this discards.

			managedImage->lastAccess = D3D12_BARRIER_ACCESS_NO_ACCESS;
			managedImage->lastLayout = D3D12_BARRIER_LAYOUT_UNDEFINED;
			managedImage->lastSync = D3D12_BARRIER_SYNC_NONE;

			ID3D12Resource *img = managedImage->image;

			if(img)
				img->lpVtbl->Release(img);
		}

		gotoIfError3(clean, dxCheckSwapchain(swapchainExt->swapchain->lpVtbl->ResizeBuffers(
			swapchainExt->swapchain,
			3, 0, 0, DXGI_FORMAT_UNKNOWN,
			flags
		), "ResizeBuffers", e_rr));
	}

	//Acquire images

	for(U8 i = 0; i < swapchain->base.images; ++i)
		gotoIfError3(clean, dxCheckSwapchain(swapchainExt->swapchain->lpVtbl->GetBuffer(
			swapchainExt->swapchain, i,
			&IID_ID3D12Resource, (void**) &TextureRef_getImgExtT(swapchainRef, Dx, 0, i)->image
		), "GetBuffer", e_rr));

clean:
	return s_uccess;
}

void DX_WRAP_FUNC(Swapchain_free)(Swapchain *swapchain, const Allocator *alloc) {

	(void) alloc;

	SwapchainRef *swapchainRef = (RefPtr*) swapchain - 1;
	DxSwapchain *swapchainExt = TextureRef_getImplExtT(DxSwapchain, swapchainRef);

	//Only the images borrowed from the presentation engine are released here; those are the GetBuffer
	// references this file took. A swapchain that owns its images never called GetBuffer, its images are
	// placed resources UnifiedTexture_createExt made, and UnifiedTexture_free releases exactly those.
	//Releasing them here as well is a double release (see the matching test in UnifiedTexture_free).

	if(!(swapchain->base.resource.flags & EGraphicsResourceFlag_InternalOwnsImages))
		for(U8 i = 0; i < swapchain->base.images; ++i) {

			ID3D12Resource *img = TextureRef_getImgExtT(swapchainRef, Dx, 0, i)->image;

			if(img)
				img->lpVtbl->Release(img);
		}

	if(swapchainExt->swapchain)
		swapchainExt->swapchain->lpVtbl->Release(swapchainExt->swapchain);
}
