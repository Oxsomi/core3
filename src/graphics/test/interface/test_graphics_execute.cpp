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

//graphics/test/interface/test_graphics_execute.cpp

//Submission and real GPU execution modules: submit state machine, memory upkeep, execution
// with readback round trips and acceleration structures (16, 28, 29, 30).

//The shared helpers in terms of the handle types. Both C++ headers come BEFORE the block below: a
//standard header included after the C headers landed in oxc::c finds its guard already tripped and
//leaves its symbols in that namespace.

#include "test_graphics_shared.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and
//so cannot be reached through the c namespace.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/string_base.h"
	#include "types/container/buffer.h"
	#include "types/container/texture_format.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_registers.h"
	#include "platforms/logx.h"
	#include "platforms/platform.h"
	#include "graphics/generic/blas.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/depth_stencil.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/instance.h"
	#include "graphics/generic/opacity_micromap.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/tlas.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc::c;
using namespace oxc::gfxtest;

//Same namespace the C headers landed in, so the definitions here match the declarations in
//test_graphics_shared.h and the macros in those headers still expand to names that resolve.

// -- 16. Submit ------------------------------------------------------------------

//Submit is the only path that reaches GraphicsDevice_rebindDescriptors, which binds the descriptor tables and the
// globals constant buffer for the frame.
//On Vulkan without VK_KHR_push_descriptor that's also the path that allocates and binds the emulated per frame set,
// so nothing else in the suite exercises it.
//An empty but closed command list is enough, since the descriptors are bound before any recorded command is replayed.

extern "C" void Test_graphicsSubmit(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/submit");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	oxc::gfx::CommandList commandList;

	if(!Test_assert(t, "create", dev.createCommandList(2 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	Test_assert(t, "begin", commandList.begin(true, e_rr));
	Test_assert(t, "stateOpen", commandList.data()->state == ECommandListState_Open);
	Test_assert(t, "beginTwice", !commandList.begin(true, nullptr));
	Test_assert(t, "end", commandList.end(e_rr));
	Test_assert(t, "stateClosed", commandList.data()->state == ECommandListState_Closed);

	//Nothing to submit at all is the one combination that has to be refused.
	//A null device is not something a handle can hold, so that one stays on the C entry point.

	Test_assert(t, "submitNothing", !dev.submit({}, {}, 0, 0, nullptr));
	Test_assert(t, "submitNullDevice", !GraphicsDeviceRef_submitCommands(NULL, NULL, NULL, 0, 0, NULL));

	//Submitted twice so a second frame in flight is used, which is what picks a different emulated set.
	//The C form asserted that a ListCommandListRef could be built from the list as well; Device::submit
	//builds that list itself, so there is nothing left for that assert to have checked.

	Test_assert(t, "submit", dev.submit({ &commandList }, {}, 0, 0, e_rr));
	Test_assert(t, "submitAgain", dev.submit({ &commandList }, {}, 0, 0, e_rr));
	Test_assert(t, "wait", dev.wait(e_rr));
}

// -- 28. Memory budget, staging buffer and frame upkeep --------------------------

//Runs after submit on purpose: pendingResources has been flushed by then, which is what makes calling
// handleNextFrame without a real command buffer safe, and the staging buffer has actually seen use.

extern "C" void Test_graphicsDeviceMemory(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/memory");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	//The staging buffer, pendingResources, the lock and resourcesInFlight are the device's own frame
	//bookkeeping, which is what this module is about and is not something the handle layer exposes.

	GraphicsDevice *device = deviceOf(deviceRef);

	Test_assert(t, "budgetNullDevice", GraphicsDeviceRef_getMemoryBudget(NULL, false) == U64_MAX);
	Test_assert(t, "limitNullDevice", GraphicsDeviceRef_getMemoryLimit(NULL, true) == U64_MAX);

	const U64 shared = dev.getMemoryBudget(false);
	const U64 local = dev.getMemoryBudget(true);
	const U64 sharedLimit = dev.getMemoryLimit(false);
	const U64 localLimit = dev.getMemoryLimit(true);

	//Vulkan needs VK_EXT_memory_budget to report usage; without it (e.g. the Android emulator) skip the checks

	const Bool hasBudget =
		dev.api() != EGraphicsApi_Vulkan ||
		(dev.info().capabilities.flags.featuresExt & EVkGraphicsFeatures_MemoryBudget);

	if (hasBudget) {

		//WARP legitimately reports 0 in use, so only the error sentinel is wrong

		Test_assert(t, "budgetShared", shared != U64_MAX);

		//Non dedicated devices report 0 device local by contract, since everything is the same memory

		if(dev.info().type == EGraphicsDeviceType_Dedicated)
			Test_assert(t, "budgetLocalDedicated", local && local != U64_MAX);

		else Test_assert(t, "budgetLocalShared", !local);

		//The OS's budget: of shared memory reported and above what is in use, of video memory on a dedicated device
		// reported and at most the device's own, and 0 device local on a device without video memory like the usage

		Test_assert(t, "limitShared", sharedLimit != U64_MAX && sharedLimit > shared);

		if(dev.info().type == EGraphicsDeviceType_Dedicated)
			Test_assert(t, "limitLocalDedicated",
				localLimit && localLimit != U64_MAX && localLimit <= dev.info().capabilities.dedicatedMemory
			);

		else Test_assert(t, "limitLocalShared", !localLimit);
	}

	else oxc::Log::debugLn(
		*dev.alloc(), "-- GraphicsDevice/memory: Device can't report memory budget, skipping budget checks"
	);

	//The staging buffer can be resized at runtime; the size is aligned to three whole pages, one per frame

	Test_assert(t, "stagingNullDevice", !GraphicsDeviceRef_resizeStagingBuffer(NULL, 12288, NULL));
	Test_assert(t, "stagingExists", device->staging != NULL);

	const U64 oldSize = device->staging ? bufferOf(device->staging)->resource.size : 0;

	if(Test_assert(t, "stagingResize", GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 12288, &t->err)))
		Test_assert(t, "stagingResized",
			device->staging && bufferOf(device->staging)->resource.size == 12288
		);

	//Restored so later frames keep the size the device was tuned with at creation

	if(oldSize)
		Test_assert(t, "stagingRestore", GraphicsDeviceRef_resizeStagingBuffer(deviceRef, oldSize, &t->err));

	//A resize that can't be satisfied fails the resize, not the device: the replacement is built before the swap,
	// so the old staging buffer has to still be there and still be its old size.
	//A PiB stays comfortably impossible even on machines with TiBs of memory.

	Test_assert(t, "stagingResizeFailsSafe", !GraphicsDeviceRef_resizeStagingBuffer(deviceRef, PEBI, NULL));

	Test_assert(t, "stagingSurvivesFailure",
		device->staging && bufferOf(device->staging)->resource.size == oldSize
	);

	//Growth for an upload or readback is twice the size plus three times the need, and never past what the device
	// can create as one buffer.
	//The cap is the largest size whose thirds each align to 4096 within the largest buffer.
	//A need that does not fit a third of the cap is refused (0) instead of resized.

	{
		const U64 cap = ((dev.info().capabilities.maxBufferSize / 3) &~ (U64) 4095) * 3;

		if(Test_assert(t, "stagingCapUsable", cap >= 16 * MIBI)) {

			Test_assert(t, "stagingSizeForNull", !GraphicsDeviceRef_stagingSizeFor(NULL, 0, 1));

			Test_assert(t, "stagingSizeForGrows",
				GraphicsDeviceRef_stagingSizeFor(deviceRef, 4 * MIBI, MIBI) == 11 * MIBI
			);

			Test_assert(t, "stagingSizeForCapped", GraphicsDeviceRef_stagingSizeFor(deviceRef, cap, MIBI) == cap);

			Test_assert(t, "stagingSizeForCappedBig",
				GraphicsDeviceRef_stagingSizeFor(deviceRef, cap / 2 + MIBI, cap / 3) == cap
			);

			Test_assert(t, "stagingSizeForOverflow",
				GraphicsDeviceRef_stagingSizeFor(deviceRef, U64_MAX / 2, MIBI) == cap
			);

			Test_assert(t, "stagingSizeForFitsThird", GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3) == cap);
			Test_assert(t, "stagingSizeForTooBig", !GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3 + 1));
		}
	}

	//A resource over half a block gets a memory block sized to itself rather than one of twice its size, and that
	// block goes as soon as the resource does.
	//Sized past half of the LARGER block size, since which one applies depends on where the backend places it.

	{
		const U64 blockSize = device->blockSizeCpu > device->blockSizeGpu ? device->blockSizeCpu : device->blockSizeGpu;
		const U64 largeSize = blockSize / 2 + 64 * KIBI;

		oxc::gfx::DeviceBuffer large;

		if (Test_assert(t, "largeCreate", dev.createBuffer(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Large buffer", largeSize, large, nullptr, &t->err
		))) {

			const U32 blockId = large.data()->resource.blockId;
			const DeviceMemoryBlock *block = &device->allocator.blocks.ptr[blockId];
			const U64 blockBytes = Buffer_length(block->allocations.buffer);

			//Rounded up to the allocation's alignment at most, which is far below a block on every API

			Test_assert(t, "largeOwnBlock", block->isDedicated);
			Test_assert(t, "largeExactBlock", blockBytes >= largeSize && blockBytes < largeSize + 4 * MIBI);

			large.release();

			Test_assert(t, "largeBlockFreed",
				blockId >= device->allocator.blocks.length || !device->allocator.blocks.ptr[blockId].isActive
			);
		}
	}

	//handleNextFrame is a frame step the submit path drives, so it demands the device lock is already held

	Test_assert(t, "frameNullDevice", !GraphicsDeviceRef_handleNextFrame(NULL, NULL, NULL));
	Test_assert(t, "frameNeedsLock", !GraphicsDeviceRef_handleNextFrame(deviceRef, NULL, NULL));

	//After submit and wait nothing is pending, so no flush runs and no command buffer is needed

	Test_assert(t, "nothingPending", !device->pendingResources.length);

	if (!device->pendingResources.length) {

		const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

		Test_assert(t, "frameLocked", GraphicsDeviceRef_handleNextFrame(deviceRef, NULL, &t->err));
		Test_assert(t, "inFlightReleased", !device->resourcesInFlight[device->fifId].list.length);

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&device->lock);
	}
}

// -- 29. GPU execution -----------------------------------------------------------

//Everything before this only ever submitted empty command lists, so the backend replay of clears, copies, scope
// barriers and the initial data upload had never actually run on a device.
//pullRegion carries the results back, so the values the GPU wrote are asserted rather than just survived.

static void Test_pullCallback(void *resource, void *context) {
	(void) resource;
	++*(U32*) context;
}

//Render target pulls hand over an owned buffer; the callback inspects it without taking ownership

typedef struct TestTexturePull {
	U32 count;
	U32 expected, matching;
	U64 len;
} TestTexturePull;

static void Test_texturePullCallback(void *resource, void *dataPtr, void *context) {

	(void) resource;

	const Buffer *data = (const Buffer*) dataPtr;
	TestTexturePull *result = (TestTexturePull*) context;

	++result->count;
	result->len = data ? Buffer_length(*data) : 0;
	result->matching = 0;

	for(U64 i = 0; data && (i + 1) * 4 <= Buffer_length(*data); ++i)
		result->matching += ((const U32*) data->ptr)[i] == result->expected;
}

extern "C" void Test_graphicsGpuExecute(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/execute");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	const Allocator *alloc = Platform_instance->alloc;

	oxc::gfx::RenderTexture target;
	oxc::gfx::DeviceTexture texture;
	oxc::gfx::CommandList commandList;
	oxc::gfx::CommandList emptyList;

	const ImageRange all = { .levelId = U32_MAX, .layerId = U32_MAX };

	if(!Test_assert(t, "createTarget", dev.createRenderTexture(
		4, 4, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Execute target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	//With initial data, so the first submit also runs the staging upload for real

	Buffer texData = Buffer_createNull();
	Test_assert(t, "texData", Buffer_createEmptyBytes(4 * 4 * 4, alloc, &texData, &t->err));

	Test_assert(t, "createTexture", dev.createTexture(
		ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_CPUBacked, 4, 4, 1,
		"Execute texture", &texData, texture, nullptr, e_rr
	));

	Buffer_free(&texData, alloc);

	//A CPU backed buffer with a known pattern, so the pull below can prove the bytes made a real GPU round trip

	oxc::gfx::DeviceBuffer pattern;

	U8 patternData[32];

	for(U8 i = 0; i < 32; ++i)
		patternData[i] = i;

	Buffer patternRef = Buffer_createRefConst(patternData, sizeof(patternData));

	Test_assert(t, "createPattern", dev.createBufferData(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked,
		"Execute pattern buffer", &patternRef, pattern, nullptr, e_rr
	));

	if(texture && Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr))) {

		Test_assert(t, "begin", commandList.begin(true, e_rr));

		//Clear in one scope, copy in the next, so the cross scope barrier is replayed too

		{
			oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
			Test_assert(t, "clearScope", (Bool) scope);

			Test_assert(t, "clear", scope.clearImagef(
				F32x4_create4(1, 0, 0, 1), all, target.handle(), e_rr
			));

			Test_assert(t, "endClearScope", scope.end(e_rr));
		}

		{
			oxc::gfx::CommandScope scope = commandList.scope({}, 2, {}, e_rr);
			Test_assert(t, "copyScope", (Bool) scope);

			Test_assert(t, "copy", scope.copyImage(target.handle(), texture.handle(), { 0 }, e_rr));

			Test_assert(t, "endCopyScope", scope.end(e_rr));
		}

		Test_assert(t, "end", commandList.end(e_rr));

		//Twice, so the second replay starts from state the first one left behind

		Test_assert(t, "submit", dev.submit({ &commandList }, {}, 0, 0, e_rr));

		//A frame that let go of a resource the GPU is still reading is the bug a drift between the list of a
		//set and its index would cause, and this is the first submit in the suite whose recording touched
		//anything at all.

		{
			GraphicsDevice *device = deviceOf(deviceRef);
			Bool agrees = true, held = false;

			for (U64 i = 0; i < device->framesInFlight; ++i) {

				const HashSetRefPtr inFlight = device->resourcesInFlight[i];
				held |= !!inFlight.list.length;

				if(inFlight.index.count != inFlight.list.length)
					agrees = false;

				for(U64 j = 0; j < inFlight.list.length; ++j)
					if(!GraphicsDevice_isInAnyFlight(device, inFlight.list.ptr[j]))
						agrees = false;
			}

			Test_assert(t, "submitPutResourcesInFlight", held);
			Test_assert(t, "inFlightIndexAgreesWithList", agrees);
			Test_assert(t, "targetInFlight", GraphicsDevice_isInAnyFlight(device, target.handle()));

			Test_assert(t, "commandListNotInFlight",
				!GraphicsDevice_isInAnyFlight(device, commandList.handle())
			);

			Test_assert(t, "inFlightNullGuards", (
				!GraphicsDevice_isInFlight(device, nullptr) &&
				!GraphicsDevice_isInAnyFlight(nullptr, commandList.handle())
			));
		}

		Test_assert(t, "submitAgain", dev.submit({ &commandList }, {}, 0, 0, e_rr));
		Test_assert(t, "wait", dev.wait(e_rr));

		//Waiting proves every frame completed, so every one emptied both halves.

		{
			GraphicsDevice *device = deviceOf(deviceRef);
			Bool emptied = true;

			for (U64 i = 0; i < device->framesInFlight; ++i)
				if(device->resourcesInFlight[i].list.length || device->resourcesInFlight[i].index.count)
					emptied = false;

			Test_assert(t, "waitEmptiedEveryFrame", emptied);
		}

		//Read the results back: the copied texture has to hold the clear color and the pattern buffer its bytes.
		//The buffer's cpuData is scribbled over first, so only a real GPU to CPU copy can make the assert pass.

		U32 pulled = 0;

		if (pattern) {

			DeviceBuffer *patternPtr = pattern.data();

			for(U8 i = 0; i < 32; ++i)
				patternPtr->cpuData.ptrNonConst[i] = 0xCC;

			Test_assert(t, "pullBuffer", pattern.pullRegion(0, 0, Test_pullCallback, &pulled, e_rr));
		}

		Test_assert(t, "pullTexture", texture.pullRegion(
			0, 0, 0, 0, 0, 0, Test_pullCallback, &pulled, e_rr
		));

		//Wrong type and out of bounds regions are refused before anything is queued.
		//Handing a render texture to the DeviceTexture entry point is the whole point of the first one, and the
		// handle layer routes each kind of texture to its own entry point, so that one stays on the C call.

		Test_assert(t, "pullWrongType", !DeviceTextureRef_pullRegion(
			target.handle(), 0, 0, 0, 0, 0, 0, NULL, NULL, NULL
		));

		Test_assert(t, "pullOOB", pattern && !pattern.pullRegion(64, 0, nullptr, nullptr, nullptr));
		Test_assert(t, "pullOOBRegion", !texture.pullRegion(1, 0, 0, 4, 0, 0, nullptr, nullptr, nullptr));

		//Nothing completes before the frame that carries the copies has provably finished

		Test_assert(t, "pullNotYet", !pulled);

		Test_assert(t, "submitPull", dev.submit({ &commandList }, {}, 0, 0, e_rr));

		//Growing the ring while pulls are in flight swaps the buffers; the pulls have to survive on the old one

		Test_assert(t, "reserveWhileInFlight", dev.reserveReadback(64 * KIBI, e_rr));

		Test_assert(t, "waitPull", dev.wait(e_rr));

		Test_assert(t, "pullCompleted", pulled == (pattern ? 2u : 1u));

		//Reserving less than what's already there never shrinks, and a NULL device is refused

		Test_assert(t, "reserveNoShrink", dev.reserveReadback(0, e_rr));
		Test_assert(t, "reserveInvalid", !GraphicsDeviceRef_reserveReadback(NULL, 0, NULL));

		//RGBA8 red is FF 00 00 FF in memory, 0xFF0000FF read as little endian

		const DeviceTexture *texPtr = texture.data();
		Bool allRed = Buffer_length(texPtr->cpuData) == 4 * 4 * 4;

		for(U64 i = 0; i < 16 && allRed; ++i)
			allRed &= ((const U32*) texPtr->cpuData.ptr)[i] == 0xFF0000FFu;

		Test_assert(t, "pixelsMatchClear", allRed);

		if (pattern) {

			const DeviceBuffer *patternPtr = pattern.data();
			Bool matches = true;

			for(U8 i = 0; i < 32; ++i)
				matches &= patternPtr->cpuData.ptr[i] == i;

			Test_assert(t, "patternSurvivedRoundTrip", matches);
		}

		//An op-less list, so upload and readback rounds don't replay the clear and copy above

		if (
			Test_assert(t, "createEmptyList", dev.createCommandList(4 * KIBI, 64, 16, emptyList, true, e_rr)) &&
			Test_assert(t, "beginEmptyList", emptyList.begin(true, e_rr)) &&
			Test_assert(t, "endEmptyList", emptyList.end(e_rr))
		) {

			//A partial upload followed by a partial pull, so the region row math is proven in both directions

			DeviceTexture *texPtr2 = texture.data();
			U32 pulledRegion = 0;

			for(U64 j = 0; j < 2; ++j)
				for(U64 i = 0; i < 2; ++i)
					((U32*) texPtr2->cpuData.ptrNonConst)[(1 + j) * 4 + (1 + i)] = 0xAABBCCDDu;

			Test_assert(t, "regionMarkDirty", texture.markDirty(1, 1, 0, 2, 2, 1, e_rr));

			Test_assert(t, "regionUploadSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

			Test_assert(t, "regionUploadWait", dev.wait(e_rr));

			for(U64 i = 0; i < 16; ++i)
				((U32*) texPtr2->cpuData.ptrNonConst)[i] = 0x5C5C5C5Cu;

			Test_assert(t, "regionPull", texture.pullRegion(
				1, 1, 0, 2, 2, 1, Test_pullCallback, &pulledRegion, e_rr
			));

			Test_assert(t, "regionPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

			Test_assert(t, "regionPullWait", dev.wait(e_rr));
			Test_assert(t, "regionPullCompleted", pulledRegion == 1);

			//The pulled region came back from the GPU while everything around it kept the scribble

			Bool regionOk = true;

			for(U64 j = 0; j < 4; ++j)
				for(U64 i = 0; i < 4; ++i) {

					const U32 got = ((const U32*) texPtr2->cpuData.ptr)[j * 4 + i];
					const Bool inRegion = i >= 1 && i < 3 && j >= 1 && j < 3;

					regionOk &= got == (inRegion ? 0xAABBCCDDu : 0x5C5C5C5Cu);
				}

			Test_assert(t, "regionRoundTrip", regionOk);

			//Compressed formats go through the same math in block rows, proven end to end with BC7

			if (dev.info().capabilities.flags.dataTypes & EGraphicsDataTypes_BCn) {

				oxc::gfx::DeviceTexture bcTex;

				Buffer bcData = Buffer_createNull();
				Test_assert(t, "bcData", Buffer_createEmptyBytes(64, alloc, &bcData, &t->err));

				for(U8 i = 0; i < 64; ++i)
					bcData.ptrNonConst[i] = (U8) (i * 3);

				Test_assert(t, "bcCreate", dev.createTexture(
					ETextureType_2D, ETextureFormatId_BC7, EGraphicsResourceFlag_CPUBacked, 8, 8, 1,
					"Execute BC7 texture", &bcData, bcTex, nullptr, e_rr
				));

				Buffer_free(&bcData, alloc);

				if (bcTex) {

					U32 pulledBc = 0;
					DeviceTexture *bcPtr = bcTex.data();

					Test_assert(t, "bcUploadSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

					Test_assert(t, "bcUploadWait", dev.wait(e_rr));

					for(U8 i = 0; i < 64; ++i)
						bcPtr->cpuData.ptrNonConst[i] = 0xEE;

					Test_assert(t, "bcPull", bcTex.pullRegion(
						0, 0, 0, 0, 0, 0, Test_pullCallback, &pulledBc, e_rr
					));

					Test_assert(t, "bcPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

					Test_assert(t, "bcPullWait", dev.wait(e_rr));
					Test_assert(t, "bcPullCompleted", pulledBc == 1);

					Bool bcMatches = true;

					for(U8 i = 0; i < 64; ++i)
						bcMatches &= bcPtr->cpuData.ptr[i] == (U8) (i * 3);

					Test_assert(t, "bcRoundTrip", bcMatches);

					//One block from the middle of the block grid; an 8x8 BC7 is 2x2 blocks of 16 bytes

					for(U8 i = 0; i < 64; ++i)
						bcPtr->cpuData.ptrNonConst[i] = 0xEE;

					Test_assert(t, "bcPullBlock", bcTex.pullRegion(
						4, 4, 0, 4, 4, 1, Test_pullCallback, &pulledBc, e_rr
					));

					Test_assert(t, "bcPullBlockSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

					Test_assert(t, "bcPullBlockWait", dev.wait(e_rr));

					Bool bcBlock = true;

					for(U8 i = 0; i < 64; ++i)
						bcBlock &= bcPtr->cpuData.ptr[i] == (i >= 48 ? (U8) (i * 3) : 0xEE);

					Test_assert(t, "bcBlockRegion", bcBlock);
				}
			}

			else Test_print(t, "Device lacks BCn, skipping compressed readback tests");

			//Render targets have no cpuData; their pulls hand the region to the callback as an owned buffer.
			//The target still holds the clear color from the replay above, which is what proves the transport.

			TestTexturePull targetPull = { .expected = 0xFF0000FFu };

			Test_assert(t, "targetPull", target.pullRegion(
				0, 0, 0, 0, 0, 0, Test_texturePullCallback, &targetPull, e_rr
			));

			Test_assert(t, "targetPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

			Test_assert(t, "targetPullWait", dev.wait(e_rr));

			Test_assert(t, "targetPullCompleted", targetPull.count == 1);
			Test_assert(t, "targetPullLen", targetPull.len == 4 * 4 * 4);
			Test_assert(t, "targetPullRed", targetPull.matching == 16);

			//Depth has to be initialized before its first read (D3D12 demands a clear, discard or copy first),
			// so a draw less render pass clears it; that same pass also regression tests that a clear load
			// alone keeps its scope alive instead of being rewound as an empty scope

			oxc::gfx::DepthStencil depth;

			Test_assert(t, "depthCreate", dev.createDepthStencil(
				4, 4, EDepthStencilFormat_D32, false, "Execute depth", depth, EMSAASamples_Off, e_rr
			));

			if (depth && (dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {

				oxc::gfx::CommandList depthList;

				if (Test_assert(t, "depthListCreate", dev.createCommandList(
					4 * KIBI, 64, 16, depthList, true, e_rr
				))) {

					Test_assert(t, "depthListBegin", depthList.begin(true, e_rr));

					const DepthStencilAttachmentInfo depthAttach = {
						.image = depth.handle(),
						.depthLoad = ELoadAttachmentType_Clear,
						.clearDepth = 0.5f
					};

					{
						oxc::gfx::CommandScope depthScope = depthList.scope({}, 1, {}, e_rr);
						Test_assert(t, "depthScope", (Bool) depthScope);

						{
							oxc::gfx::CommandRender depthRender = depthScope.render(
								I32x2_zero, I32x2_create2(4, 4),
								{ { .image = target.handle(), .load = ELoadAttachmentType_Clear } },
								&depthAttach, e_rr
							);

							Test_assert(t, "depthRenderStart", (Bool) depthRender);
							Test_assert(t, "depthRenderEnd", depthRender.end(e_rr));
						}

						Test_assert(t, "depthScopeEnd", depthScope.end(e_rr));
					}

					//The clear only scope must survive endScope, or the clear silently never runs

					Test_assert(t, "depthScopeKept", depthList.data()->activeScopes.list.length == 1);

					Test_assert(t, "depthListEnd", depthList.end(e_rr));

					Test_assert(t, "depthClearSubmit", dev.submit({ &depthList }, {}, 0, 0, e_rr));

					Test_assert(t, "depthClearWait", dev.wait(e_rr));

					//A 0.5f clear reads back as its exact bit pattern in every D32 texel

					TestTexturePull depthPull = { .expected = 0x3F000000u };

					Test_assert(t, "depthPull", depth.pullRegion(
						0, 0, 0, 0, 0, 0, 0, Test_texturePullCallback, &depthPull, e_rr
					));

					Test_assert(t, "depthPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

					Test_assert(t, "depthPullWait", dev.wait(e_rr));

					Test_assert(t, "depthPullCompleted", depthPull.count == 1);
					Test_assert(t, "depthPullLen", depthPull.len == 4 * 4 * 4);
					Test_assert(t, "depthPullHalf", depthPull.matching == 16);
				}
			}

			else Test_print(t, "Device lacks direct rendering (or depth), skipping depth pull test");

			//The stencil variant of the same clear + pull: a stencil bearing format pulls its STENCIL plane at
			// one byte per texel, so a 0xAB clear reads back as 16 bytes of 0xAB, which the U32 comparison sees as
			// four words of 0xABABABAB.
			//D32S8 rather than D24S8, since D3D12 suppresses D24S8 on some hardware by design.
			//Skipped rather than failed when absent, since neither combined format is required of an adapter.

			if (GraphicsDeviceInfo_supportsDepthStencilFormat(
				&dev.info(), EDepthStencilFormat_D32S8X24Ext
			) && (dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {

				oxc::gfx::DepthStencil stencilTex;
				oxc::gfx::CommandList stencilList;

				Test_assert(t, "stencilCreate", dev.createDepthStencil(
					4, 4, EDepthStencilFormat_D32S8X24Ext, false, "Execute stencil", stencilTex,
					EMSAASamples_Off, e_rr
				));

				if (stencilTex && Test_assert(t, "stencilListCreate", dev.createCommandList(
					4 * KIBI, 64, 16, stencilList, true, e_rr
				))) {

					Test_assert(t, "stencilListBegin", stencilList.begin(true, e_rr));

					//Both planes are cleared, since leaving depth to a load would read uninitialized memory on the
					// APIs that demand a clear, discard or copy before the first use.

					const DepthStencilAttachmentInfo stencilAttach = {
						.image = stencilTex.handle(),
						.depthLoad = ELoadAttachmentType_Clear,
						.stencilLoad = ELoadAttachmentType_Clear,
						.clearDepth = 1,
						.clearStencil = 0xAB
					};

					{
						oxc::gfx::CommandScope stencilScope = stencilList.scope({}, 1, {}, e_rr);
						Test_assert(t, "stencilScope", (Bool) stencilScope);

						{
							oxc::gfx::CommandRender stencilRender = stencilScope.render(
								I32x2_zero, I32x2_create2(4, 4),
								{ { .image = target.handle(), .load = ELoadAttachmentType_Clear } },
								&stencilAttach, e_rr
							);

							Test_assert(t, "stencilRenderStart", (Bool) stencilRender);
							Test_assert(t, "stencilRenderEnd", stencilRender.end(e_rr));
						}

						Test_assert(t, "stencilScopeEnd", stencilScope.end(e_rr));
					}

					Test_assert(t, "stencilListEnd", stencilList.end(e_rr));

					Test_assert(t, "stencilClearSubmit", dev.submit({ &stencilList }, {}, 0, 0, e_rr));

					Test_assert(t, "stencilClearWait", dev.wait(e_rr));

					TestTexturePull stencilPull = { .expected = 0xABABABABu };

					Test_assert(t, "stencilPull", stencilTex.pullRegion(
						0, 0, 0, 0, 0, 0, 1, Test_texturePullCallback, &stencilPull, e_rr
					));

					Test_assert(t, "stencilPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

					Test_assert(t, "stencilPullWait", dev.wait(e_rr));

					Test_assert(t, "stencilPullCompleted", stencilPull.count == 1);
					Test_assert(t, "stencilPullLen", stencilPull.len == 4 * 4);
					Test_assert(t, "stencilPullValue", stencilPull.matching == 4);

					//The DEPTH plane of the same combined texture: the 1.0f clear reads back as its exact bit
					// pattern, proving both planes of one format are separately reachable.

					TestTexturePull depthPlanePull = { .expected = 0x3F800000u };

					Test_assert(t, "stencilDepthPull", stencilTex.pullRegion(
						0, 0, 0, 0, 0, 0, 0, Test_texturePullCallback, &depthPlanePull, e_rr
					));

					Test_assert(t, "stencilDepthPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr));

					Test_assert(t, "stencilDepthPullWait", dev.wait(e_rr));

					Test_assert(t, "stencilDepthPullCompleted", depthPlanePull.count == 1);
					Test_assert(t, "stencilDepthPullLen", depthPlanePull.len == 4 * 4 * 4);
					Test_assert(t, "stencilDepthPullValue", depthPlanePull.matching == 16);
				}
			}

			else Test_print(t, "Device lacks D32S8 (or direct rendering), skipping stencil pull test");

			//The refusals: wrong type, missing callback and MSAA (which also can't be copied, only resolved).
			//The first two stay on the C entry point: a DeviceTexture arriving at TextureRef_pullRegion and a
			// plane 1 pull of a color target are exactly what the handle layer routes away from, so neither is
			// something a handle can express.

			Test_assert(t, "pullDeviceTexRefused", !TextureRef_pullRegion(
				texture.handle(), 0, 0, 0, 0, 0, 0, 0, Test_texturePullCallback, &targetPull, NULL
			));

			//A plane the format doesn't have is refused rather than silently pulled as plane 0: plane 1 only
			// exists on combined depth stencil formats, so a color target rejects it.

			Test_assert(t, "pullBadPlaneRefused", !TextureRef_pullRegion(
				target.handle(), 0, 0, 0, 0, 0, 0, 1, Test_texturePullCallback, &targetPull, NULL
			));

			Test_assert(t, "pullNoCallbackRefused", !target.pullRegion(0, 0, 0, 0, 0, 0, nullptr, nullptr, nullptr));

			oxc::gfx::RenderTexture msaaTarget;

			Test_assert(t, "msaaCreate", dev.createRenderTexture(
				4, 4, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Execute MSAA target", msaaTarget,
				EMSAASamples_x4, nullptr, e_rr
			));

			if (msaaTarget) {

				Test_assert(t, "pullMsaaRefused", !msaaTarget.pullRegion(
					0, 0, 0, 0, 0, 0, Test_texturePullCallback, &targetPull, nullptr
				));

				//Copying MSAA is refused at record time now; the failed command invalidates the recording,
				// which is why end isn't asserted and the list isn't reused afterwards.
				//The scope closes on its way out of the block, which the C form left to the list teardown; an
				// endScope after an invalidated recording rewinds it and reports success either way.

				Test_assert(t, "msaaCopyBegin", emptyList.begin(true, e_rr));

				{
					oxc::gfx::CommandScope msaaScope = emptyList.scope({}, 1, {}, e_rr);
					Test_assert(t, "msaaCopyScope", (Bool) msaaScope);

					Test_assert(t, "copyMsaaRefused", !msaaScope.copyImage(
						msaaTarget.handle(), target.handle(), { 0 }, nullptr
					));
				}

				(void) emptyList.end(nullptr);
			}
		}
	}

	//copyBuffer: two regions of a pattern into a zeroed buffer, pulled back after its cpuData is scribbled over, so
	// only the GPU copy can put the right bytes there; what no region covers has to stay zero.

	{
		U32 srcData[16], dstZero[16] = {};

		for(U32 i = 0; i < 16; ++i)
			srcData[i] = 0xA0000000u | i;

		Buffer srcRef = Buffer_createRefConst(srcData, sizeof(srcData));
		Buffer dstRef = Buffer_createRefConst(dstZero, sizeof(dstZero));

		oxc::gfx::DeviceBuffer copySrc, copyDst, copyOther;
		oxc::gfx::CommandList copyList;

		Test_assert(t, "copyBufferSrc", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Copy src", &srcRef, copySrc, nullptr, e_rr
		));

		Test_assert(t, "copyBufferDst", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Copy dst", &dstRef, copyDst, nullptr, e_rr
		));

		Test_assert(t, "copyBufferOther", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Copy other", &dstRef, copyOther, nullptr, e_rr
		));

		if (
			copySrc && copyDst && copyOther &&
			Test_assert(t, "copyBufferList", dev.createCommandList(4 * KIBI, 16, 16, copyList, true, e_rr))
		) {

			//A refused copy invalidates its recording, which can then be neither ended nor begun again, so every
			// refusal gets a command list of its own. Outside a scope is refused before anything else is checked.

			{
				oxc::gfx::CommandList noScope;

				const Bool listMade = dev.createCommandList(4 * KIBI, 16, 16, noScope, true, e_rr);

				if (Test_assert(t, "copyBufferNoScopeList", listMade)) {

					Test_assert(t, "copyBufferNoScopeBegin", noScope.begin(true, e_rr));

					Test_assert(t, "copyBufferNoScope", !CommandListRef_copyBuffer(
						noScope.handle(), copySrc.handle(), copyDst.handle(), { 0, 0, 4 }, nullptr
					));

					(void) noScope.end(nullptr);
				}
			}

			const struct { const C8 *name; bool same; CopyBufferRegion a, b; U32 n; } refused[] = {
				{ "copyBufferEmpty",      false, { 0, 0, 0 },   {}, 1 },
				{ "copyBufferUnaligned",  false, { 2, 0, 4 },   {}, 1 },
				{ "copyBufferLength",     false, { 0, 0, 6 },   {}, 1 },
				{ "copyBufferSrcOOB",     false, { 60, 0, 8 },  {}, 1 },
				{ "copyBufferDstOOB",     false, { 0, 64, 4 },  {}, 1 },
				{ "copyBufferSame",       true,  { 0, 32, 16 }, {}, 1 },
				{ "copyBufferOverlap",    false, { 0, 8, 16 },  { 32, 16, 8 }, 2 }
			};

			for (const auto &r : refused) {

				oxc::gfx::CommandList refusedList;

				const Bool listMade = dev.createCommandList(4 * KIBI, 16, 16, refusedList, true, e_rr);

				if(!Test_assert(t, "copyBufferRefusedList", listMade))
					continue;

				Test_assert(t, "copyBufferRefusedBegin", refusedList.begin(true, e_rr));

				{
					oxc::gfx::CommandScope scope = refusedList.scope({}, 1, {}, e_rr);

					const oxc::gfx::DeviceBuffer &dst = r.same ? copySrc : copyDst;

					Test_assert(t, r.name, r.n == 1 ?
						!scope.copyBuffer(copySrc, dst, r.a, nullptr) :
						!scope.copyBufferRegions(copySrc, dst, { r.a, r.b }, nullptr)
					);
				}

				(void) refusedList.end(nullptr);
			}

			//The real one, with a second copy in its own scope so the copy write is followed by a copy read

			Test_assert(t, "copyBufferRecord", copyList.begin(true, e_rr));

			{
				oxc::gfx::CommandScope scope = copyList.scope({}, 1, {}, e_rr);
				Test_assert(t, "copyBufferScope", (Bool) scope);

				Test_assert(t, "copyBufferRegions", scope.copyBufferRegions(
					copySrc, copyDst, { { 0, 16, 16 }, { 40, 48, 8 } }, e_rr
				));
			}

			{
				oxc::gfx::CommandScope scope = copyList.scope({}, 2, {}, e_rr);
				Test_assert(t, "copyBufferScope2", (Bool) scope);
				Test_assert(t, "copyBufferChain", scope.copyBuffer(copyDst, copyOther, { 16, 0, 16 }, e_rr));
			}

			Test_assert(t, "copyBufferEnd", copyList.end(e_rr));
			Test_assert(t, "copyBufferSubmit", dev.submit({ &copyList }, {}, 0, 0, e_rr));
			Test_assert(t, "copyBufferWait", dev.wait(e_rr));

			DeviceBuffer *dstPtr = copyDst.data();

			for(U64 i = 0; i < sizeof(dstZero); ++i)
				dstPtr->cpuData.ptrNonConst[i] = 0xCC;

			U32 pulled = 0;
			Test_assert(t, "copyBufferPull", copyDst.pullRegion(0, 0, Test_pullCallback, &pulled, e_rr));

			oxc::gfx::CommandList pullList;

			const Bool pullListMade = dev.createCommandList(4 * KIBI, 16, 16, pullList, true, e_rr);

			if (Test_assert(t, "copyBufferPullList", pullListMade)) {
				Test_assert(t, "copyBufferPullBegin", pullList.begin(true, e_rr));
				Test_assert(t, "copyBufferPullEnd", pullList.end(e_rr));
				Test_assert(t, "copyBufferPullSubmit", dev.submit({ &pullList }, {}, 0, 0, e_rr));
			}

			Test_assert(t, "copyBufferPullWait", dev.wait(e_rr));
			Test_assert(t, "copyBufferPulled", pulled == 1);

			//Words 4..7 from 0..3, words 12..13 from 10..11, zero everywhere else

			const U32 *words = (const U32*) dstPtr->cpuData.ptr;
			Bool matches = Buffer_length(dstPtr->cpuData) == sizeof(dstZero);

			for(U32 i = 0; i < 16 && matches; ++i) {

				const U32 expected =
					i >= 4 && i < 8 ? srcData[i - 4] :
					i >= 12 && i < 14 ? srcData[i - 2] : 0;

				matches &= words[i] == expected;
			}

			Test_assert(t, "copyBufferContents", matches);
		}
	}

	//A copy source in CPU sided memory across submits: one submit ends with a copy from the buffer, the next begins with a
	// copy from it and then reads it in a shader scope.
	//The second copy must find the buffer in the state its own submit expects: a heap whose buffers the API promotes
	// implicitly (an upload or readback heap) otherwise has the debug layer refuse the barrier of the scope after it, and
	// the run's validation check is what fails then. The copied bytes must arrive either way.

	for (U32 kind = 0; kind < 4; ++kind) {

		const EGraphicsResourceFlag kinds[4] = {
			EGraphicsResourceFlag_HostMemory, EGraphicsResourceFlag_HostMemoryRead,
			EGraphicsResourceFlag_CPUAllocatedBit,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_CPUAllocatedBit | EGraphicsResourceFlag_CPUReadBit)
		};

		U32 words[16];

		for(U32 i = 0; i < 16; ++i)
			words[i] = 0xB0000000u | i;

		const U32 zeros[16] = {};
		Buffer wordsRef = Buffer_createRefConst(words, sizeof(words));
		Buffer zerosRef = Buffer_createRefConst(zeros, sizeof(zeros));

		oxc::gfx::DeviceBuffer src, dstA, dstB;
		oxc::gfx::CommandList first, second, pullList;

		Test_assert(t, "copyBufferAcrossSrc", dev.createBufferData(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | kinds[kind]),
			"Copy across src", &wordsRef, src, nullptr, e_rr
		));

		Test_assert(t, "copyBufferAcrossDstA", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Copy across a", &zerosRef, dstA, nullptr, e_rr
		));

		Test_assert(t, "copyBufferAcrossDstB", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Copy across b", &zerosRef, dstB, nullptr, e_rr
		));

		if (
			src && dstA && dstB &&
			Test_assert(t, "copyBufferAcrossList", dev.createCommandList(4 * KIBI, 16, 16, first, true, e_rr)) &&
			Test_assert(t, "copyBufferAcrossList", dev.createCommandList(4 * KIBI, 16, 16, second, true, e_rr)) &&
			Test_assert(t, "copyBufferAcrossList", dev.createCommandList(KIBI, 16, 8, pullList, true, e_rr))
		) {

			Test_assert(t, "copyBufferAcrossRecord", first.begin(true, e_rr));

			{
				oxc::gfx::CommandScope scope = first.scope({}, 1, {}, e_rr);
				Test_assert(t, "copyBufferAcrossFirst", scope.copyBuffer(src, dstA, { 0, 0, 16 }, e_rr));
			}

			Test_assert(t, "copyBufferAcrossEnd", first.end(e_rr));
			Test_assert(t, "copyBufferAcrossSubmit", dev.submit({ &first }, {}, 0, 0, e_rr));
			Test_assert(t, "copyBufferAcrossWait", dev.wait(e_rr));

			const Transition srcRead = {
				.resource = src.handle(), .stage = EPipelineStage_Compute, .isWrite = false
			};

			Test_assert(t, "copyBufferAcrossRecord", second.begin(true, e_rr));

			{
				oxc::gfx::CommandScope scope = second.scope({}, 1, {}, e_rr);
				Test_assert(t, "copyBufferAcrossSecond", scope.copyBuffer(src, dstA, { 16, 16, 16 }, e_rr));
			}

			{
				oxc::gfx::CommandScope scope = second.scope({ srcRead }, 2, {}, e_rr);
				Test_assert(t, "copyBufferAcrossRead", (Bool) scope);
				Test_assert(t, "copyBufferAcrossKeep", scope.copyBuffer(dstA, dstB, { 0, 0, 32 }, e_rr));
			}

			Test_assert(t, "copyBufferAcrossEnd", second.end(e_rr));
			Test_assert(t, "copyBufferAcrossSubmit", dev.submit({ &second }, {}, 0, 0, e_rr));
			Test_assert(t, "copyBufferAcrossWait", dev.wait(e_rr));

			Test_assert(t, "copyBufferAcrossPullBegin", pullList.begin(true, e_rr));
			Test_assert(t, "copyBufferAcrossPullEnd", pullList.end(e_rr));

			if(pullBuffer(t, dev, pullList, dstB)) {

				const U32 *pulled = (const U32*) dstB.data()->cpuData.ptr;

				Test_assert(
					t, "copyBufferAcrossBytes",
					pulled && Buffer_eq(Buffer_createRefConst(pulled, 32), Buffer_createRefConst(words, 32))
				);
			}
		}
	}

	//An RGB9E5 texture, which every device has to sample: created with data, pulled back after its cpuData is
	// scribbled over. Any U32 is a valid RGB9E5 texel, so the round trip has to be bit exact.

	{
		const U32 texels[4] = { 0x00000000u, 0x8401FF00u, 0xF8000001u, 0x47D3A2B1u };
		Buffer texRef = Buffer_createRefConst(texels, sizeof(texels));

		oxc::gfx::DeviceTexture shared;

		Test_assert(t, "rgb9e5Create", dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGB9E5, EGraphicsResourceFlag_CPUBacked, 2, 2, 1,
			"Execute RGB9E5", &texRef, shared, nullptr, e_rr
		));

		oxc::gfx::CommandList pullList;
		const Bool listMade = dev.createCommandList(4 * KIBI, 16, 16, pullList, true, e_rr);

		if (shared && Test_assert(t, "rgb9e5List", listMade)) {

			DeviceTexture *texPtr = shared.data();

			Test_assert(t, "rgb9e5Begin", pullList.begin(true, e_rr));
			Test_assert(t, "rgb9e5End", pullList.end(e_rr));
			Test_assert(t, "rgb9e5Upload", dev.submit({ &pullList }, {}, 0, 0, e_rr));
			Test_assert(t, "rgb9e5UploadWait", dev.wait(e_rr));

			for(U64 i = 0; i < Buffer_length(texPtr->cpuData); ++i)
				texPtr->cpuData.ptrNonConst[i] = 0xCC;

			U32 pulled = 0;
			Test_assert(t, "rgb9e5Pull", shared.pullRegion(0, 0, 0, 0, 0, 0, Test_pullCallback, &pulled, e_rr));
			Test_assert(t, "rgb9e5PullSubmit", dev.submit({ &pullList }, {}, 0, 0, e_rr));
			Test_assert(t, "rgb9e5PullWait", dev.wait(e_rr));
			Test_assert(t, "rgb9e5Pulled", pulled == 1);

			Bool matches = Buffer_length(texPtr->cpuData) == sizeof(texels);

			for(U32 i = 0; i < 4 && matches; ++i)
				matches &= ((const U32*) texPtr->cpuData.ptr)[i] == texels[i];

			Test_assert(t, "rgb9e5RoundTrip", matches);
		}
	}
}

// -- 30. Acceleration structures -------------------------------------------------

//BLAS and TLAS creation queue their build for the next submit, so submitting after recording the updates is what
// actually builds them on the device.
//Everything here needs the raytracing feature, so software adapters skip with a message rather than fail.

extern "C" void Test_graphicsAccelerationStructures(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc::c;

	Test_setModule(t, "Raytracing/AS");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_Raytracing)) {
		Test_print(t, "Device lacks raytracing, skipping acceleration structure tests");
		return;
	}

	oxc::gfx::DeviceBuffer positions;
	oxc::gfx::DeviceBuffer plain;
	oxc::gfx::Blas blas;
	oxc::gfx::Blas badBlas;
	oxc::gfx::Tlas tlas;
	oxc::gfx::CommandList commandList;

	//One triangle in RGBA32f, which every raytracing device accepts

	const F32 triangle[12] = {
		0, 0, 0, 1,
		1, 0, 0, 1,
		0, 1, 0, 1
	};

	Buffer triData = Buffer_createRefConst(triangle, sizeof(triangle));

	if(!Test_assert(t, "createPositions", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, "AS positions", &triData, positions,
		nullptr, e_rr
	)))
		return;

	Test_assert(t, "createPlain", dev.createBuffer(
		EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None, "AS plain buffer", 48, plain, nullptr, e_rr
	));

	const DeviceData positionData = positions.region();

	//A buffer without ASReadExt usage can't feed an AS build, and a zero stride can't address vertices

	if (plain) {

		const BLASGeometry wrongUsageGeometry = BLASGeometry_unindexed(
			ETextureFormatId_RGBA32f, 0, 16, plain.region()
		);

		const BLASCreateInfo wrongUsage = BLASCreateInfo_single(ERTASBuildFlags_None, &wrongUsageGeometry
		);

		Test_assert(t, "blasWrongUsage", !dev.createBlas(wrongUsage, "Test BLAS", badBlas, nullptr));
	}

	const BLASGeometry zeroStrideGeometry = BLASGeometry_unindexed(ETextureFormatId_RGBA32f, 0, 0, positionData);

	const BLASCreateInfo zeroStride = BLASCreateInfo_single(ERTASBuildFlags_None, &zeroStrideGeometry
	);

	Test_assert(t, "blasZeroStride", !dev.createBlas(zeroStride, "Test BLAS", badBlas, nullptr));

	//An OMM index is per triangle, so asking for one without triangle indices has nothing to index against.
	//Rejected regardless of device support, since it is malformed rather than unsupported.

	const BLASGeometry ommWithoutIndicesGeometry = BLASGeometry_indexedWithOmmIndicesExt(
		ETextureFormatId_RGBA32f, 0, 16, positionData,
		ETextureFormatId_Undefined, { 0 },
		ETextureFormatId_R16u, positionData
	);

	const BLASCreateInfo ommWithoutIndices = BLASCreateInfo_single(ERTASBuildFlags_None, &ommWithoutIndicesGeometry
	);

	Test_assert(t, "blasOmmWithoutIndices", !dev.createBlas(ommWithoutIndices, "Test BLAS", badBlas, nullptr));

	//A micromap without an index buffer has nothing to link it to the triangles

	{
		BLASGeometry ommNoIndicesGeometry = BLASGeometry_unindexed(
			ETextureFormatId_RGBA32f, 0, 16, positionData
		);

		//Wrong type too, format first

		ommNoIndicesGeometry.ommMicromap = (OpacityMicromapRef*) positionData.buffer;

		const BLASCreateInfo ommNoIndices = BLASCreateInfo_single(ERTASBuildFlags_None, &ommNoIndicesGeometry
		);

		Test_assert(t, "blasOmmMicromapWithoutFormat", !dev.createBlas(ommNoIndices, "Test BLAS", badBlas, nullptr));
	}

	//An OMM index format of Undefined means no OMM at all, so carrying a buffer anyway is contradictory.

	BLASGeometry ommBufferNoFormatGeometry = BLASGeometry_unindexed(
		ETextureFormatId_RGBA32f, 0, 16, positionData
	);

	ommBufferNoFormatGeometry.ommIndexBuffer = positionData;

	const BLASCreateInfo ommBufferNoFormat = BLASCreateInfo_single(ERTASBuildFlags_None, &ommBufferNoFormatGeometry
	);

	Test_assert(t, "blasOmmBufferWithoutFormat", !dev.createBlas(ommBufferNoFormat, "Test BLAS", badBlas, nullptr));

	Test_assert(t, "blasRejectedNothing", !badBlas);

	//Opacity micromap create validation.
	//Every one of these must be refused, so the buffers can be any valid ASReadExt DeviceData; what is under
	// test is the create info, not the geometry.
	//A device without RayMicromapOpacity refuses all of them for that reason instead, which still passes but
	// proves nothing there.

	{
		oxc::gfx::OpacityMicromap badOmm;

		const OpacityMicromapUsage usage = {
			.count = 1, .subdivisionLevel = 1, .format = EOpacityMicromapFormat_Opacity2State
		};

		//Micromaps have no update mode at all, so an update flag is not merely ignored.

		OpacityMicromapCreateInfo badFlags = OpacityMicromapCreateInfo_uniform(
			ERTASBuildFlags_AllowUpdate, &positionData, &positionData, sizeof(OpacityMicromapEntry), &usage
		);

		Test_assert(t, "ommBadBuildFlags", !dev.createOpacityMicromap(badFlags, "Test BLAS", badOmm, nullptr));

		//A stride that cannot hold one record, and one that is not 4 byte aligned.

		OpacityMicromapCreateInfo shortStride = OpacityMicromapCreateInfo_uniform(
			ERTASBuildFlags_None, &positionData, &positionData, 4, &usage
		);

		Test_assert(t, "ommStrideTooSmall", !dev.createOpacityMicromap(shortStride, "Test BLAS", badOmm, nullptr));

		OpacityMicromapCreateInfo oddStride = OpacityMicromapCreateInfo_uniform(
			ERTASBuildFlags_None, &positionData, &positionData, 9, &usage
		);

		Test_assert(t, "ommStrideUnaligned", !dev.createOpacityMicromap(oddStride, "Test BLAS", badOmm, nullptr));

		//No usages at all: the entry count would be 0, so there is nothing to build.

		OpacityMicromapCreateInfo noUsages = OpacityMicromapCreateInfo_uniform(
			ERTASBuildFlags_None, &positionData, &positionData, sizeof(OpacityMicromapEntry), NULL
		);

		Test_assert(t, "ommNoUsages", !dev.createOpacityMicromap(noUsages, "Test BLAS", badOmm, nullptr));

		//A usage that describes zero entries, and one with a format neither API defines.

		const OpacityMicromapUsage zeroCount = { .count = 0, .subdivisionLevel = 1, .format = 1 };

		OpacityMicromapCreateInfo zeroUsage = OpacityMicromapCreateInfo_uniform(
			ERTASBuildFlags_None, &positionData, &positionData, sizeof(OpacityMicromapEntry), &zeroCount
		);

		Test_assert(t, "ommZeroCount", !dev.createOpacityMicromap(zeroUsage, "Test BLAS", badOmm, nullptr));

		const OpacityMicromapUsage badFormat = { .count = 1, .subdivisionLevel = 1, .format = 7 };

		OpacityMicromapCreateInfo badFormatInfo = OpacityMicromapCreateInfo_uniform(
			ERTASBuildFlags_None, &positionData, &positionData, sizeof(OpacityMicromapEntry), &badFormat
		);

		Test_assert(t, "ommBadFormat", !dev.createOpacityMicromap(badFormatInfo, "Test BLAS", badOmm, nullptr));

		//A null create info is not something a reference parameter can hold, so that one negative stays on the C
		// entry point, with a raw handle of its own for it to refuse into.

		const CharString ommName = CharString_createRefCStrConst("Test BLAS");
		OpacityMicromapRef *rawOmm = NULL;

		Test_assert(t, "ommNullInfo", !GraphicsDeviceRef_createOpacityMicromapExt(
			deviceRef, NULL, &ommName, &rawOmm, NULL
		));

		Test_assert(t, "ommRejectedNothing", !badOmm && !rawOmm);
	}

	//The input and entry buffer both have to be 128 byte aligned

	if(dev.info().capabilities.flags.features & EGraphicsFeatures_RayMicromapOpacity) {

		const OpacityMicromapUsage usage = {
			.count = 1, .subdivisionLevel = 1, .format = EOpacityMicromapFormat_Opacity2State
		};

		const DeviceData misaligned = {
			.buffer = positionData.buffer, .offset = positionData.offset + 1
		};

		const auto refused = [&](const C8 *name, const DeviceData &input, const DeviceData &entry, U32 subId) {

			oxc::gfx::OpacityMicromap bad;
			Error err = Error_none();

			const Bool created = dev.createOpacityMicromap(OpacityMicromapCreateInfo_uniform(
				ERTASBuildFlags_None, &input, &entry, sizeof(OpacityMicromapEntry), &usage
			), "Test BLAS", bad, &err);

			const Bool refusal = !created && bad.data() == nullptr &&
				err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && err.errorSubId == subId;

			Test_assert(t, name, refusal);
		};

		refused("ommMisalignedInput", misaligned, positionData, 1);
		refused("ommMisalignedEntry", positionData, misaligned, 2);
	}

	else Test_print(t, "Device lacks opacity micromaps, skipping alignment tests");

	const BLASGeometry blasInfoGeometry = BLASGeometry_unindexed(ETextureFormatId_RGBA32f, 0, 16, positionData);

	const BLASCreateInfo blasInfo = BLASCreateInfo_single(ERTASBuildFlags_None, &blasInfoGeometry);

	if(!Test_assert(t, "createBlas", dev.createBlas(blasInfo, "Test BLAS", blas, e_rr)))
		return;

	Test_assert(t, "blasTypeId", blas.handle()->refPtrType->typeId == (TypeId) EGraphicsTypeId_BLASExt);

	//One instance at identity, pointing at the BLAS just made

	const TLASInstance instance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_Default << 24,
			.blasCpu = blas.handle()
		}
	};

	if(!Test_assert(t, "createTlas", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &instance, 1, "Test TLAS", tlas, true, e_rr
	)))
		return;

	Test_assert(t, "tlasTypeId", tlas.handle()->refPtrType->typeId == (TypeId) EGraphicsTypeId_TLASExt);
	Test_assert(t, "tlasBufferSize", tlas.bufferSize() > 0);

	//Refit validation, which now lives on the setter rather than on create: a refit updates the TLAS that is
	// already there, so there is no second object to reject.
	//The TLAS above used DefaultTLAS, which is FastBuild only, so it never allowed updates.

	{
		//A null TLAS and a null instance list are neither of them expressible through a handle or a reference
		// parameter, so those two negatives keep the C entry point.

		ListTLASInstance instances {};
		ListTLASInstance_createRefConst(&instance, 1, &instances, NULL);

		Test_assert(t, "setInstancesNullTlas", !TLASRef_setInstancesExt(NULL, &instances, NULL));
		Test_assert(t, "setInstancesNullList", !TLASRef_setInstancesExt(tlas.handle(), NULL, NULL));
		Test_assert(t, "setInstancesWithoutAllowUpdate", !tlas.setInstances(&instance, 1, nullptr));

		//One that does allow updates, so the rest of the rules have something valid to run against.

		oxc::gfx::Tlas updatable;

		if (Test_assert(t, "createTlasUpdatable", dev.createTlas(
			(ERTASBuildFlags) (ERTASBuildFlags_DefaultTLAS | ERTASBuildFlags_AllowUpdate),
			&instance, 1, "Test TLAS", updatable, true, e_rr
		))) {

			//An update refits the structure that is there instead of sizing a new one, so the instance count is
			// fixed for the lifetime of the TLAS.

			const TLASInstance pairData[2] = { instance, instance };

			Test_assert(t, "setInstancesWrongLength", !updatable.setInstances(pairData, 2, nullptr));
			Test_assert(t, "setInstancesRejectedClean", !TLAS_hasFlag(updatable.data(), ETLASFlag_InstancesDirty));

			Test_assert(t, "setInstances", updatable.setInstances(&instance, 1, e_rr));
			Test_assert(t, "setInstancesDirty", TLAS_hasFlag(updatable.data(), ETLASFlag_InstancesDirty));
		}
	}

	//The CPU side instance plumbing hands back what went in

	TLASInstanceData roundTrip {};

	Test_assert(t, "instanceData", TLAS_getInstanceDataCpu(tlas.data(), 0, &roundTrip));
	Test_assert(t, "instanceBlas", roundTrip.blasCpu == blas.handle());
	Test_assert(t, "instanceOOB", !TLAS_getInstanceDataCpu(tlas.data(), 1, &roundTrip));

	//Recording the updates and submitting is what runs the actual builds on the device

	if(Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr))) {

		Test_assert(t, "begin", commandList.begin(true, e_rr));

		//The TLAS update transitions the BLASes it references, so it can't share a scope with the BLAS update;
		// the split also expresses the real dependency between the two builds.

		{
			oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
			Test_assert(t, "scope", (Bool) scope);
			Test_assert(t, "updateBlas", scope.updateBlas(blas, e_rr));
			Test_assert(t, "endScope", scope.end(e_rr));
		}

		{
			oxc::gfx::CommandScope scope = commandList.scope({}, 2, {}, e_rr);
			Test_assert(t, "scopeTlas", (Bool) scope);
			Test_assert(t, "updateTlas", scope.updateTlas(tlas, e_rr));
			Test_assert(t, "endScopeTlas", scope.end(e_rr));
		}

		Test_assert(t, "end", commandList.end(e_rr));

		Test_assert(t, "submit", dev.submit({ &commandList }, {}, 0, 0, e_rr));
		Test_assert(t, "wait", dev.wait(e_rr));
	}
}
