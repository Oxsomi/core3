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

//graphics/generic/command_list.h

#pragma once
#include "graphics/generic/command_structs.h"
#include "graphics/generic/descriptor_table.h"
#include "graphics/generic/pipeline_structs.h"
#include "graphics/generic/resource.h"
#include "types/container/ref_ptr.h"
#include "types/container/list.h"
#include "types/container/hash_set.h"
#include "types/base/lock.h"

#ifdef __cplusplus
	extern "C" {
#endif

TList(CommandOpInfo);
TList(TransitionInternal);
TList(AttachmentInfoInternal);
TList(CommandScope);
THashSet(CommandScope);                                //Keyed on scopeId

//Fixed at creation (GraphicsDeviceRef_createCommandList); a list has no setter for them.
//AllowResize: the command buffer grows when a command doesn't fit; without it the command is refused.
//Replayable: the backend keeps the translation of a recording and submits it again for as long as the recording is
// unchanged, instead of translating every op at every submit (docs/graphics_api.md, "Replayable command lists").
//A recording it can't keep (CommandList::replayBlocker, or a frame without a breadcrumb slot left for each of its scopes)
// is translated every submit, which GraphicsDevice_replayKeeps reports with a rate limited performance warning.

typedef enum ECommandListFlags {
	ECommandListFlags_None        = 0,
	ECommandListFlags_AllowResize = 1 << 0,
	ECommandListFlags_Replayable  = 1 << 1,
	ECommandListFlags_All         = (1 << 2) - 1
} ECommandListFlags;

typedef struct CommandList {

	GraphicsDeviceRef *device;

	Buffer data;                                       //Data for all commands
	ListCommandOpInfo commandOps;
	//Resources used by this command list: CommandListRef_end references each one its transitions name, until the list
	// is begun again with a clear, or freed.

	HashSetRefPtr resources;

	ListTransitionInternal transitions;                //Transitions that are pending
	HashSetCommandScope activeScopes;                  //Scopes that were successfully inserted

	//Neither set erases: a recording only inserts and clear empties both, so the order submit walks
	// activeScopes.list in, against the command ops, is never disturbed.

	ECommandListFlags flags;
	ECommandListState state;

	SpinLock lock;                                     //Begin locks this, end unlocks this.

	U64 next;

	//Temp state for the last scope

	PipelineRef *pipeline[EPipelineType_Count];

	//Bindful: heap and table state for pipelines with a custom layout; reset per scope like the pipelines
	// above. The work ops validate that the bound table's parent IS the bound heap.

	DescriptorTableRef *boundDescriptorTable;
	DescriptorHeapRef *boundDescriptorHeap;

	//Bindful: the push constant bytes a work op will hand the backend, kept inline because the layout caps
	// them at 128 bytes. Written by setPushConstants and reset per scope like every other bind state.
	//pushConstantSize is what was written, which the work op checks against the pipeline layout's own size:
	// a partial write would leave the rest of the range as whatever the last pipeline left behind.

	U8 pushConstantData[128];
	U8 pushConstantSize;
	U8 padding1[7];

	//Bindful: the push descriptors a work op will hand the backend, written by setPushDescriptors and reset
	// per scope like every other bind state.
	//The count is checked against the pipeline layout's push descriptor layout at the work op, for the same
	// reason a partial push constant write is refused: the rest would be whatever the last pipeline bound.

	Descriptor pushDescriptors[OXC3_MAX_PUSH_DESCRIPTORS];
	U8 pushDescriptorCount;
	U8 padding2[7];

	//The (pipeline, table, heap) triple the last successful work op validation ran against.
	//Bind state validation only depends on those identities, so as long as they match, re-validating is
	// skipped: 5000 draws with nothing rebound between them pay the price once.

	PipelineRef *validatedPipeline;
	DescriptorTableRef *validatedTable;
	DescriptorHeapRef *validatedHeap;

	ImageAndRange boundImages[8];

	U16 tempStateFlags;                                //ECommandStateFlags
	U8 debugRegionStack;
	U8 boundImageCount;
	U32 lastCommandId;

	I32x2 currentSize;

	U64 lastOffset;

	U32 lastScopeId;
	EDepthStencilFormat boundDepthFormat;

	EMSAASamples boundSampleCount;
	U32 padding;

	//Timing: set by CommandListRef_setScopeTimingExt before recording. When set, every scope that does not opt out
	// gets a begin and end GPU timestamp keyed by its scopeId. timingRegionStack balances manual start and end
	// regions the way debugRegionStack balances debug ones, and timingSlotCount counts the query slots this list
	// consumes at submit, which the device sums across the submit to size the timestamp pool.

	Bool timeScopes;
	Bool debugScopes;
	U8 timingRegionStack;
	U8 padding3;
	U32 timingSlotCount;
	U32 lastScopeSlotBase;                             //timingSlotCount at startScope, restored if the scope is hidden
	ECommandScopeFlags lastScopeFlags;                 //Flags of the open scope, carried startScope -> endScope
	Bool lastScopeNamed;                               //Whether the open scope was given a debug name

	//Whether the open scope carries a predicate. Requesting one without the capability is refused at
	// record time, so requested and predicated are the same fact.

	Bool lastScopePredicated;
	U8 padding4[6];

	ListTransitionInternal pendingTransitions;

	ListDeviceResourceVersion activeSwapchains;        //Locks swapchain when it's first inserted

	//Replay (ECommandListFlags_Replayable), both set by every CommandListRef_end.
	//recordId names the current recording, from a process wide counter, so a translation kept for an earlier recording,
	// or for a freed list at the same address, never matches it.
	//replayBlocker names what keeps a Replayable recording from being kept (an op or a resource kind), NULL when it can be
	// kept and for a list without the flag.

	U64 recordId;
	const C8 *replayBlocker;
	U8 padding5[40];

} CommandList;

static_assert(sizeof(CommandList) % 64 == 0, "CommandList must be a 64 byte multiple, its backend ext follows it");

typedef RefPtr CommandListRef;

#define CommandList_ext(ptr, T) (!ptr ? NULL : (T##CommandList*)(ptr + 1))        //impl
#define CommandListRef_ptr(ptr) RefPtr_data(ptr, CommandList)

//flags (ECommandListFlags) stay fixed for the list's lifetime; unknown bits are refused.

Bool GraphicsDeviceRef_createCommandList(
	GraphicsDeviceRef *device,
	U64 commandListLen,
	U64 estimatedCommandCount,
	U64 estimatedResources,
	ECommandListFlags flags,
	CommandListRef **commandList,
	Error *e_rr
);

//What a kept translation of the recording depends on beyond the recording itself (backends, at submit).
//The image key is the current image of each swapchain the recording names through any op, 8 bits each in the order of
// its resources, so each image gets a translation of its own (more than 8 swapchains is a replayBlocker).
//The stamp grows when one of those swapchains is resized or one of the descriptor tables the recording names is written
// (DescriptorTable::writeId), either of which a translation made before can't follow.

U64 CommandList_replayImageKey(const CommandList *commandList);
U64 CommandList_replayStamp(const CommandList *commandList);

#ifdef __cplusplus
	}
#endif

//Does this recording update the given TLAS? Used at submit to decide whether a compaction's follow up is
//actually part of the work being submitted.

Bool CommandList_updatesTLAS(const CommandList *commandList, TLASRef *tlas);
