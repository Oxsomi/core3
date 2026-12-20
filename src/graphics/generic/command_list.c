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

//graphics/generic/command_list.c

#include "types/container/list_impl.h"
#include "types/container/hash_set_impl.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/texture.h"
#include "graphics/generic/swapchain.h"
#include "graphics/generic/sampler.h"
#include "graphics/generic/tlas.h"
#include "graphics/generic/opacity_micromap.h"
#include "graphics/generic/blas.h"
#include "types/container/buffer.h"
#include "types/container/ref_ptr.h"
#include "types/container/texture_format.h"
#include "types/base/string_base.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"
#include "types/base/atomic.h"
#include "graphics/generic/command_list_internal.h"

TListImpl(CommandOpInfo);
TListImpl(TransitionInternal);
TListImpl(CommandScope);
THashSetImplKeyField(CommandScope, U32, scopeId);
TListImpl(Transition);
TListImpl(CommandScopeDependency);
TListImpl(ClearImageCmd);
TListImpl(AttachmentInfo);
TListImpl(CopyImageRegion);
TListImpl(CopyBufferRegion);

//The reference is taken only for a resource that isn't tracked yet, so the lookup comes before the insert.

Bool CommandList_trackResource(CommandList *commandList, RefPtr *resource, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	if(HashSetRefPtr_find(&commandList->resources, &resource) != U64_MAX)
		goto clean;

	if(!RefPtr_inc(resource))        //CommandList will keep resource alive.
		goto clean;

	if (!HashSetRefPtr_insert(&commandList->resources, resource, NULL, alloc, e_rr)) {
		RefPtr_dec(&resource);        //The reference was taken for an entry that never landed
		s_uccess = false;
		goto clean;
	}

clean:
	return s_uccess;
}

//The per scope bind state, validation cache and region counters; reset when a scope ends and with the rest of
// the recording, so nothing of one recording leaks into the next.

static void CommandList_resetScopeState(CommandList *commandList) {

	for(U64 i = 0; i < EPipelineType_Count; ++i)
		commandList->pipeline[i] = NULL;

	commandList->boundImageCount = 0;
	commandList->boundDepthFormat = EDepthStencilFormat_None;
	commandList->boundSampleCount = EMSAASamples_Off;
	commandList->boundDescriptorTable = NULL;
	commandList->boundDescriptorHeap = NULL;
	commandList->pushConstantSize = 0;
	commandList->pushDescriptorCount = 0;

	//The cached triple names objects by identity, and a freed pipeline's address could be reused by a
	// new one, so the cache doesn't outlive the scope that proved it.

	commandList->validatedPipeline = NULL;
	commandList->validatedTable = NULL;
	commandList->validatedHeap = NULL;

	ListTransitionInternal_clear(&commandList->pendingTransitions, NULL);

	commandList->tempStateFlags = 0;
	commandList->debugRegionStack = 0;
	commandList->timingRegionStack = 0;
	commandList->currentSize = I32x2_zero;
	commandList->renderReadOnlyFlags = 0;
}

//Clear, append, begin and end

Bool CommandListRef_clear(CommandListRef *commandListRef, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validate(commandListRef);

	for (U64 i = 0; i < commandList->resources.list.length; ++i)
		RefPtr_dec(&commandList->resources.list.ptrNonConst[i]);

	gotoIfError3(clean, ListCommandOpInfo_clear(&commandList->commandOps, e_rr));
	gotoIfError3(clean, HashSetRefPtr_clear(&commandList->resources, e_rr));
	gotoIfError3(clean, ListTransitionInternal_clear(&commandList->transitions, e_rr));
	gotoIfError3(clean, HashSetCommandScope_clear(&commandList->activeScopes, e_rr));

	gotoIfError3(clean, ListDeviceResourceVersion_clear(&commandList->activeSwapchains, e_rr));

	//Timing accounting is per recording, so it resets here with the rest of the recording state; a list re-recorded
	// each frame counts only its own slots rather than accumulating across frames.

	commandList->timingSlotCount = 0;

	commandList->next = 0;

	CommandList_resetScopeState(commandList);

clean:
	return s_uccess;
}

Bool CommandListRef_begin(CommandListRef *commandListRef, Bool doClear, U64 lockTimeout, Error *e_rr) {

	Bool s_uccess = true;
	ELockAcquire acq = ELockAcquire_Invalid;
	CommandList *commandList = NULL;

	if(!commandListRef || commandListRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_CommandList)
		retError(clean, Error_nullPointer(0, "CommandListRef_begin()::commandListRef invalid"));

	commandList = CommandListRef_ptr(commandListRef);

	acq = SpinLock_lock(&commandList->lock, lockTimeout);

	if(acq != ELockAcquire_Acquired)
		retError(clean, Error_invalidOperation(0, "CommandListRef_begin() couldn't acquire lock"));

	if(commandList->state == ECommandListState_Open)
		retError(clean, Error_invalidOperation(1, "CommandListRef_begin() can only be called on non open cmdlist"));

	if(!doClear && commandList->state == ECommandListState_Invalid)
		retError(clean, Error_invalidState(2, "CommandListRef_begin() must clear an invalid recording"));

	commandList->state = ECommandListState_Open;

	if(doClear)
		gotoIfError3(clean, CommandListRef_clear(commandListRef, e_rr));

	if (!doClear) {        //Reacquire swapchains to ensure versions are the same

		CommandList_resetScopeState(commandList);

		for (U64 i = 0; i < commandList->activeSwapchains.length; ++i ) {

			const DeviceResourceVersion v = commandList->activeSwapchains.ptr[i];
			Swapchain *swapchain = SwapchainRef_ptr(v.resource);

			if(SpinLock_lock(&swapchain->lock, U64_MAX) != ELockAcquire_Acquired)
				retError(clean, Error_invalidOperation(0, "CommandListRef_begin() couldn't re-acquire swapchain locks"));

			const U64 verId = swapchain->versionId;
			SpinLock_unlock(&swapchain->lock);

			if(verId != v.version)
				retError(clean, Error_invalidOperation(
					1, "CommandListRef_begin() can't be called without clear if pre-recorded swapchain versionId changed"
				));
		}
	}

clean:

	//Only undoes what this call did.
	//Locking an already open list returns AlreadyLocked rather than Acquired, so without this the failure path
	// would release the lock the first begin still owns and invalidate the recording it started.

	if(!s_uccess && acq == ELockAcquire_Acquired) {

		ListDeviceResourceVersion_clear(&commandList->activeSwapchains, e_rr);

		commandList->state = ECommandListState_Invalid;
		SpinLock_unlock(&commandList->lock);
	}

	return s_uccess;
}

//What keeps a backend from keeping this recording's translation (ECommandListFlags_Replayable), NULL when nothing does.
//A kept translation is made once per frame in flight and swapchain image, against the state each resource is in at its
// first use, so an op may only depend on the submit through those.
//Ray tracing doesn't: structures build and compact at submit, the barrier of a structure depends on whether it was built
// by then, and D3D12 writes indirect ray arguments into a buffer of the submit's own.
//Push descriptors and a rotated image copy take descriptor slots out of pools the frame resets (Vulkan without
// VK_KHR_push_descriptor, D3D12's transient ring).

//A recording names a swapchain through any op (a render target, a clear, a copy, a transition), so its swapchains are
// the ones among its resources; activeSwapchains only has the render targets.

static Bool CommandList_isSwapchain(const RefPtr *resource) {
	return resource->refPtrType->typeId == (TypeId) EGraphicsTypeId_Swapchain;
}

static const C8 *CommandList_replayBlocker(const CommandList *commandList) {

	U64 swapchains = 0;

	for(U64 i = 0; i < commandList->resources.list.length; ++i)
		swapchains += CommandList_isSwapchain(commandList->resources.list.ptr[i]);

	if(swapchains > 8)
		return "more than 8 swapchains";

	const U8 *ptr = commandList->data.ptr;

	for(U64 i = 0; i < commandList->commandOps.length; ++i) {

		const CommandOpInfo info = commandList->commandOps.ptr[i];
		const U8 *data = ptr;
		ptr += info.opSize;

		switch(info.op) {

			case ECommandOp_DispatchRaysExt: return "DispatchRaysExt";
			case ECommandOp_DispatchRaysIndirect: return "DispatchRaysIndirect";
			case ECommandOp_SetRaytracingPipelineExt: return "SetRaytracingPipelineExt";
			case ECommandOp_UpdateBLASExt: return "UpdateBLASExt";
			case ECommandOp_CompactBLASExt: return "CompactBLASExt";
			case ECommandOp_UpdateTLASExt: return "UpdateTLASExt";
			case ECommandOp_UpdateOmmExt: return "UpdateOmmExt";
			case ECommandOp_SetPushDescriptors: return "SetPushDescriptors";

			case ECommandOp_CopyImage: {

				const CopyImageCmd *copy = (const CopyImageCmd*) data;
				const CopyImageRegion *regions = (const CopyImageRegion*) (data + sizeof(CopyImageCmd));

				for(U32 j = 0; j < copy->regionCount; ++j)
					if(regions[j].outputRotation)
						return "CopyImage with a rotated region";

				break;
			}

			default:
				break;
		}
	}

	for(U64 i = 0; i < commandList->transitions.length; ++i) {

		const TypeId typeId = commandList->transitions.ptr[i].resource->refPtrType->typeId;

		if (
			typeId == (TypeId) EGraphicsTypeId_BLASExt || typeId == (TypeId) EGraphicsTypeId_TLASExt ||
			typeId == (TypeId) EGraphicsTypeId_OpacityMicromapExt
		)
			return "an acceleration structure transition";
	}

	return NULL;
}

U64 CommandList_replayImageKey(const CommandList *commandList) {

	U64 key = 0;
	U8 shift = 0;

	for(U64 i = 0; i < commandList->resources.list.length && shift < 64; ++i) {

		RefPtr *resource = commandList->resources.list.ptr[i];

		if(!CommandList_isSwapchain(resource))
			continue;

		key |= (U64) TextureRef_getUnifiedTextureFast(resource)->currentImageId << shift;
		shift += 8;
	}

	return key;
}

U64 CommandList_replayStamp(const CommandList *commandList) {

	//versionId and writeId only grow, and the newest write of any of the tables is the newest of them all, so a resize
	// or a write always grows the stamp

	U64 stamp = 0, newestWrite = 0;

	for(U64 i = 0; i < commandList->resources.list.length; ++i) {

		RefPtr *resource = commandList->resources.list.ptr[i];

		if(CommandList_isSwapchain(resource))
			stamp += SwapchainRef_ptr(resource)->versionId;

		else if(resource->refPtrType->typeId == (TypeId) EGraphicsTypeId_DescriptorTable)
			newestWrite = U64_max(newestWrite, DescriptorTableRef_ptr(resource)->writeId);
	}

	return stamp + newestWrite;
}

Bool CommandListRef_end(CommandListRef *commandListRef, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	CommandListRef_validate(commandListRef);

	if (commandList->tempStateFlags & ECommandStateFlags_HasScope)
		retError(clean, Error_invalidState(0, "CommandListRef_end() can't be called if a scope is open"));

	//A failing startScope assigns InvalidState rather than or-ing it, so it clears HasScope as a side effect and the
	// check above can't see a scope that broke instead of closing.
	//That scope already appended its StartScope op and nothing rewinds it, so closing here would hand submit a
	// recording with a StartScope that has no EndScope and never reached activeScopes.

	if (commandList->tempStateFlags & ECommandStateFlags_InvalidState)
		retError(clean, Error_invalidState(1, "CommandListRef_end() can't close a recording that was invalidated"));

	//Every transition contributes at most one resource, so this hoists the fallible half out of the loop even
	// though CommandList_trackResource would grow the set on its own.

	gotoIfError3(clean, HashSetRefPtr_reserve(
		&commandList->resources, commandList->resources.list.length + commandList->transitions.length, alloc, e_rr
	));

	for (U64 i = 0; i < commandList->transitions.length; ++i)
		gotoIfError3(clean, CommandList_trackResource(
			commandList, commandList->transitions.ptrNonConst[i].resource, alloc, e_rr
		));

	commandList->recordId = (U64) AtomicI64_inc(&GraphicsDeviceRef_ptr(commandList->device)->replayRecordIds);
	commandList->replayBlocker =
		(commandList->flags & ECommandListFlags_Replayable) ? CommandList_replayBlocker(commandList) : NULL;

	commandList->state = ECommandListState_Closed;

clean:

	//Validate fails when this thread doesn't hold the list, and unlocking then would release someone else's lock.

	if(commandList && SpinLock_isLockedForThread(&commandList->lock)) {

		if(!s_uccess)
			commandList->state = ECommandListState_Invalid;

		SpinLock_unlock(&commandList->lock);
	}

	return s_uccess;
}

Bool CommandListRef_imageRangeConflicts(RefPtr *image1, ImageRange range1, RefPtr *image2, ImageRange range2) {
	(void) range2; (void) range1;        //TODO:
	return image1 == image2;
}

Bool CommandListRef_bufferRangeConflicts(RefPtr *buffer1, BufferRange range1, RefPtr *buffer2, BufferRange range2) {
	(void) range2; (void) range1;        //TODO:
	return buffer1 == buffer2;
}

Bool CommandListRef_resourceConflicts(RefPtr *res1, RefPtr *res2) {        //TLAS, BLAS, etc.
	return res1 == res2;
}

Bool CommandListRef_isBound(CommandList *commandList, RefPtr *resource, ResourceRange range, TransitionInternal **found) {

	if(!resource)
		return false;

	for(U64 i = 0; i < commandList->pendingTransitions.length; ++i) {

		const TransitionInternal transition = commandList->pendingTransitions.ptr[i];

		if(transition.resource->refPtrType->typeId != resource->refPtrType->typeId)
			continue;

		if(TextureRef_isTexture(resource)) {
			if(CommandListRef_imageRangeConflicts(
				resource, range.image, transition.resource, transition.range.image
			)) {
				if(found) *found = &commandList->pendingTransitions.ptrNonConst[i];
				return true;
			}
		}

		else if(resource->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer) {
			if(CommandListRef_bufferRangeConflicts(
				resource, range.buffer, transition.resource, transition.range.buffer
			)) {
				if(found) *found = &commandList->pendingTransitions.ptrNonConst[i];
				return true;
			}
		}

		else if(CommandListRef_resourceConflicts(resource, transition.resource)) {
			if(found) *found = &commandList->pendingTransitions.ptrNonConst[i];
			return true;
		}
	}

	return false;
}

//Does this recording update the given TLAS? Asked at submit, so that whether a compaction's follow up
//exists is decided by what is actually being submitted rather than by a flag set while recording.

Bool CommandList_updatesTLAS(const CommandList *commandList, TLASRef *tlas) {

	if(!commandList || !tlas)
		return false;

	const U8 *ptr = commandList->data.ptr;

	for(U64 i = 0; i < commandList->commandOps.length; ++i) {

		const CommandOpInfo info = commandList->commandOps.ptr[i];
		const U8 *data = ptr;
		ptr += info.opSize;

		if(info.op == ECommandOp_UpdateTLASExt && *(TLASRef* const*) data == tlas)
			return true;
	}

	return false;
}

Bool CommandList_append(CommandList *commandList, ECommandOp op, Buffer buf, U32 extraSkipStacktrace, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = commandList ? GraphicsDeviceRef_getAlloc(commandList->device) : NULL;

	(void) extraSkipStacktrace;

	const U64 len = Buffer_length(buf);
	Bool didPush = false;

	if(len > U32_MAX)
		retError(clean, Error_outOfBounds(2, len, U32_MAX, "CommandList_append() singular command can't exceed 32-bit"));

	if((commandList->commandOps.length + 1) >> 32)
		retError(clean, Error_outOfBounds(0, U32_MAX, U32_MAX, "CommandList_append() command ops can't exceed 32-bit"));

	//A predicated scope only takes draws and dispatches, as a hard rule rather than guidance: D3D12
	// predication suppresses copies, clears, resolves, ray dispatches and acceleration structure builds,
	// where Vulkan's conditional rendering covers only draws, compute dispatches and attachment clears:
	// the spec DEFINES ray work as unaffected, so it executes regardless of the predicate there, an
	// omission likely unintended given D3D12 supports predicating it. Everything outside the shared
	// subset skips on one backend and runs on the other, and refusing the record, a portability rule
	// rather than an API limit, is what keeps one command list meaning one thing on both.

	if(commandList->lastScopePredicated && (commandList->tempStateFlags & ECommandStateFlags_HasScope))
		switch(op) {

			case ECommandOp_ClearImages:
			case ECommandOp_CopyImage:
			case ECommandOp_CopyBuffer:
			case ECommandOp_UpdateBLASExt:
			case ECommandOp_CompactBLASExt:
			case ECommandOp_UpdateTLASExt:
			case ECommandOp_UpdateOmmExt:
			case ECommandOp_DispatchRaysExt:
			case ECommandOp_DispatchRaysIndirect:
				retError(clean, Error_invalidOperation(
					1, "CommandList_append() a predicated scope only takes draws and dispatches"
				));

			default:
				break;
		}

	if(commandList->next + len > Buffer_length(commandList->data)) {

		if(!(commandList->flags & ECommandListFlags_AllowResize))
			retError(clean, Error_outOfMemory(0, "CommandList_append() out of bounds"));

		//Resize buffer to allow allocation

		Buffer resized = Buffer_createNull();
		gotoIfError3(clean, Buffer_createEmptyBytes(Buffer_length(commandList->data) * 2 + KIBI + len, alloc, &resized, e_rr));

		Buffer_memcpy(resized, commandList->data);
		Buffer_free(&commandList->data, alloc);

		commandList->data = resized;
	}

	const CommandOpInfo info = (CommandOpInfo) {
		.op = op,
		.opSize = (U32) len
	};

	gotoIfError3(clean, ListCommandOpInfo_pushBack(&commandList->commandOps, info, alloc, e_rr));
	didPush = true;

	if(len) {
		Buffer_memcpy(Buffer_createRef(commandList->data.ptrNonConst + commandList->next, len), buf);
		commandList->next += len;
	}

clean:

	if(!s_uccess) {

		if(didPush)
			ListCommandOpInfo_popBack(&commandList->commandOps, NULL, e_rr);

		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;
	}

	return s_uccess;
}

Bool CommandListRef_transitionBuffer(
	CommandList *commandList,
	DeviceBufferRef *buffer,
	BufferRange range,
	ETransitionType type,
	EPipelineStage stage,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandList ? GraphicsDeviceRef_getAlloc(commandList->device) : NULL;

	if(!buffer)
		return s_uccess;

	TransitionInternal *oldState = NULL;

	if(CommandListRef_isBound(commandList, buffer, (ResourceRange) { .buffer = range }, &oldState)) {

		//Reads of one buffer combine into one state; KeepAlive adds nothing; a write or a NoCombine type is refused

		if(oldState->type != (U32) type) {

			const U32 both = oldState->type | (U32) type;

			if(oldState->type == ETransitionType_KeepAlive)
				oldState->type = type;

			else if(type != ETransitionType_KeepAlive) {

				if(both & (ETransitionType_IsWrite | ETransitionType_NoCombine))
					retError(clean, Error_invalidOperation(
						4, "CommandListRef_transitionBuffer()::buffer was already transitioned in scope with an"
						" incompatible type; only the same type again or reads (vertex, index, indirect, shader read,"
						" copy read, predicate) can be combined"
					));

				oldState->type = both;
			}
		}

		oldState->stageMask |= EPipelineStage_toMask(stage);
		return s_uccess;
	}

	const TransitionInternal transition = (TransitionInternal) {
		.resource = buffer,
		.range = (ResourceRange) { .buffer = range },
		.stageMask = EPipelineStage_toMask(stage),
		.type = type
	};

	gotoIfError3(clean, ListTransitionInternal_pushBack(&commandList->pendingTransitions, transition, alloc, e_rr));

clean:
	return s_uccess;
}

Bool CommandListRef_transitionRTAS(
	CommandList *commandList,
	RTASRef *rtasPtr,
	ETransitionType type,
	EPipelineStage stage,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandList ? GraphicsDeviceRef_getAlloc(commandList->device) : NULL;

	if(!rtasPtr)
		return s_uccess;

	Bool isTLAS = rtasPtr->refPtrType->typeId == (TypeId) EGraphicsTypeId_TLASExt;
	Bool isOMM = rtasPtr->refPtrType->typeId == (TypeId) EGraphicsTypeId_OpacityMicromapExt;

	RTAS rtas =
		isTLAS ? TLASRef_ptr(rtasPtr)->base :
		(isOMM ? OpacityMicromapRef_ptr(rtasPtr)->base : BLASRef_ptr(rtasPtr)->base);

	if(stage == EPipelineStage_RTASBuild && type == ETransitionType_ShaderWrite) {

		if(rtas.tempScratchBuffer)
			gotoIfError3(clean, CommandListRef_transitionBuffer(
				commandList, rtas.tempScratchBuffer, (BufferRange) { 0 },
				ETransitionType_ShaderWrite, EPipelineStage_RTASBuild, e_rr
			));

		//A refit reads and writes the same structure, so the transition this function already records for the
		// AS itself is the barrier the update needs; there is no separate source to declare.

		if (isOMM) {

			OpacityMicromap *micromap = OpacityMicromapRef_ptr(rtasPtr);

			gotoIfError3(clean, CommandListRef_transitionBuffer(
				commandList,
				micromap->inputBuffer.buffer,
				(BufferRange) {
					.startRange = micromap->inputBuffer.offset,
					.endRange = micromap->inputBuffer.offset + micromap->inputBuffer.len
				},
				ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
			));

			gotoIfError3(clean, CommandListRef_transitionBuffer(
				commandList,
				micromap->entryBuffer.buffer,
				(BufferRange) {
					.startRange = micromap->entryBuffer.offset,
					.endRange = micromap->entryBuffer.offset + micromap->entryBuffer.len
				},
				ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
			));
		}

		else if(isTLAS) {

			TLAS *tlas = TLASRef_ptr(rtasPtr);

			if(!TLAS_hasFlag(tlas, ETLASFlag_UseDeviceMemory)) {
				gotoIfError3(clean, CommandListRef_transitionBuffer(
					commandList, tlas->tempInstanceBuffer, (BufferRange) { 0 },
					ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
				));
			}

			else gotoIfError3(clean, CommandListRef_transitionBuffer(
				commandList,
				tlas->deviceData.buffer,
				(BufferRange) {
					.startRange = tlas->deviceData.offset,
					.endRange = tlas->deviceData.offset + tlas->deviceData.len
				},
				ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
			));
		}

		else {

			BLAS *blas = BLASRef_ptr(rtasPtr);

			if(blas->base.asConstructionType == EBLASConstructionType_Procedural) {
				gotoIfError3(clean, CommandListRef_transitionBuffer(
					commandList,
					blas->aabbBuffer.buffer,
					(BufferRange) {
						.startRange = blas->aabbBuffer.offset + blas->aabbOffset,
						.endRange = blas->aabbBuffer.offset + blas->aabbBuffer.len
					},
					ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
				));
			}

			//Every geometry the build walks, since they may sit in different buffers entirely

			else for(U64 i = 0; i < blas->geometries.length; ++i) {

				const BLASGeometry geometry = blas->geometries.ptr[i];

				gotoIfError3(clean, CommandListRef_transitionBuffer(
					commandList,
					geometry.indexBuffer.buffer,
					(BufferRange) {
						.startRange = geometry.indexBuffer.offset,
						.endRange = geometry.indexBuffer.offset + geometry.indexBuffer.len
					},
					ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
				));

				//The end of the POSITION range, not the index range; this used to read indexBuffer, which gave an
				// unindexed BLAS an empty range and an indexed one a range belonging to a different buffer.

				gotoIfError3(clean, CommandListRef_transitionBuffer(
					commandList,
					geometry.positionBuffer.buffer,
					(BufferRange) {
						.startRange = geometry.positionBuffer.offset + geometry.positionOffset,
						.endRange = geometry.positionBuffer.offset + geometry.positionBuffer.len
					},
					ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
				));

				//The build reads the opacity micromap indices too, so they need the same barrier.
				//Unconditional like the index buffer above, which is also absent on an unindexed BLAS.

				gotoIfError3(clean, CommandListRef_transitionBuffer(
					commandList,
					geometry.ommIndexBuffer.buffer,
					(BufferRange) {
						.startRange = geometry.ommIndexBuffer.offset,
						.endRange = geometry.ommIndexBuffer.offset + geometry.ommIndexBuffer.len
					},
					ETransitionType_ShaderRead, EPipelineStage_RTASBuild, e_rr
				));
			}
		}
	}

	//A BLAS that links a micromap reads it during its build and traversal keeps reading it afterwards, so the
	// micromap follows the BLAS into whatever scope the BLAS entered, in read state either way.

	if(!isTLAS && !isOMM && BLASRef_ptr(rtasPtr)->base.asConstructionType == EBLASConstructionType_Geometry) {

		const ListBLASGeometry geometries = BLASRef_ptr(rtasPtr)->geometries;

		//Geometries are free to share one micromap, and transitioning it twice to the same state is a no-op

		for(U64 i = 0; i < geometries.length; ++i)
			if(geometries.ptr[i].ommMicromap)
				gotoIfError3(clean, CommandListRef_transitionRTAS(
					commandList, geometries.ptr[i].ommMicromap, ETransitionType_ShaderRead, stage, e_rr
				));
	}

	TransitionInternal *oldState = NULL;
	if(CommandListRef_isBound(commandList, rtasPtr, (ResourceRange) { 0 }, &oldState)) {

		if(oldState->type != (U32) type)
			retError(clean, Error_invalidOperation(
				4, "CommandListRef_transitionRTAS()::rtas was already transitioned in scope!"
			));

		oldState->stageMask |= EPipelineStage_toMask(stage);
		return s_uccess;
	}

	const TransitionInternal transition = (TransitionInternal) {
		.resource = rtasPtr, .stageMask = EPipelineStage_toMask(stage), .type = type
	};
	gotoIfError3(clean, ListTransitionInternal_pushBack(&commandList->pendingTransitions, transition, alloc, e_rr));

clean:
	return s_uccess;
}

Bool CommandListRef_transitionImage(
	CommandList *commandList,
	TextureRef *image,
	ImageRange range,
	ETransitionType type,
	EPipelineStage stage,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandList ? GraphicsDeviceRef_getAlloc(commandList->device) : NULL;

	if(!image)
		return s_uccess;

	TransitionInternal *oldState = NULL;

	if(CommandListRef_isBound(commandList, image, (ResourceRange) { .image = range }, &oldState)) {

		if(oldState->type != (U32) type)
			retError(clean, Error_invalidOperation(
				4, "CommandListRef_transitionImage()::image was already transitioned in scope!"
			));

		switch (type) {

			case ETransitionType_Clear:
			case ETransitionType_CopyWrite:
			case ETransitionType_ShaderWrite:
			case ETransitionType_ResolveTargetWrite:
				retError(clean, Error_invalidOperation(
					4,
					"CommandListRef_transitionImage()::image was used as writable target in the same scope, "
					"this is a write hazard and needs a separate scope to handle synchronization properly."
				));

			default:
				break;
		}

		//To combine shader transitions we just take the highest up shader stage it's used

		oldState->stageMask |= EPipelineStage_toMask(stage);
		return s_uccess;
	}

	const TransitionInternal transition = (TransitionInternal) {
		.resource = image,
		.range = (ResourceRange) { .image = range },
		.stageMask = EPipelineStage_toMask(stage),
		.type = type
	};

	gotoIfError3(clean, ListTransitionInternal_pushBack(&commandList->pendingTransitions, transition, alloc, e_rr));

clean:
	return s_uccess;
}

//Render calls

Bool CommandListRef_startScope(
	CommandListRef *commandListRef,
	const ListTransition *transitions,
	U32 id,
	const ListCommandScopeDependency *deps,
	ECommandScopeFlags flags,
	const CharString *name,
	DeviceBufferRef *predicate,
	U64 predicateOffset,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer scopeName = Buffer_createNull();

	CommandListRef_validate(commandListRef);

	GraphicsDeviceRef *device = commandList->device;

	if(transitions && transitions->length > U32_MAX)
		retError(clean, Error_outOfBounds(
			1, transitions->length, U32_MAX, "CommandListRef_startScope()::transitions.length > U32_MAX"
		));

	if(commandList->tempStateFlags & ECommandStateFlags_HasScope)        //No nested scopes
		retError(clean, Error_invalidOperation(
			0, "CommandListRef_startScope() scope is already present. Nested scopes are unsupported"
		));

	if(predicate) {

		//Requesting a predicate without the capability is an ERROR, matching startRenderExt: silently
		// running a scope the caller asked to be conditional is the wrong kind of surprise when the
		// predicate guards correctness. A caller that wants the run-anyway degradation branches on
		// EGraphicsFeatures2_Predication and passes no predicate.

		if(!(GraphicsDeviceRef_ptr(device)->info.capabilities.flags.features2 & EGraphicsFeatures2_Predication))
			retError(clean, Error_unsupportedOperation(
				3, "CommandListRef_startScope()::predicate requires EGraphicsFeatures2_Predication"
			));

		if(predicateOffset & 7)
			retError(clean, Error_invalidParameter(
				7, 0, "CommandListRef_startScope()::predicateOffset has to be 8-byte aligned"
			));

		if(predicate->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceBuffer)
			retError(clean, Error_invalidParameter(
				6, 1, "CommandListRef_startScope()::predicate has to be a DeviceBuffer"
			));

		const DeviceBuffer *predBuf = DeviceBufferRef_ptr(predicate);

		if(!(predBuf->usage & EDeviceBufferUsage_Predicate))
			retError(clean, Error_invalidParameter(
				6, 2, "CommandListRef_startScope()::predicate needs EDeviceBufferUsage_Predicate"
			));

		//Compared without adding, since an offset near U64_MAX would wrap the sum past the check.

		if(predicateOffset > predBuf->resource.size || predBuf->resource.size - predicateOffset < sizeof(U64))
			retError(clean, Error_outOfBounds(
				7, predicateOffset, predBuf->resource.size,
				"CommandListRef_startScope()::predicateOffset out of bounds"
			));

		if(predBuf->resource.device != device)
			retError(clean, Error_unsupportedOperation(
				2, "CommandListRef_startScope()::predicate's device is incompatible"
			));
	}

	gotoIfError3(clean, ListTransitionInternal_clear(&commandList->pendingTransitions, e_rr));
	gotoIfError3(clean, ListTransitionInternal_reserve(
		&commandList->pendingTransitions, transitions ? transitions->length : 0, alloc, e_rr
	));

	for(U64 i = 0; i < (transitions ? transitions->length : 0); ++i) {

		Transition transition = transitions->ptr[i];
		RefPtr *res = transition.resource;

		if(!res)
			retError(clean, Error_nullPointer(1, "CommandListRef_startScope()::transitions[i].resource is NULL"));

		UnifiedTexture tex = TextureRef_getUnifiedTexture(res, NULL);
		Bool isSampler = res->refPtrType->typeId == (TypeId) EGraphicsTypeId_Sampler;

		GraphicsResource resource = tex.resource;

		if (tex.resource.device)
			resource = tex.resource;

		else if (res->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer)
			resource = DeviceBufferRef_ptr(res)->resource;

		else if(isSampler)
			resource = (GraphicsResource) { .device = SamplerRef_ptr(res)->device };        //Only device is required here

		//Get device and mark as readonly

		else if (res->refPtrType->typeId == (TypeId) EGraphicsTypeId_TLASExt) {

			TLAS *tlas = TLASRef_ptr(res);

			if(!TLAS_hasFlag(tlas, ETLASFlag_UseDeviceMemory))
				for (U64 j = 0; j < tlas->cpuInstances.length; ++j) {

					TLASInstanceData dat = (TLASInstanceData) { 0 };
					TLAS_getInstanceDataCpu(tlas, j, &dat);

					if (!dat.blasCpu)
						continue;

					gotoIfError3(clean, CommandListRef_transitionRTAS(
						commandList, dat.blasCpu,
						ETransitionType_ShaderRead, transition.stage, e_rr
					));
				}

			resource = (GraphicsResource) {
				.device = TLASRef_ptr(res)->base.device, .flags = EGraphicsResourceFlag_ShaderRead
			};
		}

		//Get device and mark as readonly

		else if (res->refPtrType->typeId == (TypeId) EGraphicsTypeId_BLASExt)
			resource = (GraphicsResource) {
				.device = BLASRef_ptr(res)->base.device, .flags = EGraphicsResourceFlag_ShaderRead
			};

		else {
			retError(clean, Error_invalidParameter(
				1, 0, "CommandListRef_startScope()::transitions[i].resource's type is unsupported"
			));
		}

		TransitionInternal transitionDst;

		if(!isSampler) {

			if (transition.isWrite && !(resource.flags & EGraphicsResourceFlag_ShaderWrite))
				retError(clean, Error_constData(
					0, 0, "CommandListRef_startScope()::transitions[i].resource should be writable"
				));

			//A constant buffer read is a shader read too: CBV capability comes from the uniform usage
			// rather than ShaderRead, which is the SRV path (see EGraphicsResourceFlag_ShaderRead's docs)

			const Bool isUniform =
				res->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer &&
				(DeviceBufferRef_ptr(res)->usage & EDeviceBufferUsage_Uniform);

			if(!transition.isWrite && !(resource.flags & EGraphicsResourceFlag_ShaderRead) && !isUniform)
				retError(clean, Error_unsupportedOperation(
					1, "CommandListRef_startScope()::transitions[i].resource should be readable"
				));

			transitionDst = (TransitionInternal) {
				.resource = res,
				.range = transition.range,
				.stageMask = EPipelineStage_toMask(transition.stage),
				.type = transition.isWrite ? ETransitionType_ShaderWrite : ETransitionType_ShaderRead
			};
		}

		else transitionDst = (TransitionInternal) { .resource = res, .type = ETransitionType_KeepAlive };

		if(resource.device != device)
			retError(clean, Error_unsupportedOperation(
				0, "CommandListRef_startScope()::transitions[i].resource's device is incompatible"
			));

		TransitionInternal *found = NULL;

		if(CommandListRef_isBound(commandList, res, transition.range, &found)) {

			if(found->type != transitionDst.type)
				retError(clean, Error_invalidOperation(
					0, "CommandListRef_startScope()::transitions[i].resource is already transitioned"
				));

			//Combining two declarations for one resource is a union: the resource really is accessed from
			// every stage that was declared, and a mask is the only thing that can say so.

			found->stageMask |= transitionDst.stageMask;
			continue;
		}

		gotoIfError3(clean, ListTransitionInternal_pushBack(&commandList->pendingTransitions, transitionDst, alloc, e_rr));
	}

	//Scope has to be unique

	if(HashSetCommandScope_find(&commandList->activeScopes, &id) != U64_MAX)
		retError(clean, Error_alreadyDefined(0, "CommandListRef_startScope()::id should be unique"));

	//Find deps

	for (U64 j = 0; j < (deps ? deps->length : 0); ++j) {

		CommandScopeDependency dep = deps->ptr[j];

		if(dep.type == ECommandScopeDependencyType_Unconditional)        //Don't care
			continue;

		if(HashSetCommandScope_find(&commandList->activeScopes, &dep.id) == U64_MAX)
			retError(clean, Error_notFound(0, 0, "CommandListRef_startScope()::deps[j] not found"));
	}

	//TODO: Append deps to array so runtime can use it (U32 only)

	commandList->lastCommandId = (U32) commandList->commandOps.length;
	commandList->lastOffset = commandList->next;
	commandList->lastScopeSlotBase = commandList->timingSlotCount;
	commandList->lastScopeId = id;
	commandList->lastScopeFlags = flags;

	commandList->lastScopePredicated = predicate != NULL;

	//The predicate's transition is the scope's own rather than the caller's: the read happens at scope
	// granularity and the resource list this feeds is also what keeps the buffer alive.

	if(predicate) {

		for(U64 i = 0; i < commandList->pendingTransitions.length; ++i)
			if(commandList->pendingTransitions.ptr[i].resource == predicate)
				retError(clean, Error_invalidOperation(
					2, "CommandListRef_startScope()::predicate may not also appear in transitions"
				));

		const TransitionInternal predTransition = (TransitionInternal) {
			.resource = predicate,
			.type = ETransitionType_Predicate
		};

		gotoIfError3(clean, ListTransitionInternal_pushBack(&commandList->pendingTransitions, predTransition, alloc, e_rr));
	}

	//A named scope carries its name in the StartScope payload, NUL terminated and 16-byte aligned like a marker,
	// so buildTimings can label a timing entry and the backend an auto debug region with it.
	//Unnamed scopes keep the empty payload and cost nothing.

	const U64 namel = name ? CharString_length(*name) : 0;
	commandList->lastScopeNamed = namel != 0;

	//A non-empty payload always leads with the predicate header, zeroed where there is none, so the name
	// sits at one fixed offset for every consumer.

	if(namel || predicate) {

		const U64 nameBytes = namel ? ((namel + 1 + 15) &~ 15) : 0;

		gotoIfError3(clean, Buffer_createEmptyBytes(sizeof(CommandScopePredicate) + nameBytes, alloc, &scopeName, e_rr));

		CommandScopePredicate header = (CommandScopePredicate) { .buffer = predicate, .offset = predicateOffset };
		Buffer_memcpy(scopeName, Buffer_createRefConst(&header, sizeof(header)));

		if(namel)
			Buffer_memcpy(
				Buffer_createRef(scopeName.ptrNonConst + sizeof(CommandScopePredicate), nameBytes),
				CharString_bufferConst(*name)
			);
	}

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_StartScope, scopeName, 0, e_rr));

	commandList->tempStateFlags |= ECommandStateFlags_HasScope;

clean:

	Buffer_free(&scopeName, alloc);

	if(!s_uccess && commandList)
		commandList->tempStateFlags = ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_endScope(CommandListRef *commandListRef, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	CommandListRef_validateScope(commandListRef, clean)

	//Check if scope has to be hidden.

	if (
		(commandList->tempStateFlags & ECommandStateFlags_InvalidState) ||            //Hide scope
		!(commandList->tempStateFlags & ECommandStateFlags_HasModifyOp)
	) {
		//Pretend the last commands didn't happen

		gotoIfError3(clean, ListCommandOpInfo_resize(&commandList->commandOps, commandList->lastCommandId, NULL, e_rr));
		commandList->next = commandList->lastOffset;
		commandList->timingSlotCount = commandList->lastScopeSlotBase;

		goto clean;
	}

	if(commandList->debugRegionStack)
		retError(clean, Error_invalidOperation(
			0, "CommandListRef_endScope() can't close scope while debugRegion is still active"
		));

	if(commandList->timingRegionStack)
		retError(clean, Error_invalidOperation(
			0, "CommandListRef_endScope() can't close scope while a timing region is still active"
		));

	if(!I32x2_eq2(commandList->currentSize, I32x2_zero))
		retError(clean, Error_invalidOperation(1, "CommandListRef_endScope() can't close scope while render is active"));

	//Push command, transitions and scope

	if((commandList->transitions.length + commandList->pendingTransitions.length) >> 32)
		retError(clean, Error_outOfBounds(
			0, commandList->transitions.length + commandList->pendingTransitions.length, U32_MAX,
			"CommandListRef_endScope() transitionCount of command list can't exceed U32_MAX"
		));

	const U32 commandOps = (U32) ((commandList->commandOps.length + 1) - commandList->lastCommandId);
	const U64 commandLen = commandList->next - commandList->lastOffset;
	const U32 transitionOffset = (U32) commandList->transitions.length;

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_EndScope, Buffer_createNull(), 0, e_rr));
	gotoIfError3(clean, ListTransitionInternal_pushAll(
		&commandList->transitions,
		commandList->pendingTransitions,
		alloc,
		e_rr
	));

	//A scope emits a begin and end timestamp when its list is timing scopes and it did not opt out.
	//Counted here, after the hide check above, so a hidden scope reserves nothing;
	// the backend assigns the actual slot indices in op order at submit.

	const Bool timed = commandList->timeScopes && !(commandList->lastScopeFlags & ECommandScopeFlags_DisableTimestamp);

	const Bool debugRegion = commandList->debugScopes && commandList->lastScopeNamed &&
		!(commandList->lastScopeFlags & ECommandScopeFlags_DisableDebug);

	if(timed)
		commandList->timingSlotCount += 2;

	const CommandScope scope = (CommandScope) {
		.commandBufferOffset = commandList->lastOffset,
		.commandBufferLength = commandLen,
		.commandOpOffset = commandList->lastCommandId,
		.transitionOffset = transitionOffset,
		.commandOps = commandOps,
		.transitionCount = (U32) commandList->pendingTransitions.length,
		.scopeId = commandList->lastScopeId,
		.flags =
			(timed ? ECommandScopeInternalFlags_Timed : 0) |
			(debugRegion ? ECommandScopeInternalFlags_DebugRegion : 0) |
			(commandList->lastScopePredicated ? ECommandScopeInternalFlags_Predicated : 0)
	};

	{
		U64 existing = U64_MAX;

		gotoIfError3(clean, HashSetCommandScope_insert(&commandList->activeScopes, scope, &existing, alloc, e_rr));

		//startScope already refused a duplicate id, and nothing between there and here can add one.

		if(existing != U64_MAX)
			retError(clean, Error_alreadyDefined(1, "CommandListRef_endScope() scope id was already recorded"));
	}

clean:

	if (commandList) {

		CommandList_resetScopeState(commandList);

		if(!s_uccess)
			commandList->state = ECommandListState_Invalid;
	}

	return s_uccess;
}

//Free and create

void CommandList_free(void *cmdGeneric, const Allocator *alloc) {

	CommandList *cmd = (CommandList*) cmdGeneric;

	(void) alloc;

	SpinLock_lock(&cmd->lock, U64_MAX);

	for (U64 i = 0; i < cmd->resources.list.length; ++i)
		RefPtr_dec(cmd->resources.list.ptrNonConst + i);

	ListCommandOpInfo_free(&cmd->commandOps, alloc);
	HashSetRefPtr_free(&cmd->resources, alloc);
	HashSetCommandScope_free(&cmd->activeScopes, alloc);
	ListTransitionInternal_free(&cmd->transitions, alloc);
	ListTransitionInternal_free(&cmd->pendingTransitions, alloc);
	ListDeviceResourceVersion_free(&cmd->activeSwapchains, alloc);
	Buffer_free(&cmd->data, alloc);

	RefPtr_dec(&cmd->device);
}

Bool GraphicsDeviceRef_createCommandList(
	GraphicsDeviceRef *deviceRef,
	U64 commandListLen,
	U64 estimatedCommandCount,
	U64 estimatedResources,
	ECommandListFlags flags,
	CommandListRef **commandListRef,
	Error *e_rr
) {

	Bool s_uccess = true;

	//Checked first, since getTypes on a NULL device yields a non NULL member pointer that faults in RefPtr_create.

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_createCommandList()::deviceRef is required"));

	if(flags & ~ECommandListFlags_All)
		retError(clean, Error_invalidParameter(4, 0, "GraphicsDeviceRef_createCommandList()::flags has unknown bits"));

	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	gotoIfError3(clean, RefPtr_create(&GraphicsDeviceRef_getTypes(deviceRef)->commandList, commandListRef, e_rr));

	CommandList *commandList = CommandListRef_ptr(*commandListRef);

	gotoIfError3(clean, Buffer_createEmptyBytes(commandListLen, alloc, &commandList->data, e_rr));

	gotoIfError3(clean, ListCommandOpInfo_reserve(&commandList->commandOps, estimatedCommandCount, alloc, e_rr));
	gotoIfError3(clean, HashSetRefPtr_reserve(&commandList->resources, estimatedResources, alloc, e_rr));
	gotoIfError3(clean, HashSetCommandScope_reserve(&commandList->activeScopes, 16, alloc, e_rr));
	gotoIfError3(clean, ListTransitionInternal_reserve(&commandList->transitions, estimatedResources, alloc, e_rr));
	gotoIfError3(clean, ListTransitionInternal_reserve(&commandList->pendingTransitions, 32, alloc, e_rr));

	RefPtr_inc(deviceRef);
	commandList->device = deviceRef;
	commandList->flags = flags;

	goto success;

clean:
	RefPtr_dec(commandListRef);

success:
	return s_uccess;
}
