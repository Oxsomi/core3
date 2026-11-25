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

//graphics/d3d12/generic/dx_vendor_extension.c
//
//Vendor shader extensions of D3D12 (ESHExtension2_VendorDxil).
//NVIDIA's driver is told which UAV is the fake one per compute or graphics PSO, and for state objects by the device.
//AMD's devices are made next to the instance's AGS context, in the one translation unit that includes the AGS header.
//Both read their reserved UAV from every root signature (DxPipelineLayout).

#include "graphics/d3d12/dx_device.h"
#include "platforms/platform.h"
#include "platforms/logx.h"

#include <nvapi.h>
#include <nvShaderExtnEnums.h>

//OXC3_NO_VENDOR_SHADER_EXTENSIONS leaves the extensions unclaimed, which keeps a device on the plain D3D12 creation path.

Bool DxVendorExtension_isDisabled() {

	Bool disabled = false;

	if(!Platform_getEnvBool(
		CharString_createRefCStrConst("OXC3_NO_VENDOR_SHADER_EXTENSIONS"), Platform_instance->alloc, &disabled, NULL
	))
		return false;

	return disabled;
}

//NVAPI declares these for C++ only, so they are mirrored here to match nvapi.h.

typedef struct DxNvExtensionDesc {
	NvU32 baseVersion;
	NvU32 psoExtension;
} DxNvExtensionDesc;

typedef struct DxNvSlotDesc {
	DxNvExtensionDesc base;
	NvU32 version;
	NvU32 uavSlot;
	NvU32 registerSpace;
} DxNvSlotDesc;

NvAPI_Status __cdecl NvAPI_D3D12_IsNvShaderExtnOpCodeSupported(ID3D12Device *device, NvU32 opCode, _Bool *supported);

NvAPI_Status __cdecl NvAPI_D3D12_CreateComputePipelineState(
	ID3D12Device *device, const D3D12_COMPUTE_PIPELINE_STATE_DESC *desc,
	NvU32 numExtensions, const DxNvExtensionDesc **extensions, ID3D12PipelineState **pipeline
);

NvAPI_Status __cdecl NvAPI_D3D12_CreateGraphicsPipelineState(
	ID3D12Device *device, const D3D12_GRAPHICS_PIPELINE_STATE_DESC *desc,
	NvU32 numExtensions, const DxNvExtensionDesc **extensions, ID3D12PipelineState **pipeline
);

Bool DxVendorExtension_nvSupportsShaderClock(ID3D12Device10 *device) {

	_Bool supported = false;

	const NvAPI_Status status =
		NvAPI_D3D12_IsNvShaderExtnOpCodeSupported((ID3D12Device*) device, NV_EXTN_OP_GET_SPECIAL, &supported);

	return status == NVAPI_OK && supported;
}

//Compute and graphics PSOs get the slot through the PSO extension of NVAPI's creation calls.
//Those PSOs have no cached blob, so they stay out of the pipeline library.

Bool DxVendorExtension_createNvPipeline(
	ID3D12Device10 *device, Bool isCompute, const void *desc, ID3D12PipelineState **result, Error *e_rr
) {

	Bool s_uccess = true;

	const DxNvSlotDesc slot = (DxNvSlotDesc) {
		.base = (DxNvExtensionDesc) {
			.baseVersion = (NvU32) (sizeof(DxNvExtensionDesc) | (1 << 16)),
			.psoExtension = 5            //NV_PSO_SET_SHADER_EXTENSION_SLOT_AND_SPACE
		},
		.version = (NvU32) (sizeof(DxNvSlotDesc) | (1 << 16)),
		.uavSlot = 0,
		.registerSpace = DX_NV_EXTENSION_SPACE
	};

	const DxNvExtensionDesc *extensions[1] = { &slot.base };

	const NvAPI_Status status = isCompute ?
		NvAPI_D3D12_CreateComputePipelineState(
			(ID3D12Device*) device, (const D3D12_COMPUTE_PIPELINE_STATE_DESC*) desc, 1, extensions, result
		) :
		NvAPI_D3D12_CreateGraphicsPipelineState(
			(ID3D12Device*) device, (const D3D12_GRAPHICS_PIPELINE_STATE_DESC*) desc, 1, extensions, result
		);

	if(status != NVAPI_OK)
		retError(clean, Error_invalidState(0, "DxVendorExtension_createNvPipeline() NVAPI couldn't create the pipeline"));

clean:
	return s_uccess;
}

//Every state object the device creates after this takes the slot, so it is set before the first one.

Bool DxVendorExtension_setNvDeviceSlot(ID3D12Device10 *device) {
	return NvAPI_D3D12_SetNvShaderExtnSlotSpace((IUnknown*) device, 0, DX_NV_EXTENSION_SPACE) == NVAPI_OK;
}
