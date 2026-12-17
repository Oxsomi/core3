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

//graphics/generic/pipeline.h

#pragma once
#include "types/container/list.h"
#include "types/container/string.h"
#include "types/container/texture_format.h"
#include "graphics/generic/pipeline_structs.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct RefPtr RefPtr;
typedef RefPtr GraphicsDeviceRef;
typedef RefPtr DeviceBufferRef;
typedef RefPtr PipelineLayoutRef;

//Graphics pipeline

typedef struct PipelineGraphicsInfo {

	VertexBindingLayout vertexLayout;        //Can be empty if pipeline generates all vertices itself

	Rasterizer rasterizer;

	DepthStencilState depthStencil;
	BlendState blendState;

	U8 msaa;                                 //EMSAASamples
	U8 topologyMode;                         //ETopologyMode
	U16 padding;

	U32 subPass;                             //When renderPass is used

	U32 patchControlPoints;                  //Only if TessellationShader feature is enabled.
	F32 msaaMinSampleShading;                //MSAA quality improvement (but extra perf overhead), set to > 0 to enable

	//One of these can be used but not together.

	//If DirectRendering is on (used in between start render).
	//Otherwise, this is ignored.

	U8 attachmentFormatsExt[8];              //ETextureFormatId

	U32 attachmentCountExt;
	EDepthStencilFormat depthFormatExt;

	//If DirectRendering is off (used in between start render pass).

	RefPtr *renderPass;                      //Required only if DirectRendering is not on.

} PipelineGraphicsInfo;

//Raytracing pipeline

typedef enum EPipelineFlags {
	EPipelineFlags_None                               = 0,
	EPipelineFlags_InternalWeakDeviceRef              = 1 << 0,       //Internal use only

	//Create the pipeline with driver introspection captured, so GraphicsDeviceRef_getPipelineExecutables can return
	// the per-stage ISA disassembly + VGPR/SGPR statistics.
	//Requires EGraphicsFeatures2_PipelineExecutableInfo on the device; ignored (no capture) otherwise.
	//Only set it for inspection: capture can disable pipeline caching / cost extra.

	EPipelineFlags_CaptureISA                         = 1 << 1
} EPipelineFlags;

//One numeric statistic the driver reports for a pipeline executable (e.g. "Used VGPRs" = 24).
//value holds the raw bits; reinterpret it per format.

typedef enum EPipelineStatisticFormat {
	EPipelineStatisticFormat_Bool,
	EPipelineStatisticFormat_I64,
	EPipelineStatisticFormat_U64,
	EPipelineStatisticFormat_F64
} EPipelineStatisticFormat;

typedef struct PipelineStatistic {
	CharString name;
	CharString description;
	U64 value;                                  //Bit pattern; reinterpret per format
	U8 format;                                  //EPipelineStatisticFormat
	U8 padding[7];
} PipelineStatistic;

TList(PipelineStatistic);

//One executable within a created pipeline (a compute pipeline has one; graphics/RT can have several).
//Carries the driver's ISA disassembly + the numeric statistics.
//Owns its strings + statistics list.

typedef struct PipelineExecutable {
	CharString name;                            //Driver's name, e.g. "Compute Shader"
	CharString description;
	CharString disassembly;                     //ISA text (first text internal representation), or empty
	U32 stages;                                 //Bit mask of EGfxPipelineStage this executable covers
	U32 subgroupSize;
	ListPipelineStatistic statistics;
} PipelineExecutable;

TList(PipelineExecutable);

void PipelineExecutable_free(PipelineExecutable *exec, const Allocator *alloc);
void ListPipelineExecutable_freeUnderlying(ListPipelineExecutable *list, const Allocator *alloc);

typedef struct PipelineRaytracingGroup {

	//Indices into the local stage offset
	//Set to U32_MAX to indicate "no shader" (as long as EPipelineRaytracingFlags_NoNull<X> is not set).
	//Intersection can be U32_MAX anyways for triangle geometry.

	U32 closestHit, anyHit, intersection;

} PipelineRaytracingGroup;

TList(PipelineRaytracingGroup);

typedef struct PipelineRaytracingInfo {

	U8 flags;                                //EPipelineRaytracingFlags
	U8 maxRecursionDepth;                    //1 or 2. For multiple bounces, use for loop in raygen shader.
	U16 pad0[3];

	//Only valid after construction

	ListPipelineRaytracingGroup groups;

	DeviceBufferRef *shaderBindingTable;     //Auto generated SBT

	//Layout: [ hits (groupCount), misses (missCount), raygens (raygenCount), callables (callableCount) ]

	U32 raygenCount, missCount;
	U32 callableCount, pad1[3];

} PipelineRaytracingInfo;

TList(PipelineGraphicsInfo);
TList(PipelineRaytracingInfo);
TList(PipelineStage);

typedef struct Pipeline {

	GraphicsDeviceRef *device;

	EPipelineType type;
	EPipelineFlags flags;

	U32 extensions;              //ESHExtension: union over the stages' binaries, minus their dormant extensions
	Bool statsTracked;           //Counted in the device's memory stats
	Bool gpuBytesEstimated;      //gpuBytes is its IR size, not what the driver compiled it to
	U8 padding[2];
	U32 gpuBytes;                //Its code on the device, see GraphicsDeviceRef_getMemoryStats
	U32 irBytes;                 //The DXIL or SPIR-V it was built from

	PipelineLayoutRef *layout;

	ListPipelineStage stages;

} Pipeline;

static_assert(sizeof(Pipeline) % 64 == 0, "Pipeline must be a 64 byte multiple, its backend ext follows it");

//True when any of the pipeline's stages is a mesh stage; such a pipeline is drawn with dispatchMesh

static inline Bool Pipeline_hasMeshStage(const Pipeline *pipeline) {

	if(!pipeline)
		return false;

	for(U64 i = 0; i < pipeline->stages.length; ++i) {
		if(pipeline->stages.ptr[i].stageType == EPipelineStage_MeshExt)
			return true;
	}

	return false;
}

typedef RefPtr PipelineRef;

#define Pipeline_ext(ptr, T) (!(ptr) ? NULL : (T##Pipeline*)(ptr + 1))        //impl
#define PipelineRef_ptr(ptr) RefPtr_data(ptr, Pipeline)

void *Pipeline_infoOffset(Pipeline *ref);
#define Pipeline_info(ptr, T) ((T*)Pipeline_infoOffset(ptr))

typedef struct SHFile SHFile;
typedef struct ListSHFile ListSHFile;

typedef enum ESHExtension ESHExtension;

//Get the first shader entry that's compatible with the current capabilities (extensions, shader model).
//And that has the same entrypointName and defines.
//Returns (U16 entryId, U16 binaryId) or U32_MAX if invalid
U32 GraphicsDeviceRef_getFirstShaderEntry(
	GraphicsDeviceRef *deviceRef,
	const SHFile *shaderBinary,
	const CharString *entrypointName,
	const ListCharString *defines,              //[ key, value ][]
	const ListCharString *uniforms,             //[ name, value ][]; value compared against the binary's uniform stringified
	ESHExtension disallow,                      //Extensions that should be disallowed (only find with extension disabled)
	ESHExtension require                        //Extensions that should be required (only find with extension enabled)
);

Bool GraphicsDeviceRef_createPipelineCompute(
	GraphicsDeviceRef *deviceRef,
	const SHFile *shaderBinary,
	const CharString *name,                     //Temporary name for debugging
	U32 entryId,                                //Identifier from getFirstShaderEntry
	const CharString *entryName,                //Optional: SPIRV entrypoint to use (NULL/empty = "main"); ignored for DXIL
	EPipelineFlags flags,
	PipelineLayoutRef *layout,
	PipelineRef **pipeline,
	Error *e_rr
);

//Driver introspection for a created pipeline: per-executable ISA disassembly + VGPR/SGPR statistics.
//The pipeline must have been created with EPipelineFlags_CaptureISA on a device with
// EGraphicsFeatures2_PipelineExecutableInfo.
//Backend: Vulkan (VK_KHR_pipeline_executable_properties); unsupported backends/devices return an error.
//Caller frees *result via ListPipelineExecutable_freeUnderlying.

Bool GraphicsDeviceRef_getPipelineExecutables(
	PipelineRef *pipeline,
	const Allocator *alloc,
	ListPipelineExecutable *result,
	Error *e_rr
);

Bool GraphicsDeviceRef_createPipelineGraphics(
	GraphicsDeviceRef *deviceRef,
	const ListSHFile *shaderBinary,
	ListPipelineStage *stages,                  //Will be moved
	const PipelineGraphicsInfo *info,
	const CharString *name,                     //Temporary name for debugging
	EPipelineFlags flags,
	PipelineLayoutRef *layout,
	PipelineRef **pipelines,
	Error *e_rr
);

//stages, groups will be freed
Bool GraphicsDeviceRef_createPipelineRaytracingExt(
	GraphicsDeviceRef *deviceRef,
	ListPipelineStage *stages,                  //Will be moved
	const ListSHFile *binaries,
	ListPipelineRaytracingGroup *groups,        //Will be moved
	const PipelineRaytracingInfo *info,
	const CharString *name,                     //Temporary name for debugging
	EPipelineFlags flags,
	PipelineLayoutRef *layout,
	PipelineRef **pipeline,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
