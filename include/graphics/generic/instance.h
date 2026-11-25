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

//graphics/generic/instance.h

#pragma once
#include "graphics/generic/device_info.h"
#include "types/base/atomic.h"
#include "types/container/string.h"
#include "types/container/ref_ptr.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct RefPtr RefPtr;
typedef struct RefPtrType RefPtrType;
typedef struct Allocator Allocator;

typedef struct GraphicsApplicationInfo {
	CharString name;
	U32 version, padding;
} GraphicsApplicationInfo;

//EGraphicsApi (and the GRAPHICS_API_* defines) live in device_info.h, which this header includes,
// moved there for C++ layer compatibility (see the note at its definition).

extern const C8 *EGraphicsApi_name[EGraphicsApi_Count];

typedef enum EGraphicsInstanceFlags {
	EGraphicsInstanceFlags_None              = 0,
	EGraphicsInstanceFlags_IsDebug           = 1 << 0,
	EGraphicsInstanceFlags_IsVerbose         = 1 << 1,
	EGraphicsInstanceFlags_DisableDebug      = 1 << 2,
	EGraphicsInstanceFlags_DisableGPUBV      = 1 << 3    //Disable GPU based validation (but keep other debugging)
} EGraphicsInstanceFlags;

//RefPtrTypes of every object kind the instance (and its devices) can create.
//The instance owns them in an allocation of their own, since each must outlive every RefPtr created with it.
//It is filled in GraphicsInstance_create and read only from then on, so a write into it faults under the guard allocator.
//The lengths depend on the api's ext sizes, the allocator is the one the instance was created with.

//The three pipeline types share EGraphicsTypeId_Pipeline but differ in length: graphics and raytracing
// pipelines store their info block behind the backend data (Pipeline_infoOffset), compute has none.
//Each object carries the RefPtrType that created it, so freeing uses the right length per kind.

typedef struct GraphicsObjectTypes {
	RefPtrType device, buffer, deviceTexture, renderTexture, depthStencil, swapchain;
	RefPtrType pipelineCompute, pipelineGraphics, pipelineRaytracing, sampler, blas, tlas;
	RefPtrType opacityMicromap;
	RefPtrType descriptorLayout, descriptorTable, descriptorHeap, pipelineLayout;
	RefPtrType commandList;
} GraphicsObjectTypes;

typedef struct GraphicsInstance {

	GraphicsApplicationInfo application;

	EGraphicsApi api;
	U32 apiVersion;

	EGraphicsInstanceFlags flags;
	U32 padding[13];

	//Validation messages the api's debug layers reported, so CI can hard fail when any slip through.
	//They live on the instance because the backends run as their own DLLs and share it through this memory.

	AtomicI64 validationErrors;
	AtomicI64 validationWarnings;

	const Allocator *alloc;             //Allocator all graphics objects of this instance are created with

	const GraphicsObjectTypes *types;

} GraphicsInstance;

static_assert(sizeof(GraphicsInstance) % 64 == 0, "GraphicsInstance must be a 64 byte multiple, its backend ext follows it");

typedef RefPtr GraphicsInstanceRef;
typedef struct ListGraphicsDeviceInfo ListGraphicsDeviceInfo;

#define GraphicsInstance_ext(ptr, T) (!ptr ? NULL : (T##GraphicsInstance*)(ptr + 1))        //impl
#define GraphicsInstanceRef_ptr(ptr) RefPtr_data(ptr, GraphicsInstance)

Bool GraphicsInterface_create(Error *e_rr);              //Prepare interface to query info about supported APIs
Bool GraphicsInterface_supportsApi(EGraphicsApi api);

//Resolves EGraphicsApi_Count into the default api of the current platform
EGraphicsApi EGraphicsApi_resolve(EGraphicsApi api);

//Make the RefPtrType used to allocate the GraphicsInstance itself.
//The result must stay alive for as long as the instance does (see RefPtr_create).
//GraphicsInterface_create() must have been called before for a valid result (object sizes).
RefPtrType GraphicsInstance_makeType(EGraphicsApi api, const Allocator *alloc);

Bool GraphicsInstance_create(
	const GraphicsApplicationInfo *info,
	EGraphicsApi api,                                    //EGraphicsApi_Count = Default
	EGraphicsInstanceFlags flags,
	const Allocator *alloc,                              //Must match type->alloc
	const RefPtrType *type,                              //GraphicsInstance_makeType (must outlive instance)
	GraphicsInstanceRef **inst,
	Error *e_rr
);

//disabledCaps may be NULL; set bits are removed before returning devices or applying requiredCapabilities.
//OXC3_DISABLE_CAPABILITIES adds named exclusions to this mask, and dependent capabilities are cleared too.
//featuresExt uses the instance's API. Returned infos are owned by the caller and use the instance's allocator.

Bool GraphicsInstance_getDeviceInfos(
	const GraphicsInstance *inst,
	ListGraphicsDeviceInfo *infos,
	const GraphicsDeviceCapFlags *disabledCaps,
	Error *e_rr
);

//How many validation errors and warnings the api's debug layers reported so far (0 when validation is off).
//Performance and info messages aren't counted, only real errors and warnings.
//Warnings also count descriptors a debug device's bindless table still held when it was freed.
U64 GraphicsInstance_getValidationErrors(GraphicsInstance *inst);
U64 GraphicsInstance_getValidationWarnings(GraphicsInstance *inst);

TList(GraphicsDeviceInfo);

static const U64 GraphicsInstance_vendorMaskAll = 0xFFFFFFFFFFFFFFFF;
static const U64 GraphicsInstance_deviceTypeAll = 0xFFFFFFFFFFFFFFFF;

Bool GraphicsInstance_getPreferredDevice(
	const GraphicsInstance *inst,
	const GraphicsDeviceCapabilities *requiredCapabilities,
	const GraphicsDeviceCapFlags *disabledCaps,
	U64 vendorMask,
	U64 deviceTypeMask,
	GraphicsDeviceInfo *deviceInfo,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
