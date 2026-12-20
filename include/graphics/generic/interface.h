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

//graphics/generic/interface.h

#pragma once
#include "graphics/generic/instance.h"
#include "types/container/list_basic_types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef enum ECommandOp ECommandOp;
typedef enum EResourceType EResourceType;

typedef union ResourceRange ResourceRange;
typedef struct Sampler Sampler;
typedef struct BLAS BLAS;
typedef struct TLAS TLAS;
typedef struct OpacityMicromap OpacityMicromap;
typedef struct Pipeline Pipeline;
typedef struct Swapchain Swapchain;
typedef struct CommandList CommandList;
typedef struct DeviceBuffer DeviceBuffer;
typedef struct TextureRange TextureRange;
typedef struct DescriptorLayout DescriptorLayout;
typedef struct DescriptorTable DescriptorTable;
typedef struct DescriptorHeap DescriptorHeap;
typedef struct PipelineLayout PipelineLayout;
typedef struct GraphicsDevice GraphicsDevice;
typedef struct SHBinaryInfo SHBinaryInfo;
typedef struct SHEntry SHEntry;
typedef struct DeviceMemoryAllocator DeviceMemoryAllocator;
typedef struct CBufferData CBufferData;
typedef struct Descriptor Descriptor;

typedef struct ListDescriptor ListDescriptor;
typedef struct ListSHFile ListSHFile;
typedef struct ListPipelineExecutable ListPipelineExecutable;
typedef struct ListCommandListRef ListCommandListRef;
typedef struct ListSwapchainRef ListSwapchainRef;
typedef struct DeviceMemoryBlock DeviceMemoryBlock;

typedef struct RefPtr RefPtr;

typedef RefPtr BLASRef;
typedef RefPtr TLASRef;
typedef RefPtr OpacityMicromapRef;
typedef RefPtr TextureRef;
typedef RefPtr DeviceTextureRef;
typedef RefPtr DeviceBufferRef;
typedef RefPtr GraphicsDeviceRef;
typedef RefPtr SwapchainRef;
typedef RefPtr DescriptorLayoutRef;
typedef RefPtr DescriptorTableRef;
typedef RefPtr DescriptorHeapRef;
typedef RefPtr PipelineLayoutRef;

//GraphicsObjectSize and its helpers live in graphics_types.h, since texture.h needs them and is included
//from underneath this header.

typedef struct GraphicsObjectSizes {
	GraphicsObjectSize blas, tlas, pipeline, sampler, buffer, image, swapchain, device, instance;
	GraphicsObjectSize descriptorLayout, descriptorTable, descriptorHeap, pipelineLayout;
	GraphicsObjectSize opacityMicromap;
} GraphicsObjectSizes;

//Dynamic linking will load the dlls to generate the function tables.
//Static linking should be preferred for better inlining / reduced code size.
//While dynamic linking should be preferred for debugging and easily switching from Vulkan to D3D12 for example.
//All functions except creating a graphics instance expect
// that GraphicsInterface_init was called before, undefined behavior otherwise.
//GraphicsInstance automatically calls GraphicsInterface_init which guards against multiple inits.

#ifndef GRAPHICS_API_DYNAMIC

	Bool GraphicsInterface_init(Error *e_rr);
	Bool GraphicsInterface_supports(EGraphicsApi api);
	impl const GraphicsObjectSizes *GraphicsInterface_getObjectSizes(EGraphicsApi api);

#else

	//RTAS

	typedef void (*OpacityMicromap_freeImpl)(OpacityMicromap *micromap);
	typedef Bool (*OpacityMicromap_initImpl)(OpacityMicromap *micromap, Error *e_rr);

	typedef Bool (*OpacityMicromapRef_flushImpl)(
		void *commandBuffer, GraphicsDeviceRef *deviceRef, OpacityMicromapRef *pending, Error *e_rr
	);

	typedef void (*BLAS_freeImpl)(BLAS *blas);
	typedef Bool (*BLAS_initImpl)(BLAS *blas, Error *e_rr);
	typedef Bool (*BLASRef_flushImpl)(void *commandBuffer, GraphicsDeviceRef *deviceRef, BLASRef *pending, Error *e_rr);

	//Compaction in two halves; the generic layer has already checked that it may happen at all.
	//
	//prepareCompact runs at RECORD time: read the postbuild size and allocate the destination, reporting
	//recorded = false when the driver found no saving.
	//
	//compact runs at SUBMIT time with the live command buffer: record the copy, swap the structure over,
	//and hand the old one to the frame's in-flight list. Neither half waits on the device.

	typedef Bool (*BLASRef_prepareCompactImpl)(GraphicsDeviceRef *deviceRef, BLASRef *blas, Bool *recorded, Error *e_rr);
	typedef Bool (*BLASRef_compactImpl)(void *commandBuffer, GraphicsDeviceRef *deviceRef, BLASRef *blas, Error *e_rr);

	typedef void (*TLAS_freeImpl)(TLAS *tlas);
	typedef Bool (*TLAS_initImpl)(TLAS *tlas, Error *e_rr);
	typedef Bool (*TLASRef_flushImpl)(void *commandBuffer, GraphicsDeviceRef *deviceRef, TLASRef *pending, Error *e_rr);

	//Pipelines

	typedef Bool (*GraphicsDevice_createPipelineComputeImpl)(
		GraphicsDevice *device,
		const CharString *name,
		const CharString *entryName,
		Pipeline *pipeline,
		const SHBinaryInfo *buf,
		const SHEntry *entry,
		Error *e_rr
	);

	typedef Bool (*GraphicsDevice_createPipelineGraphicsImpl)(
		GraphicsDevice *dev,
		const ListSHFile *binaries,
		const CharString *name,
		Pipeline *pipeline,
		Error *e_rr
	);

	typedef Bool (*GraphicsDevice_createPipelineRaytracingImpl)(
		GraphicsDeviceRef *deviceRef,
		const ListSHFile *binaries,
		const CharString *name,
		U8 maxPayloadSize,
		U8 maxAttributeSize,
		const ListU32 *binaryIndices,
		Pipeline *pipeline,
		Error *e_rr
	);

	typedef void (*Pipeline_freeImpl)(Pipeline *pipeline, const Allocator *alloc);

	typedef Bool (*Pipeline_getExecutablesImpl)(
		Pipeline *pipeline, const Allocator *alloc, ListPipelineExecutable *result, Error *e_rr
	);

	//Shader targets other than the device itself that its driver can still compile for, if any.

	typedef Bool (*GraphicsDeviceRef_listShaderTargetsImpl)(
		GraphicsDeviceRef *deviceRef, const Allocator *alloc, ListCharString *result, Error *e_rr
	);

	//Which of those the next device created in this process compiles for.

	typedef Bool (*GraphicsDeviceRef_selectShaderTargetImpl)(
		GraphicsDeviceRef *deviceRef, const CharString *name, Error *e_rr
	);

	//Sampler

	typedef Bool (*GraphicsDeviceRef_createSamplerImpl)(
		GraphicsDeviceRef *dev, Sampler *sampler, const CharString *name, Error *e_rr
	);

	typedef void (*Sampler_freeImpl)(Sampler *sampler);

	//Device buffer

	typedef Bool (*GraphicsDeviceRef_createBufferImpl)(
		GraphicsDeviceRef *dev, DeviceBuffer *buf, const CharString *name, Error *e_rr
	);

	typedef void (*DeviceBuffer_freeImpl)(DeviceBuffer *buffer);

	typedef Bool (*DeviceBufferRef_pullImpl)(
		void *commandBuffer,
		GraphicsDeviceRef *deviceRef,
		DeviceBufferRef *resource,
		U64 offset,
		U64 len,
		U64 stagingOffset,
		Error *e_rr
	);

	typedef Bool (*DeviceTextureRef_pullImpl)(
		void *commandBuffer,
		GraphicsDeviceRef *deviceRef,
		DeviceTextureRef *resource,
		const TextureRange *range,
		U64 stagingOffset,
		U64 *rowPitch,
		Error *e_rr
	);

	typedef Bool (*DeviceBufferRef_flushImpl)(
		void *commandBuffer,
		GraphicsDeviceRef *deviceRef,
		DeviceBufferRef *pending,
		Error *e_rr
	);

	//Device texture

	typedef Bool (*UnifiedTexture_createImpl)(TextureRef *textureRef, const CharString *name, Error *e_rr);
	typedef Bool (*DeviceTextureRef_flushImpl)(
		void *commandBuffer,
		GraphicsDeviceRef *deviceRef,
		DeviceTextureRef *pending,
		Error *e_rr
	);

	typedef void (*UnifiedTexture_freeImpl)(TextureRef *textureRef);

	//Swapchain

	typedef Bool (*GraphicsDeviceRef_createSwapchainImpl)(GraphicsDeviceRef *dev, SwapchainRef *swapchain, Error *e_rr);
	typedef void (*Swapchain_freeImpl)(Swapchain *data, const Allocator *alloc);

	//DescriptorLayout

	typedef Bool (*GraphicsDeviceRef_createDescriptorLayoutImpl)(
		GraphicsDeviceRef *dev, DescriptorLayout *layout, const CharString *name, Error *e_rr
	);

	typedef void (*DescriptorLayout_freeImpl)(DescriptorLayout *layout, const Allocator *alloc);

	//PipelineLayout

	typedef Bool (*GraphicsDeviceRef_createPipelineLayoutImpl)(
		GraphicsDeviceRef *dev,
		PipelineLayout *layout,
		const CharString *name,
		Error *e_rr
	);

	typedef void (*PipelineLayout_freeImpl)(PipelineLayout *layout, const Allocator *alloc);

	//DescriptorTable

	typedef Bool (
		*DescriptorHeap_createDescriptorTableImpl)(DescriptorHeapRef *heap,
		DescriptorTable *table,
		const CharString *name,
		Error *e_rr
	);

	typedef void (*DescriptorTable_freeImpl)(DescriptorTable *table, const Allocator *alloc);

	typedef Bool (*DescriptorTable_setDescriptorsImpl)(
		DescriptorTable *table,
		U64 bindId,
		U64 arrayId,
		const ListDescriptor *darr,
		Error *e_rr
	);

	typedef Bool (*DescriptorTable_unsetDescriptorsImpl)(
		DescriptorTable *table,
		U64 bindId,
		U64 arrayId,
		U64 count,
		Error *e_rr
	);

	//DescriptorHeap

	typedef Bool (*GraphicsDeviceRef_createDescriptorHeapImpl)(
		GraphicsDeviceRef *dev,
		DescriptorHeap *heap,
		const CharString *name,
		Error *e_rr
	);

	typedef void (*DescriptorHeap_freeImpl)(DescriptorHeap *heap, const Allocator *alloc);

	//Allocator

	typedef Bool (*DeviceMemoryAllocator_allocateImpl)(
		DeviceMemoryAllocator *allocator,
		void *requirementsExt,
		Bool cpuSided,
		U32 *blockId,
		U64 *blockOffset,
		EResourceType resourceType,
		const CharString *objectName,
		DeviceMemoryBlock *resultBlock,
		Error *e_rr
	);

	typedef Bool (*DeviceMemoryAllocator_freeAllocationImpl)(GraphicsDevice *device, void *ext);

	//Device

	typedef Bool (*GraphicsDevice_initImpl)(
		const GraphicsInstance *instance,
		const GraphicsDeviceInfo *deviceInfo,
		GraphicsDeviceRef **deviceRef,
		Error *e_rr
	);

	typedef Bool (*GraphicsDevice_finishInitImpl)(GraphicsDeviceRef *deviceRef, Error *e_rr);

	typedef U64 (*GraphicsDevice_getMemoryBudgetImpl)(GraphicsDevice *device, Bool isDeviceLocal);
	typedef U64 (*GraphicsDevice_getMemoryLimitImpl)(GraphicsDevice *device, Bool isDeviceLocal);

	typedef Bool (*GraphicsDevice_loadPipelineCacheImpl)(
		GraphicsDevice *device,
		Buffer driverData,
		Bool *accepted,
		Error *e_rr
	);

	typedef Bool (*GraphicsDevice_savePipelineCacheImpl)(
		GraphicsDevice *device,
		const Allocator *alloc,
		Buffer *driverData,
		Error *e_rr
	);

	typedef void (*GraphicsDevice_freeImpl)(const GraphicsInstance *instance, void *ext);

	typedef Bool (*GraphicsDeviceRef_waitImpl)(GraphicsDeviceRef *deviceRef, Error *e_rr);
	typedef Bool (*GraphicsDeviceRef_waitFrameImpl)(GraphicsDeviceRef *deviceRef, U64 submitId, Error *e_rr);
	typedef Bool (*GraphicsDeviceRef_frameDoneImpl)(GraphicsDeviceRef *deviceRef, U64 submitId);

	typedef Bool (*GraphicsDeviceRef_reportLossImpl)(GraphicsDeviceRef *deviceRef);

	typedef Bool (*GraphicsDevice_submitCommandsImpl)(
		GraphicsDeviceRef *deviceRef,
		const ListCommandListRef *commandLists,
		const ListSwapchainRef *swapchains,
		CBufferData *data,
		Error *e_rr
	);

	typedef void (*CommandList_processImpl)(
		CommandList *commandList,
		GraphicsDeviceRef *deviceRef,
		ECommandOp op,
		const U8 *data,
		void *commandListExt
	);

	//Instance

	typedef Bool (*GraphicsInstance_createImpl)(
		const GraphicsApplicationInfo *info, GraphicsInstanceRef **instanceRef, Error *e_rr
	);

	typedef void (*GraphicsInstance_freeImpl)(GraphicsInstance *inst, const Allocator *alloc);
	typedef Bool (*GraphicsInstance_getDeviceInfosImpl)(
		const GraphicsInstance *inst,
		ListGraphicsDeviceInfo *infos,
		Error *e_rr
	);

	//Glue to define what a graphics interface requires

	typedef struct GraphicsInterfaceTable {

		EGraphicsApi                                     api;
		U32                                              padding;

		GraphicsObjectSizes                              objectSizes;

		BLAS_initImpl                                    blasInit;
		BLASRef_flushImpl                                blasFlush;
		BLASRef_prepareCompactImpl                       blasPrepareCompact;
		BLASRef_compactImpl                              blasCompact;
		BLAS_freeImpl                                    blasFree;

		OpacityMicromap_initImpl                         opacityMicromapInit;
		OpacityMicromapRef_flushImpl                     opacityMicromapFlush;
		OpacityMicromap_freeImpl                         opacityMicromapFree;

		TLAS_initImpl                                    tlasInit;
		TLASRef_flushImpl                                tlasFlush;
		TLAS_freeImpl                                    tlasFree;

		GraphicsDevice_createPipelineGraphicsImpl        pipelineCreateGraphics;
		GraphicsDevice_createPipelineComputeImpl         pipelineCreateCompute;
		GraphicsDevice_createPipelineRaytracingImpl      pipelineCreateRt;
		Pipeline_freeImpl                                pipelineFree;
		Pipeline_getExecutablesImpl                      pipelineGetExecutables;
		GraphicsDeviceRef_listShaderTargetsImpl          deviceListShaderTargets;
		GraphicsDeviceRef_selectShaderTargetImpl         deviceSelectShaderTarget;

		GraphicsDeviceRef_createSamplerImpl              samplerCreate;
		Sampler_freeImpl                                 samplerFree;

		GraphicsDeviceRef_createBufferImpl               bufferCreate;
		DeviceBufferRef_flushImpl                        bufferFlush;
		DeviceBufferRef_pullImpl                         bufferPull;
		DeviceBuffer_freeImpl                            bufferFree;

		UnifiedTexture_createImpl                        textureCreate;
		DeviceTextureRef_flushImpl                       textureFlush;
		DeviceTextureRef_pullImpl                        texturePull;
		UnifiedTexture_freeImpl                          textureFree;

		GraphicsDeviceRef_createSwapchainImpl            swapchainCreate;
		Swapchain_freeImpl                               swapchainFree;

		GraphicsDeviceRef_createDescriptorLayoutImpl     descriptorLayoutCreate;
		DescriptorLayout_freeImpl                        descriptorLayoutFree;

		GraphicsDeviceRef_createPipelineLayoutImpl       pipelineLayoutCreate;
		PipelineLayout_freeImpl                          pipelineLayoutFree;

		DescriptorHeap_createDescriptorTableImpl         descriptorTableCreate;
		DescriptorTable_freeImpl                         descriptorTableFree;
		DescriptorTable_setDescriptorsImpl               descriptorTableSet;
		DescriptorTable_unsetDescriptorsImpl             descriptorTableUnset;

		GraphicsDeviceRef_createDescriptorHeapImpl       descriptorHeapCreate;
		DescriptorHeap_freeImpl                          descriptorHeapFree;

		DeviceMemoryAllocator_allocateImpl               memoryAllocate;
		DeviceMemoryAllocator_freeAllocationImpl         memoryFree;

		GraphicsDevice_initImpl                          deviceInit;
		GraphicsDevice_finishInitImpl                    deviceFinishInit;
		GraphicsDeviceRef_waitImpl                       deviceWait;
		GraphicsDeviceRef_waitFrameImpl                  deviceWaitFrame;
		GraphicsDeviceRef_frameDoneImpl                  deviceFrameDone;
		GraphicsDeviceRef_reportLossImpl                 deviceReportLoss;
		GraphicsDevice_freeImpl                          deviceFree;
		GraphicsDevice_submitCommandsImpl                deviceSubmitCommands;
		GraphicsDevice_getMemoryBudgetImpl               deviceGetMemoryBudget;
		GraphicsDevice_getMemoryLimitImpl                deviceGetMemoryLimit;
		GraphicsDevice_loadPipelineCacheImpl             deviceLoadPipelineCache;
		GraphicsDevice_savePipelineCacheImpl             deviceSavePipelineCache;

		CommandList_processImpl                          commandListProcess;

		GraphicsInstance_createImpl                      instanceCreate;
		GraphicsInstance_freeImpl                        instanceFree;
		GraphicsInstance_getDeviceInfosImpl              instanceGetDevices;

	} GraphicsInterfaceTable;

	typedef struct Platform Platform;
	typedef struct GraphicsInterface GraphicsInterface;

	typedef GraphicsInterfaceTable (*GraphicsInterface_getTableImpl)(Platform *instance, GraphicsInterface *interf);

	typedef struct GraphicsInterface {
		GraphicsInterfaceTable tables[EGraphicsApi_Count];
	} GraphicsInterface;

	extern GraphicsInterface *GraphicsInterface_instance;

	Bool GraphicsInterface_init(Error *e_rr);
	Bool GraphicsInterface_supports(EGraphicsApi api);

	const GraphicsObjectSizes *GraphicsInterface_getObjectSizes(EGraphicsApi api);

#endif

const GraphicsObjectSizes *GraphicsDeviceRef_getObjectSizes(GraphicsDeviceRef *device);

//These have two different meanings depending on how OxC3 graphics is linked:
//Dynamic linking: These are just wrappers that call the graphics table directly.
//Static linking:  These are direct callers to the implementation.

//RTAS

void OpacityMicromap_freeExt(OpacityMicromap *micromap);
Bool OpacityMicromap_initExt(OpacityMicromap *micromap, Error *e_rr);

Bool OpacityMicromapRef_flushExt(
	void *commandBuffer, GraphicsDeviceRef *deviceRef, OpacityMicromapRef *pending, Error *e_rr
);

void BLAS_freeExt(BLAS *blas);
Bool BLAS_initExt(BLAS *blas, Error *e_rr);
Bool BLASRef_flushExt(void *commandBuffer, GraphicsDeviceRef *deviceRef, BLASRef *pending, Error *e_rr);
Bool BLASRef_prepareCompactExt(GraphicsDeviceRef *deviceRef, BLASRef *blas, Bool *recorded, Error *e_rr);
Bool BLASRef_compactExt(void *commandBuffer, GraphicsDeviceRef *deviceRef, BLASRef *blas, Error *e_rr);

void TLAS_freeExt(TLAS *tlas);
Bool TLAS_initExt(TLAS *tlas, Error *e_rr);
Bool TLASRef_flushExt(void *commandBuffer, GraphicsDeviceRef *deviceRef, TLASRef *pending, Error *e_rr);

//Pipelines

Bool GraphicsDevice_createPipelineComputeExt(
	GraphicsDevice *device,
	const CharString *name,
	const CharString *entryName,        //Optional SPIRV entrypoint override (NULL/empty = "main"); ignored for DXIL
	Pipeline *pipeline,
	const SHBinaryInfo *buf,
	const SHEntry *entry,               //Its wave size, which a SPIR-V pipeline asks for and DXIL carries itself
	Error *e_rr
);

Bool GraphicsDevice_createPipelineGraphicsExt(
	GraphicsDevice *dev,
	const ListSHFile *binaries,
	const CharString *name,
	Pipeline *pipeline,
	Error *e_rr
);

Bool GraphicsDevice_createPipelineRaytracingInternalExt(
	GraphicsDeviceRef *deviceRef,
	const ListSHFile *binaries,
	const CharString *name,
	U8 maxPayloadSize,
	U8 maxAttributeSize,
	const ListU32 *binaryIndices,
	Pipeline *pipeline,
	Error *e_rr
);

void Pipeline_freeExt(Pipeline *pipeline, const Allocator *alloc);
Bool Pipeline_getExecutablesExt(Pipeline *pipeline, const Allocator *alloc, ListPipelineExecutable *result, Error *e_rr);

Bool GraphicsDeviceRef_listShaderTargetsExt(
	GraphicsDeviceRef *deviceRef, const Allocator *alloc, ListCharString *result, Error *e_rr
);

Bool GraphicsDeviceRef_selectShaderTargetExt(GraphicsDeviceRef *deviceRef, const CharString *name, Error *e_rr);

//Sampler

Bool GraphicsDeviceRef_createSamplerExt(GraphicsDeviceRef *dev, Sampler *sampler, const CharString *name, Error *e_rr);
void Sampler_freeExt(Sampler *sampler);

//Device buffer

Bool GraphicsDeviceRef_createBufferExt(GraphicsDeviceRef *dev, DeviceBuffer *buf, const CharString *name, Error *e_rr);
void DeviceBuffer_freeExt(DeviceBuffer *buffer);
Bool DeviceBufferRef_flushExt(void *commandBuffer, GraphicsDeviceRef *deviceRef, DeviceBufferRef *pending, Error *e_rr);

Bool DeviceBufferRef_pullExt(
	void *commandBuffer, GraphicsDeviceRef *deviceRef, DeviceBufferRef *resource,
	U64 offset, U64 len, U64 stagingOffset, Error *e_rr
);

//Device texture

Bool UnifiedTexture_createExt(TextureRef *textureRef, const CharString *name, Error *e_rr);
Bool DeviceTextureRef_flushExt(void *commandBuffer, GraphicsDeviceRef *deviceRef, DeviceTextureRef *pending, Error *e_rr);

Bool DeviceTextureRef_pullExt(
	void *commandBuffer, GraphicsDeviceRef *deviceRef, DeviceTextureRef *resource,
	const TextureRange *range, U64 stagingOffset, U64 *rowPitch, Error *e_rr
);

void UnifiedTexture_freeExt(TextureRef *textureRef);

//Swapchain

Bool GraphicsDeviceRef_createSwapchainExt(GraphicsDeviceRef *dev, SwapchainRef *swapchain, Error *e_rr);
void Swapchain_freeExt(Swapchain *data, const Allocator *alloc);

//DescriptorLayout

Bool GraphicsDeviceRef_createDescriptorLayoutExt(
	GraphicsDeviceRef *dev,
	DescriptorLayout *layout,
	const CharString *name,
	Error *e_rr
);

void DescriptorLayout_freeExt(DescriptorLayout *layout, const Allocator *alloc);

//PipelineLayout

Bool GraphicsDeviceRef_createPipelineLayoutExt(
	GraphicsDeviceRef *dev, PipelineLayout *layout, const CharString *name, Error *e_rr
);

void PipelineLayout_freeExt(PipelineLayout *layout, const Allocator *alloc);

//DescriptorTable

Bool DescriptorHeap_createDescriptorTableExt(
	DescriptorHeapRef *heap, DescriptorTable *table, const CharString *name, Error *e_rr
);

void DescriptorTable_freeExt(DescriptorTable *table, const Allocator *alloc);

Bool DescriptorTable_setDescriptorsExt(
	DescriptorTable *table,
	U64 bindingId,
	U64 arrayId,
	const ListDescriptor *darr,
	Error *e_rr
);

Bool DescriptorTable_unsetDescriptorsExt(
	DescriptorTable *table,
	U64 bindingId,
	U64 arrayId,
	U64 count,
	Error *e_rr
);

//DescriptorHeap

Bool GraphicsDeviceRef_createDescriptorHeapExt(
	GraphicsDeviceRef *dev, DescriptorHeap *heap, const CharString *name, Error *e_rr
);

void DescriptorHeap_freeExt(DescriptorHeap *heap, const Allocator *alloc);

//Allocator

//Needs explicit lock, because allocator is accessed after.
Bool DeviceMemoryAllocator_allocateExt(
	DeviceMemoryAllocator *allocator,
	void *requirementsExt,
	Bool cpuSided,
	U32 *blockId,
	U64 *blockOffset,
	EResourceType resourceType,
	const CharString *objectName,        //Name of the object that allocates (for dedicated allocations)
	DeviceMemoryBlock *resultBlock,
	Error *e_rr
);

Bool DeviceMemoryAllocator_freeAllocationExt(GraphicsDevice *device, void *ext);

//Device

Bool GraphicsDevice_initExt(
	const GraphicsInstance *instance,
	const GraphicsDeviceInfo *deviceInfo,
	GraphicsDeviceRef **deviceRef,
	Error *e_rr
);

//Runs after the generic device's layouts and globals buffers exist, before device creation returns.
Bool GraphicsDevice_finishInitExt(GraphicsDeviceRef *deviceRef, Error *e_rr);

U64 GraphicsDevice_getMemoryBudgetExt(GraphicsDevice *device, Bool isDeviceLocal);
U64 GraphicsDevice_getMemoryLimitExt(GraphicsDevice *device, Bool isDeviceLocal);

//The driver's half of a pipeline cache (GraphicsDeviceRef_setPipelineCache): load merges driverData into the device's
// cache and ignores data from another device or driver; save hands out a copy of what the device's cache holds.

Bool GraphicsDevice_loadPipelineCacheExt(GraphicsDevice *device, Buffer driverData, Bool *accepted, Error *e_rr);
Bool GraphicsDevice_savePipelineCacheExt(GraphicsDevice *device, const Allocator *alloc, Buffer *driverData, Error *e_rr);

void GraphicsDevice_freeExt(const GraphicsInstance *instance, void *ext);

Bool GraphicsDeviceRef_waitExt(GraphicsDeviceRef *deviceRef, Error *e_rr);

//Waits for the submit with this id alone and reads its timestamps back; the caller holds the device's lock and
// checked that no later submit recycled its slot (GraphicsDeviceRef_waitFrame).

Bool GraphicsDeviceRef_waitFrameExt(GraphicsDeviceRef *deviceRef, U64 submitId, Error *e_rr);

//Whether the submit with this id finished, without waiting (its fence's status); the caller holds the device's lock and
// checked that no later submit recycled its slot (GraphicsDeviceRef_frameDone). A lost device answers true.

Bool GraphicsDeviceRef_frameDoneExt(GraphicsDeviceRef *deviceRef, U64 submitId);

//Returns whether the device is lost, and if so logs why; see GraphicsDeviceRef_reportLoss.
Bool GraphicsDeviceRef_reportLossExt(GraphicsDeviceRef *deviceRef);

Bool GraphicsDevice_submitCommandsExt(
	GraphicsDeviceRef *deviceRef,
	const ListCommandListRef *commandLists,
	const ListSwapchainRef *swapchains,
	CBufferData *data,
	Error *e_rr
);

void CommandList_processExt(
	CommandList *commandList,
	GraphicsDeviceRef *deviceRef,
	ECommandOp op,
	const U8 *data,
	void *commandListExt
);

//Instance

Bool GraphicsInstance_createExt(const GraphicsApplicationInfo *info, GraphicsInstanceRef **instanceRef, Error *e_rr);
void GraphicsInstance_freeExt(GraphicsInstance *inst, const Allocator *alloc);
Bool GraphicsInstance_getDeviceInfosExt(const GraphicsInstance *inst, ListGraphicsDeviceInfo *infos, Error *e_rr);

#ifdef __cplusplus
	}
#endif
