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

//graphics/d3d12/generic/dx_texture.c

#include "graphics/d3d12/dx_device.h"
#include "graphics/generic/interface.h"
#include "graphics/d3d12/dx_interface.h"
#include "graphics/generic/texture.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/instance.h"
#include "platforms/logx.h"
#include "types/container/list_basic_types.h"
#include "types/container/texture_format.h"
#include "types/container/string_unicode.h"
#include "types/base/constants.h"

void DX_WRAP_FUNC(UnifiedTexture_free)(TextureRef *textureRef) {

	const UnifiedTexture utex = TextureRef_getUnifiedTexture(textureRef, NULL);

	for(U8 i = 0; i < utex.images; ++i) {

		const DxUnifiedTexture *image = TextureRef_getImgExtT(textureRef, Dx, 0, i);

		if (
			image->image && (
			utex.resource.type != EResourceType_Swapchain ||
			(utex.resource.flags & EGraphicsResourceFlag_InternalOwnsImages)
		))
			image->image->lpVtbl->Release(image->image);
	}
}

UnifiedTexture *TextureRef_getUnifiedTextureIntern(TextureRef *tex, DeviceResourceVersion *version);

Bool DX_WRAP_FUNC(UnifiedTexture_create)(TextureRef *textureRef, const CharString *name, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = textureRef ?
		GraphicsDeviceRef_getAlloc(TextureRef_getUnifiedTexture(textureRef, NULL).resource.device) : NULL;

	UnifiedTexture *texture = TextureRef_getUnifiedTextureIntern(textureRef, NULL);

	//Prepare temporary free-ables and extended data.

	ListU16 temp16 = (ListU16) { 0 };
	ELockAcquire acq = ELockAcquire_Invalid;
	U32 dedicatedBlock = U32_MAX;        //A dedicated block that is pushed while its resource is not made yet

	GraphicsDevice *device = GraphicsDeviceRef_ptr(texture->resource.device);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	DXGI_FORMAT dxFormat = DXGI_FORMAT_UNKNOWN;
	DXGI_FORMAT dxFormatFullyQualified = DXGI_FORMAT_UNKNOWN;

	if(texture->depthFormat)
		dxFormatFullyQualified = dxFormat = EDepthStencilFormat_toDXFormat(texture->depthFormat);

	//We make everything typeless to allow an easy copy image for example

	else switch(texture->textureFormatId) {

		case ETextureFormatId_R8: case ETextureFormatId_R8s: case ETextureFormatId_R8u: case ETextureFormatId_R8i:
			dxFormat = DXGI_FORMAT_R8_TYPELESS;
			break;

		case ETextureFormatId_RG8 : case ETextureFormatId_RG8s: case ETextureFormatId_RG8u: case ETextureFormatId_RG8i:
			dxFormat = DXGI_FORMAT_R8G8_TYPELESS;
			break;

		case ETextureFormatId_RGBA8 : case ETextureFormatId_RGBA8s: case ETextureFormatId_RGBA8u: case ETextureFormatId_RGBA8i:
			dxFormat = DXGI_FORMAT_R8G8B8A8_TYPELESS;
			break;

		case ETextureFormatId_BGRA8:
			dxFormat = DXGI_FORMAT_B8G8R8A8_TYPELESS;
			break;

		case ETextureFormatId_R16 : case ETextureFormatId_R16s:
		case ETextureFormatId_R16u: case ETextureFormatId_R16i: case ETextureFormatId_R16f:
			dxFormat = DXGI_FORMAT_R16_TYPELESS;
			break;

		case ETextureFormatId_RG16 : case ETextureFormatId_RG16s:
		case ETextureFormatId_RG16u: case ETextureFormatId_RG16i: case ETextureFormatId_RG16f:
			dxFormat = DXGI_FORMAT_R16G16_TYPELESS;
			break;

		case ETextureFormatId_RGBA16 : case ETextureFormatId_RGBA16s:
		case ETextureFormatId_RGBA16u: case ETextureFormatId_RGBA16i: case ETextureFormatId_RGBA16f:
			dxFormat = DXGI_FORMAT_R16G16B16A16_TYPELESS;
			break;

		case ETextureFormatId_R32u: case ETextureFormatId_R32i: case ETextureFormatId_R32f:
			dxFormat = DXGI_FORMAT_R32_TYPELESS;
			break;

		case ETextureFormatId_RG32u: case ETextureFormatId_RG32i: case ETextureFormatId_RG32f:
			dxFormat = DXGI_FORMAT_R32G32_TYPELESS;
			break;

		case ETextureFormatId_RGB32u: case ETextureFormatId_RGB32i: case ETextureFormatId_RGB32f:
			dxFormat = DXGI_FORMAT_R32G32B32_TYPELESS;
			break;

		case ETextureFormatId_RGBA32u: case ETextureFormatId_RGBA32i: case ETextureFormatId_RGBA32f:
			dxFormat = DXGI_FORMAT_R32G32B32A32_TYPELESS;
			break;

		case ETextureFormatId_BGR10A2:                             dxFormat = DXGI_FORMAT_R10G10B10A2_TYPELESS;  break;
		case ETextureFormatId_RGB9E5:                              dxFormat = DXGI_FORMAT_R9G9B9E5_SHAREDEXP;    break;
		case ETextureFormatId_BC6H:                                dxFormat = DXGI_FORMAT_BC6H_TYPELESS;         break;

		case ETextureFormatId_BC4:    case ETextureFormatId_BC4s:  dxFormat = DXGI_FORMAT_BC4_TYPELESS;          break;
		case ETextureFormatId_BC5:    case ETextureFormatId_BC5s:  dxFormat = DXGI_FORMAT_BC5_TYPELESS;          break;

		case ETextureFormatId_BC7: case ETextureFormatId_BC7_sRGB: dxFormat = DXGI_FORMAT_BC7_TYPELESS;          break;

		default:
			retError(clean, Error_unsupportedOperation(
				0, "UnifiedTexture_create() was called with unsupported texture format"
			));
	}

	if(!texture->depthFormat)
		dxFormatFullyQualified = ETextureFormatId_toDXFormat(texture->textureFormatId);

	Bool isDeviceTexture = texture->resource.type == EResourceType_DeviceTexture;

	//Query about alignment and size

	D3D12_RESOURCE_DESC1 resourceDesc = (D3D12_RESOURCE_DESC1) {

		.Dimension =
			texture->type == ETextureType_3D ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D,

		.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT,
		.Width = texture->width,
		.Height = texture->height,
		.DepthOrArraySize = texture->length,
		.MipLevels = texture->levels,
		.Format = dxFormat,
		.SampleDesc = (DXGI_SAMPLE_DESC) { .Count = 1 << texture->sampleCount, .Quality = 0 }
	};

	if(!isDeviceTexture) {

		if(texture->depthFormat)
			resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

		else resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
	}

	if(texture->resource.flags & EGraphicsResourceFlag_ShaderWrite)
		resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

	if(!(texture->resource.flags & EGraphicsResourceFlag_ShaderRead) && texture->depthFormat)
		resourceDesc.Flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;

	//The tight alignment spec allows textures too; the driver just may ignore the request, unlike for buffers.
	//The explicit 64 KiB Alignment above has to be cleared along with it, exactly like the buffer path does.
	//GetResourceAllocationInfo2 honors the flag over the field and returns the driver's tight alignment, but
	// CreatePlacedResource2 still validates the field, so leaving it demands a 64 KiB offset while the allocator
	// correctly hands out the tight one the query returned.
	//That mismatch only surfaces once earlier allocations leave the heap cursor unaligned, which is why it
	// survived locally and failed CI, and only for textures, since buffers already cleared the field.

	#if D3D12_SDK_VERSION >= 618
		if(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_TightAlignment) {
			resourceDesc.Flags |= D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT;
			resourceDesc.Alignment = 0;
		}
	#endif

	//Allocate memory
	//
	//A swapchain normally allocates nothing: DXGI hands it the buffers.
	//One that OWNS them, which is a swapchain over a virtual window, allocates like any other texture,
	// except that it has N images where everything else has one.
	//A resource carries a SINGLE allocation, so those N become N PLACED resources at stride offsets into one heap,
	// which is what placed resources exist for.

	const Bool ownsImages = !!(texture->resource.flags & EGraphicsResourceFlag_InternalOwnsImages);

	if(texture->resource.type != EResourceType_Swapchain || ownsImages) {

		const U8 imageCount = ownsImages ? texture->images : 1;

		D3D12_RESOURCE_ALLOCATION_INFO1 allocInfo = (D3D12_RESOURCE_ALLOCATION_INFO1) { 0 };
		D3D12_RESOURCE_ALLOCATION_INFO retVal = (D3D12_RESOURCE_ALLOCATION_INFO) { 0 };
		D3D12_RESOURCE_ALLOCATION_INFO *res = NULL;

		//Small texture optimization:
		//DeviceTextures with certain properties allow 4KiB alignment rather than 64KiB.
		// (This generally happens when the mip 0 size is <64KiB)
		//RenderTextures or DepthStencils can't.
		//This saves some space.

		//It is asked for through the resource desc, which the placed resource is then created with too.
		//Tight alignment (an Alignment of 0) already lets the driver go below it.

		if (texture->resource.type == EResourceType_DeviceTexture && resourceDesc.Alignment) {

			resourceDesc.Alignment = D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT;

			res = deviceExt->device->lpVtbl->GetResourceAllocationInfo2(
				deviceExt->device, &retVal, 0, 1, &resourceDesc, &allocInfo
			);

			//Small alignment failed, try again with default alignment.

			if (!res || allocInfo.Alignment != D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT || allocInfo.SizeInBytes == U64_MAX) {

				resourceDesc.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
				allocInfo = (D3D12_RESOURCE_ALLOCATION_INFO1) { 0 };
				retVal = (D3D12_RESOURCE_ALLOCATION_INFO) { 0 };

				res = deviceExt->device->lpVtbl->GetResourceAllocationInfo2(
					deviceExt->device, &retVal, 0, 1, &resourceDesc, &allocInfo
				);
			}
		}

		else res = deviceExt->device->lpVtbl->GetResourceAllocationInfo2(
			deviceExt->device, &retVal, 0, 1, &resourceDesc, &allocInfo
		);

		if(!res)
			retError(clean, Error_invalidState(0, "D3D12UnifiedTexture_create() couldn't query allocInfo"));

		//TODO: versioned image

		DxUnifiedTexture *managedImageExt = TextureRef_getImgExtT(textureRef, Dx, 0, 0);

		Bool cpuSided = texture->resource.flags & EGraphicsResourceFlag_CPUAllocatedBit;
		const Bool demoteFirst = texture->resource.flags & EGraphicsResourceFlag_DemoteFirst;

		//Dedicated allocations for depth stencil and render targets that are >=512px
		//Magic number from NV best practices and seems to match Vulkan's behavior closely.
		//Also for anything the OS may demote first (EGraphicsResourceFlag_DemoteFirst), whatever its size or the device
		//type: a residency priority is a heap's, and a shared heap would lower the resources placed beside it too.

		if (
			imageCount == 1 &&
			(demoteFirst || (
				!isDeviceTexture &&
				texture->width >= 512 && texture->height >= 512 &&
				device->info.type == EGraphicsDeviceType_Dedicated
			))
		) {

			//DemoteFirst rides the first argument, so a demoted render target or depth stencil lands at Low instead
			//of the High a dedicated one that is not demoted gets

			const EDeviceMemoryPriority priority = DxGraphicsDevice_priorityOf(
				!!(texture->resource.flags & (EGraphicsResourceFlag_CPUAllocatedBit | EGraphicsResourceFlag_DemoteFirst)),
				texture->resource.type != EResourceType_DeviceTexture
			);

			DeviceMemoryBlock block = (DeviceMemoryBlock) {
				.isActive = true,
				.typeExt = (U32) allocInfo.Alignment,
				.allocationTypeExt = !cpuSided,        //Don't share dedicated and non dedicated allocations
				.isDedicated = true,
				.priority = (U8) priority
			};

			if(device->flags & EGraphicsDeviceFlags_IsDebug)
				Error_captureStackTrace(block.stackTrace, (U8) (sizeof(block.stackTrace) / sizeof(void*)), 1);

			if(allocInfo.SizeInBytes > device->info.capabilities.maxAllocationSize)
				retError(clean, Error_invalidState(0, "D3D12UnifiedTexture_create() couldn't allocate resource size!"));

			U64 usedMem = DX_WRAP_FUNC(GraphicsDevice_getMemoryBudget)(device, !cpuSided);
			U64 maxAlloc = cpuSided ? device->info.capabilities.sharedMemory : device->info.capabilities.dedicatedMemory;

			if(usedMem != U64_MAX && usedMem + allocInfo.SizeInBytes > maxAlloc)
				retError(clean, Error_outOfMemory(0, "Dedicated memory block allocation would exceed available memory"));

			//Forbidden from going past the OS budget (GraphicsDeviceRef_forbidOverBudgetFallback): refused before anything is
			// set aside, and the resource is created not resident and made resident under the OS's budget

			D3D12_HEAP_DESC heap = getDxHeapDesc(
				device, &cpuSided, allocInfo.Alignment, EResourceType_Undefined, false, false, false, false
			);

			const Bool forbidden = DxGraphicsDevice_forbidsOverBudget(device);

			if(forbidden) {
				gotoIfError3(clean, DxGraphicsDevice_checkBudget(
					device, DxGraphicsDevice_heapInVideoMemory(device, &heap), allocInfo.SizeInBytes, e_rr
				));

				heap.Flags |= D3D12_HEAP_FLAG_CREATE_NOT_RESIDENT;
			}

			acq = SpinLock_lock(&device->allocator.lock, U64_MAX);

			if(device->allocator.blocks.length >= U32_MAX)
				retError(clean, Error_invalidState(0, "D3D12UnifiedTexture_create() couldn't allocate dedicated block"));

			U32 blockId = (U32) device->allocator.blocks.length;
			gotoIfError3(clean, ListDeviceMemoryBlock_pushBack(&device->allocator.blocks, block, alloc, e_rr));
			dedicatedBlock = blockId;

			AllocationBuffer *allocBuf = &device->allocator.blocks.ptrNonConst[blockId].allocations;

			const AllocationBufferCreate bufferCreate = (AllocationBufferCreate) {
				.size = allocInfo.SizeInBytes,
				.nonLinearAlignment = 0,
				.alloc = alloc,
				.allocationBuffer = allocBuf
			};

			gotoIfError3(clean, AllocationBuffer_create(&bufferCreate, true, e_rr));

			const AllocationBufferAllocate allocate = (AllocationBufferAllocate) {
				.allocationBuffer = allocBuf,
				.alignment = allocInfo.Alignment,
				.isNonLinearResource = false,
				.alloc = alloc
			};

			U8 *dummy = NULL;
			gotoIfError3(clean, AllocationBuffer_allocateBlock(&allocate, allocInfo.SizeInBytes, (const U8**) &dummy, e_rr));

			if(acq == ELockAcquire_Acquired)
				SpinLock_unlock(&device->allocator.lock);

			acq = ELockAcquire_Invalid;

			D3D12_CLEAR_VALUE clearValue = (D3D12_CLEAR_VALUE) { .Format = dxFormatFullyQualified };

			if(device->flags & EGraphicsDeviceFlags_IsDebug)
				Log_debugLnx(
					"-- Graphics: Allocating dedicated memory block (%"PRIu32" with size %"PRIu64")\n"
					"\t%s (Memory left: %"PRIu64")",
					blockId,
					allocInfo.SizeInBytes,
					cpuSided ? "Cpu sided allocation" : "Gpu sided allocation",
					maxAlloc - usedMem
				);

			gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommittedResource3(
				deviceExt->device,
				&heap.Properties,
				heap.Flags,
				&resourceDesc,
				D3D12_BARRIER_LAYOUT_COMMON,
				texture->resource.type == EResourceType_DeviceTexture ? NULL : &clearValue,
				NULL, 0, NULL,
				&IID_ID3D12Resource,
				(void**) &managedImageExt->image
			), e_rr));

			if(forbidden)
				gotoIfError3(clean, DxGraphicsDevice_makeResident(
					device, (ID3D12Pageable*) managedImageExt->image, e_rr
				));

			DxGraphicsDevice_setResidencyPriority(deviceExt, (ID3D12Pageable*) managedImageExt->image, priority);

			texture->resource.allocated = true;
			texture->resource.blockId = blockId;
			texture->resource.blockOffset = 0;
			dedicatedBlock = U32_MAX;
		}

		else {

			//Every image came from the same resourceDesc,
			// so one query describes all of them and they sit at a constant stride.
			//For the single image case this is exactly the size the query returned.

			const U64 alignment = allocInfo.Alignment;
			const U64 stride = alignment
				? (allocInfo.SizeInBytes + alignment - 1) / alignment * alignment
				: allocInfo.SizeInBytes;

			DxBlockRequirements req = (DxBlockRequirements) {
				.flags = EDxBlockFlags_None,
				.alignment = (U32) allocInfo.Alignment,
				.length = stride * imageCount
			};

			DeviceMemoryBlock block;
			gotoIfError3(clean, DX_WRAP_FUNC(DeviceMemoryAllocator_allocate)(
				&device->allocator,
				&req,
				cpuSided,
				&texture->resource.blockId,
				&texture->resource.blockOffset,
				texture->resource.type,
				name,
				&block, e_rr
			));

			texture->resource.allocated = true;

			D3D12_CLEAR_VALUE clearValue = (D3D12_CLEAR_VALUE) { .Format = dxFormatFullyQualified };

			for(U8 i = 0; i < imageCount; ++i) {

				DxUnifiedTexture *imageExt = TextureRef_getImgExtT(textureRef, Dx, 0, i);

				gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreatePlacedResource2(
					deviceExt->device,
					block.ext,
					texture->resource.blockOffset + stride * i,
					&resourceDesc,
					D3D12_BARRIER_LAYOUT_COMMON,
					texture->resource.type == EResourceType_DeviceTexture ? NULL : &clearValue,
					0, NULL,
					&IID_ID3D12Resource,
					(void**) &imageExt->image
				), e_rr));
			}
		}
	}

	//Name resources

	for(U8 i = 0; i < texture->images; ++i) {

		DxUnifiedTexture *managedImageExt = TextureRef_getImgExtT(textureRef, Dx, 0, i);

		//A new texture starts never initialised: the zeroed layout would read as COMMON, so UNDEFINED is set
		// explicitly and the first barrier ever discards. Swapchain images run this loop too, at create and re-create.

		managedImageExt->lastAccess = D3D12_BARRIER_ACCESS_NO_ACCESS;
		managedImageExt->lastLayout = D3D12_BARRIER_LAYOUT_UNDEFINED;

		if((device->flags & EGraphicsDeviceFlags_IsDebug) && name && CharString_length(*name)) {
			gotoIfError3(clean, CharString_toUTF16(*name, alloc, &temp16, e_rr));
			gotoIfError3(clean, dxCheck(managedImageExt->image->lpVtbl->SetName(managedImageExt->image, temp16.ptr), e_rr));
			ListU16_free(&temp16, alloc);
		}
	}

clean:

	//A dedicated block whose resource was not made is given back, since the texture never took it and so never frees it.
	//Trailing inactive blocks go as well, as when a texture frees its block.

	if(dedicatedBlock != U32_MAX) {

		const ELockAcquire relock = acq == ELockAcquire_Acquired ? acq : SpinLock_lock(&device->allocator.lock, U64_MAX);

		if(relock >= ELockAcquire_Success) {

			DeviceMemoryBlock *pushed = &device->allocator.blocks.ptrNonConst[dedicatedBlock];
			AllocationBuffer_free(&pushed->allocations, alloc);
			pushed->isActive = false;

			while(device->allocator.blocks.length && !ListDeviceMemoryBlock_last(device->allocator.blocks)->isActive)
				ListDeviceMemoryBlock_popBack(&device->allocator.blocks, NULL, NULL);

			if(relock == ELockAcquire_Acquired && acq != ELockAcquire_Acquired)
				SpinLock_unlock(&device->allocator.lock);
		}
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->allocator.lock);

	//After the allocator lock, as a buffer's. A texture has no device address, so DRED's own object pointer is what
	// finds it. Swapchains are left out: a resize replaces their images without freeing the resource.

	if(s_uccess && texture->resource.type != EResourceType_Swapchain)
		for(U8 i = 0; i < texture->images && s_uccess; ++i)
			s_uccess = GraphicsDevice_registerResource(
				device, textureRef,
				DxObject_identity((IUnknown*) TextureRef_getImgExtT(textureRef, Dx, 0, i)->image), name, e_rr
			);

	ListU16_free(&temp16, alloc);
	return s_uccess;
}

Bool DxUnifiedTexture_transition(
	ListDxTrackedResource *trackedResources,
	DxUnifiedTexture *image,
	D3D12_BARRIER_SYNC sync,
	D3D12_BARRIER_ACCESS access,
	D3D12_BARRIER_LAYOUT layout,
	const D3D12_BARRIER_SUBRESOURCE_RANGE *range,
	ListD3D12_TEXTURE_BARRIER *imageBarriers,
	D3D12_BARRIER_GROUP *dependency,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	//"Never initialised" is its own state: a new texture starts at UNDEFINED and only that first barrier ever
	// discards. A submit reset returns lastSync to NONE but never touches lastLayout, so contents survive it.

	const Bool neverInit = image->lastLayout == D3D12_BARRIER_LAYOUT_UNDEFINED;

	//Avoid duplicate barriers except in one case:
	//direct3d12 has the concept of UAVBarriers, which always need to be inserted in-between two compute calls.
	//Otherwise, it's not synchronized correctly.
	//A duplicate is same sync, access AND layout: a barrier that changes the layout is not a duplicate.

	if (
		image->lastSync == sync && image->lastAccess == access && layout == image->lastLayout &&
		!(access & D3D12BarrierAccess_Write)
	)
		return s_uccess;

	//Handle image barrier

	//The first use of a resource has SyncBefore NONE, and the spec demands AccessBefore NO_ACCESS with it;
	// the zeroed initial access reads as ACCESS_COMMON, which is invalid in that combination.

	const D3D12_TEXTURE_BARRIER imageBarrier = (D3D12_TEXTURE_BARRIER) {

		.SyncBefore = image->lastSync,
		.SyncAfter = sync,

		.AccessBefore = image->lastSync == D3D12_BARRIER_SYNC_NONE ? D3D12_BARRIER_ACCESS_NO_ACCESS : image->lastAccess,
		.AccessAfter = access,

		//The layout before is always the last layout: layout is a property of the resource that outlives a
		// submit, so a reset leaves it in place and the first barrier of a submit keeps the contents.
		//Only the never initialised state discards, through UNDEFINED: the validator refuses LAYOUT_COMMON
		// as the before layout of a NO_ACCESS barrier. The DISCARD flag is what makes that first use count as
		// the resource's initialization: NOT_ZEROED render target capable resources must see a discard, clear
		// or copy first, and only a flagged barrier is the discard (an unflagged UNDEFINED transition leaves
		// compression metadata uninitialized).

		.LayoutBefore = image->lastLayout,
		.LayoutAfter = layout,

		.Flags =
			neverInit ? D3D12_TEXTURE_BARRIER_FLAG_DISCARD : D3D12_TEXTURE_BARRIER_FLAG_NONE,

		.pResource = image->image,

		.Subresources = *range
	};

	//Track the resource before mutating it: the submit reset can then return it to NONE. A failed tracked push
	// leaves the state untouched and unlisted; a failed barrier push after the tracked one leaves a listed
	// resource whose reset is a no-op, and neither path records a barrier for untracked state.

	if (imageBarrier.SyncBefore == D3D12_BARRIER_SYNC_NONE)
		gotoIfError3(clean, ListDxTrackedResource_pushBack(trackedResources, (DxTrackedResource *)image, alloc, e_rr));

	gotoIfError3(clean, ListD3D12_TEXTURE_BARRIER_pushBack(imageBarriers, imageBarrier, alloc, e_rr));

	image->lastLayout = imageBarrier.LayoutAfter;
	image->lastSync = imageBarrier.SyncAfter;
	image->lastAccess = imageBarrier.AccessAfter;

	dependency->pTextureBarriers = imageBarriers->ptr;
	dependency->NumBarriers = (U32) imageBarriers->length;

clean:
	return s_uccess;
}
