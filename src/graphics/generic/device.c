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

//graphics/generic/device.c

#include "types/container/list_impl.h"
#include "types/base/platform_types.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "types/container/memory_stream.h"
#include "graphics/generic/instance.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/device_texture.h"
#include "graphics/generic/swapchain.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/descriptor_heap.h"
#include "graphics/generic/descriptor_table.h"
#include "graphics/generic/descriptor_layout.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/blas.h"
#include "graphics/generic/tlas.h"
#include "graphics/generic/pipeline.h"
#include "types/container/buffer.h"
#include "platforms/logx.h"
#include "platforms/file.h"
#include "platforms/platform.h"
#include "types/container/ref_ptr.h"
#include "types/base/string_read.h"
#include "formats/oiSH/sh_file.h"
#include "types/base/string_read_helper.h"
#include "types/base/time.h"
#include "types/base/mathi.h"
#include "types/base/mathf.h"
#include "types/base/constants.h"

#include <stddef.h>

TListNamedImpl(ListSpinLockPtr);
TListNamedImpl(ListCommandListRef);
TListNamedImpl(ListSwapchainRef);
TListImpl(DevicePendingPull);
TListImpl(GraphicsTiming);
TListImpl(TimingEntry);

//Internal dependency normalization from device_info.c, also used after instance capability masking.

void GraphicsDeviceInfo_fixCapabilities(GraphicsDeviceInfo *info, EGraphicsApi api);

//Frees a timings list filled by GraphicsDeviceRef_getTimings: its owned name copies, then the array itself.

void ListGraphicsTiming_freeUnderlying(ListGraphicsTiming *timings, const Allocator *alloc) {

	if(!timings)
		return;

	for(U64 i = 0; i < timings->length; ++i)
		CharString_free(&timings->ptrNonConst[i].name, alloc);

	ListGraphicsTiming_free(timings, alloc);
}

//Copies the most recently read frame's timings into a caller-owned list, names and all,
// so the result outlives the next read that overwrites the device's own copy; submitId gets the frame's submit.
//The caller frees it with ListGraphicsTiming_freeUnderlying; a list a previous call filled may be passed back,
// its old contents are released first.

Bool GraphicsDeviceRef_getTimings(GraphicsDeviceRef *deviceRef, ListGraphicsTiming *timings, U64 *submitId, Error *e_rr) {

	Bool s_uccess = true;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_getTimings()::deviceRef is required"));

	if(!timings)
		retError(clean, Error_nullPointer(1, "GraphicsDeviceRef_getTimings()::timings is required"));

	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);
	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	ListGraphicsTiming_freeUnderlying(timings, alloc);

	for(U64 i = 0; i < device->timings.length; ++i) {

		GraphicsTiming t = device->timings.ptr[i];
		t.name = CharString_createNull();

		if(CharString_length(device->timings.ptr[i].name))
			gotoIfError3(clean, CharString_createCopy(device->timings.ptr[i].name, alloc, &t.name, e_rr));

		if(!ListGraphicsTiming_pushBack(timings, t, alloc, e_rr)) {
			CharString_free(&t.name, alloc);
			s_uccess = false;
			goto clean;
		}
	}

	if(submitId)
		*submitId = device->timingsSubmitId;

clean:
	return s_uccess;
}

//Walks the frame's submitted lists in op order, assigning a query slot to each timing point
// and building the entry that will pair with its raw ticks later.
//The backend op walk assigns the SAME slots in the same order via its own cursor, so the two never diverge.
//Slots are counted, never per-op reserved, so an opted-out or hidden scope costs nothing.
//Returns the slot count (0 when timing is off, over the pool, or an allocation failed).

U32 GraphicsDevice_buildTimings(GraphicsDevice *device, U8 fifId, const ListCommandListRef *lists, const Allocator *alloc) {

	device->timingCursor = 0;
	device->timingSubmitIds[fifId] = device->submitId;                //The submit being recorded, see submitCommands
	ListTimingEntry_clear(&device->timingEntries[fifId], NULL);
	ListCharString_freeUnderlying(&device->timingNames[fifId], alloc);
	ListU64_clear(&device->timingStack, NULL);

	U64 total = 0;

	for(U64 i = 0; i < (lists ? lists->length : 0); ++i)
		total += CommandListRef_ptr(lists->ptr[i])->timingSlotCount;

	if(!total)
		return 0;

	if(total > GRAPHICS_TIMESTAMP_QUERIES_MAX) {
		Log_warnLnx(
			"Timestamps: %"PRIu64" query slots this frame exceed the %u ceiling, timing skipped for the frame",
			total, (U32) GRAPHICS_TIMESTAMP_QUERIES_MAX
		);

		return 0;
	}

	Bool ok = true;

	for(U64 i = 0; ok && i < lists->length; ++i) {

		CommandList *cl = CommandListRef_ptr(lists->ptr[i]);
		const U8 *ptr = cl->data.ptr;
		U32 scopeCounter = 0;
		Bool curScopeTimed = false;

		for(U64 j = 0; ok && j < cl->commandOps.length; ++j) {

			const CommandOpInfo info = cl->commandOps.ptr[j];
			const U8 *data = ptr;
			ptr += info.opSize;

			switch(info.op) {

				case ECommandOp_StartScope: {

					const CommandScope scope = cl->activeScopes.list.ptr[scopeCounter++];
					curScopeTimed = (scope.flags & ECommandScopeInternalFlags_Timed) != 0;

					if(curScopeTimed) {

						//A named scope carries its name in the StartScope payload; a timed named scope reports it, keyed by
						// its id all the same.

						U32 nameIndex = U32_MAX;

						if (
							info.opSize > sizeof(CommandScopePredicate) &&
							((const C8*) data)[sizeof(CommandScopePredicate)]
						) {
							CharString copy = CharString_createNull();

							if(CharString_createCopy(
								CharString_createRefCStrConst((const C8*) data + sizeof(CommandScopePredicate)),
								alloc, &copy, NULL
							)) {
								nameIndex = (U32) device->timingNames[fifId].length;
								if(!ListCharString_pushBack(&device->timingNames[fifId], copy, alloc, NULL)) {
									CharString_free(&copy, alloc);
									ok = false;
								}
							}
						}

						const TimingEntry e = (TimingEntry) {
							.id = scope.scopeId, .nameIndex = nameIndex,
							.beginSlot = device->timingCursor++, .endSlot = U32_MAX
						};

						ok &= ListU64_pushBack(&device->timingStack, device->timingEntries[fifId].length, alloc, NULL);
						ok &= ListTimingEntry_pushBack(&device->timingEntries[fifId], e, alloc, NULL);
					}

					break;
				}

				case ECommandOp_EndScope:

					if(curScopeTimed && device->timingStack.length) {
						const U32 idx = (U32) device->timingStack.ptr[device->timingStack.length - 1];
						ListU64_popBack(&device->timingStack, NULL, NULL);
						device->timingEntries[fifId].ptrNonConst[idx].endSlot = device->timingCursor++;
					}

					break;

				//A manual region records its id and name; an insert is the same minus the end.
				//The name was copied into the command buffer at record time and is copied again here into the frame's
				// owned storage, so the caller's original string never has to outlive either.

				case ECommandOp_StartTimingRegion:
				case ECommandOp_InsertTiming: {

					const U32 id = ((const TimingRegionCmd*) data)->id;
					const C8 *namePtr = (const C8*) (data + sizeof(TimingRegionCmd));
					U32 nameIndex = U32_MAX;

					if(namePtr[0]) {
						CharString copy = CharString_createNull();

						if(CharString_createCopy(CharString_createRefCStrConst(namePtr), alloc, &copy, NULL)) {
							nameIndex = (U32) device->timingNames[fifId].length;
							if(!ListCharString_pushBack(&device->timingNames[fifId], copy, alloc, NULL)) {
								CharString_free(&copy, alloc);
								ok = false;
							}
						}
					}

					const TimingEntry e = (TimingEntry) {
						.id = id, .nameIndex = nameIndex,
						.beginSlot = device->timingCursor++, .endSlot = U32_MAX
					};

					if(info.op == ECommandOp_StartTimingRegion)
						ok &= ListU64_pushBack(&device->timingStack, device->timingEntries[fifId].length, alloc, NULL);

					ok &= ListTimingEntry_pushBack(&device->timingEntries[fifId], e, alloc, NULL);
					break;
				}

				case ECommandOp_EndTimingRegion:

					if(device->timingStack.length) {
						const U32 idx = (U32) device->timingStack.ptr[device->timingStack.length - 1];
						ListU64_popBack(&device->timingStack, NULL, NULL);
						device->timingEntries[fifId].ptrNonConst[idx].endSlot = device->timingCursor++;
					}

					break;

				default:
					break;
			}
		}
	}

	//An allocation failed mid-build, so the entries are incomplete and the slot total no longer matches what the
	// backend would write. Drop the whole frame's timing rather than report or size against a partial set.

	if(!ok) {
		ListTimingEntry_clear(&device->timingEntries[fifId], NULL);
		ListCharString_freeUnderlying(&device->timingNames[fifId], alloc);
		device->timingCursor = 0;
	}

	return device->timingCursor;
}

//Pairs the resolved raw ticks with the entries built above into device->timings.
//A span reports the delta, a point its absolute tick time; both times are nanoseconds.
//device->timings takes owned copies of the names, freed when it is next refilled or the device is torn down.

Bool GraphicsDevice_resolveTimings(
	GraphicsDevice *device, U8 fifId, const U64 *ticks, U32 tickCount, F32 nsPerTick, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	//device->timings owns its name copies (the timingNames they are copied from go when buildTimings reuses the slot),
	// so the previous frame's are freed before refilling; from here on the timings are this frame's.

	for(U64 i = 0; i < device->timings.length; ++i)
		CharString_free(&device->timings.ptrNonConst[i].name, alloc);

	device->timingsSubmitId = device->timingSubmitIds[fifId];
	gotoIfError3(clean, ListGraphicsTiming_clear(&device->timings, e_rr));

	const ListTimingEntry entries = device->timingEntries[fifId];
	const ListCharString names = device->timingNames[fifId];

	for(U64 i = 0; i < entries.length; ++i) {

		const TimingEntry e = entries.ptr[i];

		if(e.beginSlot >= tickCount)
			continue;

		U64 gpuNs;

		if(e.endSlot == U32_MAX)
			gpuNs = (U64) ((F64) ticks[e.beginSlot] * nsPerTick);

		else {

			if(e.endSlot >= tickCount || ticks[e.endSlot] < ticks[e.beginSlot])
				continue;                //Out of range, or a counter that wrapped within its valid bits: drop the one span

			gpuNs = (U64) ((F64) (ticks[e.endSlot] - ticks[e.beginSlot]) * nsPerTick);
		}

		CharString nameCopy = CharString_createNull();

		if(e.nameIndex != U32_MAX && e.nameIndex < names.length && CharString_length(names.ptr[e.nameIndex]))
			gotoIfError3(clean, CharString_createCopy(names.ptr[e.nameIndex], alloc, &nameCopy, e_rr));

		const GraphicsTiming t = (GraphicsTiming) {
			.id = e.id,
			.gpuNs = gpuNs,
			.name = nameCopy
		};

		if(!ListGraphicsTiming_pushBack(&device->timings, t, alloc, e_rr)) {
			CharString_free(&nameCopy, alloc);
			s_uccess = false;
			goto clean;
		}
	}

clean:
	return s_uccess;
}

static void GraphicsDevice_completePulls(GraphicsDevice *device, U64 fifId);

void GraphicsDevice_free(void *deviceGeneric, const Allocator *alloc) {

	GraphicsDevice *device = (GraphicsDevice*) deviceGeneric;

	(void) alloc;

	if(!device)
		return;

	//Nothing below may run while the GPU works: the decs can destroy what a recorded command buffer names, and
	//destroying a device wants every queue idle whatever the reference counts say. Counting keeps objects alive,
	//it cannot stop the GPU. The PUBLIC wait is the one to call: it also drains the frames in flight, which has
	//to happen here rather than below, since below is past the backend device those references destroy against.
	//RefPtr_data puts the data after the header, so the ref precedes it.
	//
	//A device that never finished being created has nothing to wait for and no backend to ask.

	GraphicsDeviceRef *deviceRef = ((RefPtr*) deviceGeneric) - 1;

	if(device->framesInFlight) {

		Error err = Error_none();

		if(!GraphicsDeviceRef_wait(deviceRef, &err))
			Log_errorLnx("GraphicsDevice_free() couldn't wait for the device, freeing regardless");
	}

	for(U64 i = 0; i < 4; ++i)
		RefPtr_dec(&device->copyShaders[i]);

	RefPtr_dec(&device->copyPipelineLayout);        //Even though it's 'ref counted' it's internal so destruction order matters
	RefPtr_dec(&device->copyDescLayout);
	RefPtr_dec(&device->copyDescPushDesc);
	RefPtr_dec(&device->defaultDescriptorTable);
	RefPtr_dec(&device->defaultPipelineLayout);
	RefPtr_dec(&device->defaultDescLayout);
	RefPtr_dec(&device->defaultCBufferLayout);
	RefPtr_dec(&device->defaultDescriptorHeaps);

	for(U64 i = 0; i < device->framesInFlight; ++i)
		RefPtr_dec(&device->frameData[i]);

	RefPtr_dec(&device->staging);
	RefPtr_dec(&device->stagingReadback);

	//Unfinished pulls can't complete anymore, so only their refs and buffers are released
	// (their callbacks never fire)

	for(U64 i = 0; i < device->pendingPulls.length; ++i) {
		RefPtr_dec(&device->pendingPulls.ptrNonConst[i].resource);
		RefPtr_dec(&device->pendingPulls.ptrNonConst[i].stream);
		Buffer_free(&device->pendingPulls.ptrNonConst[i].textureData, alloc);
	}

	ListDevicePendingPull_free(&device->pendingPulls, alloc);

	for(U64 j = 0; j < MAX_FRAMES_IN_FLIGHT; ++j) {

		for(U64 i = 0; i < device->pullsInFlight[j].length; ++i) {
			RefPtr_dec(&device->pullsInFlight[j].ptrNonConst[i].resource);
			RefPtr_dec(&device->pullsInFlight[j].ptrNonConst[i].stagingReadback);
			RefPtr_dec(&device->pullsInFlight[j].ptrNonConst[i].stream);
			Buffer_free(&device->pullsInFlight[j].ptrNonConst[i].textureData, alloc);
		}

		ListDevicePendingPull_free(&device->pullsInFlight[j], alloc);
		AllocationBuffer_free(&device->stagingReadbackAllocations[j], alloc);

		//timingNames owns its name copies, so freeUnderlying releases the strings too.

		ListCharString_freeUnderlying(&device->timingNames[j], alloc);
		ListTimingEntry_free(&device->timingEntries[j], alloc);
	}

	ListGraphicsTiming_freeUnderlying(&device->timings, alloc);
	ListU64_free(&device->timingStack, alloc);
	ListU32_free(&device->compactionFreeQueries, alloc);
	ListRefPtr_free(&device->liveTlases, alloc);

	SpinLock_lock(&device->lock, U64_MAX);
	SpinLock_lock(&device->allocator.lock, U64_MAX);
	ListWeakRefPtr_free(&device->pendingResources, alloc);

	for(U64 i = 0; i < sizeof(device->stagingAllocations) / sizeof(device->stagingAllocations[0]); ++i)
		AllocationBuffer_free(&device->stagingAllocations[i], alloc);

	GraphicsDevice_freeExt(GraphicsInstanceRef_ptr(device->instance), (void*) GraphicsInstance_ext(device, ));

	U64 leakedBlocks = 0;

	for (U64 i = 0; i < device->allocator.blocks.length; ++i) {
		const DeviceMemoryBlock block = device->allocator.blocks.ptr[i];
		leakedBlocks += (Bool) Buffer_length(block.allocations.buffer);
	}

	if(leakedBlocks)
		Log_warnLnx("Leaked graphics device memory (showing up to 16/"PRIu64" entries):", leakedBlocks);

	for (U64 i = 0; i < leakedBlocks && i < 16; ++i) {

		const DeviceMemoryBlock block = device->allocator.blocks.ptr[i];
		const U64 leaked = Buffer_length(block.allocations.buffer);

		if(!leaked)
			continue;

		Log_warnLnx("%"PRIu64": %"PRIu64" bytes", i, leaked);

		if(device->flags & EGraphicsDeviceFlags_IsDebug)
			Log_printCapturedStackTraceCustom(
				alloc, (const void**) block.stackTrace, sizeof(block.stackTrace) / sizeof(void*),
				ELogLevel_Warn, ELogOptions_NewLine
			);
	}

	ListDeviceMemoryBlock_free(&device->allocator.blocks, alloc);
	ListSpinLockPtr_free(&device->currentLocks, alloc);

	//Empty by now, since the wait at the top drained them. A dec HERE would be past the backend device these
	//references destroy against, so the warning is the right shape and is now unreachable rather than advisory.

	for(U64 i = 0; i < device->framesInFlight; ++i) {

		if(device->resourcesInFlight[i].list.length)
			Log_warnLnx(
				"GraphicsDevice_free detected resourcesInFlight still left on free. "
			"This shouldn't be possible, as all resources should already be released!"
			);

		HashSetRefPtr_free(&device->resourcesInFlight[i], alloc);
	}

	GraphicsDevice_freeResourceRegistry(device, alloc);
	ListU64_free(&device->pipelineSizes, alloc);
	GraphicsDevice_freePlatform(device);
	RefPtr_dec(&device->instance);
}

Bool GraphicsDeviceRef_createPrebuiltShaders(GraphicsDeviceRef *deviceRef, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	Buffer tempBuffer = Buffer_createNull();        //File_read with a NULL type allocates it from the platform's allocator
	MemoryStreamRef *tempStream = NULL;
	SHFile tmpBinary = (SHFile) { 0 };
	DescriptorLayoutInfo pushDescriptors = (DescriptorLayoutInfo) { 0 };
	DescriptorLayoutInfo info = (DescriptorLayoutInfo) { 0 };

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	//Load prebuilt shaders

	const CharString virtualSection = CharString_createRefCStrConst("//OxC3_graphics");

	//The section outlives this device, so it takes the platform's stream type.

	gotoIfError3(clean, File_loadVirtual(&virtualSection, NULL, NULL, NULL, alloc, e_rr));

	//image_copy shaders, only the 2nd can rotate images

	const CharString path = CharString_createRefCStrConst("//OxC3_graphics/shaders/image_copy.oiSH");
	gotoIfError3(clean, File_read(&path, U64_MAX, 0, 0, NULL, &tempBuffer, e_rr));

	gotoIfError3(clean, MemoryStream_createFromBufferRegion(
		Buffer_createRefFromBuffer(tempBuffer, true), 0, Buffer_length(tempBuffer),
		EMemoryStreamFlags_None, &Platform_instance->types.memoryStream, &tempStream, e_rr
	));

	U64 streamOffset = 0;
	gotoIfError3(clean, SHFile_read((StreamRef*)tempStream, &streamOffset, false, alloc, &tmpBinary, e_rr));

	//ROTATE is a uniform (not a define), so select the permutation by its stringified value ("false" / "true").
	//TEXEL is a DEFINE, because it types the shader's two textures and a uniform is a spec constant that
	// cannot.
	//A view's format is always the image's own and Vulkan requires the view's numeric type to match
	// what the shader declares, so the copy exists once per numeric class as well as once per rotation:
	// index = rotate | (isFloat << 1).

	CharString uniformsFalse[2] = {
		CharString_createRefCStrConst("ROTATE"), CharString_createRefCStrConst("false")
	};

	CharString uniformsTrue[2] = {
		CharString_createRefCStrConst("ROTATE"), CharString_createRefCStrConst("true")
	};

	CharString definesUint[2] = {
		CharString_createRefCStrConst("TEXEL"), CharString_createRefCStrConst("U32x4")
	};

	CharString definesFloat[2] = {
		CharString_createRefCStrConst("TEXEL"), CharString_createRefCStrConst("F32x4")
	};

	for(U64 i = 0; i < 4; ++i) {

		ListCharString uniformsList = (ListCharString) { 0 };
		gotoIfError3(clean, ListCharString_createRefConst(
			(i & 1) ? uniformsTrue : uniformsFalse, 2, &uniformsList, e_rr
		));

		ListCharString definesList = (ListCharString) { 0 };
		gotoIfError3(clean, ListCharString_createRefConst(
			(i & 2) ? definesFloat : definesUint, 2, &definesList, e_rr
		));

		CharString entry = CharString_createRefCStrConst("mainSingle");

		U32 mainSingle = GraphicsDeviceRef_getFirstShaderEntry(
			deviceRef,
			&tmpBinary,
			&entry,
			&definesList,          //defines: select the texel type
			&uniformsList,         //uniforms: select the ROTATE permutation
			ESHExtension_None,
			ESHExtension_None
		);

		if(mainSingle == U32_MAX)
			retError(clean, Error_invalidState(0, "GraphicsDeviceRef_createPrebuiltShaders() couldn't find entrypoint"));

		//Our copy shader uses push descriptors and push constants,
		//But just in case, it could also handle making a descriptor layout.

		if(!device->copyPipelineLayout) {

			DescriptorBinding pushConstants = (DescriptorBinding) { 0 };

			gotoIfError3(clean, GraphicsDeviceRef_detectLayoutFromEntry(
				deviceRef,
				&tmpBinary,
				mainSingle,
				EDescriptorLayoutFlags_InternalWeakDeviceRef,
				EDetectDescriptorLayoutFlags_AssumePushDescriptors | EDetectDescriptorLayoutFlags_AssumePushConstants,
				NULL,
				NULL,
				&pushConstants,
				&info,
				&pushDescriptors,
				e_rr
			));

			if(info.bindings.length) {
				const CharString copyDescLayoutName = CharString_createRefCStrConst("Copy image desc layout");
				gotoIfError3(clean, GraphicsDeviceRef_createDescriptorLayout(
					deviceRef, &info, &copyDescLayoutName, &device->copyDescLayout, e_rr
				));
			}

			if(pushDescriptors.bindings.length) {
				const CharString copyDescPushName = CharString_createRefCStrConst("Copy image push desc layout");
				gotoIfError3(clean, GraphicsDeviceRef_createDescriptorLayout(
					deviceRef, &pushDescriptors, &copyDescPushName, &device->copyDescPushDesc, e_rr
				));
			}

			PipelineLayoutInfo pipelineInfo = (PipelineLayoutInfo) {
				.flags = EPipelineLayoutFlags_InternalWeakDeviceRef,
				.bindings = device->copyDescLayout,
				.pushDescriptors = device->copyDescPushDesc,
				.pushConstants = pushConstants
			};

			const CharString copyPipelineLayout = CharString_createRefCStrConst("Copy image pipeline layout");

			gotoIfError3(clean, GraphicsDeviceRef_createPipelineLayout(
				deviceRef,
				&pipelineInfo,
				&copyPipelineLayout,
				&device->copyPipelineLayout,
				e_rr
			));
		}

		CharString copyImageName = CharString_createRefCStrConst("Copy image shader");

		gotoIfError3(clean, GraphicsDeviceRef_createPipelineCompute(
			deviceRef,
			&tmpBinary,
			&copyImageName,
			mainSingle,
			&entry,        //Packaged shaders keep their original SPIRV entrypoint name ("mainSingle", not "main")
			EPipelineFlags_InternalWeakDeviceRef,
			device->copyPipelineLayout,
			&device->copyShaders[i],
			e_rr
		));
	}

clean:
	DescriptorLayoutInfo_free(&info, alloc);
	DescriptorLayoutInfo_free(&pushDescriptors, alloc);
	SHFile_free(&tmpBinary, alloc);
	RefPtr_dec(&tempStream);
	Buffer_free(&tempBuffer, Platform_instance->alloc);
	return s_uccess;
}

typedef enum EDescriptorTypeCount {

	EDescriptorTypeCount_Texture2D          = 131072,
	EDescriptorTypeCount_TextureCube        = 32768,
	EDescriptorTypeCount_Texture3D          = 32768,

	EDescriptorTypeCount_Buffer             = 131072,
	EDescriptorTypeCount_RWBuffer           = 131072,

	EDescriptorTypeCount_RWTexture3D        = 32768,
	EDescriptorTypeCount_RWTexture3Di       = 8192,
	EDescriptorTypeCount_RWTexture3Du       = 8192,
	EDescriptorTypeCount_RWTexture2D        = 131072,
	EDescriptorTypeCount_RWTexture2Di       = 16384,
	EDescriptorTypeCount_RWTexture2Du       = 16384,

	EDescriptorTypeCount_Sampler            = 996,
	EDescriptorTypeCount_TLASExt            = 16,

	//DirectX bindings

	EDescriptorTypeOffset_Texture2D         = 0,
	EDescriptorTypeOffset_TextureCube       = EDescriptorTypeOffset_Texture2D + EDescriptorTypeCount_Texture2D,
	EDescriptorTypeOffset_Texture3D         = EDescriptorTypeOffset_TextureCube + EDescriptorTypeCount_TextureCube,
	EDescriptorTypeOffset_Buffer            = EDescriptorTypeOffset_Texture3D + EDescriptorTypeCount_Texture3D,
	EDescriptorTypeOffset_TLASExt           = EDescriptorTypeOffset_Buffer + EDescriptorTypeCount_Buffer,

	EDescriptorTypeOffset_RWBuffer          = 0,
	EDescriptorTypeOffset_RWTexture3D       = EDescriptorTypeOffset_RWBuffer + EDescriptorTypeCount_RWBuffer,
	EDescriptorTypeOffset_RWTexture3Di      = EDescriptorTypeOffset_RWTexture3D + EDescriptorTypeCount_RWTexture3D,
	EDescriptorTypeOffset_RWTexture3Du      = EDescriptorTypeOffset_RWTexture3Di + EDescriptorTypeCount_RWTexture3Di,
	EDescriptorTypeOffset_RWTexture2D       = EDescriptorTypeOffset_RWTexture3Du + EDescriptorTypeCount_RWTexture3Du,
	EDescriptorTypeOffset_RWTexture2Di      = EDescriptorTypeOffset_RWTexture2D + EDescriptorTypeCount_RWTexture2D,
	EDescriptorTypeOffset_RWTexture2Du      = EDescriptorTypeOffset_RWTexture2Di + EDescriptorTypeCount_RWTexture2Di,

	EDescriptorTypeOffset_Sampler           = 0,

	EDescriptorTypeCount_Buffers            =
		EDescriptorTypeCount_Buffer + EDescriptorTypeCount_RWBuffer,

	EDescriptorTypeCount_TexturesRead       =
		EDescriptorTypeCount_Texture2D + EDescriptorTypeCount_Texture3D + EDescriptorTypeCount_TextureCube,

	EDescriptorTypeCount_TexturesRW         =
		EDescriptorTypeCount_RWTexture2D + EDescriptorTypeCount_RWTexture2Du + EDescriptorTypeCount_RWTexture2Di +
		EDescriptorTypeCount_RWTexture3D + EDescriptorTypeCount_RWTexture3Du + EDescriptorTypeCount_RWTexture3Di

} EDescriptorTypeCount;

//Lives here rather than in descriptor_layout.c because the counts and offsets it hands out are the device's,
// EDescriptorTypeCount above is what defines them and GraphicsDeviceRef_create below is the only internal user.

//Sizes a descriptor heap so it can hold exactly the layout that is going to be allocated out of it.
//Deriving this rather than hardcoding it is what lets a caller supply a layout at all: the counts used to come
// from EDescriptorTypeCount, so any layout asking for more of a type than OxC3's own would fail at table
// creation, and any layout asking for less would quietly over-allocate the heap.
//Read and write buffers share one pool, which is why both fold into maxBuffersRW.

static DescriptorHeapInfo GraphicsDevice_heapForLayout(const DescriptorLayoutInfo *layout, EDescriptorHeapFlags flags) {

	DescriptorHeapInfo heapInfo = (DescriptorHeapInfo) { .flags = flags, .maxDescriptorTables = 1 };

	for (U64 i = 0; i < layout->bindings.length; ++i) {

		const DescriptorBinding b = layout->bindings.ptr[i];
		const EGfxRegisterType type = (EGfxRegisterType)(b.registerType & EGfxRegisterType_TypeMask);
		const Bool isWrite = (b.registerType & EGfxRegisterType_IsWrite) != 0;

		switch (type) {

			case EGfxRegisterType_Sampler:
			case EGfxRegisterType_SamplerComparisonState:
				heapInfo.maxSamplers = (U16) U64_min(U16_MAX, (U64) heapInfo.maxSamplers + b.count);
				break;

			case EGfxRegisterType_AccelerationStructure:
				heapInfo.maxAccelerationStructures =
					(U16) U64_min(U16_MAX, (U64) heapInfo.maxAccelerationStructures + b.count);
				break;

			case EGfxRegisterType_SubpassInput:
				heapInfo.maxInputAttachments = (U16) U64_min(U16_MAX, (U64) heapInfo.maxInputAttachments + b.count);
				break;

			case EGfxRegisterType_ConstantBuffer:
				heapInfo.maxConstantBuffers += b.count;
				break;

			default:

				if (type >= EGfxRegisterType_TextureStart && type <= EGfxRegisterType_TextureEnd) {

					if (b.registerType & EGfxRegisterType_IsCombinedSampler)
						heapInfo.maxCombinedSamplers =
							(U16) U64_min(U16_MAX, (U64) heapInfo.maxCombinedSamplers + b.count);

					if (isWrite)
						heapInfo.maxTexturesRW += b.count;

					else heapInfo.maxTextures += b.count;
				}

				//Every remaining buffer kind, readable or writable, comes out of the same pool

				else if (type >= EGfxRegisterType_BufferStart && type < EGfxRegisterType_AccelerationStructure)
					heapInfo.maxBuffersRW += b.count;

				break;
		}
	}

	return heapInfo;
}

Bool GraphicsDevice_defaultBindlessLayout(
	const GraphicsDeviceInfo *info,
	EGfxBinaryType binaryType,
	EGraphicsDeviceFlags flags,
	DescriptorLayoutInfo *result,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	ListDescriptorBinding bindingsRef = (ListDescriptorBinding) { 0 };
	ListCharString bindingNamesRef = (ListCharString) { 0 };

	DescriptorLayoutInfo layoutInfo = (DescriptorLayoutInfo) {
		.flags = EDescriptorLayoutFlags_AllowBindlessOnArrays
	};

	if(!info || !result)
		retError(clean, Error_nullPointer(
			!info ? 0 : 2, "GraphicsDevice_defaultBindlessLayout()::info and result are required"
		));

	//Samplers too, since this overwrites the whole info: the sampler forms share storage, so the one term covers
	// either of them, and a list left behind here is both leaked and mislabeled by the flags that come with it.

	if(result->bindings.ptr || result->bindingNames.ptr || result->immutableSamplers.ptr)
		retError(clean, Error_invalidParameter(
			2, 0, "GraphicsDevice_defaultBindlessLayout()::result wasn't empty, probably indicates memleak"
		));

	//Only the two binary types that exist today have binding numbers here, and EGfxBinaryType already reserves
	// AIR and WGSL, so anything else is refused rather than quietly handed DXIL's registers.
	//That is the whole reason this takes the enum instead of a bool: a third backend would have silently
	// inherited whichever branch the bool fell through to.

	if(binaryType != EGfxBinaryType_SPIRV && binaryType != EGfxBinaryType_DXIL)
		retError(clean, Error_unsupportedOperation(
			0, "GraphicsDevice_defaultBindlessLayout() has no default layout for this binary type"
		));

	const Bool isSpirv = binaryType == EGfxBinaryType_SPIRV;

	//These names are string literals, so the refs to them stay valid for as long as the process does.

	CharString bindingNames[13] = {
		CharString_createRefCStrConst("_samplers"),
		CharString_createRefCStrConst("_textures2D"),
		CharString_createRefCStrConst("_textureCubes"),
		CharString_createRefCStrConst("_textures3D"),
		CharString_createRefCStrConst("_buffer"),
		CharString_createRefCStrConst("_rwBuffer"),
		CharString_createRefCStrConst("_rwTextures3D"),
		CharString_createRefCStrConst("_rwTextures3Di"),
		CharString_createRefCStrConst("_rwTextures3Du"),
		CharString_createRefCStrConst("_rwTextures2D"),
		CharString_createRefCStrConst("_rwTextures2Di"),
		CharString_createRefCStrConst("_rwTextures2Du")
	};

	DescriptorBinding bindings[13] = {
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Sampler,
			.count = EDescriptorTypeCount_Sampler,
			.binding = (GfxBinding) {
				.space = isSpirv ? 0 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 0 : EDescriptorTypeOffset_Sampler
			},
			.visibility = U32_MAX
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture2D,
			.count = EDescriptorTypeCount_Texture2D,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 0 : EDescriptorTypeOffset_Texture2D
			},
			.visibility = U32_MAX
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_TextureCube,
			.count = EDescriptorTypeCount_TextureCube,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 1 : EDescriptorTypeOffset_TextureCube
			},
			.visibility = U32_MAX
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture3D,
			.count = EDescriptorTypeCount_Texture3D,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 2 : EDescriptorTypeOffset_Texture3D
			},
			.visibility = U32_MAX
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_ByteAddressBuffer,
			.count = EDescriptorTypeCount_Buffer,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 3 : EDescriptorTypeOffset_Buffer
			},
			.visibility = U32_MAX
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_ByteAddressBuffer | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWBuffer,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 4 : EDescriptorTypeOffset_RWBuffer
			},
			.visibility = U32_MAX
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture3D | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWTexture3D,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 5 : EDescriptorTypeOffset_RWTexture3D
			},
			.visibility = U32_MAX,
			.textureFormat = (GfxTextureFormat) { .primitive = EGfxTexturePrimitive_Float }
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture3D | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWTexture3Di,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 6 : EDescriptorTypeOffset_RWTexture3Di
			},
			.visibility = U32_MAX,
			.textureFormat = (GfxTextureFormat) { .primitive = EGfxTexturePrimitive_SInt }
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture3D | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWTexture3Du,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 7 : EDescriptorTypeOffset_RWTexture3Du
			},
			.visibility = U32_MAX,
			.textureFormat = (GfxTextureFormat) { .primitive = EGfxTexturePrimitive_UInt }
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWTexture2D,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 8 : EDescriptorTypeOffset_RWTexture2D
			},
			.visibility = U32_MAX,
			.textureFormat = (GfxTextureFormat) { .primitive = EGfxTexturePrimitive_UNorm }
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWTexture2Di,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 9 : EDescriptorTypeOffset_RWTexture2Di
			},
			.visibility = U32_MAX,
			.textureFormat = (GfxTextureFormat) { .primitive = EGfxTexturePrimitive_SInt }
		},
		(DescriptorBinding) {
			.registerType = EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite,
			.count = EDescriptorTypeCount_RWTexture2Du,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 10 : EDescriptorTypeOffset_RWTexture2Du
			},
			.visibility = U32_MAX,
			.textureFormat = (GfxTextureFormat) { .primitive = EGfxTexturePrimitive_UInt }
		}
	};

	U64 descBindings = 12;

	//_samplers is first in both arrays, so dropping it is a shift of everything after it.
	//Done before the raytracing append below, which writes at descBindings.
	//Without it the layout declares no sampler at all, which means no sampler heap (heapForLayout derives
	// maxSamplers from the bindings), no sampler root table on D3D12, and one fewer descriptor set on
	// Vulkan, where sets are capped at 4.

	if (!(flags & EGraphicsDeviceFlags_EnableDynamicSamplers)) {

		for (U64 i = 1; i < descBindings; ++i) {
			bindings[i - 1] = bindings[i];
			bindingNames[i - 1] = bindingNames[i];
		}

		--descBindings;
	}

	//The name is written at the same index as the row, since dropping _samplers above moves every later one
	// down: a name sitting at a fixed slot would belong to whichever row ended up there instead.
	//Which matters beyond the name itself, because the names ARE how a derived layout tells the runtime's
	// own registers from a caller's (GraphicsDeviceRef_isRuntimeRegister).

	if (info->capabilities.flags.features & EGraphicsFeatures_Raytracing) {

		bindingNames[descBindings] = CharString_createRefCStrConst("_tlasExt");

		bindings[descBindings++] = (DescriptorBinding) {
			.registerType = EGfxRegisterType_AccelerationStructure,
			.count = EDescriptorTypeCount_TLASExt,
			.binding = (GfxBinding) {
				.space = isSpirv ? 1 : OXC3_RESERVED_SPACE,
				.binding = isSpirv ? 11 : EDescriptorTypeOffset_TLASExt
			},
			.visibility = U32_MAX
		};
	}

	//Both stack arrays have to be copied out, since the result outlives this function.

	gotoIfError3(clean, ListDescriptorBinding_createRefConst(bindings, descBindings, &bindingsRef, e_rr));
	gotoIfError3(clean, ListCharString_createRefConst(bindingNames, descBindings, &bindingNamesRef, e_rr));

	gotoIfError3(clean, ListDescriptorBinding_createCopy(bindingsRef, alloc, &layoutInfo.bindings, e_rr));
	gotoIfError3(clean, ListCharString_createCopy(bindingNamesRef, alloc, &layoutInfo.bindingNames, e_rr));

	*result = layoutInfo;
	layoutInfo = (DescriptorLayoutInfo) { 0 };

clean:
	DescriptorLayoutInfo_free(&layoutInfo, alloc);
	return s_uccess;
}

Bool GraphicsDeviceRef_create(
	GraphicsInstanceRef *instanceRef,
	const GraphicsDeviceInfo *info,
	EGraphicsDeviceFlags flags,
	EGraphicsBufferingMode bufferMode,
	const DescriptorLayoutInfo *bindlessLayout,
	const DescriptorHeapInfo *reservedDescriptors,
	const Buffer *pipelineCache,
	GraphicsDeviceRef **deviceRef,
	Error *e_rr
) {

	Bool s_uccess = true;
	Bool allocated = false;

	const Allocator *alloc = NULL;
	DescriptorLayoutInfo descLayoutInfo = (DescriptorLayoutInfo) { 0 };

	if(!instanceRef || !info || !deviceRef)
		retError(clean, Error_nullPointer(
			!instanceRef ? 0 : (!info ? 1 : 2),
			"GraphicsDeviceRef_create()::instanceRef, info and deviceRef are required"
		));

	if(instanceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsInstance)
		retError(clean, Error_invalidParameter(
			0, 0, "GraphicsDeviceRef_create()::instanceRef was an invalid type"
		));

	if(*deviceRef)
		retError(clean, Error_invalidParameter(
			1, 0, "GraphicsDeviceRef_create()::*deviceRef wasn't NULL, probably indicates memleak"
		));

	GraphicsInstance *instance = GraphicsInstanceRef_ptr(instanceRef);

	gotoIfError3(clean, GraphicsDeviceInfo_checkUsable(info, instance->alloc, e_rr));

	//Create RefPtr

	alloc = instance->alloc;

	gotoIfError3(clean, RefPtr_create(&instance->types.device, deviceRef, e_rr));
	allocated = true;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(*deviceRef);

	gotoIfError3(clean, ListWeakRefPtr_reserve(&device->pendingResources, 128, alloc, e_rr));

	if (bufferMode < 2 || bufferMode > 3)
		bufferMode = _PLATFORM_TYPE == PLATFORM_ANDROID ? EGraphicsBufferingMode_Double : EGraphicsBufferingMode_Triple;

	device->info = *info;
	device->flags = flags;
	device->framesInFlight = (U8) bufferMode;

	Bool isDebugInstance = instance->flags & EGraphicsInstanceFlags_IsDebug;

	if((device->flags & EGraphicsDeviceFlags_IsDebug) && !isDebugInstance)
		retError(clean, Error_invalidState(
			0, "GraphicsDeviceRef_create() tried to create debug device but the instance had it disabled"
		));

	//A debug instance makes a debug device in every build, not only without NDEBUG: in a release build the instance
	// is only debug when the caller asked for it, and a device that ignored the request validated without ever
	// reporting, since D3D12 forwards its messages to the log through the DEVICE's info queue.

	if(!(device->flags & EGraphicsDeviceFlags_DisableDebug) && isDebugInstance)
		device->flags |= EGraphicsDeviceFlags_IsDebug;

	if(!(device->flags & EGraphicsDeviceFlags_IsDebug))
		device->info.capabilities.flags.features &=~ EGraphicsFeatures_RayValidation;

	GraphicsDeviceInfo_fixCapabilities(&device->info, instance->api);

	if(device->flags & EGraphicsDeviceFlags_AllowUnsafeExtensionExecution)
		Log_warnLnx(
			"GraphicsDeviceRef_create() EGraphicsDeviceFlags_AllowUnsafeExtensionExecution: binaries marked "
			"UnsafeExtensionExecution may use extensions OxC3 doesn't recognize, which the device isn't checked for. "
			"Be certain the device supports them (%s)",
			device->info.name
		);

	if(device->flags & EGraphicsDeviceFlags_AllowUnsafeExperimentExecution)
		Log_warnLnx(
			"GraphicsDeviceRef_create() EGraphicsDeviceFlags_AllowUnsafeExperimentExecution: binaries marked "
			"UnsafeExperimentExecution run unvalidated and without feature checks. The device cannot be asked which "
			"instructions it executes, so be certain of what runs on it (%s)",
			device->info.name
		);

	gotoIfError3(clean, RefPtr_inc(instanceRef));
	device->instance = instanceRef;

	//The platform part of the device, set up with the device.

	gotoIfError3(clean, GraphicsDevice_initPlatform(device, e_rr));

	//Create mem alloc, set info/instance/pending resources

	device->allocator = (DeviceMemoryAllocator) { .device = device };
	gotoIfError3(clean, ListDeviceMemoryBlock_reserve(&device->allocator.blocks, 16, alloc, e_rr));

	//These configure the allocator, so they have to be known before anything can allocate device memory.
	//GraphicsDevice_initExt already creates buffers of its own (d3d12's timestamp readbacks for one),
	// and a zero block size divides by zero in DeviceMemoryAllocator_allocateExt.
	//Everything below reads only info, which was copied in full above and is untouched by initExt.

	//Determine some flushing and block size sizes for the current GPU

	//Determine when we need to flush.
	//As a rule of thumb I decided for 20% occupied mem by just copies.
	//Or if there's distinct shared mem available too it can allocate 10% more in that memory too
	// (as long as it doesn't exceed 33%).
	//Flush threshold is kept under 4 GiB to avoid TDRs because even if the mem is available it might be slow.
	//TODO: Instead, we should base this on a quick PCIE benchmark,
	// which is tricky because there might be other things using PCIE right now.
	//Maybe we can read out this speed directly?
	//It's more future proof than this (PCIE8 for example could be so much faster)

	const Bool isDistinct = device->info.type == EGraphicsDeviceType_Dedicated;
	U64 cpuHeapSize = device->info.capabilities.sharedMemory;
	U64 gpuHeapSize = device->info.capabilities.dedicatedMemory;

	device->flushThreshold = U64_min(
		4 * GIBI,
		isDistinct ? U64_min(gpuHeapSize / 3, cpuHeapSize / 10 + gpuHeapSize / 5) :
		cpuHeapSize / 5
	);

	//20M vertices per frame limit (TODO: Base this on build time benchmark too)
	device->flushThresholdPrimitives = 20 * MIBI / 3;

	//Block sizes based on memory of each device (CPU or GPU):
	// 0 -  6GB ("4GB"):   64MB
	// 6 - 12GB ("8GB"):  128MB
	//12 GB+    ("16GB"): 256MB
	//Capped there, as VMA does: a bigger block only holds more that may never be used, and the first blocks of each
	// kind are smaller still (see the allocators).

	if (!isDistinct) {        //Assume 50/50 split to take a conservative block size approach
		cpuHeapSize >>= 1;
		gpuHeapSize >>= 1;
	}

	device->blockSizeCpu = (64 * MIBI) << (U64) F64_clamp(F64_round(F64_log2((F64) cpuHeapSize)) - 32, 0, 2);
	device->blockSizeGpu = (64 * MIBI) << (U64) F64_clamp(F64_round(F64_log2((F64) gpuHeapSize)) - 32, 0, 2);

	//Create in flight resource refs

	for (U64 i = 0; i < device->framesInFlight; ++i)
		gotoIfError3(clean, HashSetRefPtr_reserve(&device->resourcesInFlight[i], 64, alloc, e_rr));

	//Create extended device

	gotoIfError3(clean, GraphicsDevice_initExt(instance, &device->info, deviceRef, e_rr));

	//Create the default descriptor heap, layout, table and pipeline layout.
	//All of it is skipped if the device has no bindless, including when the capability was disabled by the caller.
	//TODO: Allow user to define the heap sizes too

	if(device->info.capabilities.flags.features & EGraphicsFeatures_Bindless) {

		//The layout is described first, because the heap is then sized to hold exactly it.
		//The caller can hand over a layout of their own, otherwise OxC3's default is what the device runs with.
		//Either way the device copies it, since the layout has to outlive whatever the caller passed in.

		CharString name = CharString_createRefCStrConst("Default descriptor layout");
		const EGfxBinaryType binaryType =
			instance->api == EGraphicsApi_Direct3D12 ? EGfxBinaryType_DXIL : EGfxBinaryType_SPIRV;

		const Bool isSpirv = binaryType == EGfxBinaryType_SPIRV;

		if (bindlessLayout) {

			descLayoutInfo.flags = bindlessLayout->flags;

			gotoIfError3(clean, ListDescriptorBinding_createCopy(
				bindlessLayout->bindings, alloc, &descLayoutInfo.bindings, e_rr
			));

			gotoIfError3(clean, ListCharString_createCopyUnderlying(
				&bindlessLayout->bindingNames, alloc, &descLayoutInfo.bindingNames, e_rr
			));

			//No sampler exists before the device does, so a sampler this layout bakes is only ever given by value.

			if (
				!(bindlessLayout->flags & EDescriptorLayoutFlags_InternalStaticSamplers) &&
				bindlessLayout->immutableSamplers.length
			)
				retError(clean, Error_invalidParameter(
					4, 0,
					"GraphicsDeviceRef_create()::bindlessLayout names sampler refs; a sampler it bakes has to be added "
					"by value through DescriptorLayoutInfo_addStaticSampler"
				));

			if(bindlessLayout->flags & EDescriptorLayoutFlags_InternalStaticSamplers)
				gotoIfError3(clean, ListPLSamplerInfo_createCopy(
					bindlessLayout->staticSamplers, alloc, &descLayoutInfo.staticSamplers, e_rr
				));
		}

		else gotoIfError3(clean, GraphicsDevice_defaultBindlessLayout(
			&device->info, binaryType, flags, &descLayoutInfo, alloc, e_rr
		));

		//The device holds this layout for its entire lifetime, so the layout must not keep the device alive in turn.

		descLayoutInfo.flags |= EDescriptorLayoutFlags_InternalWeakDeviceRef;

		//Now the heap, sized from the layout above rather than from EDescriptorTypeCount.
		//A supplied layout asking for more of a type than OxC3's own would otherwise fail at table creation,
		// and one asking for less would leave the heap over-allocated for descriptors nobody can address.

		DescriptorHeapInfo heapInfo = GraphicsDevice_heapForLayout(
			&descLayoutInfo, EDescriptorHeapFlags_InternalWeakDeviceRef | EDescriptorHeapFlags_AllowBindless
		);

		//One constant buffer per frame in flight on top of whatever the layout asked for.
		//These are the device's own per frame globals rather than anything the caller declared, which is why
		// the old hardcoded heap reserved three of them and deriving purely from the layout would drop them.

		if(heapInfo.maxConstantBuffers < MAX_FRAMES_IN_FLIGHT)
			heapInfo.maxConstantBuffers = MAX_FRAMES_IN_FLIGHT;

		//The push ring: texture push descriptors and rotated copies take transient slots from the bound
		// heap, and binding THIS heap (Device defaultHeap) is how a bindless app serves them without a heap
		// of its own.
		//Sized for the pushes of a whole frame rather than of a single bind, since every emission needs its
		// own slot and the earlier ones stay live until the frame retires.
		//A few hundred descriptors is tens of kilobytes, which is far cheaper than the path not working at
		// all for anyone who did not size a heap themselves.

		heapInfo.maxPushDescriptors = OXC3_MAX_PUSH_DESCRIPTORS * 64;

		//Extra capacity the caller asked for, so bindful tables can be created from this same heap and live
		// beside the bindless set without a second heap and the heap switch a second heap costs.
		//maxDescriptorTables adds too: the default table takes the one the heap starts with.
		//The U16 sized fields clamp rather than wrap; createDescriptorHeap still enforces the real limits.

		if (reservedDescriptors) {

			heapInfo.maxAccelerationStructures = (U16) U64_min(
				U16_MAX, (U64) heapInfo.maxAccelerationStructures + reservedDescriptors->maxAccelerationStructures
			);

			heapInfo.maxSamplers = (U16) U64_min(
				U16_MAX, (U64) heapInfo.maxSamplers + reservedDescriptors->maxSamplers
			);

			heapInfo.maxInputAttachments = (U16) U64_min(
				U16_MAX, (U64) heapInfo.maxInputAttachments + reservedDescriptors->maxInputAttachments
			);

			heapInfo.maxCombinedSamplers = (U16) U64_min(
				U16_MAX, (U64) heapInfo.maxCombinedSamplers + reservedDescriptors->maxCombinedSamplers
			);

			heapInfo.maxTextures += reservedDescriptors->maxTextures;
			heapInfo.maxTexturesRW += reservedDescriptors->maxTexturesRW;
			heapInfo.maxBuffersRW += reservedDescriptors->maxBuffersRW;
			heapInfo.maxConstantBuffers += reservedDescriptors->maxConstantBuffers;
			heapInfo.maxDescriptorTables += reservedDescriptors->maxDescriptorTables;
			heapInfo.maxPushDescriptors += reservedDescriptors->maxPushDescriptors;
		}

		name = CharString_createRefCStrConst("Default heap");
		gotoIfError3(clean, GraphicsDeviceRef_createDescriptorHeap(
			*deviceRef, &heapInfo, &name, &device->defaultDescriptorHeaps, e_rr
		));

		//Create descriptor set & table

		name = CharString_createRefCStrConst("Default descriptor layout");
		gotoIfError3(clean, GraphicsDeviceRef_createDescriptorLayout(
			*deviceRef, &descLayoutInfo, &name, &device->defaultDescLayout, e_rr
		));

		name = CharString_createRefCStrConst("Default descriptor table");
		gotoIfError3(clean, DescriptorHeapRef_createDescriptorTable(
			device->defaultDescriptorHeaps,
			device->defaultDescLayout,
			EDescriptorTableFlags_InternalWeakDeviceRef,
			&name,
			&device->defaultDescriptorTable, e_rr
		));

		//Create push descriptor

		descLayoutInfo = (DescriptorLayoutInfo) {
			.flags = EDescriptorLayoutFlags_InternalWeakDeviceRef | EDescriptorLayoutFlags_HasPushDescriptors
		};

		DescriptorBinding cbv = (DescriptorBinding) {
			.registerType = EGfxRegisterType_ConstantBuffer,
			.count = 1,
			//Vulkan keeps it in its own set; DXIL uses the reserved space so a custom layout's b0 can't land
			// on top of it

			.binding = (GfxBinding) {
				.space = isSpirv ? 2 : OXC3_RESERVED_SPACE,
				.binding = 0
			},
			.visibility = U32_MAX,
			.constantBufferSize = (U32) sizeof(CBufferData)
		};

		CharString cbvName = CharString_createRefCStrConst("globals");

		gotoIfError3(clean, ListDescriptorBinding_createRefConst(&cbv, 1, &descLayoutInfo.bindings, e_rr));
		gotoIfError3(clean, ListCharString_createRefConst(&cbvName, 1, &descLayoutInfo.bindingNames, e_rr));

		name = CharString_createRefCStrConst("Constant buffer push descriptor");
		gotoIfError3(clean, GraphicsDeviceRef_createDescriptorLayout(
			*deviceRef, &descLayoutInfo, &name, &device->defaultCBufferLayout, e_rr
		));

		//Create pipeline layout

		name = CharString_createRefCStrConst("Default pipeline layout");
		PipelineLayoutInfo pipelineLayoutInfo = (PipelineLayoutInfo) {
			.flags = EPipelineLayoutFlags_InternalWeakDeviceRef,
			.bindings = device->defaultDescLayout,
			.pushDescriptors = device->defaultCBufferLayout
		};

		gotoIfError3(clean, GraphicsDeviceRef_createPipelineLayout(
			*deviceRef, &pipelineLayoutInfo, &name, &device->defaultPipelineLayout, e_rr
		));
	}

	//Create constant buffer and staging buffer / allocators

	//Allocate staging buffer.
	//For block size 256MiB: 64 MiB / NBuffering (2 or 3) = 32MiB or 21.333 MiB per frame.
	//For block size 64MiB: 16 MiB / NBuffering (2 or 3) = 8MiB or 5.3 MiB per frame.
	//    This block size is generally used in very memory limited systems (such as Android devices)
	//    that generally use shared mem (so won't push much over staging buffer).
	//If out of mem this will grow to be bigger.
	//But it's only used for "small" allocations (< 25% of staging buffer)
	//If a lot of these larger allocations are found it will resize the staging buffer to try to encompass it too.

	U64 stagingSize = device->blockSizeCpu / 4;
	gotoIfError3(clean, GraphicsDeviceRef_resizeStagingBuffer(*deviceRef, stagingSize, e_rr));

	//Allocate UBO

	CharString perFrameData = CharString_createRefCStrConst("Per frame data");

	for(U64 i = 0; i < device->framesInFlight; ++i)
		gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
			*deviceRef,
			EDeviceBufferUsage_Uniform,
			EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit,
			NULL,
			&perFrameData,
			sizeof(CBufferData), &device->frameData[i], e_rr
		));

	//Finish backend setup after the default layouts and per-frame buffers exist.

	gotoIfError3(clean, GraphicsDevice_finishInitExt(*deviceRef, e_rr));

	//The creation cache goes through the setter, before the internal pipelines are built, so they load from it.

	if(pipelineCache && Buffer_length(*pipelineCache))
		gotoIfError3(clean, GraphicsDeviceRef_setPipelineCache(*deviceRef, *pipelineCache, e_rr));

	//Load prebuilt shaders

	gotoIfError3(clean, GraphicsDeviceRef_createPrebuiltShaders(*deviceRef, e_rr));

clean:

	//Only holds anything if creating the descriptor layout it was meant for failed, otherwise it was moved into it.

	DescriptorLayoutInfo_free(&descLayoutInfo, alloc);

	if (!s_uccess && allocated)
		RefPtr_dec(deviceRef);

	return s_uccess;
}

//Only used to name a register in an error, so the base type plus the RW prefix is as much detail as is useful.

static const C8 *getRegisterTypeName(EGfxRegisterType type) {

	const Bool isWrite = !!(type & EGfxRegisterType_IsWrite);

	switch (type & EGfxRegisterType_TypeMask) {

		case EGfxRegisterType_Sampler:                   return "SamplerState";
		case EGfxRegisterType_SamplerComparisonState:    return "SamplerComparisonState";
		case EGfxRegisterType_ConstantBuffer:            return "ConstantBuffer";
		case EGfxRegisterType_PushConstants:             return "PushConstants";
		case EGfxRegisterType_AccelerationStructure:     return "RaytracingAccelerationStructure";
		case EGfxRegisterType_SubpassInput:              return "SubpassInput";

		case EGfxRegisterType_ByteAddressBuffer:         return isWrite ? "RWByteAddressBuffer" : "ByteAddressBuffer";
		case EGfxRegisterType_StructuredBuffer:          return isWrite ? "RWStructuredBuffer" : "StructuredBuffer";
		case EGfxRegisterType_StructuredBufferAtomic:    return "Append/ConsumeBuffer";
		case EGfxRegisterType_StorageBuffer:             return isWrite ? "RWStorageBuffer" : "StorageBuffer";
		case EGfxRegisterType_StorageBufferAtomic:       return isWrite ? "RWStorageBufferAtomic" : "StorageBufferAtomic";

		case EGfxRegisterType_Texture1D:                 return isWrite ? "RWTexture1D" : "Texture1D";
		case EGfxRegisterType_Texture2D:                 return isWrite ? "RWTexture2D" : "Texture2D";
		case EGfxRegisterType_Texture3D:                 return isWrite ? "RWTexture3D" : "Texture3D";
		case EGfxRegisterType_TextureCube:               return isWrite ? "RWTextureCube" : "TextureCube";
		case EGfxRegisterType_Texture2DMS:               return isWrite ? "RWTexture2DMS" : "Texture2DMS";

		default:                                        return "Unknown";
	}
}

//A bindless register is an array the shader indexes with a descriptor handle, and the only thing it can index into
// is the layout the device was created with, so the binary and that layout have to describe the same slots.
//An oiSH built against a different layout is exactly what this catches, which is what makes recreating an older
// OxC3 layout enough to keep older oiSH files running.
//Only arrays are checked, since that's what EDescriptorLayoutFlags_AllowBindlessOnArrays exposes and what
// GraphicsDeviceRef_createDescriptorLayout turns into a bindless type id.
//Push constants, push descriptors and singular bound resources come from whatever pipeline layout the caller hands
// to the pipeline, so rejecting them here would break every pipeline that brings a layout of its own.
//An unbounded array reflects as a count of 0 and adopts whatever size the layout offers,
// so it only requires the slot to be an array at all.

static Bool GraphicsDevice_checkShaderBindless(
	const GraphicsDevice *device, const SHBinaryInfo *bin, EGfxBinaryType binaryType, Error *e_rr
) {

	Bool s_uccess = true;

	const DescriptorLayout *layout =
		!device->defaultDescLayout ? NULL : DescriptorLayoutRef_ptr(device->defaultDescLayout);

	for (U64 i = 0; i < bin->registers.length; ++i) {

		const SHRegisterRuntime *reg = &bin->registers.ptr[i];
		const GfxBinding *regBinding = &reg->reg.bindings.arr[binaryType];

		//U32_MAX for both space and binding means the register isn't present in this binary type at all.

		if(regBinding->space == U32_MAX && regBinding->binding == U32_MAX)
			continue;

		//Push constants are a pipeline layout concept, they never resolve through a descriptor table.

		if((reg->reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_PushConstants)
			continue;

		U32 count = 1;

		for(U64 j = 0; j < reg->arrays.length; ++j)
			count *= reg->arrays.ptr[j];

		if(count == 1)        //Not an array, so it's bound through a pipeline layout rather than bindlessly
			continue;

		const U64 nameLen = CharString_length(reg->name);
		const C8 *typeName = getRegisterTypeName(reg->reg.registerType);
		const C8 *unbounded = count ? "" : " (unbounded)";

		//A device with the bindless feature always has a layout, so the caller of this function catches that case
		// first and with a better message; this stays as a guard in case the two ever drift apart.

		if (!layout) {

			Log_errorLnx(
				"Shader register %.*s (%s, space %"PRIu32", binding %"PRIu32", count %"PRIu32"%s) is a bindless "
				"array, but this device has no bindless layout",
				(int) nameLen, reg->name.ptr, typeName, regBinding->space, regBinding->binding, count, unbounded
			);

			retError(clean, Error_invalidState(
				0, "GraphicsDeviceRef_checkShaderFeatures() binary uses bindless arrays, but it is unsupported or turned off"
			));
		}

		//A slot is space, binding and register type together, since DXIL lets samplers, SRVs, UAVs and CBVs share a
		// space and a binding id while living in ranges of their own.
		//IsCombinedSampler is left out of the comparison because SHFile_combine merges registers that only differ in
		// it, so an oiSH can carry the bit for a binary type that doesn't actually combine.

		const DescriptorLayoutInfo *info = &layout->info;

		const U32 typeMask = ~(U32) EGfxRegisterType_IsCombinedSampler;
		const U32 regType = (U32) reg->reg.registerType & typeMask;

		U64 match = U64_MAX;
		U64 slotMatch = U64_MAX;
		U64 nameMatch = U64_MAX;

		for (U64 j = 0; j < info->bindings.length; ++j) {

			const DescriptorBinding *b = &info->bindings.ptr[j];

			//The name is only tracked to describe a layout that moved the register somewhere else.

			if (
				nameMatch == U64_MAX && j < info->bindingNames.length &&
				CharString_equalsStringSensitive(&info->bindingNames.ptr[j], &reg->name)
			)
				nameMatch = j;

			if(b->binding.space != regBinding->space || b->binding.binding != regBinding->binding)
				continue;

			if(slotMatch == U64_MAX)
				slotMatch = j;

			if (((U32) b->registerType & typeMask) == regType) {
				match = j;
				break;
			}
		}

		//Name what the layout has instead, since the fix is to line the layout back up with the oiSH.

		if (match == U64_MAX) {

			const U64 other = slotMatch != U64_MAX ? slotMatch : nameMatch;

			if (other == U64_MAX)
				Log_errorLnx(
					"Shader register %.*s (%s, space %"PRIu32", binding %"PRIu32", count %"PRIu32"%s) has no "
					"matching binding in the device's bindless layout",
					(int) nameLen, reg->name.ptr, typeName, regBinding->space, regBinding->binding, count, unbounded
				);

			else {

				const DescriptorBinding *b = &info->bindings.ptr[other];

				const CharString otherName =
					other < info->bindingNames.length ? info->bindingNames.ptr[other] : CharString_createNull();

				Log_errorLnx(
					"Shader register %.*s (%s, space %"PRIu32", binding %"PRIu32", count %"PRIu32"%s) doesn't match "
					"the device's bindless layout, which has %.*s (%s, space %"PRIu32", binding %"PRIu32", "
					"count %"PRIu32") instead",
					(int) nameLen, reg->name.ptr, typeName, regBinding->space, regBinding->binding, count, unbounded,
					(int) CharString_length(otherName), otherName.ptr, getRegisterTypeName(b->registerType),
					b->binding.space, b->binding.binding, b->count
				);
			}

			retError(clean, Error_invalidState(
				0,
				"GraphicsDeviceRef_checkShaderFeatures() binary's bindless registers don't match the device's "
				"bindless layout"
			));
		}

		//The layout has to be an array too and it has to cover every index the shader can reach.

		const DescriptorBinding *matched = &info->bindings.ptr[match];

		if (matched->count <= 1 || matched->count < count) {

			Log_errorLnx(
				"Shader register %.*s (%s, space %"PRIu32", binding %"PRIu32") needs a bindless array of at least "
				"%"PRIu32"%s, but the device's bindless layout has %"PRIu32" there",
				(int) nameLen, reg->name.ptr, typeName, regBinding->space, regBinding->binding, count, unbounded,
				matched->count
			);

			retError(clean, Error_invalidState(
				0,
				"GraphicsDeviceRef_checkShaderFeatures() binary's bindless array doesn't fit in the device's "
				"bindless layout"
			));
		}
	}

clean:
	return s_uccess;
}

U8 GraphicsDeviceCapabilities_pickWaveSize(const GraphicsDeviceCapabilities *caps, U16 waveSize, U8 defaultLanes) {

	if(!caps || !waveSize || !SHEntry_isValidWaveSize(waveSize))
		return 0;

	const U8 required = SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Required);

	if(required)
		return required >= caps->waveSizeMin && required <= caps->waveSizeMax ? required : 0;

	const U8 low = U8_max(SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Min), caps->waveSizeMin);
	const U8 high = U8_min(SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Max), caps->waveSizeMax);

	if(low > high)
		return 0;

	const U8 preferred = SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Preferred);

	if(preferred >= low && preferred <= high)
		return preferred;

	//Every bound is a power of two, so the clamp is one too.

	return U8_clamp(defaultLanes, low, high);
}

Bool GraphicsDeviceRef_checkShaderFeatures(
	GraphicsDeviceRef *deviceRef, const SHBinaryInfo *bin, const SHEntry *entry, Error *e_rr
) {

	Bool s_uccess = true;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_checkShaderFeatures()::deviceRef is required"));

	if(!bin || !entry)
		retError(clean, Error_nullPointer(
			!bin ? 1 : 2, "GraphicsDeviceRef_checkShaderFeatures()::bin and entry are required"
		));

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	ESHExtension extensions = (bin->identifier.extensions &~ bin->dormantExtensions) & ESHExtension_All;
	const ESHExtension2 extensions2 = (bin->identifier.extensions2 &~ bin->dormantExtensions2) & ESHExtension2_All;

	//The unsafe markers and the tiers are declarations, so a binary's dormant bits never excuse them.

	const ESHExtension declared = bin->identifier.extensions;
	const ESHExtension2 declared2 = bin->identifier.extensions2;

	EGraphicsFeatures features = EGraphicsFeatures_None;
	EGraphicsFeatures2 features2 = EGraphicsFeatures2_None;
	EDxGraphicsFeatures featuresDx = EDxGraphicsFeatures_None;
	EGraphicsDataTypes dataTypes = EGraphicsDataTypes_None;

	if(extensions & ESHExtension_SubgroupOperations)        features |= EGraphicsFeatures_SubgroupOperations;
	if(extensions & ESHExtension_SubgroupArithmetic)        features |= EGraphicsFeatures_SubgroupArithmetic;
	if(extensions & ESHExtension_SubgroupShuffle)           features |= EGraphicsFeatures_SubgroupShuffle;
	if(extensions & ESHExtension_SubgroupQuad)              features |= EGraphicsFeatures_SubgroupQuad;

	if(extensions & ESHExtension_Multiview)                 features |= EGraphicsFeatures_Multiview;

	if(extensions & ESHExtension_RayQuery)                  features |= EGraphicsFeatures_RayQuery;
	if(extensions & ESHExtension_RayMicromapOpacity)        features |= EGraphicsFeatures_RayMicromapOpacity;
	if(extensions & ESHExtension_RayReorder)                features |= EGraphicsFeatures_RayReorder;
	if(extensions & ESHExtension_RayTriPosition)            features |= EGraphicsFeatures_RayTriPosition;
	if(extensions & ESHExtension_Barycentrics)              features |= EGraphicsFeatures_Barycentrics;

	if(extensions & ESHExtension_ComputeDeriv)              features |= EGraphicsFeatures_ComputeDeriv;
	if(extensions & ESHExtension_MeshTaskTexDeriv)          features |= EGraphicsFeatures_MeshTaskTexDeriv;

	if(extensions & ESHExtension_WriteMSTexture)            features |= EGraphicsFeatures_WriteMSTexture;

	if(extensions & ESHExtension_Bindless)                  features |= EGraphicsFeatures_Bindless;
	if(extensions & ESHExtension_DescriptorHeap)            features2 |= EGraphicsFeatures2_DescriptorHeap;

	if(extensions2 & ESHExtension2_IntegerDot4x8)           features2 |= EGraphicsFeatures2_IntegerDot4x8;

	if(extensions & ESHExtension_F64)                       dataTypes |= EGraphicsDataTypes_F64;
	if(extensions & ESHExtension_I64)                       dataTypes |= EGraphicsDataTypes_I64;

	if(extensions & ESHExtension_16BitTypes)                dataTypes |= EGraphicsDataTypes_I16 | EGraphicsDataTypes_F16;

	if(extensions & ESHExtension_AtomicI64)                 dataTypes |= EGraphicsDataTypes_AtomicI64;
	if(extensions & ESHExtension_AtomicF32)                 dataTypes |= EGraphicsDataTypes_AtomicF32;
	if(extensions & ESHExtension_AtomicF64)                 dataTypes |= EGraphicsDataTypes_AtomicF64;

	if(extensions & ESHExtension_PAQ)                       featuresDx |= EDxGraphicsFeatures_PAQ;

	if ((bin->identifier.shaderVersion >> 8) == 6)           //Check shader model compatibility
		switch ((U8) bin->identifier.shaderVersion) {
			case 6:                                         featuresDx |= EDxGraphicsFeatures_SM6_6;    break;
			case 7:                                         featuresDx |= EDxGraphicsFeatures_SM6_7;    break;
			case 8:                                         featuresDx |= EDxGraphicsFeatures_SM6_8;    break;
			case 9:                                         featuresDx |= EDxGraphicsFeatures_SM6_9;    break;
			case 10:                                        featuresDx |= EDxGraphicsFeatures_SM6_10;   break;
			default:                                                                                    break;
		}

	if(entry->waveSize >> 4)                                featuresDx |= EDxGraphicsFeatures_WaveSizeMinMax;
	else if(entry->waveSize)                                featuresDx |= EDxGraphicsFeatures_WaveSize;

	const EGfxBinaryType binaryType =
		GraphicsInstanceRef_ptr(device->instance)->api == EGraphicsApi_Direct3D12 ?
		EGfxBinaryType_DXIL : EGfxBinaryType_SPIRV;

	//An unsafe experiment runs only on a device made to take one, and there its author vouches for what it
	// declares, so its features are not held against the device.
	//What is not a matter of support stays checked: the bindless layout, the vendor and a blob for this api.

	const Bool isUnsafe = !!(declared & ESHExtension_UnsafeExperimentExecution);

	if(isUnsafe && !(device->flags & EGraphicsDeviceFlags_AllowUnsafeExperimentExecution))
		retError(clean, Error_unsupportedOperation(
			0,
			"GraphicsDeviceRef_checkShaderFeatures() binary is an unsafe experiment (UnsafeExperimentExecution), which "
			"only a device created with EGraphicsDeviceFlags_AllowUnsafeExperimentExecution takes"
		));

	//Extensions OxC3 doesn't recognize were never reflected, so nothing below can check them: the device has to have
	// been made to take that on trust.

	if (
		(declared & ESHExtension_UnsafeExtensionExecution) &&
		!(device->flags & EGraphicsDeviceFlags_AllowUnsafeExtensionExecution)
	)
		retError(clean, Error_unsupportedOperation(
			0,
			"GraphicsDeviceRef_checkShaderFeatures() binary uses extensions OxC3 doesn't recognize "
			"(UnsafeExtensionExecution), which only a device created with "
			"EGraphicsDeviceFlags_AllowUnsafeExtensionExecution takes"
		));

	//A tier is held against every device, an experiment's included: whether the driver claims it is the one thing an
	// experiment can be checked for.

	EGraphicsFeatures2 tiers = EGraphicsFeatures2_None;

	if(declared2 & ESHExtension2_ExperimentTier1)           tiers |= EGraphicsFeatures2_ExperimentTier1;
	if(declared2 & ESHExtension2_ExperimentTier2)           tiers |= EGraphicsFeatures2_ExperimentTier2;

	if((device->info.capabilities.flags.features2 & tiers) != tiers)
		retError(clean, Error_unsupportedOperation(
			0,
			"GraphicsDeviceRef_checkShaderFeatures() binary declares an experiment tier (ExperimentTier1 or "
			"ExperimentTier2) that the device's driver doesn't claim"
		));

	if(!isUnsafe && (device->info.capabilities.flags.features & features) != features)
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_checkShaderFeatures() one of the features is missing"));

	if(!isUnsafe && (device->info.capabilities.flags.features2 & features2) != features2)
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_checkShaderFeatures() one of the features2 is missing"));

	if(!isUnsafe && (device->info.capabilities.flags.dataTypes & dataTypes) != dataTypes)
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_checkShaderFeatures() one of the dataTypes is missing"));

	//Reading an oiSH widens a was-everything mask to today's everything, so this comparison stays exact
	// however many vendors have been added since the binary was written.

	if(bin->vendorMask != ESHVendor_allMask(ESHVendor_Count))
		if(!((bin->vendorMask >> device->info.vendor) & 1))
			retError(clean, Error_invalidState(
				0, "GraphicsDeviceRef_checkShaderFeatures() binary is incompatible with vendor"
			));

	//Check for D3D12 features, shader models and DXIL

	if(binaryType == EGfxBinaryType_DXIL) {

		if((device->info.capabilities.flags.featuresExt & (U32) featuresDx) != (U32) featuresDx)
			retError(clean, Error_invalidState(0, "GraphicsDeviceRef_checkShaderFeatures() one of the featuresDx is missing"));

		if(!Buffer_length(bin->binaries[EGfxBinaryType_DXIL]))
			retError(clean, Error_invalidState(0, "GraphicsDeviceRef_checkShaderFeatures() DXIL binary is missing"));
	}

	//Check for SPIRV

	else if(!Buffer_length(bin->binaries[EGfxBinaryType_SPIRV]))
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_checkShaderFeatures() SPIRV binary is missing"));

	//A wave size outside the device's range is refused here rather than by the pipeline, as D3D12 would refuse it.
	//It counts for an unsafe experiment too, since it is no feature the author could vouch for.

	if(entry->waveSize && !GraphicsDeviceCapabilities_pickWaveSize(&device->info.capabilities, entry->waveSize, 0))
		retError(clean, Error_unsupportedOperation(
			0,
			"GraphicsDeviceRef_checkShaderFeatures() entry's WaveSize names no wave size the device runs "
			"(GraphicsDeviceCapabilities::waveSizeMin to waveSizeMax)"
		));

	//A sampler ARRAY only resolves against the bindless _samplers[] binding, which the device only declares
	// when it was created with EnableDynamicSamplers.
	//Checked by name against the layout rather than by flag, because a caller supplying their own bindless
	// layout decides this too.
	//Reported here so the failure names the reason instead of surfacing as a binding the layout never had.

	if (extensions & ESHExtension_DynamicSamplers) {

		Bool anySamplerArray = false;

		if (device->defaultDescLayout) {

			const DescriptorLayout *descLayout = DescriptorLayoutRef_ptr(device->defaultDescLayout);

			for (U64 i = 0; i < descLayout->info.bindings.length && !anySamplerArray; ++i) {

				const DescriptorBinding b = descLayout->info.bindings.ptr[i];
				const EGfxRegisterType type = (EGfxRegisterType)(b.registerType & EGfxRegisterType_TypeMask);

				anySamplerArray =
					(type == EGfxRegisterType_Sampler || type == EGfxRegisterType_SamplerComparisonState) &&
					b.count > 1;
			}
		}

		if(!anySamplerArray)
			retError(clean, Error_unsupportedOperation(
				0,
				"GraphicsDeviceRef_checkShaderFeatures() the shader indexes a sampler array, which needs a "
				"device created with EGraphicsDeviceFlags_EnableDynamicSamplers (or a bindless layout that "
				"declares one). A sampler known at layout time should be an immutable sampler instead"
			));
	}

	//The bindless registers have to line up with the layout the device is actually running,
	// otherwise the descriptor handles the shader indexes with would resolve to the wrong arrays.
	//Only binaries that the oiSH marks as needing bindless are checked,
	// since anything that still fits a bindful layout is driven by a pipeline layout of the caller's own.
	//It runs last so a binary that can't run here for a simpler reason (a missing feature, the wrong vendor or no
	// blob for this api) still reports that reason rather than a layout mismatch it was never going to reach.

	if(extensions & ESHExtension_Bindless)
		gotoIfError3(clean, GraphicsDevice_checkShaderBindless(device, bin, binaryType, e_rr));

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_removePending(GraphicsDeviceRef *deviceRef, RefPtr *resource) {

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		return false;

	Bool supported = false;

	const EGraphicsTypeId type = (EGraphicsTypeId) resource->refPtrType->typeId;
	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	ListWeakRefPtr *pendingList = NULL;

	switch (type) {

		case EGraphicsTypeId_DeviceBuffer:
			supported = DeviceBufferRef_ptr(resource)->resource.device == deviceRef;
			pendingList = &device->pendingResources;
			break;

		case EGraphicsTypeId_DeviceTexture:
			supported = DeviceTextureRef_ptr(resource)->base.resource.device == deviceRef;
			pendingList = &device->pendingResources;
			break;

		default:
			return false;
	}

	if(!supported || !pendingList)
		return false;

	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return false;

	const U64 found = ListWeakRefPtr_findFirst(*pendingList, resource, 0, NULL);
	Bool s_uccess = true;

	if (found == U64_MAX)
		goto clean;

	gotoIfError3(clean, ListWeakRefPtr_erase(pendingList, found, NULL));

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

Bool GraphicsDevice_isInFlight(const GraphicsDevice *device, RefPtr *resource) {

	if(!device || !resource)
		return false;

	return HashSetRefPtr_find(&device->resourcesInFlight[device->fifId], &resource) != U64_MAX;
}

Bool GraphicsDevice_isInAnyFlight(const GraphicsDevice *device, RefPtr *resource) {

	if(!device || !resource)
		return false;

	for (U64 i = 0; i < device->framesInFlight; ++i)
		if(HashSetRefPtr_find(&device->resourcesInFlight[i], &resource) != U64_MAX)
			return true;

	return false;
}

Bool GraphicsDevice_reserveInFlight(GraphicsDevice *device, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	if(!device)
		retError(clean, Error_nullPointer(0, "GraphicsDevice_reserveInFlight()::device is required"));

	{
		HashSetRefPtr *inFlight = &device->resourcesInFlight[device->fifId];

		gotoIfError3(clean, HashSetRefPtr_reserve(inFlight, inFlight->list.length + 1, alloc, e_rr));
	}

clean:
	return s_uccess;
}

Bool GraphicsDevice_addInFlight(GraphicsDevice *device, RefPtr *resource, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	if(!device || !resource)
		retError(clean, Error_nullPointer(
			!device ? 0 : 1, "GraphicsDevice_addInFlight()::device and resource are required"
		));

	gotoIfError3(clean, HashSetRefPtr_insert(&device->resourcesInFlight[device->fifId], resource, NULL, alloc, e_rr));

clean:
	return s_uccess;
}

Bool GraphicsDevice_clearInFlight(GraphicsDevice *device, U8 fifId, Error *e_rr) {

	Bool s_uccess = true;

	if(!device || fifId >= device->framesInFlight)
		retError(clean, Error_outOfBounds(
			1, fifId, device ? device->framesInFlight : 0, "GraphicsDevice_clearInFlight()::fifId out of bounds"
		));

	{
		HashSetRefPtr *inFlight = &device->resourcesInFlight[fifId];

		for(U64 i = 0; i < inFlight->list.length; ++i)
			RefPtr_dec(inFlight->list.ptrNonConst + i);

		gotoIfError3(clean, HashSetRefPtr_clear(inFlight, e_rr));
	}

clean:
	return s_uccess;
}

static void GraphicsDevice_shrinkStaging(GraphicsDeviceRef *deviceRef);
static void GraphicsDevice_shrinkStagingReadback(GraphicsDeviceRef *deviceRef);

//What a ring's frame region holds right now, the blocks still allocated

static U64 GraphicsDevice_allocatedBytes(const AllocationBuffer *allocations) {

	const ListAllocationBufferBlock *entries = &allocations->allocations;
	U64 used = 0;

	for(U64 i = 0; i < entries->length; ++i)
		if(!(entries->ptr[i].startAndNonLinearAndFree >> 63))
			used += entries->ptr[i].end - (entries->ptr[i].startAndNonLinearAndFree & (((U64) 1 << 62) - 1));

	return used;
}

//The readback ring's use by a frame, counted toward the shrink's peak before its pulls complete and free it

static void GraphicsDevice_noteReadbackUse(GraphicsDevice *device, U8 fifId) {

	if(!device->stagingReadback)
		return;

	const U64 used = GraphicsDevice_allocatedBytes(&device->stagingReadbackAllocations[fifId]);
	const U64 peakKiB = U64_max(device->stagingReadbackPeakKiB, (used + KIBI - 1) / KIBI);

	device->stagingReadbackPeakKiB = (U32) U64_min(U32_MAX, peakKiB);
}

Bool GraphicsDeviceRef_handleNextFrame(GraphicsDeviceRef *deviceRef, void *commandBuffer, Error *e_rr) {

	Bool s_uccess = true;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_handleNextFrame()::deviceRef is required"));

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(!SpinLock_isLockedForThread(&device->lock))
		retError(clean, Error_invalidState(
			0, "GraphicsDeviceRef_handleNextFrame() requires device to be locked by caller"
		));

	//Release resources that were in flight.
	//This might cause resource deletions because we might be the last one releasing them.
	//For example temporary staging resources are released this way.

	gotoIfError3(clean, GraphicsDevice_clearInFlight(device, device->fifId, e_rr));

	//Release all allocations of buffer that was in flight, after noting how much of it the frame used

	{
		const U64 used = GraphicsDevice_allocatedBytes(&device->stagingAllocations[device->fifId]);
		device->stagingPeakKiB = (U32) U64_max(device->stagingPeakKiB, (used + KIBI - 1) / KIBI);
		++device->stagingQuietFrames;
	}

	AllocationBuffer_freeAll(&device->stagingAllocations[device->fifId]);

	GraphicsDevice_shrinkStaging(deviceRef);

	//The readback buffer's use by the same frame, counted before its pulls complete and free it

	if (device->stagingReadback) {
		GraphicsDevice_noteReadbackUse(device, device->fifId);
		++device->stagingReadbackQuietFrames;
	}

	//This frame in flight provably completed, so its readbacks can land in cpuData and report

	GraphicsDevice_completePulls(device, device->fifId);

	GraphicsDevice_shrinkStagingReadback(deviceRef);

	//Update buffer data

	for(U64 i = 0; i < device->pendingResources.length; ++i) {

		RefPtr *pending = device->pendingResources.ptr[i];

		EGraphicsTypeId type = (EGraphicsTypeId) pending->refPtrType->typeId;

		switch(type) {

			case EGraphicsTypeId_DeviceBuffer:
				gotoIfError3(clean, DeviceBufferRef_flushExt(commandBuffer, deviceRef, pending, e_rr));
				break;

			case EGraphicsTypeId_DeviceTexture:
				gotoIfError3(clean, DeviceTextureRef_flushExt(commandBuffer, deviceRef, pending, e_rr));
				break;

			default:
				retError(clean, Error_unsupportedOperation(
					5, "GraphicsDeviceRef_handleNextFrame() unsupported pending graphics object"
				));
		}
	}

	gotoIfError3(clean, ListWeakRefPtr_clear(&device->pendingResources, e_rr));

clean:
	return s_uccess;
}

void GraphicsDevice_noteStagingBypass(GraphicsDevice *device, U64 bytes) {
	device->stagingPeakKiB = (U32) U64_min(U32_MAX, U64_max(device->stagingPeakKiB, (bytes + KIBI - 1) / KIBI));
}

//The region (a third of the staging buffer) that holds twice a frame's peak: 4 MiB doubled until it does

static U64 GraphicsDevice_stagingRegionFor(U64 peak) {

	U64 target = 4 * MIBI;

	while(target < peak * 2)
		target <<= 1;

	return target;
}

//Loading fills the staging buffer, after which a frame only uploads a little. Once that has held for 64 frames, it
// shrinks to three regions (one per frame in flight) of 4 MiB doubled until they hold twice the peak, which counts
// uploads that went through a temporary buffer too, but not below what GraphicsDeviceRef_shrinkStagingBuffer settled on.
// A frame that copied from the old buffer holds it in flight until it completes. Optional, so a failure keeps the old
// buffer.

static void GraphicsDevice_shrinkStaging(GraphicsDeviceRef *deviceRef) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(device->stagingQuietFrames < 64 || !device->staging)
		return;

	const U64 region = DeviceBufferRef_ptr(device->staging)->resource.size / 3;
	const U64 peak = (U64) device->stagingPeakKiB * KIBI;

	device->stagingQuietFrames = 0;
	device->stagingPeakKiB = 0;

	const U64 target = U64_max(GraphicsDevice_stagingRegionFor(peak), device->stagingFloor);

	if(peak * 4 > region || target >= region)
		return;

	if(!GraphicsDeviceRef_resizeStagingBuffer(deviceRef, target * 3, NULL))
		Log_warnLnx("GraphicsDevice_shrinkStaging() couldn't shrink the staging buffer, it keeps its size");
}

//The same shrink on the application's word (it knows its load is over), with the region sized for sizePerFrame rather
// than the peak. It shrinks now to three regions for sizePerFrame and stores the floor; the device lock is held for the
// resize only, nothing waits under it. The old buffer is released the normal way: a frame that copied from it keeps its
// own reference in flight, and GraphicsDevice_clearInFlight frees it once that frame is out of flight.

Bool GraphicsDeviceRef_shrinkStagingBuffer(GraphicsDeviceRef *deviceRef, U64 sizePerFrame, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_shrinkStagingBuffer()::deviceRef is required"));

	if(sizePerFrame > TIBI)
		retError(clean, Error_outOfBounds(
			1, sizePerFrame, TIBI, "GraphicsDeviceRef_shrinkStagingBuffer()::sizePerFrame is limited to 1TiB"
		));

	device = GraphicsDeviceRef_ptr(deviceRef);

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(0, "GraphicsDeviceRef_shrinkStagingBuffer() couldn't acquire device lock"));

	//Never below what an earlier call asked for: several users of one device each state their own frames' need

	const U64 target = U64_max(GraphicsDevice_stagingRegionFor(sizePerFrame), device->stagingFloor);

	if(device->staging && target < DeviceBufferRef_ptr(device->staging)->resource.size / 3)
		gotoIfError3(clean, GraphicsDeviceRef_resizeStagingBuffer(deviceRef, target * 3, e_rr));

	//The window starts over: the load's peak would otherwise keep the next quiet frames from shrinking anything.
	//Only once the resize went through (or none was needed): a failed call leaves floor and counters untouched

	device->stagingFloor = target;
	device->stagingQuietFrames = 0;
	device->stagingPeakKiB = 0;

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

Bool GraphicsDeviceRef_resizeStagingBuffer(GraphicsDeviceRef *deviceRef, U64 newSize, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	DeviceBufferRef *newStaging = NULL;
	AllocationBuffer newAllocations[MAX_FRAMES_IN_FLIGHT] = { 0 };

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_resizeStagingBuffer()::deviceRef is required"));

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	newSize = (((newSize + 2) / 3 + 4095) &~ 4095) * 3;            //Align to ensure we never get incompatible staging buffers

	//The replacement is built completely before the live one is touched, so a failure (typically out of memory)
	// fails the resize and leaves the device on the staging buffer it already had.
	//That briefly holds both buffers, which is the price of the next submit surviving a failed resize.

	CharString stagingBufferName = CharString_createRefCStrConst("Staging buffer");

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		deviceRef,
		EDeviceBufferUsage_None,
		EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit,
		NULL,
		&stagingBufferName,
		newSize, &newStaging, e_rr
	));

	const DeviceBuffer *staging = DeviceBufferRef_ptr(newStaging);
	const Buffer stagingBuffer = Buffer_createRef(staging->resource.mappedMemoryExt, newSize);

	for(U64 i = 0; i < sizeof(newAllocations) / sizeof(newAllocations[0]); ++i) {

		const AllocationBufferCreate create = (AllocationBufferCreate) {
			.size = newSize / 3,
			.alloc = alloc,
			.allocationBuffer = &newAllocations[i]
		};

		gotoIfError3(clean, AllocationBuffer_createRefFromRegion(&create, stagingBuffer, newSize / 3 * i, e_rr));
	}

	//Swap only happens once nothing can fail anymore.
	//If the old staging buffer was still in flight, dec'ing it won't free it until it's out of flight.

	if (device->staging) {

		for(U64 i = 0; i < sizeof(device->stagingAllocations) / sizeof(device->stagingAllocations[0]); ++i)
			AllocationBuffer_free(&device->stagingAllocations[i], alloc);

		RefPtr_dec(&device->staging);
	}

	device->staging = newStaging;
	newStaging = NULL;

	for(U64 i = 0; i < sizeof(newAllocations) / sizeof(newAllocations[0]); ++i) {
		device->stagingAllocations[i] = newAllocations[i];
		newAllocations[i] = (AllocationBuffer) { 0 };
	}

	//The automatic shrink counts its 64 frames from here: what a frame uploads is only noted when its slot comes around
	// again, so a load could lose the buffer it just grew

	device->stagingQuietFrames = 0;

clean:

	for(U64 i = 0; i < sizeof(newAllocations) / sizeof(newAllocations[0]); ++i)
		AllocationBuffer_free(&newAllocations[i], alloc);

	RefPtr_dec(&newStaging);

	return s_uccess;
}

U64 GraphicsDeviceRef_stagingSizeFor(GraphicsDeviceRef *deviceRef, U64 prevSize, U64 needed) {

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		return 0;

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	//The resize aligns each third to 4096, so the cap is the largest size that still aligns to at most the largest buffer.

	const U64 cap = ((device->info.capabilities.maxBufferSize / 3) &~ 4095) * 3;

	if(needed > cap / 3)
		return 0;

	if(prevSize > (U64_MAX - needed * 3) / 2)
		return cap;

	return U64_min(prevSize * 2 + needed * 3, cap);
}

//Readback twin of the staging buffer; same thirds, same create then swap, but CPU readable memory.

static Bool GraphicsDeviceRef_resizeStagingReadbackBuffer(GraphicsDeviceRef *deviceRef, U64 newSize, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	DeviceBufferRef *newStaging = NULL;
	AllocationBuffer newAllocations[MAX_FRAMES_IN_FLIGHT] = { 0 };

	newSize = (((newSize + 2) / 3 + 4095) &~ 4095) * 3;

	CharString name = CharString_createRefCStrConst("Staging readback buffer");

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		deviceRef,
		EDeviceBufferUsage_None,
		EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit |
		EGraphicsResourceFlag_CPUReadBit,
		NULL,
		&name,
		newSize, &newStaging, e_rr
	));

	const DeviceBuffer *staging = DeviceBufferRef_ptr(newStaging);
	const Buffer stagingBuffer = Buffer_createRef(staging->resource.mappedMemoryExt, newSize);

	for(U64 i = 0; i < sizeof(newAllocations) / sizeof(newAllocations[0]); ++i) {

		const AllocationBufferCreate create = (AllocationBufferCreate) {
			.size = newSize / 3,
			.alloc = alloc,
			.allocationBuffer = &newAllocations[i]
		};

		gotoIfError3(clean, AllocationBuffer_createRefFromRegion(&create, stagingBuffer, newSize / 3 * i, e_rr));
	}

	if (device->stagingReadback) {

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
			AllocationBuffer_free(&device->stagingReadbackAllocations[i], alloc);

		RefPtr_dec(&device->stagingReadback);
	}

	device->stagingReadback = newStaging;
	newStaging = NULL;

	for(U64 i = 0; i < sizeof(newAllocations) / sizeof(newAllocations[0]); ++i) {
		device->stagingReadbackAllocations[i] = newAllocations[i];
		newAllocations[i] = (AllocationBuffer) { 0 };
	}

	//The automatic shrink counts its 64 frames from here, so the frames that grew the buffer keep it

	device->stagingReadbackQuietFrames = 0;

clean:

	for(U64 i = 0; i < sizeof(newAllocations) / sizeof(newAllocations[0]); ++i)
		AllocationBuffer_free(&newAllocations[i], alloc);

	RefPtr_dec(&newStaging);

	return s_uccess;
}

Bool GraphicsDeviceRef_reserveReadback(GraphicsDeviceRef *deviceRef, U64 sizePerFrame, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_reserveReadback()::deviceRef is required"));

	if(sizePerFrame > TIBI)
		retError(clean, Error_outOfBounds(
			1, sizePerFrame, TIBI, "GraphicsDeviceRef_reserveReadback()::sizePerFrame is limited to 1TiB"
		));

	if(!sizePerFrame)
		sizePerFrame = 1;

	device = GraphicsDeviceRef_ptr(deviceRef);

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(0, "GraphicsDeviceRef_reserveReadback() couldn't acquire device lock"));

	//A reservation only grows the buffer, and stays the floor the automatic shrink keeps to

	if (
		!device->stagingReadback ||
		DeviceBufferRef_ptr(device->stagingReadback)->resource.size / 3 < sizePerFrame
	)
		gotoIfError3(clean, GraphicsDeviceRef_resizeStagingReadbackBuffer(deviceRef, sizePerFrame * 3, e_rr));

	device->stagingReadbackFloor = U64_max(device->stagingReadbackFloor, sizePerFrame);

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

//A large pull grows the readback buffer, after which a frame reads back little. Once that has held for 64 frames it
// shrinks as the staging buffer does, to three regions of 4 MiB doubled until they hold twice the peak, and never
// below the most reserveReadback asked for a frame. A pull still in flight holds the buffer it was recorded into, so
// swapping it here is safe. Optional, so a failure keeps the old buffer.

static void GraphicsDevice_shrinkStagingReadback(GraphicsDeviceRef *deviceRef) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(device->stagingReadbackQuietFrames < 64 || !device->stagingReadback)
		return;

	const U64 region = DeviceBufferRef_ptr(device->stagingReadback)->resource.size / 3;
	const U64 peak = (U64) device->stagingReadbackPeakKiB * KIBI;

	device->stagingReadbackQuietFrames = 0;
	device->stagingReadbackPeakKiB = 0;

	U64 target = 4 * MIBI;

	while(target < peak * 2 || target < device->stagingReadbackFloor)
		target <<= 1;

	if(peak * 4 > region || target >= region)
		return;

	if(!GraphicsDeviceRef_resizeStagingReadbackBuffer(deviceRef, target * 3, NULL))
		Log_warnLnx("GraphicsDevice_shrinkStagingReadback() couldn't shrink the readback buffer, it keeps its size");
}

//Row measures of a pull region for any pullable texture type, in block rows for compressed formats.
//Depth formats aren't representable as an ETextureFormat, which is why this can't just call getSize directly.

static void GraphicsDevice_pullRowMeasures(
	RefPtr *resource,
	const TextureRange *range,
	U64 *rowBytes,
	U64 *rows,
	U64 *fullRowBytes,
	U64 *fullRows,
	U64 *xOffBytes,
	U64 *yRowOff
) {

	const UnifiedTexture utex = TextureRef_getUnifiedTexture(resource, NULL);

	if (utex.depthFormat) {

		//Pull bytes rather than plain bytes: the range says which plane rides this pull, and each plane has its
		// own texel size (the stencil of a combined format is 1 byte, D24's depth is a 32 bit word).

		const U8 texel = EDepthStencilFormat_getPullBytes((EDepthStencilFormat) utex.depthFormat, (U8) range->planeId);

		*rowBytes = (U64) TextureRange_width(*range) * texel;
		*rows = TextureRange_height(*range);

		if(fullRowBytes)
			*fullRowBytes = (U64) utex.width * texel;

		if(fullRows)
			*fullRows = utex.height;

		if(xOffBytes)
			*xOffBytes = (U64) range->startRange[0] * texel;

		if(yRowOff)
			*yRowOff = range->startRange[1];

		return;
	}

	const ETextureFormat format = ETextureFormatId_unpack[utex.textureFormatId];

	U8 alignY = 1;
	ETextureFormat_getAlignment(format, NULL, &alignY);

	*rowBytes = ETextureFormat_getSize(format, TextureRange_width(*range), alignY, 1);
	*rows = ((U64) TextureRange_height(*range) + alignY - 1) / alignY;

	if(fullRowBytes)
		*fullRowBytes = ETextureFormat_getSize(format, utex.width, alignY, 1);

	if(fullRows)
		*fullRows = ((U64) utex.height + alignY - 1) / alignY;

	if(xOffBytes)
		*xOffBytes = ETextureFormat_getSize(format, range->startRange[0], alignY, 1);

	if(yRowOff)
		*yRowOff = range->startRange[1] / alignY;
}

//Completes the pulls recorded for this frame in flight by copying readback memory into cpuData and firing the
// callbacks.
//This never waits itself: both callers already hold proof the frame finished, handleNextFrame through the frame
// pacing fence wait that gates reusing this slot (~framesInFlight of latency) and wait() through the full stall
// the caller explicitly asked for.

static void GraphicsDevice_completePulls(GraphicsDevice *device, U64 fifId) {

	ListDevicePendingPull *pulls = &device->pullsInFlight[fifId];

	if(!pulls->length)
		return;

	for (U64 i = 0; i < pulls->length; ++i) {

		DevicePendingPull *pull = &pulls->ptrNonConst[i];
		Bool ok = true;

		//A lost device wrote nothing, so the pull is dropped rather than handing on whatever the readback held: a
		// stream hears that it failed, the other callbacks never fire.

		if(AtomicI64_load(&device->lossReported)) {

			if(pull->stream && pull->streamCallback)
				pull->streamCallback(pull->resource, false, pull->context);

			Buffer_free(&pull->textureData, GraphicsDevice_getAlloc(device));
			RefPtr_dec(&pull->resource);
			RefPtr_dec(&pull->stagingReadback);
			RefPtr_dec(&pull->stream);
			continue;
		}

		//The union member that's live follows from the destination: a pull with a stream uses streamCallback,
		//otherwise cpuData owners use callback and the rest textureCallback

		const TypeId typeId = pull->resource->refPtrType->typeId;

		const Bool ownsCpuData =
			typeId == (TypeId) EGraphicsTypeId_DeviceBuffer || typeId == (TypeId) EGraphicsTypeId_DeviceTexture;

		//Each pull reads the ring it was recorded into, which isn't necessarily the device's current one

		const U8 *mapped = DeviceBufferRef_ptr(pull->stagingReadback)->resource.mappedMemoryExt;
		const U8 *src = mapped + pull->stagingOffset;

		if(typeId == (TypeId) EGraphicsTypeId_DeviceBuffer) {

			DeviceBuffer *buffer = DeviceBufferRef_ptr(pull->resource);
			const U64 start = pull->range.buffer.startRange;
			const U64 len = pull->range.buffer.endRange - start;

			//A stream destination takes the region straight out of the readback, so nothing the size of the
			//resource has to be resident. The write is the only step here that can fail, which is why a
			// stream pull reports whether it landed and a cpuData pull has nothing to report.

			if (pull->stream) {

				OxStream *stream = RefPtr_data(pull->stream, OxStream);
				Error err = Error_none();

				ok = stream->write(
					stream, pull->streamOffset, len, Buffer_createRefConst(src, len),
					GraphicsDevice_getAlloc(device), &err
				);
			}

			else Buffer_memcpy(
				Buffer_createRef(buffer->cpuData.ptrNonConst + start, len),
				Buffer_createRefConst(src, len)
			);
		}

		else {

			const TextureRange range = pull->range.texture;

			U64 regionRow, rows, fullRow, fullRows, xOff, yRow;
			GraphicsDevice_pullRowMeasures(pull->resource, &range, &regionRow, &rows, &fullRow, &fullRows, &xOff, &yRow);

			const U16 z = range.startRange[2];

			//De-pitch the backend's row stride back into the tight full texture rows cpuData uses,
			// at the region's offsets; all row measures are block rows for compressed formats

			if (pull->stream) {

				OxStream *stream = RefPtr_data(pull->stream, OxStream);
				Error err = Error_none();
				U64 at = pull->streamOffset;

				for(U64 k = 0; k < TextureRange_length(range) && ok; ++k)
					for(U64 j = 0; j < rows && ok; ++j) {

						ok = stream->write(
							stream, at, regionRow,
							Buffer_createRefConst(src + pull->rowPitch * (j + k * rows), regionRow),
							GraphicsDevice_getAlloc(device), &err
						);

						at += regionRow;
					}
			}

			else if (ownsCpuData) {

				DeviceTexture *texture = DeviceTextureRef_ptr(pull->resource);

				for(U64 k = 0; k < TextureRange_length(range); ++k)
					for(U64 j = 0; j < rows; ++j)
						Buffer_memcpy(
							Buffer_createRef(
								texture->cpuData.ptrNonConst + fullRow * (yRow + j + (z + k) * fullRows) + xOff,
								regionRow
							),
							Buffer_createRefConst(src + pull->rowPitch * (j + k * rows), regionRow)
						);
			}

			//Render targets have no cpuData, so the region is handed to the callback as an owned tight buffer

			else {

				//The destination was allocated when the pull was queued, so completion can't fail anymore

				for(U64 k = 0; k < TextureRange_length(range); ++k)
					for(U64 j = 0; j < rows; ++j)
						Buffer_memcpy(
							Buffer_createRef(pull->textureData.ptrNonConst + regionRow * (j + k * rows), regionRow),
							Buffer_createRefConst(src + pull->rowPitch * (j + k * rows), regionRow)
						);

				if(pull->textureCallback)
					pull->textureCallback(pull->resource, &pull->textureData, pull->context);

				Buffer_free(&pull->textureData, GraphicsDevice_getAlloc(device));
			}
		}

		//Reported alongside the callback, which is optional, since a readback that quietly wrote nothing is
		//worse than a loud one.

		if(pull->stream && !ok) {

			const U64 folded = GraphicsDevice_logThrottled(
				device, EGraphicsDeviceMessage_PullStreamFailed, 1 * SECOND
			);

			if(folded)
				Log_errorLnx("A pull could not write to its stream (%"PRIu64" since the last report)", folded);
		}

		//textureCallback shares the union and already fired inside the render target branch above

		if(pull->stream) {
			if(pull->streamCallback)
				pull->streamCallback(pull->resource, ok, pull->context);
		}

		else if(ownsCpuData && pull->callback)
			pull->callback(pull->resource, pull->context);

		RefPtr_dec(&pull->resource);
		RefPtr_dec(&pull->stagingReadback);
		RefPtr_dec(&pull->stream);
	}

	ListDevicePendingPull_clear(pulls, NULL);
	AllocationBuffer_freeAll(&device->stagingReadbackAllocations[fifId]);
}

//Records the queued pulls into the command buffer, after the frame's own commands so they see its results.
//Called by the backends at the end of GraphicsDevice_submitCommands.

Bool GraphicsDeviceRef_flushPendingPulls(GraphicsDeviceRef *deviceRef, void *commandBuffer, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(!device->pendingPulls.length)
		return s_uccess;

	//Total readback memory needed; texture rows are conservatively padded to D3D12's 256 byte row pitch and
	// every region begins at a 512 byte aligned placed footprint offset, which Vulkan doesn't mind either

	U64 needed = 0;

	for (U64 i = 0; i < device->pendingPulls.length; ++i) {

		const DevicePendingPull *pull = &device->pendingPulls.ptr[i];
		U64 len;

		if(pull->resource->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer)
			len = pull->range.buffer.endRange - pull->range.buffer.startRange;

		else {

			U64 rowBytes, rows;
			GraphicsDevice_pullRowMeasures(pull->resource, &pull->range.texture, &rowBytes, &rows, NULL, NULL, NULL, NULL);

			const U64 pitch = (rowBytes + 255) &~ 255;
			len = pitch * rows * TextureRange_length(pull->range.texture);
		}

		needed += ((len + 511) &~ 511) + 512;
	}

	if(!device->stagingReadback)
		gotoIfError3(clean, GraphicsDeviceRef_resizeStagingReadbackBuffer(deviceRef, needed * 3, e_rr));

	AllocationBuffer *allocations = &device->stagingReadbackAllocations[device->fifId];
	const U8 *base = DeviceBufferRef_ptr(device->stagingReadback)->resource.mappedMemoryExt;

	for (U64 i = 0; i < device->pendingPulls.length; ++i) {

		DevicePendingPull pull = device->pendingPulls.ptr[i];
		const Bool isBuffer = pull.resource->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer;

		U64 len;
		U64 pitch = 0;

		if(isBuffer)
			len = pull.range.buffer.endRange - pull.range.buffer.startRange;

		else {

			U64 rowBytes, rows;
			GraphicsDevice_pullRowMeasures(pull.resource, &pull.range.texture, &rowBytes, &rows, NULL, NULL, NULL, NULL);

			pitch = (rowBytes + 255) &~ 255;
			len = pitch * rows * TextureRange_length(pull.range.texture);
		}

		const AllocationBufferAllocate allocation = (AllocationBufferAllocate) {
			.allocationBuffer = allocations,
			.alignment = 512,
			.alloc = alloc
		};

		const U8 *location = NULL;

		if (!AllocationBuffer_allocateBlock(&allocation, len, &location, NULL)) {

			//Grown like the upload staging buffer, after which the allocation has to succeed

			const U64 prevSize = DeviceBufferRef_ptr(device->stagingReadback)->resource.size;
			const U64 newSize = GraphicsDeviceRef_stagingSizeFor(deviceRef, prevSize, needed);

			if(!newSize)
				retError(clean, Error_outOfBounds(
					0, needed, device->info.capabilities.maxBufferSize / 3,
					"GraphicsDeviceRef_flushPendingPulls() readback doesn't fit a third of the largest staging buffer"
				));

			gotoIfError3(clean, GraphicsDeviceRef_resizeStagingReadbackBuffer(deviceRef, newSize, e_rr));

			allocations = &device->stagingReadbackAllocations[device->fifId];
			base = DeviceBufferRef_ptr(device->stagingReadback)->resource.mappedMemoryExt;

			const AllocationBufferAllocate retry = (AllocationBufferAllocate) {
				.allocationBuffer = allocations,
				.alignment = 512,
				.alloc = alloc
			};

			gotoIfError3(clean, AllocationBuffer_allocateBlock(&retry, len, &location, e_rr));
		}

		pull.stagingOffset = (U64) (location - base);
		pull.rowPitch = isBuffer ? len : pitch;

		if(isBuffer) {
			gotoIfError3(clean, DeviceBufferRef_pullExt(
				commandBuffer, deviceRef, pull.resource,
				pull.range.buffer.startRange, len, pull.stagingOffset, e_rr
			));
		}

		else {

			U64 backendPitch = pull.rowPitch;

			gotoIfError3(clean, DeviceTextureRef_pullExt(
				commandBuffer, deviceRef, pull.resource, &pull.range.texture, pull.stagingOffset, &backendPitch, e_rr
			));

			pull.rowPitch = backendPitch;
		}

		//The pull keeps the ring it was recorded into alive until completion, since a grow swaps the device's ring

		pull.stagingReadback = device->stagingReadback;

		gotoIfError3(clean, ListDevicePendingPull_pushBack(&device->pullsInFlight[device->fifId], pull, alloc, e_rr));
		RefPtr_inc(device->stagingReadback);        //Owned by the in flight entry just pushed

		//Ownership of the refs and the destination buffer moved to the in flight list.
		//Everything released by the loop under clean has to be cleared here, or it is released twice.

		device->pendingPulls.ptrNonConst[i].resource = NULL;
		device->pendingPulls.ptrNonConst[i].stream = NULL;
		device->pendingPulls.ptrNonConst[i].textureData = Buffer_createNull();
	}

clean:

	//Anything that didn't make it into the in flight list still owns its ref and destination buffer

	for(U64 i = 0; i < device->pendingPulls.length; ++i) {
		RefPtr_dec(&device->pendingPulls.ptrNonConst[i].resource);
		RefPtr_dec(&device->pendingPulls.ptrNonConst[i].stream);
		Buffer_free(&device->pendingPulls.ptrNonConst[i].textureData, alloc);
	}

	ListDevicePendingPull_clear(&device->pendingPulls, NULL);
	return s_uccess;
}

//Every exit path clears the queue, the failing ones included: a borrowed queue that outlived this call would
// be read by a flush after the lender had freed it.

Bool GraphicsDeviceRef_submitCommandsJob(
	GraphicsDeviceRef *deviceRef,
	const ListCommandListRef *commandLists,
	const ListSwapchainRef *swapchains,
	F32 deltaTime,
	F32 time,
	JobQueue *uploadQueue,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!deviceRef)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_submitCommandsJob()::deviceRef is required"));

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	device->uploadJobQueue = uploadQueue;

	s_uccess = GraphicsDeviceRef_submitCommands(deviceRef, commandLists, swapchains, deltaTime, time, e_rr);

	device->uploadJobQueue = NULL;

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_submitCommands(
	GraphicsDeviceRef *deviceRef,
	const ListCommandListRef *commandLists,
	const ListSwapchainRef *swapchains,
	F32 deltaTime,
	F32 time,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = NULL;
	SpinLock *lockPtr = NULL;
	ELockAcquire deviceAcq = ELockAcquire_Invalid;
	U64 firstLock = 0;
	Bool frameStarted = false;

	//Validation

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_submitCommands()::deviceRef is required"));

	if(swapchains && swapchains->length > sizeof(((CBufferData*)NULL)->swapchains) / 8)
		retError(clean, Error_invalidParameter(
			2, 1, "GraphicsDeviceRef_submitCommands()::swapchains.length is limited to 16"
		));

	device = GraphicsDeviceRef_ptr(deviceRef);

	//A lost device runs nothing more, and a driver may not say so again (a lost device's waits can succeed), so the
	// loss already seen is what refuses the submit.

	if(AtomicI64_load(&device->lossReported))
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_submitCommands() the device was lost"));

	deviceAcq = SpinLock_lock(&device->lock, U64_MAX);

	if(deviceAcq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_submitCommands() couldn't acquire device lock"));

	firstLock = device->currentLocks.length;
	ELockAcquire acq = ELockAcquire_Invalid;

	//Empty lists are allowed only while uploads or pulls are pending; that submit only moves the data

	if (
		(!swapchains || !swapchains->length) &&
		(!commandLists || !commandLists->length) &&
		!device->pendingResources.length &&
		!device->pendingPulls.length
	)
		retError(clean, Error_invalidOperation(
			0, "GraphicsDeviceRef_submitCommands()::swapchains, commandLists, pending resources or pending pulls are required"
		));

	//Validate command lists

	for(U64 i = 0; i < (!commandLists ? 0 : commandLists->length); ++i) {

		CommandListRef *cmdRef = commandLists->ptr[i];

		if(!cmdRef || cmdRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_CommandList)
			retError(clean, Error_nullPointer(1, "GraphicsDeviceRef_submitCommands()::commandLists[i] is required"));

		CommandList *cmd = CommandListRef_ptr(cmdRef);

		if(cmd->device != deviceRef)
			retError(clean, Error_unsupportedOperation(
				0, "GraphicsDeviceRef_submitCommands()::commandLists[i]'s device and the current device are different"
			));

		//A list lock another thread holds means that thread is recording the list, so the submit refuses
		// it instead of waiting while holding device->lock.

		lockPtr = &cmd->lock;
		acq = SpinLock_lock(lockPtr, 0);

		if(acq == ELockAcquire_TimedOut) {
			lockPtr = NULL;
			retError(clean, Error_invalidState(
				3, "GraphicsDeviceRef_submitCommands()::commandLists[i] is being recorded on another thread"
			));
		}

		if(acq < ELockAcquire_Success) {
			lockPtr = NULL;
			retError(clean, Error_invalidState(1, "GraphicsDeviceRef_submitCommands()::commandLists[i] couldn't be acquired"));
		}

		if(acq == ELockAcquire_Acquired)
			gotoIfError3(clean, ListSpinLockPtr_pushBack(&device->currentLocks, lockPtr, alloc, e_rr));

		lockPtr = NULL;

		if(cmd->state != ECommandListState_Closed)
			retError(clean, Error_invalidParameter(
				1, (U32) i, "GraphicsDeviceRef_submitCommands()::commandLists[i] wasn't closed properly"
			));
	}

	//A compaction MOVED a structure some TLAS had resolved, and none of the lists in this submit updates
	//that TLAS. Letting it through would trace against a structure released when the frame completes, which
	//shows up as missing geometry and a FASTER frame rather than as a fault. Refuse instead.
	//
	//The question is asked of the RECORDINGS being submitted rather than of a flag set while recording, so
	//a list recorded once and submitted many times answers for every one of those submits, and a list that
	//is recorded and never submitted answers for none.
	//
	//Says nothing about a device memory TLAS, which is the caller's; see CommandListRef_compactBLASExt.

	for (U64 i = 0; i < device->liveTlases.length; ++i) {

		TLASRef *tlasRef = (TLASRef*) device->liveTlases.ptr[i];
		const TLAS *tlas = TLASRef_ptr(tlasRef);

		//The structure the compaction moved is released when the submit holding the copy completes, so this
		// TLAS is still valid for THAT submit. Anything after it would be tracing released memory.

		if(!TLAS_hasFlag(tlas, ETLASFlag_AddressesStale) || tlas->staleAtSubmitId >= device->submitId)
			continue;

		Bool updated = false;

		for(U64 j = 0; !updated && j < (!commandLists ? 0 : commandLists->length); ++j) {

			CommandListRef *listRef = commandLists->ptr[j];

			if(listRef && listRef->refPtrType->typeId == (TypeId) EGraphicsTypeId_CommandList)
				updated = CommandList_updatesTLAS(CommandListRef_ptr(listRef), tlasRef);
		}

		if(!updated)
			retError(clean, Error_invalidState(
				0,
				"GraphicsDeviceRef_submitCommands() a BLAS was compacted out from under a TLAS that still "
				"holds its old address, and no list in this submit updates it"
			));
	}

	for (U64 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

		SwapchainRef *swapchainRef = swapchains->ptr[i];

		for(U64 j = 0; j < i; ++j)
			if(swapchainRef == swapchains->ptr[j])
				retError(clean, Error_invalidParameter(
					2, 2, "GraphicsDeviceRef_submitCommands()::swapchains[i] is duplicated"
				));

		if(!swapchainRef || swapchainRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_Swapchain)
			retError(clean, Error_nullPointer(2, "GraphicsDeviceRef_submitCommands()::swapchains[i] is required"));

		Swapchain *swapchaini = SwapchainRef_ptr(swapchainRef);

		if(swapchaini->base.resource.device != deviceRef)
			retError(clean, Error_unsupportedOperation(
				1, "GraphicsDeviceRef_submitCommands()::swapchains[i]'s device and the current device are different"
			));

		lockPtr = &swapchaini->lock;
		acq = SpinLock_lock(lockPtr, U64_MAX);

		if(acq < ELockAcquire_Success) {

			lockPtr = NULL;

			retError(clean, Error_invalidState(
				2, "GraphicsDeviceRef_submitCommands()::swapchains[i] couldn't acquire lock"
			));
		}

		if(acq == ELockAcquire_Acquired)
			gotoIfError3(clean, ListSpinLockPtr_pushBack(&device->currentLocks, lockPtr, alloc, e_rr));

		lockPtr = NULL;

		//Validate if the swapchain with a different version is bound, if yes, we have a stale cmdlist

		for (U64 j = 0; j < (!commandLists ? 0 : commandLists->length); ++j) {

			CommandListRef *cmdRef = commandLists->ptr[j];
			CommandList *cmd = CommandListRef_ptr(cmdRef);

			for(U64 k = 0; k < cmd->activeSwapchains.length; ++k) {

				DeviceResourceVersion vK = cmd->activeSwapchains.ptr[k];

				if(vK.resource == swapchainRef && vK.version != swapchaini->versionId)
					retError(clean, Error_invalidState(
						0, "GraphicsDeviceRef_submitCommands()::swapchains[i] has outdated commands in submitted command list"
					));
			}
		}
	}

	//Lock all resources linked to command lists

	for(U64 i = 0; i < device->pendingResources.length; ++i) {

		WeakRefPtr *res = device->pendingResources.ptr[i];

		EGraphicsTypeId id = (EGraphicsTypeId) res->refPtrType->typeId;

		switch (id) {

			case EGraphicsTypeId_DeviceBuffer:
				lockPtr = &DeviceBufferRef_ptr(res)->lock;
				break;

			case EGraphicsTypeId_DeviceTexture:
				lockPtr = &DeviceTextureRef_ptr(res)->lock;
				break;

			default:
				retError(clean, Error_unimplemented(
					0, "GraphicsDeviceRef_submitCommands() pendingResources contains unsupported type"
				));
		}

		if(!lockPtr)
			continue;

		acq = SpinLock_lock(lockPtr, U64_MAX);

		if(acq < ELockAcquire_Success) {
			lockPtr = NULL;
			retError(clean, Error_invalidState(2, "GraphicsDeviceRef_submitCommands() couldn't acquire resource"));
		}

		if(acq == ELockAcquire_Acquired)
			gotoIfError3(clean, ListSpinLockPtr_pushBack(&device->currentLocks, lockPtr, alloc, e_rr));

		lockPtr = NULL;
	}

	//We start counting from 1, since implementation might set fence to 0 as init.
	//We don't want a possible deadlock there.

	device->fifId = device->submitId % device->framesInFlight;
	++device->submitId;
	frameStarted = true;

	//Fill in the per frame globals

	Ns now = Time_now();

	CBufferData data = (CBufferData) {
		.frameId = (U32) device->submitId,
		.time = device->firstSubmit ? (F32) ((F64) (now - device->firstSubmit) / SECOND) : 0,
		.deltaTime = device->firstSubmit ? (F32) ((F64) (now - device->lastSubmit) / SECOND) : 0,
		.swapchainCount = (U32) (!swapchains ? 0 : swapchains->length)
	};

	if (deltaTime >= 0) {
		data.deltaTime = deltaTime;
		data.time = time;
	}

	//Submit impl should also set the swapchains and process all command lists and swapchains.
	//This is not present here because the API impl is the one in charge of how it is threaded.

	gotoIfError3(clean, GraphicsDevice_submitCommandsExt(deviceRef, commandLists, swapchains, &data, e_rr));

	//Add resources from command lists to resources in flight

	for (U64 j = 0; j < (!commandLists ? 0 : commandLists->length); ++j) {

		CommandListRef *cmdRef = commandLists->ptr[j];
		CommandList *cmd = CommandListRef_ptr(cmdRef);

		for(U64 i = 0; i < cmd->resources.list.length; ++i) {

			RefPtr *ptr = cmd->resources.list.ptr[i];

			if(GraphicsDevice_isInFlight(device, ptr))
				continue;

			gotoIfError3(clean, GraphicsDevice_addInFlight(device, ptr, alloc, e_rr));
			RefPtr_inc(ptr);
		}
	}

	//Ensure our next fence value is used

	device->lastSubmit = Time_now();

	if(!device->firstSubmit)
		device->firstSubmit = device->lastSubmit;

	device->pendingBytes = 0;
	device->pendingPrimitives = 0;

clean:

	//Any failure, since a loss can surface at any of the waits and calls above; a device that is not lost reports
	// nothing.

	if(!s_uccess && device)
		GraphicsDeviceRef_reportLoss(deviceRef);

	//A frame that failed without a loss after its breadcrumbs started is never the one a later loss is blamed on.
	//breadcrumbSubmit says whether they started: it only names this submit once the backend began the frame.

	if (
		!s_uccess && frameStarted && device->breadcrumbs &&
		device->breadcrumbSubmit[device->fifId] == device->submitId &&
		!AtomicI64_load(&device->lossReported)
	)
		device->breadcrumbFailedFrames |= (U64) 1 << device->fifId;

	if(lockPtr)
		SpinLock_unlock(lockPtr);

	if(deviceAcq >= ELockAcquire_Success) {

		for(U64 i = device->currentLocks.length; i > firstLock; --i)
			SpinLock_unlock(device->currentLocks.ptr[i - 1]);

		ListSpinLockPtr_resize(&device->currentLocks, firstLock, alloc, NULL);

		if(deviceAcq == ELockAcquire_Acquired)
			SpinLock_unlock(&device->lock);
	}

	return s_uccess;
}

U64 GraphicsDeviceRef_getMemoryBudget(GraphicsDeviceRef *deviceRef, Bool isDeviceLocal) {

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_GraphicsDevice)
		return U64_MAX;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(device->info.type != EGraphicsDeviceType_Dedicated && isDeviceLocal)
		return 0;

	return GraphicsDevice_getMemoryBudgetExt(device, isDeviceLocal);
}

U64 GraphicsDeviceRef_getMemoryLimit(GraphicsDeviceRef *deviceRef, Bool isDeviceLocal) {

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_GraphicsDevice)
		return U64_MAX;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(device->info.type != EGraphicsDeviceType_Dedicated && isDeviceLocal)
		return 0;

	return GraphicsDevice_getMemoryLimitExt(device, isDeviceLocal);
}

Bool GraphicsDeviceRef_forbidOverBudgetFallback(GraphicsDeviceRef *deviceRef, Bool forbid, Error *e_rr) {

	Bool s_uccess = true;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(
			0, "GraphicsDeviceRef_forbidOverBudgetFallback()::deviceRef is required and has to be a GraphicsDevice"
		));

	AtomicI64 *count = &GraphicsDeviceRef_ptr(deviceRef)->noOverBudgetFallback;

	if(forbid) {
		AtomicI64_inc(count);
		goto clean;
	}

	//Never below zero, so a give back without a take (or one twice) cannot forbid the fallback later

	for(I64 now = AtomicI64_load(count); now > 0; now = AtomicI64_load(count))
		if(AtomicI64_cmpStore(count, now, now - 1) == now)
			break;

clean:
	return s_uccess;
}

Bool GraphicsDevice_logOnce(GraphicsDevice *device, EGraphicsDeviceMessage message) {

	if(!device)
		return false;

	//Fetch or returns the PREVIOUS bits, so the first caller sees the bit clear and everyone after sees it set

	return !(AtomicI64_or(&device->runtimeMessages, (I64) message) & (I64) message);
}

U64 GraphicsDevice_logThrottled(GraphicsDevice *device, EGraphicsDeviceMessage message, Ns interval) {

	if(!device)
		return 0;

	//The state is indexed by the message's BIT POSITION, so anything that is not a single known bit has no
	// slot and is reported every time rather than silently never.

	U64 bit = (U64) message;

	if(!bit || (bit & (bit - 1)))
		return 1;

	U8 slot = 0;

	while(bit > 1) {
		bit >>= 1;
		++slot;
	}

	if(slot >= EGraphicsDeviceMessage_Bits)
		return 1;

	AtomicI64_inc(&device->logFolded[slot]);

	const Ns now = Time_now();
	const I64 last = AtomicI64_load(&device->logLast[slot]);

	if(last && (Ns) last + interval > now)
		return 0;

	//Whoever claims the window reports; everyone else folds into the next one.

	if(AtomicI64_cmpStore(&device->logLast[slot], last, (I64) now) != last)
		return 0;

	return (U64) AtomicI64_store(&device->logFolded[slot], 0);
}

//midSubmit is the flush that splits a submit still being recorded: submitId already counts that submit, so it is
// not complete, and its frame in flight (fifId) keeps what it holds until the submit's own fence proves it done.

static Bool GraphicsDeviceRef_waitIntern(GraphicsDeviceRef *deviceRef, Bool midSubmit, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_wait()::deviceRef is required"));

	device = GraphicsDeviceRef_ptr(deviceRef);

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(0, "GraphicsDeviceRef_wait() device's lock couldn't be acquired"));

	//A lost device runs nothing more, so what it had in flight is released as if it completed; otherwise every
	// resource a submit held at the loss leaks at device free. The wait still fails.

	if(!GraphicsDeviceRef_waitExt(deviceRef, e_rr)) {

		s_uccess = false;
		GraphicsDeviceRef_reportLoss(deviceRef);

		if(!AtomicI64_load(&device->lossReported))
			goto clean;
	}

	//The device is idle (or lost), so every submit recorded so far has finished.
	//Mid submit that excludes the submit being recorded, which only had its commands up to the flush executed.

	device->completedSubmitId = midSubmit && device->submitId ? device->submitId - 1 : device->submitId;

	//What the flush thresholds counted has executed, so they count from zero again; otherwise every upload or build
	// after the first flush of a submit would flush again.

	if(midSubmit) {
		device->pendingBytes = 0;
		device->pendingPrimitives = 0;
	}

	for (U64 i = 0; i < device->framesInFlight; ++i) {

		HashSetRefPtr *inFlight = &device->resourcesInFlight[i];

		//The submit being recorded keeps its references: what it holds can still be in use on the CPU by the caller
		// that triggered the flush (a pending buffer whose last reference is this list, a BLAS mid build).
		//Only internal buffers nothing else references can go, which are the temporary staging buffers.
		//The commands that read them have run, and releasing them is what bounds memory over a long upload.
		//Its staging ring is reset for the same reason: the copies out of it have executed.
		//Its readbacks are recorded after every command, so a flush never has any of this submit's to complete.

		if(midSubmit && i == device->fifId) {

			for (U64 j = inFlight->list.length; j > 0; --j) {

				RefPtr *res = inFlight->list.ptrNonConst[j - 1];

				if (
					res->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceBuffer ||
					!(DeviceBufferRef_ptr(res)->resource.flags & EGraphicsResourceFlag_InternalWeakDeviceRef) ||
					AtomicI64_load(&res->refCount) != 1
				)
					continue;

				//Walking down, the entry swapped into the hole was already visited.

				gotoIfError3(clean, HashSetRefPtr_eraseSwap(inFlight, j - 1, &res, e_rr));
				RefPtr_dec(&res);
			}

			AllocationBuffer_freeAll(&device->stagingAllocations[i]);
			continue;
		}

		//Release resources that were in flight.
		//This might cause resource deletions because we might be the last one releasing them.
		//For example temporary staging resources are released this way.

		gotoIfError3(clean, GraphicsDevice_clearInFlight(device, (U8) i, e_rr));

		//Release all allocations of buffer that was in flight

		AllocationBuffer_freeAll(&device->stagingAllocations[i]);

		//Waiting proves every frame completed, so all recorded readbacks can land and report now

		GraphicsDevice_completePulls(device, i);
	}

clean:

	if(!s_uccess && device)
		GraphicsDeviceRef_reportLoss(deviceRef);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

Bool GraphicsDeviceRef_wait(GraphicsDeviceRef *deviceRef, Error *e_rr) {
	return GraphicsDeviceRef_waitIntern(deviceRef, false, e_rr);
}

Bool GraphicsDeviceRef_waitFlush(GraphicsDeviceRef *deviceRef, Error *e_rr) {
	return GraphicsDeviceRef_waitIntern(deviceRef, true, e_rr);
}

//The backend waits for the frame's own fence and reads its timestamps back, then its pulls land.
//completedSubmitId doesn't decide whether to wait: a frame a full wait completed still has its timestamps to read, and
// the fence of a finished frame answers at once.

Bool GraphicsDeviceRef_waitFrame(GraphicsDeviceRef *deviceRef, U64 submitId, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_waitFrame()::deviceRef is required"));

	device = GraphicsDeviceRef_ptr(deviceRef);

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(0, "GraphicsDeviceRef_waitFrame() device's lock couldn't be acquired"));

	if(!submitId || submitId > device->submitId)
		retError(clean, Error_outOfBounds(
			1, submitId, device->submitId, "GraphicsDeviceRef_waitFrame()::submitId must name a submit made on the device"
		));

	//The first submit into the frame's slot after it waited for it, completed its pulls and read its timestamps; the
	// frame is known complete either way

	if(device->submitId - submitId < device->framesInFlight) {

		const U8 fifId = (U8) ((submitId - 1) % device->framesInFlight);

		//As for GraphicsDeviceRef_wait: a wait that failed may have found the device lost

		if(!GraphicsDeviceRef_waitFrameExt(deviceRef, submitId, e_rr)) {
			GraphicsDeviceRef_reportLoss(deviceRef);
			s_uccess = false;
			goto clean;
		}

		GraphicsDevice_noteReadbackUse(device, fifId);
		GraphicsDevice_completePulls(device, fifId);
	}

	if(submitId > device->completedSubmitId)
		device->completedSubmitId = submitId;

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

//completedSubmitId isn't asked either (GraphicsDeviceRef_waitFrame): the fence of the frame's slot answers

Bool GraphicsDeviceRef_frameDone(GraphicsDeviceRef *deviceRef, U64 submitId, Bool *done, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_frameDone()::deviceRef is required"));

	if(!done)
		retError(clean, Error_nullPointer(2, "GraphicsDeviceRef_frameDone()::done is required"));

	device = GraphicsDeviceRef_ptr(deviceRef);

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(0, "GraphicsDeviceRef_frameDone() device's lock couldn't be acquired"));

	if(!submitId || submitId > device->submitId)
		retError(clean, Error_outOfBounds(
			1, submitId, device->submitId, "GraphicsDeviceRef_frameDone()::submitId must name a submit made on the device"
		));

	*done = device->submitId - submitId >= device->framesInFlight || GraphicsDeviceRef_frameDoneExt(deviceRef, submitId);

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

Bool GraphicsDeviceRef_setWaitSpin(GraphicsDeviceRef *deviceRef, Ns spin, Error *e_rr) {

	Bool s_uccess = true;

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_setWaitSpin()::deviceRef is required"));

	if(spin > SECOND)
		retError(clean, Error_outOfBounds(1, spin, SECOND, "GraphicsDeviceRef_setWaitSpin()::spin is limited to 1s"));

	AtomicI64_store(&GraphicsDeviceRef_ptr(deviceRef)->waitSpin, (I64) spin);

clean:
	return s_uccess;
}

const Allocator *GraphicsDevice_getAlloc(const GraphicsDevice *device) {
	return device ? GraphicsInstanceRef_ptr(device->instance)->alloc : NULL;
}

const Allocator *GraphicsDeviceRef_getAlloc(GraphicsDeviceRef *device) {
	return GraphicsDevice_getAlloc(GraphicsDeviceRef_ptr(device));
}

const GraphicsObjectTypes *GraphicsDevice_getTypes(const GraphicsDevice *device) {
	return device ? &GraphicsInstanceRef_ptr(device->instance)->types : NULL;
}

const GraphicsObjectTypes *GraphicsDeviceRef_getTypes(GraphicsDeviceRef *device) {
	return GraphicsDevice_getTypes(GraphicsDeviceRef_ptr(device));
}

//Both counters are written under the device lock by a submit or a wait, so the reads take that lock too.

static U64 GraphicsDeviceRef_getCounter(GraphicsDeviceRef *deviceRef, Bool completed) {

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		return 0;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return 0;

	const U64 counter = completed ? device->completedSubmitId : device->submitId;

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return counter;
}

U64 GraphicsDeviceRef_getSubmitId(GraphicsDeviceRef *deviceRef) {
	return GraphicsDeviceRef_getCounter(deviceRef, false);
}

U64 GraphicsDeviceRef_getCompletedSubmitId(GraphicsDeviceRef *deviceRef) {
	return GraphicsDeviceRef_getCounter(deviceRef, true);
}

Bool GraphicsDeviceRef_listShaderTargets(
	GraphicsDeviceRef *deviceRef, const Allocator *alloc, ListCharString *result, Error *e_rr
) {

	Bool s_uccess = true;

	if(!deviceRef || !result)
		retError(clean, Error_nullPointer(!deviceRef ? 0 : 2, "GraphicsDeviceRef_listShaderTargets() requires both"));

	if(result->ptr)
		retError(clean, Error_invalidParameter(
			2, 0, "GraphicsDeviceRef_listShaderTargets()::result isn't empty, may indicate memleak"
		));

	gotoIfError3(clean, GraphicsDeviceRef_listShaderTargetsExt(deviceRef, alloc, result, e_rr));

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_selectShaderTarget(GraphicsDeviceRef *deviceRef, const CharString *name, Error *e_rr) {

	Bool s_uccess = true;

	if(!deviceRef)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_selectShaderTarget()::deviceRef is required"));

	gotoIfError3(clean, GraphicsDeviceRef_selectShaderTargetExt(deviceRef, name, e_rr));

clean:
	return s_uccess;
}
