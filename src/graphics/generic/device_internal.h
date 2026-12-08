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

//graphics/generic/device_internal.h

#pragma once
#include "formats/gfx_util/gfx_util.h"
#include "graphics/generic/device.h"
#include "graphics/generic/blas.h"
#include "graphics/generic/sampler.h"
#include "graphics/generic/texture.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Internal declarations shared between the generic code, the backends and the graphics tests; not part of the public API and
// never installed.

//Device loss diagnostics (docs/graphics_api.md, "Device loss").
//A backend registers each buffer and texture it creates, once; DeviceBuffer_free and UnifiedTexture_free unregister it
// before its API object goes. apiObject is the D3D12 resource's IUnknown or the Vulkan handle.

Bool GraphicsDevice_registerResource(
	GraphicsDevice *device,
	RefPtr *resource,                           //DeviceBufferRef or TextureRef
	U64 apiObject,
	const CharString *name,
	Error *e_rr
);

void GraphicsDevice_unregisterResource(GraphicsDevice *device, const RefPtr *resource);

//What an address or an API object resolves to: the resource, its kind, the offset into it, or a freed one and how long
// ago, or the memory block when only that is known. res->match says whether anything matched, and the caller frees
// res->name. Returns false only when it couldn't look or couldn't copy the name.

Bool GraphicsDevice_resolveResource(
	GraphicsDevice *device, U64 address, U64 apiObject, GraphicsLossResource *res, const Allocator *alloc, Error *e_rr
);

//The same as text, appended to str. Returns whether anything matched.

Bool GraphicsDevice_describeResource(
	GraphicsDevice *device, U64 address, U64 apiObject, CharString *str, const Allocator *alloc, Error *e_rr
);

//Resolves a report's fault addresses and DRED style allocations against the registry, which a backend can't: names the
// resource of each, and for an address nothing holds the ranges registered around it and the backend's bound ones.
//Called once the backend filled the report, with its own lists in place.

Bool GraphicsDevice_resolveLossReport(GraphicsDevice *device, GraphicsDeviceLossReport *report, Error *e_rr);

//The device's side of a report: api, versions and driver, then the scopes its breadcrumbs followed,
// taken out of the device's breadcrumbUnfinishedScopes.
//Breadcrumbs stay absent without any, or when an allocation fails.

void GraphicsDevice_fillLossIdentity(GraphicsDevice *device, GraphicsDeviceLossReport *report);
Bool GraphicsDevice_fillLossBreadcrumbs(GraphicsDevice *device, GraphicsDeviceLossReport *report);

void GraphicsDevice_freeResourceRegistry(GraphicsDevice *device, const Allocator *alloc);      //Last, at device free

//Counts a descriptor heap or pipeline's GPU memory in the device's memory stats once, after it was created; its
// free takes it out again. A pipeline's is an estimate when only its IR size was available.

typedef struct DescriptorHeap DescriptorHeap;
typedef struct Pipeline Pipeline;

void DescriptorHeap_trackMemory(DescriptorHeap *heap, U64 gpuBytes);
void Pipeline_trackMemory(Pipeline *pipeline, U64 gpuBytes, U64 irBytes, Bool isEstimate);

//Where a buffer view of this register type may start, in a table or pushed: a constant buffer at a multiple of 256, a
// byte address or structured buffer at a multiple of the device's bufferViewAlignment, a structured one of its stride too.

Bool Descriptor_validateBufferStart(
	GraphicsDeviceRef *deviceRef, EGfxRegisterType type, U32 structuredStride, U64 start, Error *e_rr
);

//The size of a new shared memory block: the first blocks of a kind are an eighth, a quarter and a half of the full
// size, as VMA's are, since most kinds (readback, acceleration structures, a host memory type) only ever hold a few
// small resources. Grown to fit the request, which is at most half the full size.

static inline U64 DeviceMemoryAllocator_newBlockSize(U64 fullSize, U32 blocksOfKind, U64 request) {

	U64 size = fullSize >> (blocksOfKind < 3 ? 3 - blocksOfKind : 0);

	while(size < request && size < fullSize)
		size <<= 1;

	return size;
}

//A new shared block halved while it would go past the OS budget or the device's memory, but never below the request or
// minSize (a heap's alignment), so only a request that can't fit by itself is refused. U64_MAX means not reported.

static inline U64 DeviceMemoryAllocator_fitBlockSize(
	U64 size, U64 request, U64 minSize, U64 usedMem, U64 budget, U64 maxAlloc
) {

	if(usedMem == U64_MAX)
		return size;

	while (
		(size >> 1) >= request && (size >> 1) >= minSize && (
			usedMem > maxAlloc || maxAlloc - usedMem < size ||
			(budget != U64_MAX && (usedMem > budget || budget - usedMem < size))
		)
	)
		size >>= 1;

	return size;
}

//The driver's code size of the pipeline with this key, if one was recorded (this run or a loaded pipeline cache).
//The key is a hash of everything a backend hands the driver to build the pipeline.

Bool GraphicsDevice_findPipelineSize(GraphicsDevice *device, U64 key, U64 *bytes);

//Builds such a key, starting from Buffer_fnv1a64Offset.

U64 Pipeline_hash(U64 hash, const void *data, U64 length);
U64 Pipeline_hashString(U64 hash, const C8 *str);

//The pipeline's layout as part of its key: flags, push constants and both descriptor layouts' bindings

typedef RefPtr PipelineLayoutRef;
U64 Pipeline_hashLayout(U64 hash, PipelineLayoutRef *layout);
Bool GraphicsDevice_recordPipelineSize(GraphicsDevice *device, U64 key, U64 bytes, Error *e_rr);

//An upload too large for the staging buffer, which goes through a temporary one instead. Counted towards the staging
// peak, so the staging buffer isn't shrunk below what such uploads need.

void GraphicsDevice_noteStagingBypass(GraphicsDevice *device, U64 bytes);

//The GraphicsResource behind a registered buffer or texture; only valid while the device lock is held.
typedef struct GraphicsResource GraphicsResource;
const GraphicsResource *LiveResource_res(const LiveResource *live);

//Loses a healthy device so a report can be tested against it (the graphics API doc's "Simulating a loss" section).
//D3D12 removes the device, which getLossReport finds.
//Vulkan has no such call, so nothing sees the loss until a submit or a wait does.

Bool GraphicsDeviceRef_simulateLoss(GraphicsDeviceRef *deviceRef, Error *e_rr);

//Gathers, once per device, what is known about a loss (GraphicsDeviceLossReport) and logs it: the reason, the fault
// and the resources it hit. Submit and wait call it when they fail; it does nothing for a device that is not lost.

void GraphicsDeviceRef_reportLoss(GraphicsDeviceRef *deviceRef);

//The backends' side of breadcrumbs: the next slot of the frame being recorded, for a scope, or U32_MAX when there are
// no breadcrumbs or the frame used them all. The first claim of a frame returns 0.

U32 GraphicsDevice_claimBreadcrumb(GraphicsDevice *device, U32 scopeId);

//Starts the frame being recorded over, once its previous submit provably completed: its slots back to 0, and kept
// first when not every scope of that submit had ended (see breadcrumbUnfinishedScopes), unless that submit failed
// without a loss (breadcrumbFailedFrames). Before anything is recorded.

void GraphicsDevice_startBreadcrumbs(GraphicsDevice *device);

//GraphicsDeviceRef_wait for a backend's flush, which splits a submit that is still being recorded.
//The submit being recorded is not marked complete (completedSubmitId stops one short of submitId) and keeps the
// resources it holds in flight, except internal staging buffers nothing else references.

Bool GraphicsDeviceRef_waitFlush(GraphicsDeviceRef *deviceRef, Error *e_rr);

Bool GraphicsDeviceRef_handleNextFrame(GraphicsDeviceRef *deviceRef, void *commandBuffer, Error *e_rr);

//Records the queued pullRegion reads into the command buffer; called by backends after the frame's commands.
Bool GraphicsDeviceRef_flushPendingPulls(GraphicsDeviceRef *deviceRef, void *commandBuffer, Error *e_rr);

//Whether uploads or pullRegion reads wait for the next submit, which records them even without command lists.
//The caller holds the device lock.
Bool GraphicsDevice_hasPendingTransfers(const GraphicsDevice *device);
Bool GraphicsDeviceRef_resizeStagingBuffer(GraphicsDeviceRef *deviceRef, U64 newSize, Error *e_rr);

//The size a staging buffer of prevSize bytes grows to for an upload or readback of needed bytes: twice prevSize plus
// three times needed, capped at the device's largest buffer.
//Returns 0 when needed is over a third of that cap, and for a deviceRef that is not a device.
U64 GraphicsDeviceRef_stagingSizeFor(GraphicsDeviceRef *deviceRef, U64 prevSize, U64 needed);

//Gives back the bytes one buffer or texture queued and zeroes its share.
void GraphicsDevice_unqueue(AtomicI64 *pending, U64 *queued);

//Changes how many recorded builds in unsubmitted lists hold the structure (never below 0) and settles whether its
// primitives are in the device's pendingPrimitives. A delta of 0 only settles, for when isCompleted changed.
//Takes the device's blasBudgetLock, which nothing is taken under.
void BLAS_queueBuilds(BLAS *blas, I64 delta);

//The steps of CommandListRef_compactBLASExt, which is the entry point a caller uses.
//prepareCompactBLAS reports recorded = false when there is nothing to do, keeping a copy that would move nothing out of
// the recording.

//Marks every live CPU instanced TLAS referencing the structure as AddressesStale | InstancesDirty.
//Called when a compaction is recorded and again when it is adopted at submit, since a pending TLAS build in the same
// submit can clear the record time mark before the copy that moves the structure has run.
//duringSubmit says the submit counter has already advanced past the submit being processed.

Bool GraphicsDeviceRef_markTlasesStaleForBLAS(
	GraphicsDeviceRef *deviceRef, BLASRef *blasRef, Bool duringSubmit, Error *e_rr
);

Bool GraphicsDeviceRef_prepareCompactBLAS(GraphicsDeviceRef *deviceRef, BLASRef *blasRef, Bool *recorded, Error *e_rr);

//The backends' side of compaction: claim and return a compacted-size slot. needsPool reports that the claim crossed into a
// pool the backend has not created storage for yet, so the caller adds one before using the slot.

Bool GraphicsDevice_claimCompactionQuery(GraphicsDevice *device, U32 base, U32 *query, Bool *needsPool, Error *e_rr);
U32 GraphicsDevice_compactionPoolSize(const GraphicsDevice *device, U32 base);
void GraphicsDevice_compactionQueryPool(U32 query, U32 base, U32 *pool, U32 *index);

void GraphicsDevice_releaseCompactionQuery(GraphicsDevice *device, U32 query, const Allocator *alloc);

//A layout the device owns bakes samplers of its own, and those must not keep the device alive.

typedef enum ESamplerFlags {
	ESamplerFlags_None                      = 0,
	ESamplerFlags_InternalWeakDeviceRef     = 1 << 0
} ESamplerFlags;

Bool GraphicsDeviceRef_createSamplerInternal(
	GraphicsDeviceRef *dev,
	SamplerInfo info,
	ESamplerFlags flags,
	Bool disallowBindlessDescriptor,
	DescriptorTableRef *bindlessDescriptorTable,
	const CharString *name,
	SamplerRef **sampler,
	Error *e_rr
);

//A texture's current image and the backend structs placed after it, which the backends and submit processing read.

UnifiedTextureImage TextureRef_getCurrImage(TextureRef *tex, U32 subResource);

void *TextureRef_getImplExt(TextureRef *ref);
#define TextureRef_getImplExtT(T, t) ((T*) TextureRef_getImplExt(t))

void *TextureRef_getImgExt(TextureRef *ref, U32 subResource, U8 imageId);
#define TextureRef_getImgExtT(t, prefix, subResource, imageId) \
	((prefix##UnifiedTexture*) TextureRef_getImgExt(t, subResource, imageId))

void *TextureRef_getCurrImgExt(TextureRef *ref, U32 subResource);
#define TextureRef_getCurrImgExtT(t, prefix, subResource) \
	((prefix##UnifiedTexture*) TextureRef_getCurrImgExt(t, subResource))

#ifdef __cplusplus
	}
#endif
