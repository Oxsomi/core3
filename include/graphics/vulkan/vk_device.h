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

//graphics/vulkan/vk_device.h

#pragma once
#include "graphics/vulkan/vulkan.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/device.h"
#include "types/container/list.h"
#include "types/container/list_basic_types.h"
#include "types/math/vec4.h"
#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_WINDOWS       //For fallback to query memory usage
	#define UNICODE
	#define WIN32_LEAN_AND_MEAN
	#define NOMINMAX
	#include <dxgi1_4.h>
#endif

typedef RefPtr PipelineRef;

//Special features that are only important for implementation, but we do want to be cached.

typedef enum EVkCommandQueue {

	EVkCommandQueue_Copy,                    //Queue for dedicated host -> device copies
	EVkCommandQueue_Compute,
	EVkCommandQueue_Graphics,

	//EVkCommandQueue_VideoDecode,           //TODO:
	//EVkCommandQueue_VideoEncode

	EVkCommandQueue_Count

} EVkCommandQueue;

typedef struct VkCommandQueue {

	VkQueue queue;

	U32 queueId;                    //Queue family
	U32 resolvedQueueId;            //Index into command pool array for that queue

	EVkCommandQueue type;
	U32 pad;

} VkCommandQueue;

typedef enum EDescriptorSetType {

	EDescriptorSetType_Sampler,
	EDescriptorSetType_Resources,
	EDescriptorSetType_CBuffer0,
	EDescriptorSetType_CBuffer1,    //Versioning
	EDescriptorSetType_CBuffer2,

	EDescriptorSetType_Count,
	EDescriptorSetType_UniqueLayouts = EDescriptorSetType_CBuffer1

} EDescriptorSetType;

typedef struct VkCommandAllocator {
	VkCommandPool pool;
	VkCommandBuffer cmd;
} VkCommandAllocator;

TList(VkCommandAllocator);
TList(VkSemaphore);
TList(VkResult);
TList(VkSwapchainKHR);
TList(VkPipelineStageFlags);
TList(VkDescriptorPool);
TList(VkQueryPool);
TList(VkAccelerationStructureKHR);
TList(VkCommandBuffer);

typedef struct VkDeviceBuffer VkDeviceBuffer;

//A kept translation of a Replayable recording (GraphicsDevice_replayKeeps): a primary command buffer translated once
// for one frame in flight, swapchain image key and breadcrumb claim position, and submitted again by every later
// submit of the recording in that frame.

typedef struct VkReplayState {

	union {
		VkDeviceBuffer *buffer;
		VkUnifiedTexture *image;
	};

	//The tracker states of this resource: entry (first use), exit (last use), saved (what the first use found)

	VkPipelineStageFlagBits2 entryStage, exitStage, savedStage;
	VkAccessFlagBits2 entryAccess, exitAccess, savedAccess;
	VkImageLayout entryLayout, exitLayout, savedLayout;

	VkImageSubresourceRange range;        //Images only, what the entry transition covers

	Bool isImage;
	U8 padding[7];

} VkReplayState;

TList(VkReplayState);

typedef struct VkReplayKept {

	const void *list;                  //The CommandList it translates; only compared, as the list may have been freed
	U64 recordId;                      //CommandList::recordId it translates
	U64 imageKey, stamp;               //CommandList_replayImageKey and CommandList_replayStamp it was translated for
	U64 lastSubmitId;                  //The last submit that executed it

	VkCommandBuffer cmd;

	//The query slots its timed scopes and timing regions write, its own rather than the frame's, reset at its start.
	//NULL when it writes none or the device has no timestamps.

	VkQueryPool timestamps;
	U32 timestampCount;                //Slots it writes, in the order GraphicsDevice_buildTimings numbers the list's

	U8 fifId;                          //The frame in flight it runs in
	U8 padding[3];

	//Breadcrumbs (GraphicsDevice::breadcrumbs): its scopes' slots are baked in, from the frame's claim position at its
	// start (breadcrumbBase, so part of the key), and a replay claims breadcrumbScopes (scope ids, in order) there again.

	U32 breadcrumbBase;
	U32 padding2;
	ListU32 breadcrumbScopes;

	ListVkReplayState states;

} VkReplayKept;

TList(VkReplayKept);

//What a retired kept translation still holds until the frame that last ran it is done

typedef struct VkReplayRetired {
	VkCommandBuffer cmd;
	VkQueryPool timestamps;
} VkReplayRetired;

TList(VkReplayRetired);

//The slots of a frame's timing (GraphicsDevice_buildTimings) that a kept translation wrote into its own pool

typedef struct VkReplayTiming {
	VkQueryPool pool;
	U32 base, count;
} VkReplayTiming;

TList(VkReplayTiming);

//The highest descriptor set index OxC3 will bind on Vulkan, and so the highest register space a layout may
//name there: on SPIR-V a space IS a set index, and a pipeline layout has to describe EVERY index up to the
//highest one it uses, so a lone binding at set 99 would need 100 set layouts and a device that can bind them.
//maxBoundDescriptorSets is only guaranteed to be 4.
//Devices commonly report 8 or 32, but binding up to what
//the CURRENT device allows would let a shader validate on a desktop and fail on a phone, so this stays at the
//floor every device is required to support and a layout that builds anywhere builds everywhere.

#define OXC3_VK_MAX_BOUND_SETS 4

typedef struct VkGraphicsDevice {

	VkDevice device;
	VkCommandQueue queues[EVkCommandQueue_Count];       //Don't have to be unique queues! Indexed by EVkCommandQueue

	U32 uniqueQueues[EVkCommandQueue_Count];            //Queue families ([resolvedQueues], indexed through resolvedId)

	U32 resolvedQueues;

	//3D as 1D flat List: resolvedQueueId + (frameInFlightId * threadCount + threadId) * resolvedQueues
	ListVkCommandAllocator commandPools;

	ListVkSemaphore submitSemaphores;

	VkFence commitFence[MAX_FRAMES_IN_FLIGHT];

	//A submit, wait or present saw VK_ERROR_DEVICE_LOST. Remembered rather than asked again: AMD's driver answers a
	// later vkDeviceWaitIdle on a lost device with VK_SUCCESS, so the loss is only known from the call that saw it.
	//Atomic, since a compaction query recorded into a command list sets it without the device lock.

	AtomicI64 lost;

	//Breadcrumbs (GraphicsDevice::breadcrumbs): memory the process allocated, imported as device memory with
	// VK_EXT_external_memory_host so it stays readable after the device is lost, and a buffer over it the scopes'
	// VK_AMD_buffer_marker writes land in.

	void *breadcrumbHost;
	VkDeviceMemory breadcrumbMemory;
	VkBuffer breadcrumbBuffer;

	//Bit i: whether commitFence[i] has a signal queued, from a successful vkQueueSubmit until the fence is reset.
	//While clear the fence is unsignaled with nothing pending, so the next submit at that slot skips the wait and the
	// reset and uses it directly; a device wait skips it as well.
	//A frame that fails still submits empty to keep it set (see VkGraphicsDevice_submitCommands); only a
	// vkQueueSubmit that itself fails leaves it clear.

	U8 commitFencePending;
	U8 padding0[7];

	//Timing (EGraphicsFeatures2_Timestamps): one query pool per frame in flight, host-read at the fence-gated
	// recycle a frame later. timestampPeriod is nanoseconds per tick, timestampValidBits the meaningful low bits on
	// the graphics queue, and timestampCursor the transient next slot while an op walk records.

	VkQueryPool timestampPool[MAX_FRAMES_IN_FLIGHT];

	//Compacted-size queries, one slot per BLAS awaiting compaction. The size only exists once the build has
	//EXECUTED, so it cannot be read inside the build's own submit.
	//
	//Slots return to the free list as compactions consume them, so what is bounded is how many structures
	//await compaction AT ONCE, and the storage grows for that too.

	#define VK_COMPACTION_QUERIES_BASE 256                      //First pool; each one after it doubles

	ListVkQueryPool compactionPools;                        //Slot i is index i % N of pool i / N

	//Structures a compaction replaced. The buffer under one is a RefPtr and rides the frame's in-flight
	//list, but the acceleration structure handle is not, so it is destroyed here when the fence for the
	//frame that recorded the copy proves that copy done.

	ListVkAccelerationStructureKHR retiredAs[MAX_FRAMES_IN_FLIGHT];

	//A resize retires the swapchain it replaced: images acquired from it can still be outstanding, and
	//recreating one may not cost the caller a device idle. Destroyed when its slot's fence comes back.

	ListVkSwapchainKHR retiredSwapchains[MAX_FRAMES_IN_FLIGHT];

	//Replay (ECommandListFlags_Replayable): the kept translations and the pool their command buffers come from (made at the
	// first).
	//A kept translation that a newer recording, a stamp or disuse retired waits in replayRetired of its frame in flight,
	// and is freed once that frame's fence came back and its timestamps were read; replayTimings is what that read takes
	// from the kept translations the frame ran.
	//A frame that runs kept translations is split around them: frameSegments are the frame's command buffers after its
	// first (from the frame's own pool, reset with it), submitBuffers the frame's and the kept ones in submit order.

	VkCommandPool replayPool;
	ListVkReplayKept replayKept;
	ListVkReplayRetired replayRetired[MAX_FRAMES_IN_FLIGHT];
	ListVkReplayTiming replayTimings[MAX_FRAMES_IN_FLIGHT];
	ListVkCommandBuffer frameSegments[MAX_FRAMES_IN_FLIGHT];
	ListVkCommandBuffer submitBuffers;

	U32 timestampCapacity[MAX_FRAMES_IN_FLIGHT];
	F32 timestampPeriod;
	U32 timestampValidBits;
	U32 timestampCursor;

	//The subgroup size a compute pipeline runs at unless it asks for another, and the most subgroups its workgroup may
	// hold when it does (zero without EVkGraphicsFeatures_SubgroupSizeControl), queried once.

	U16 subgroupSize;
	U16 maxComputeWorkgroupSubgroups;

	//Push descriptor emulation, allocated when VK_KHR_push_descriptor is unavailable or disabled.
	//One set per frame in flight, each pointing at that frame's globals buffer for the lifetime of the device,
	// written during device finalization and only bound afterwards.

	VkDescriptorPool cbufferPool;
	VkDescriptorSet cbufferSets[MAX_FRAMES_IN_FLIGHT];

	//The other half of that emulation, for a CALLER's push descriptors (and the device's own rotated copy,
	// which pushes its two textures through the same mechanism).
	//Those change per work op, so one pre-written set can't serve them the way cbufferSets serves the
	// globals: each push takes a set of its own, allocated from the frame it was recorded in and reused
	// only once that frame's fence says the GPU is done with it.
	//A LIST per frame because a descriptor pool cannot grow: exhausting the active one appends another,
	// and the whole list is reset in one go when the frame comes back around.
	//pushPoolActive is the index currently being allocated from, so a reset is just setting it back to 0.

	ListVkDescriptorPool pushPools[MAX_FRAMES_IN_FLIGHT];
	U32 pushPoolActive[MAX_FRAMES_IN_FLIGHT];
	U32 pushPoolSetCount[MAX_FRAMES_IN_FLIGHT];
	U32 padding3;

	//A set layout with no bindings, which fills the gaps in a pipeline layout's set list.
	//On SPIR-V a binding's space IS its descriptor set index, so a pipeline layout has to place each
	// DescriptorLayout set at the index its space names rather than packing them from 0; a layout whose
	// bindings live in spaces 0 and 2 then needs something at index 1, and this is it.

	VkDescriptorSetLayout emptySetLayout;

	VkPhysicalDeviceMemoryProperties memoryProperties;

	//VK_EXT_descriptor_heap's limits and descriptor sizes, queried once; zero without EGraphicsFeatures2_DescriptorHeap

	VkPhysicalDeviceDescriptorHeapPropertiesEXT descriptorHeapProperties;

	//Temporary storage for submit time stuff

	ListVkSemaphore waitSemaphoresList;
	ListVkResult results;
	ListU32 swapchainIndices;
	ListVkSwapchainKHR swapchainHandles;
	ListVkPipelineStageFlags waitStages;
	ListVkBufferMemoryBarrier2 bufferTransitions;
	ListVkImageMemoryBarrier2 imageTransitions;
	ListVkImageCopy imageCopyRanges;
	ListVkBufferImageCopy bufferImageCopyRanges;
	ListVkMappedMemoryRange mappedMemoryRange;
	ListVkBufferCopy bufferCopies;

	PFN_vkGetSwapchainImagesKHR getSwapchainImages;

	PFN_vkCmdBeginRenderingKHR cmdBeginRendering;
	PFN_vkCmdEndRenderingKHR cmdEndRendering;

	PFN_vkAcquireNextImageKHR acquireNextImage;
	PFN_vkCreateSwapchainKHR createSwapchain;
	PFN_vkDestroySwapchainKHR destroySwapchain;

	PFN_vkCmdBuildAccelerationStructuresKHR cmdBuildAccelerationStructures;
	PFN_vkCreateAccelerationStructureKHR createAccelerationStructure;
	PFN_vkCmdCopyAccelerationStructureKHR copyAccelerationStructure;
	PFN_vkCmdWriteAccelerationStructuresPropertiesKHR writeAccelerationStructuresProperties;
	PFN_vkDestroyAccelerationStructureKHR destroyAccelerationStructure;
	PFN_vkGetAccelerationStructureBuildSizesKHR getAccelerationStructureBuildSizes;
	PFN_vkGetAccelerationStructureDeviceAddressKHR getAccelerationStructureDeviceAddress;
	PFN_vkGetDeviceAccelerationStructureCompatibilityKHR getAccelerationStructureCompatibility;

	//Only loaded with EGraphicsFeatures_RayMicromapOpacity: it creates micromap arrays, which build, size and
	// destroy through the ordinary acceleration structure entry points above.

	PFN_vkCreateAccelerationStructure2KHR createAccelerationStructure2;

	PFN_vkCmdTraceRaysKHR traceRays;
	PFN_vkCmdTraceRaysIndirectKHR traceRaysIndirect;
	PFN_vkCreateRayTracingPipelinesKHR createRaytracingPipelines;
	PFN_vkGetRayTracingShaderGroupHandlesKHR getRayTracingShaderGroupHandles;

	PFN_vkCmdPipelineBarrier2KHR cmdPipelineBarrier2;

	PFN_vkCreateQueryPool createQueryPool;
	PFN_vkDestroyQueryPool destroyQueryPool;
	PFN_vkCmdResetQueryPool cmdResetQueryPool;
	PFN_vkCmdWriteTimestamp cmdWriteTimestamp;
	PFN_vkCmdBeginConditionalRenderingEXT cmdBeginConditionalRendering;   //NULL without Predication
	PFN_vkCmdEndConditionalRenderingEXT cmdEndConditionalRendering;
	PFN_vkGetQueryPoolResults getQueryPoolResults;

	//Pipeline executable introspection (VK_KHR_pipeline_executable_properties); only loaded when the capability is on.

	PFN_vkGetPipelineExecutablePropertiesKHR getPipelineExecutableProperties;
	PFN_vkGetPipelineExecutableStatisticsKHR getPipelineExecutableStatistics;
	PFN_vkGetPipelineExecutableInternalRepresentationsKHR getPipelineExecutableInternalRepresentations;

	//These functions are manually loaded because the runtime will load them anyways.
	//However, some of these might not be present when statically linked or on the device itself.
	//And so they're just manually loaded.

	PFN_vkAllocateMemory allocateMemory;
	PFN_vkMapMemory mapMemory;
	PFN_vkFreeMemory freeMemory;
	PFN_vkCmdClearColorImage cmdClearColorImage;
	PFN_vkCmdCopyImage cmdCopyImage;
	PFN_vkCmdSetViewport cmdSetViewport;
	PFN_vkCmdSetScissor cmdSetScissor;
	PFN_vkCmdSetBlendConstants cmdSetBlendConstants;
	PFN_vkCmdSetStencilReference cmdSetStencilReference;
	PFN_vkCmdBindPipeline cmdBindPipeline;
	PFN_vkCmdPushConstants cmdPushConstants;
	PFN_vkCmdBindIndexBuffer cmdBindIndexBuffer;
	PFN_vkCmdBindVertexBuffers cmdBindVertexBuffers;
	PFN_vkCmdDrawIndexed cmdDrawIndexed;
	PFN_vkCmdDraw cmdDraw;
	PFN_vkCmdDrawIndexedIndirectCountKHR cmdDrawIndexedIndirectCount;
	PFN_vkCmdDrawIndirectCountKHR cmdDrawIndirectCount;
	PFN_vkCmdDrawIndexedIndirect cmdDrawIndexedIndirect;
	PFN_vkCmdDrawIndirect cmdDrawIndirect;
	PFN_vkCmdDispatch cmdDispatch;
	PFN_vkCmdDispatchIndirect cmdDispatchIndirect;
	PFN_vkCreateComputePipelines createComputePipelines;
	PFN_vkDestroyPipeline destroyPipeline;
	PFN_vkDestroyShaderModule destroyShaderModule;
	PFN_vkDestroyBuffer destroyBuffer;
	PFN_vkCreateBuffer createBuffer;
	PFN_vkGetBufferMemoryRequirements2 getBufferMemoryRequirements2;
	PFN_vkBindBufferMemory bindBufferMemory;
	PFN_vkGetBufferDeviceAddressKHR getBufferDeviceAddress;
	PFN_vkUpdateDescriptorSets updateDescriptorSets;
	PFN_vkFlushMappedMemoryRanges flushMappedMemoryRanges;
	PFN_vkCmdCopyBuffer cmdCopyBuffer;
	PFN_vkCmdCopyImageToBuffer cmdCopyImageToBuffer;
	PFN_vkCmdCopyBufferToImage cmdCopyBufferToImage;
	PFN_vkGetDeviceQueue getDeviceQueue;
	PFN_vkCreateSemaphore createSemaphore;
	PFN_vkCreateDescriptorSetLayout createDescriptorSetLayout;
	PFN_vkCreatePipelineLayout createPipelineLayout;
	PFN_vkCreateDescriptorPool createDescriptorPool;
	PFN_vkAllocateDescriptorSets allocateDescriptorSets;
	PFN_vkFreeCommandBuffers freeCommandBuffers;
	PFN_vkDestroyCommandPool destroyCommandPool;
	PFN_vkDestroySemaphore destroySemaphore;
	PFN_vkDestroyDescriptorSetLayout destroyDescriptorSetLayout;
	PFN_vkDestroyDescriptorPool destroyDescriptorPool;
	PFN_vkResetDescriptorPool resetDescriptorPool;
	PFN_vkDestroyPipelineLayout destroyPipelineLayout;
	PFN_vkDeviceWaitIdle deviceWaitIdle;
	PFN_vkCreateCommandPool createCommandPool;
	PFN_vkResetCommandPool resetCommandPool;
	PFN_vkAllocateCommandBuffers allocateCommandBuffers;
	PFN_vkBeginCommandBuffer beginCommandBuffer;
	PFN_vkCmdBindDescriptorSets cmdBindDescriptorSets;
	PFN_vkCmdPushDescriptorSetKHR cmdPushDescriptorSet;
	PFN_vkEndCommandBuffer endCommandBuffer;
	PFN_vkQueueSubmit queueSubmit;
	PFN_vkQueuePresentKHR queuePresentKHR;
	PFN_vkCreateGraphicsPipelines createGraphicsPipelines;
	PFN_vkDestroyImageView destroyImageView;
	PFN_vkCreateImage createImage;
	PFN_vkGetImageMemoryRequirements2 getImageMemoryRequirements2;
	PFN_vkBindImageMemory bindImageMemory;
	PFN_vkCreateImageView createImageView;
	PFN_vkDestroySampler destroySampler;
	PFN_vkCreateSampler createSampler;
	PFN_vkCreateShaderModule createShaderModule;
	PFN_vkDestroyImage destroyImage;
	PFN_vkCreateFence createFence;
	PFN_vkWaitForFences waitForFences;
	PFN_vkGetDeviceFaultInfoEXT getDeviceFaultInfo;                             //EGraphicsFeatures2_DeviceFault
	PFN_vkGetMemoryHostPointerPropertiesEXT getMemoryHostPointerProperties;     //Breadcrumbs only
	PFN_vkCmdWriteBufferMarker2AMD cmdWriteBufferMarker2;                       //EGraphicsFeatures2_WriteBufferImmediate
	PFN_vkResetFences resetFences;
	PFN_vkDestroyFence destroyFence;
	PFN_vkFreeDescriptorSets freeDescriptorSets;
	PFN_vkCreatePipelineCache createPipelineCache;
	PFN_vkDestroyPipelineCache destroyPipelineCache;
	PFN_vkGetPipelineCacheData getPipelineCacheData;
	PFN_vkMergePipelineCaches mergePipelineCaches;

	VkPipelineCache pipelineCache;        //Every pipeline built merges into it (GraphicsDeviceRef_getPipelineCache)
	PFN_vkCmdFillBuffer cmdFillBuffer;    //VkGraphicsDevice_commitMemory's fill

	VkPipelineCacheHeaderVersionOne pipelineCacheHeader;        //What this device's cache data starts with

	U32 nonLinearAlignment;
	U8 framesInFlight; Bool hasLocalMemory;
	U16 atomSize;

	U64 maxHeapSizes[2];

	U32 heapIds[2];

	Bool hasDistinctMemory;
	Bool hasOnlyLocalMemory;
	U8 padding1[6];

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS        //For fallback to query memory usage
		IDXGIAdapter3 *dxgiAdapter;
	#else
		U64 padding2;
	#endif

} VkGraphicsDevice;

//A breadcrumb (GraphicsDevice::breadcrumbs): a slot set to value once every earlier command passed stage. Nothing for
// U32_MAX.

void VkGraphicsDevice_breadcrumb(
	const GraphicsDevice *device,
	const VkGraphicsDevice *deviceExt,
	VkCommandBuffer buffer,
	U32 slot,
	U32 value,
	VkPipelineStageFlags2 stage
);

//Hands out one descriptor set per emulated push from the current frame's pools, appending another pool when
// the active one runs out. Reached when VK_KHR_push_descriptor is unavailable or disabled.
//The set is owned by the frame, not the caller: it stays valid until that frame is recycled and must not be
// freed or kept past the submit that recorded it.

Bool VkGraphicsDevice_allocPushDescriptorSet(
	GraphicsDevice *device,
	VkDescriptorSetLayout layout,
	VkDescriptorSet *result,
	Error *e_rr
);

typedef struct VkCommandBufferState {

	RefPtr *tempPipelines[EPipelineType_Count];   //Pipelines that were set via command, but not bound yet
	RefPtr *pipelines[EPipelineType_Count];       //Currently bound pipelines

	//Bindful: table state set by BindDescriptorTable, emitted lazily at the work ops.
	//defaultDescriptorsDirty means a custom layout bind disturbed the default table's sets, so the next work
	// op on a default layout pipeline has to rebind them.

	//Bindful: heap and table state set by the bind commands, emitted lazily at the work ops.
	//The heap has nothing to emit on Vulkan today (a descriptor heap is a pool), but the state is recorded so
	// VK_EXT_descriptor_heap can map the explicit bind directly later.
	//defaultDescriptorsBound starts false: the default sets only bind at the first work op that runs a
	// default layout pipeline, so a purely bindful frame never pays for them.

	RefPtr *boundDescriptorTable;
	RefPtr *boundDescriptorHeap;

	//Push constants are re-emitted per bind point, because a pipeline layout change invalidates them and
	// the three bind points each carry their own set

	U8 pushConstantData[128];
	U8 pushConstantSize;
	U8 pushConstantsEmitted[3];               //Per bind point: compute, graphics, rt
	U8 padding2[4];
	RefPtr *lastBoundTable[3];
	VkPipelineLayout lastBoundLayout[3];

	//What the constants were last pushed against, per bind point. Emitted alone can't answer it: a pipeline
	//layout change invalidates push constants, and a layout without bindings never touches lastBoundLayout.

	VkPipelineLayout lastPushLayout[3];

	//Push descriptors travel with the command buffer the same way, and a layout switch invalidates them too.

	Descriptor pushDescriptors[OXC3_MAX_PUSH_DESCRIPTORS];
	U8 pushDescriptorCount;
	U8 pushDescriptorsEmitted[3];             //Per bind point: compute, graphics, rt
	U8 padding4[4];
	VkPipelineLayout lastPushDescLayout[3];

	Bool defaultDescriptorsBound;
	U8 padding0[15];

	F32x4 blendConstants, tempBlendConstants;

	U8 stencilRef, tempStencilRef;

	//Zero is a valid request, so a fresh buffer needs these to tell "never emitted" from "emitted as zero"

	Bool stencilRefEmitted, blendConstantsEmitted;

	U32 scopeCounter;
	U8 curScopeFlags;                                  //ECommandScopeInternalFlags of the open scope, StartScope -> EndScope
	Bool replayFailed;                                 //A step of the kept translation failed (printed), so it isn't kept
	U8 padding5[2];
	U32 breadcrumbSlot;                                //Of the open scope, U32_MAX without one
	U32 padding6;

	VkCommandBuffer buffer;

	//Set while translating a kept translation (VkReplayKept): the first transition of each resource is taken as its entry
	// state (VkCommandBufferState_takeReplayEntry) rather than emitted, and timestamps go to replayTimestamps.

	ListVkReplayState *replayStates;
	VkQueryPool replayTimestamps;
	U32 replayTimestampCount, replayCursor;

	SetPrimitiveBuffersCmd boundBuffers, tempBoundBuffers;

	VkViewport boundViewport, tempViewport;
	VkRect2D boundScissor, tempScissor;

} VkCommandBufferState;

typedef struct VkDescriptorHeap {
	VkDescriptorPool pool;
	U64 padding;
} VkDescriptorHeap;

typedef struct VkDescriptorLayout {
	VkDescriptorSetLayout layouts[4];
	U32 setIds[4];
} VkDescriptorLayout;

TList(VkDescriptorBufferInfo);
TList(VkDescriptorImageInfo);

typedef struct VkDescriptorTableRange {

	union {
		ListVkDescriptorBufferInfo updateBuffers;
		ListVkDescriptorImageInfo updateImages;
		ListVkAccelerationStructureKHR tlases;
	};

	ListU32 views;
	ListU32 newViews;        //Temp data for new view ids

} VkDescriptorTableRange;

TList(VkDescriptorTableRange);

typedef struct VkDescriptorTable {

	VkDescriptorSet sets[4];
	ListVkDescriptorTableRange ranges;

	U8 bindCommands, pad[3], counts[4];
	U32 offsets[4];

} VkDescriptorTable;

VkCommandAllocator *VkGraphicsDevice_getCommandAllocator(
	VkGraphicsDevice *device,
	U32 resolvedQueueId,
	U64 threadId,
	U8 frameInFlightId,
	U8 fifCount
);

Bool VkGraphicsDevice_findAllMemory(VkGraphicsDevice *deviceExt, Error *e_rr);

Bool VkGraphicsDevice_flush(GraphicsDeviceRef *deviceRef, VkCommandBufferState *commandBuffer, Error *e_rr);

//Forgets what the state says is bound, so the next work op binds again: for a fresh command buffer.

void VkCommandBufferState_forgetBound(VkCommandBufferState *commandBuffer);

//While a kept translation is translated (replayStates set): takes the transition of resource (a VkUnifiedTexture if
// isImage, else a VkDeviceBuffer) as its entry state if it is the first of that resource, writing it into the tracker
// without a barrier; *taken says whether it was. Otherwise the caller transitions as usual.

Bool VkCommandBufferState_takeReplayEntry(
	VkCommandBufferState *temp,
	void *resource,
	Bool isImage,
	VkPipelineStageFlags2 stage,
	VkAccessFlags2 access,
	VkImageLayout layout,
	const VkImageSubresourceRange *range,
	Bool *taken,
	const Allocator *alloc,
	Error *e_rr
);

//Has the device commit a new allocation now, as D3D12 does when it creates a heap: Vulkan commits memory on the first
// submit that references it, which put the cost of a big resize into its first frame (340 ms for 1.1 GB at 4K on an
// RTX 3070). A 4 byte fill of buffer, a resource in that allocation, submitted and waited on.

Bool VkGraphicsDevice_commitMemory(GraphicsDevice *device, VkBuffer buffer, Error *e_rr);

//Makes room for count more of the instance's binding records on a device with EVkGraphicsFeatures_AddressBindingReport,
// so the reports of the binds that follow record them without allocating; on any other device it does nothing.
//A report arrives in a callback, which has no way to fail, so a record it had to allocate for would be lost when memory
// runs out. Reserving first moves that failure to the bind's caller, which refuses its resource instead.

Bool VkGraphicsDevice_reserveBindings(GraphicsDevice *device, U64 count, Error *e_rr);

//checkVkError that also remembers VK_ERROR_DEVICE_LOST in VkGraphicsDevice::lost for GraphicsDeviceRef_reportLoss.
//Every result that can report a loss (queue, fence, command buffer, present and query paths) goes through it.

Bool VkGraphicsDevice_check(VkGraphicsDevice *deviceExt, VkResult res, Error *e_rr);

//Builds a pipeline through the device's pipeline cache and counts its code in the memory stats: the size recorded for
// key when it was built before, else what the driver added to a cache of its own (merged into the device's after),
// else irBytes as an estimate. key hashes everything that went into createInfo (Pipeline_hash).

typedef struct Pipeline Pipeline;

Bool VkGraphicsDevice_buildPipeline(
	GraphicsDevice *device,
	Pipeline *pipeline,
	const void *createInfo,                    //Vk*PipelineCreateInfo of pipeline->type
	U64 key,
	U64 irBytes,
	VkPipeline *result,
	Error *e_rr
);

//Bytes in use in the device local or the host heap, and the OS budget for it (U64_MAX when either is unknown).
U64 VkGraphicsDevice_getMemoryUsage(GraphicsDevice *device, Bool isDeviceLocal, U64 *budget);
