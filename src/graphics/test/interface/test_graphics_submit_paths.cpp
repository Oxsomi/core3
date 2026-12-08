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

//graphics/test/interface/test_graphics_submit_paths.cpp
//
//The submit paths an ordinary frame never takes: swapchain only frames, flushes, the submit budget and failed recordings.
//The flush and failure modules reach into the device's own bookkeeping, which the C++ layer doesn't expose.

#include <stdlib.h>

#include "test_graphics_shared.hpp"

//The x macros of Log_errorLnx name ELogOptions_NewLine unqualified, so the c namespace can't reach them.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/atomic.h"
	#include "types/base/thread.h"
	#include "types/base/time.h"
	#include "types/container/buffer.h"
	#include "types/container/memory_stream.h"
	#include "types/container/ref_ptr.h"
	#include "platforms/window.h"
	#include "platforms/window_manager.h"
	#include "graphics/generic/blas.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/swapchain.h"
	#include "graphics/generic/texture.h"
}}

namespace {

	using namespace oxc;

	c::Bool makeEmptyList(c::Test *t, gfx::Device &dev, gfx::CommandList &emptyList) {
		return
			c::Test_assert(t, "createList", dev.createCommandList(4 * c::KIBI, 64, 16, emptyList, true, &t->err)) &&
			c::Test_assert(t, "beginList", emptyList.begin(true, &t->err)) &&
			c::Test_assert(t, "endList", emptyList.end(&t->err));
	}

	void pullCompleted(void *resource, void *context) {
		(void) resource;
		++*(c::U32*)context;
	}

	void streamPulled(void *resource, c::Bool ok, void *context) {
		(void) resource;
		*(c::U32*)context += ok ? 1 : 0x100;
	}

	struct PixelPull {
		c::U32 count;
		c::U32 first;
		c::U32 mismatches;
	};

	void pixelsPulled(void *resource, void *dataPtr, void *context) {

		(void) resource;

		const c::Buffer *data = (const c::Buffer*) dataPtr;
		PixelPull *result = (PixelPull*) context;
		++result->count;

		if(!data || c::Buffer_length(*data) < 4)
			return;

		const c::U32 *texels = (const c::U32*) data->ptr;
		result->first = texels[0];

		for(c::U64 i = 0; i * 4 + 4 <= c::Buffer_length(*data); ++i)
			result->mismatches += texels[i] != texels[0];
	}

	//The bit position GraphicsDevice_logThrottled files a message under.

	c::U8 messageSlot(c::EGraphicsDeviceMessage message) {

		c::U8 slot = 0;

		for(c::U64 bit = (c::U64) message; bit > 1; bit >>= 1)
			++slot;

		return slot;
	}

	//Whether the submit flush has run since this was made, which it counts through the throttled log.

	struct SplitWatch {

		c::GraphicsDevice *device;
		c::U8 slot;
		c::I64 folded, last;

		explicit SplitWatch(c::GraphicsDevice *dev) noexcept :
			device(dev), slot(messageSlot(c::EGraphicsDeviceMessage_SubmitFlushed)),
			folded(c::AtomicI64_load(&dev->logFolded[slot])), last(c::AtomicI64_load(&dev->logLast[slot])) { }

		[[nodiscard]] c::Bool tripped() const noexcept {
			return
				c::AtomicI64_load(&device->logFolded[slot]) != folded ||
				c::AtomicI64_load(&device->logLast[slot]) != last;
		}
	};

	struct ThresholdGuard {

		c::U64 *threshold;
		c::U64 original;

		ThresholdGuard(c::U64 *ptr, c::U64 value) noexcept : threshold(ptr), original(*ptr) { *ptr = value; }
		~ThresholdGuard() noexcept { *threshold = original; }

		ThresholdGuard(const ThresholdGuard&) = delete;
		ThresholdGuard &operator=(const ThresholdGuard&) = delete;
	};

	//One 64 x 64 RGBA8 texture, which queues 16 KiB of upload.

	constexpr c::U16 BUDGET_SIDE = 64;
	constexpr c::U64 BUDGET_TEXTURE_BYTES = (c::U64) BUDGET_SIDE * BUDGET_SIDE * 4;

	c::Bool makeBudgetTexture(c::Test *t, gfx::Device &dev, gfx::DeviceTexture &texture) {

		c::Buffer data = c::Buffer_createNull();

		if(!c::Test_assert(t, "texelAlloc", c::Buffer_createEmptyBytes(BUDGET_TEXTURE_BYTES, dev.alloc(), &data, &t->err)))
			return false;

		const c::Bool made = c::Test_assert(t, "textureCreate", dev.createTexture(
			c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_CPUBacked,
			BUDGET_SIDE, BUDGET_SIDE, 1, "Budget texture", &data, texture, nullptr, &t->err
		));

		c::Buffer_free(&data, dev.alloc());
		return made;
	}

	//A regression of the failure path hangs, and a hung suite reports nothing.
	//Past the limit this names the leg and ends the process.

	struct Watchdog {
		c::AtomicI64 done;
		c::Ns limit;
		const c::Allocator *alloc;
		const c::C8 *what;
	};

	void watchdogRun(void *ptr) {

		Watchdog *w = (Watchdog*) ptr;
		const c::Ns start = c::Time_now();

		while(!c::AtomicI64_load(&w->done)) {

			if(c::Time_now() - start > w->limit) {
				Log::errorLn(*w->alloc, "%s didn't finish within its time limit, the device is likely wedged", w->what);
				_Exit(1);
			}

			c::Thread_sleep(50 * c::MS);
		}
	}
}

//A frame of only swapchains is accepted by GraphicsDeviceRef_submitCommands, so it has to work on every backend.
//Over a VIRTUAL window so it runs headless; the execute is the same for both kinds.

extern "C" void Test_graphicsSubmitSwapchainOnly(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsDevice/submitSwapchainOnly");

	Device dev = Device::share(deviceRef);

	c::WindowManager manager = {};
	c::WindowRef *windowRef = NULL;

	const c::WindowManagerCallbacks managerCallbacks = {};

	if(!c::Test_assert(t, "createManager", c::WindowManager_create(managerCallbacks, 0, &manager, e_rr)))
		return;

	const c::WindowCallbacks windowCallbacks = {};
	const c::CharString title = c::CharString_createRefCStrConst("Swapchain only submit test");

	const c::I32x2 pos = c::I32x2_create2(0, 0);
	const c::I32x2 size = c::EResolution_get(c::EResolution_SD);
	const c::I32x2 maxSize = c::I32x2_create2(4096, 4096);

	if(!c::Test_assert(t, "createVirtualWindow", c::WindowManager_createWindow(
		&manager, c::EWindowType_Virtual, pos, size, size, maxSize,
		c::EWindowHint_None, title, windowCallbacks, c::EWindowFormat_AutoRGBA8, 0, &windowRef, e_rr
	)))
		goto clean;

	{
		Swapchain swapchain;

		if(!c::Test_assert(t, "createSwapchain", dev.createSwapchain(
			RefPtr_data(windowRef, c::Window), false, swapchain, {}, e_rr
		)))
			goto clean;

		const c::U8 fif = dev.framesInFlight();
		const c::U8 images = c::TextureRef_getUnifiedTexture(swapchain.handle(), NULL).images;
		const c::U8 startImage = c::TextureRef_getUnifiedTexture(swapchain.handle(), NULL).currentImageId;

		//More than framesInFlight, so every frame slot is reused by a frame that recorded nothing.

		for(c::U32 i = 0; i < (c::U32) fif + 1; ++i)
			if(!c::Test_assert(t, "submitSwapchainOnly", dev.submit({}, { &swapchain }, 0, 0, e_rr)))
				break;

		c::Test_assert(t, "waitSwapchainOnly", dev.wait(e_rr));

		c::Test_assert(
			t, "ringAdvanced",
			c::TextureRef_getUnifiedTexture(swapchain.handle(), NULL).currentImageId == (startImage + fif + 1) % images
		);

		//A frame of only swapchains carries the pending uploads and pulls as well.
		//cpuData is scribbled over before the pull, so only the bytes the upload put on the device can restore it.

		c::U8 bytes[32];

		for(c::U8 i = 0; i < 32; ++i)
			bytes[i] = (c::U8) (i * 7 + 1);

		c::Buffer bytesRef = c::Buffer_createRefConst(bytes, sizeof(bytes));
		DeviceBuffer transfer;

		if(c::Test_assert(t, "createTransfer", dev.createBufferData(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_CPUBacked, "Swapchain only transfer", &bytesRef, transfer,
			nullptr, e_rr
		))) {

			c::Test_assert(t, "uploadSwapchainOnly", dev.submit({}, { &swapchain }, 0, 0, e_rr));

			for(c::U8 i = 0; i < 32; ++i)
				transfer.data()->cpuData.ptrNonConst[i] = 0xCC;

			c::U32 pulled = 0;

			c::Test_assert(t, "queueTransferPull", transfer.pullRegion(0, 0, pullCompleted, &pulled, e_rr));
			c::Test_assert(t, "pullSwapchainOnly", dev.submit({}, { &swapchain }, 0, 0, e_rr));
			c::Test_assert(t, "waitTransfer", dev.wait(e_rr));
			c::Test_assert(t, "transferPulledBack", pulled == 1 && c::Buffer_eq(transfer.data()->cpuData, bytesRef));
		}

		CommandList commandList;

		if(c::Test_assert(t, "createList", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr))) {

			const c::ImageRange all = {};

			c::Test_assert(t, "begin", commandList.begin(true, e_rr));

			{
				CommandScope scope = commandList.scope({}, 1, {}, e_rr);
				c::Test_assert(t, "scope", (c::Bool) scope);
				c::Test_assert(t, "clear", scope.clearImagef(c::F32x4_create4(0, 1, 0, 1), all, swapchain.handle(), e_rr));
				c::Test_assert(t, "scopeEnd", scope.end(e_rr));
			}

			c::Test_assert(t, "end", commandList.end(e_rr));

			PixelPull pulled = {};

			c::Test_assert(t, "queuePull", c::TextureRef_pullRegion(
				swapchain.handle(), 0, 0, 0, 0, 0, 0, 0, pixelsPulled, &pulled, e_rr
			));

			c::Test_assert(t, "submitAfter", dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr));
			c::Test_assert(t, "waitAfter", dev.wait(e_rr));

			c::Test_assert(t, "pullCompleted", pulled.count == 1);
			c::Test_assert(t, "pullIsClearColor", pulled.first == 0xFF00FF00u && !pulled.mismatches);
		}

		//Before the window, since the swapchain holds a WEAK reference to it.

		swapchain.release();
	}

clean:

	if(windowRef)
		c::RefPtr_dec(&windowRef);

	c::WindowManager_free(&manager);
}

//Uploads crossing flushThreshold split the submit mid recording, which is lowered here since the real one is a fraction
// of the heap.
//Every upload has to land on both sides of every split, and completedSubmitId stops one short of submitId until a real wait.
//The pulls ride the part that executes last, so they also catch a wait that returns before that part has run.

extern "C" void Test_graphicsSubmitFlush(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Test_setModule(t, "GraphicsDevice/submitFlush");

	Device dev = Device::share(deviceRef);
	c::GraphicsDevice *device = c::deviceOf(dev.handle());
	const c::Allocator *alloc = dev.alloc();

	CommandList emptyList;

	if(!makeEmptyList(t, dev, emptyList) || !c::Test_assert(t, "idle", dev.wait(&t->err)))
		return;

	//A submit left in flight, so the split's wait is what proves it complete

	if(!c::Test_assert(t, "submitBefore", dev.submit({ &emptyList }, {}, 0, 0, &t->err)))
		return;

	const c::U64 submitBefore = device->submitId;

	c::Test_assert(t, "beforeNotComplete", device->completedSubmitId < submitBefore);

	//Eight 16 KiB textures against a 40 KiB threshold: a split after every third.

	constexpr c::U32 count = 8;
	constexpr c::U16 side = 64;

	DeviceTexture textures[count];
	c::U32 pulled[count] = {};
	c::Bool made = true;

	for (c::U32 i = 0; made && i < count; ++i) {

		c::Buffer dat = c::Buffer_createNull();

		made = c::Test_assert(t, "texelAlloc", c::Buffer_createUninitializedBytes(
			(c::U64) side * side * 4, alloc, &dat, &t->err
		));

		if(!made)
			break;

		for(c::U32 j = 0; j < (c::U32) side * side; ++j)
			((c::U32*)dat.ptrNonConst)[j] = (i << 24) | j;

		made = c::Test_assert(t, "textureCreate", dev.createTexture(
			c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_CPUBacked,
			side, side, 1, "Flush split texture", &dat, textures[i], nullptr, &t->err
		));

		if(!made) {
			c::Buffer_free(&dat, alloc);
			break;
		}

		made = c::Test_assert(t, "queuePull", textures[i].pullRegion(0, 0, 0, 0, 0, 0, pullCompleted, &pulled[i], &t->err));
	}

	if(!made)
		return;

	const c::U8 slot = messageSlot(c::EGraphicsDeviceMessage_SubmitFlushed);
	const c::I64 foldedBefore = c::AtomicI64_load(&device->logFolded[slot]);
	const c::I64 lastBefore = c::AtomicI64_load(&device->logLast[slot]);

	const c::U64 threshold = device->flushThreshold;
	device->flushThreshold = 40 * c::KIBI;

	const c::Bool submitted = c::Test_assert(t, "submitSplit", dev.submit({}, {}, 0, 0, &t->err));

	device->flushThreshold = threshold;

	if(!submitted)
		return;

	c::Test_assert(
		t, "splitHappened",
		c::AtomicI64_load(&device->logFolded[slot]) != foldedBefore || c::AtomicI64_load(&device->logLast[slot]) != lastBefore
	);

	c::Test_assert(t, "splitCompletedBefore", device->completedSubmitId == submitBefore);
	c::Test_assert(t, "splitNotSelf", device->submitId == submitBefore + 1);

	//Clearing the host copy makes the comparison one against what the device holds, not the source of the upload.

	for(c::U32 i = 0; i < count; ++i)
		c::Test_assert(t, "clearHostCopy", c::Buffer_unsetAllBits(textures[i].data()->cpuData, &t->err));

	if(!c::Test_assert(t, "waitSplit", dev.wait(&t->err)))
		return;

	c::Test_assert(t, "waitCompletesAll", device->completedSubmitId == device->submitId);

	c::U32 intact = 0;

	for (c::U32 i = 0; i < count; ++i) {

		const c::Buffer data = textures[i].data()->cpuData;

		if(pulled[i] != 1 || c::Buffer_length(data) < (c::U64) side * side * 4)
			continue;

		c::Bool match = true;

		for(c::U32 j = 0; match && j < (c::U32) side * side; ++j)
			match = ((const c::U32*)data.ptr)[j] == ((i << 24) | j);

		intact += match;
	}

	c::Test_assert(t, "uploadsIntact", intact == count);
}

//The budget counts queued work as it is queued and gives it back when a submit takes it, so a caller can submit by it.
//A caller that submits before pending plus its next 16 KiB texture reaches the 40 KiB threshold never has the device
// split a submit, where one that ignores the budget does.

extern "C" void Test_graphicsSubmitBudget(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Test_setModule(t, "GraphicsDevice/submitBudget");

	Device dev = Device::share(deviceRef);
	c::GraphicsDevice *device = c::deviceOf(dev.handle());
	c::Error *e_rr = &t->err;

	//Whatever earlier modules left queued goes first

	if(dev.submitBudget().pendingBytes && !gfxtest::submitTransfers(t, dev))
		return;

	const c::GraphicsSubmitBudget idle = dev.submitBudget();

	c::Test_assert(t, "idleBytes", !idle.pendingBytes);
	c::Test_assert(t, "idlePrimitives", !idle.pendingPrimitives);
	c::Test_assert(t, "thresholdBytes", idle.thresholdBytes && idle.thresholdBytes == device->flushThreshold);
	c::Test_assert(
		t, "thresholdPrimitives",
		idle.thresholdPrimitives && idle.thresholdPrimitives == device->flushThresholdPrimitives
	);

	const c::U64 bufferSize = 64 * c::KIBI;

	{
		DeviceBuffer buffer;

		if(!c::Test_assert(t, "createBuffer", dev.createBuffer(
			c::EDeviceBufferUsage_None,
			(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderRead | c::EGraphicsResourceFlag_CPUBacked),
			"Budget buffer", bufferSize, buffer, nullptr, e_rr
		)))
			return;

		c::Test_assert(t, "bufferQueued", dev.submitBudget().pendingBytes == bufferSize);

		if(!gfxtest::submitTransfers(t, dev))
			return;

		c::Test_assert(t, "bufferSubmitted", !dev.submitBudget().pendingBytes);

		//A mark that meets a pending range merges into it, rounded out to 256 bytes, and the budget follows the union.

		struct Mark { c::U64 offset, count, queued; };

		const Mark marks[] = {
			{ 1000, 100, 100 },
			{ 1020, 50, 512 },
			{ 1100, 100, 512 },
			{ 1200, 400, 1024 },
			{ 40000, 10, 1034 },
			{ 0, 0, bufferSize }
		};

		for(const Mark &mark : marks) {
			c::Test_assert(t, "markDirty", buffer.markDirty(mark.offset, mark.count, e_rr));
			c::Test_assert(t, "markCountedOnce", dev.submitBudget().pendingBytes == mark.queued);
		}

		c::Test_assert(t, "refusedMark", !buffer.markDirty(bufferSize, 1));
		c::Test_assert(t, "refusedMarkQueuesNothing", dev.submitBudget().pendingBytes == bufferSize);

		if(!gfxtest::submitTransfers(t, dev))
			return;

		c::Test_assert(t, "marksSubmitted", !dev.submitBudget().pendingBytes);
	}

	//A buffer freed before its upload gives its share back

	{
		DeviceTexture texture;

		if(!makeBudgetTexture(t, dev, texture))
			return;

		c::Test_assert(t, "textureQueued", dev.submitBudget().pendingBytes == BUDGET_TEXTURE_BYTES);

		{
			DeviceBuffer dropped;

			if(!c::Test_assert(t, "createDropped", dev.createBuffer(
				c::EDeviceBufferUsage_None,
				(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderRead | c::EGraphicsResourceFlag_CPUBacked),
				"Budget dropped buffer", bufferSize, dropped, nullptr, e_rr
			)))
				return;

			c::Test_assert(t, "bothQueued", dev.submitBudget().pendingBytes == BUDGET_TEXTURE_BYTES + bufferSize);
		}

		c::Test_assert(t, "droppedGivenBack", dev.submitBudget().pendingBytes == BUDGET_TEXTURE_BYTES);

		if(!gfxtest::submitTransfers(t, dev))
			return;

		c::Test_assert(t, "textureSubmitted", !dev.submitBudget().pendingBytes);

		//Overlapping marks merge into the box around both, which counts once

		c::Test_assert(t, "textureMark", texture.markDirty(0, 0, 0, 8, 8, 1, e_rr));
		c::Test_assert(t, "textureMarkQueued", dev.submitBudget().pendingBytes == 8 * 8 * 4);
		c::Test_assert(t, "textureMarkOverlap", texture.markDirty(4, 4, 0, 8, 8, 1, e_rr));
		c::Test_assert(t, "textureOverlapCountsOnce", dev.submitBudget().pendingBytes == 12 * 12 * 4);

		if(!gfxtest::submitTransfers(t, dev))
			return;

		c::Test_assert(t, "textureMarksSubmitted", !dev.submitBudget().pendingBytes);
	}

	constexpr c::U32 count = 8;

	const ThresholdGuard guard(&device->flushThreshold, 40 * c::KIBI);

	{
		const SplitWatch watch(device);
		DeviceTexture textures[count];

		for(c::U32 i = 0; i < count; ++i) {

			const c::GraphicsSubmitBudget budget = dev.submitBudget();

			if(budget.pendingBytes + BUDGET_TEXTURE_BYTES >= budget.thresholdBytes && !gfxtest::submitTransfers(t, dev))
				return;

			if(!makeBudgetTexture(t, dev, textures[i]))
				return;
		}

		if(!gfxtest::submitTransfers(t, dev))
			return;

		c::Test_assert(t, "budgetSplitNeverFlushes", !watch.tripped());
	}

	{
		const SplitWatch watch(device);
		DeviceTexture textures[count];

		for(c::U32 i = 0; i < count; ++i)
			if(!makeBudgetTexture(t, dev, textures[i]))
				return;

		c::Test_assert(t, "ignoredBudgetQueued", dev.submitBudget().pendingBytes == count * BUDGET_TEXTURE_BYTES);

		if(!gfxtest::submitTransfers(t, dev))
			return;

		c::Test_assert(t, "ignoredBudgetFlushes", watch.tripped());
		c::Test_assert(t, "ignoredBudgetSubmitted", !dev.submitBudget().pendingBytes);
	}
}

//The same for BLAS builds: a BLAS counts once from the moment a build of it is recorded, however many lists hold it,
// for as long as a build of it has work to do at a submit.
//Each BLAS here covers 4 triangles; with the threshold at 6 a recording holds one build before the next would reach it.

extern "C" void Test_graphicsSubmitBudgetBlas(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Test_setModule(t, "GraphicsDevice/submitBudgetBlas");

	Device dev = Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	if(!(dev.info().capabilities.flags.features & c::EGraphicsFeatures_Raytracing)) {
		c::Test_print(t, "Device lacks raytracing, skipping BLAS submit budget tests");
		return;
	}

	gfxtest::RtDedicatedDevice dedicated(t, dev);

	if(!dedicated)
		return;

	c::GraphicsDevice *device = c::deviceOf(dev.handle());
	const c::Allocator *alloc = dev.alloc();

	constexpr c::U32 TRIANGLES = 4;

	//The first 8 serve the sequences up to the cases below, which each take a fresh unbuilt one

	constexpr c::U32 TWICE = 8, TWO_LISTS = 9, CLEARED = 10, LIST_FREED = 11, BLAS_FREED = 12;
	constexpr c::U32 KEPT = 13, HIDDEN = 14;
	constexpr c::U32 UPDATABLE = 15, UPDATABLE_TWO = 16;
	constexpr c::U32 BLAS_TOTAL = 17;

	OwnedList<c::Buffer> soup(alloc);

	if(!c::Test_assert(t, "allocSoup", c::Buffer_createUninitializedBytes(
		(c::U64) TRIANGLES * 3 * 4 * sizeof(c::F32), alloc, &soup.list, e_rr
	)))
		return;

	c::F32 *verts = (c::F32*) soup.list.ptrNonConst;

	for(c::U32 i = 0; i < TRIANGLES * 3; ++i) {
		verts[i * 4 + 0] = (c::F32) (i / 3) + (i % 3 == 1 ? 1.0f : 0.0f);
		verts[i * 4 + 1] = i % 3 == 2 ? 1.0f : 0.0f;
		verts[i * 4 + 2] = 0;
		verts[i * 4 + 3] = 1;
	}

	DeviceBuffer positions;

	if(!c::Test_assert(t, "createPositions", dev.createBufferData(
		c::EDeviceBufferUsage_ASReadExt, c::EGraphicsResourceFlag_None, "Budget positions", &soup.list, positions, nullptr, e_rr
	)))
		return;

	const c::BLASGeometry geometry = c::BLASGeometry_unindexed(c::ETextureFormatId_RGBA32f, 0, 16, positions.region());
	const c::BLASCreateInfo info = c::BLASCreateInfo_single(c::ERTASBuildFlags_FastBuild, &geometry);

	const c::BLASCreateInfo infoUpdate = c::BLASCreateInfo_single(
		(c::ERTASBuildFlags) (c::ERTASBuildFlags_FastBuild | c::ERTASBuildFlags_AllowUpdate), &geometry
	);

	Blas blases[BLAS_TOTAL];

	for(c::U32 i = 0; i < BLAS_TOTAL; ++i)
		if(!c::Test_assert(t, "createBlas", dev.createBlas(i >= UPDATABLE ? infoUpdate : info, "Budget BLAS", blases[i], e_rr)))
			return;

	CommandList list;

	if(!c::Test_assert(t, "createList", dev.createCommandList(c::KIBI, 32, 32, list, true, e_rr)))
		return;

	c::U32 scopeId = 0;

	const auto recordIn = [&](CommandList &into, c::U32 blas) -> c::Bool {

		CommandScope scope = into.scope({}, scopeId++, {}, e_rr);

		return
			c::Test_assert(t, "scope", (c::Bool) scope) &&
			c::Test_assert(t, "updateBlas", scope.updateBlas(blases[blas], e_rr));
	};

	const auto record = [&](c::U32 blas) -> c::Bool { return recordIn(list, blas); };

	const auto pending = [&]() { return dev.submitBudget().pendingPrimitives; };

	if(!c::Test_assert(t, "begin", list.begin(true, e_rr)))
		return;

	c::Test_assert(t, "blasIdle", !pending());

	if(!record(0))
		return;

	c::Test_assert(t, "firstBuildQueued", pending() == TRIANGLES);

	if(!record(1))
		return;

	c::Test_assert(t, "secondBuildQueued", pending() == TRIANGLES * 2);

	if(!c::Test_assert(t, "end", list.end(e_rr)))
		return;

	c::Test_assert(t, "queuedUntilSubmitted", pending() == TRIANGLES * 2);

	if(!gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "buildsSubmitted", !pending());

	if(!c::Test_assert(t, "beginRebuild", list.begin(true, e_rr)) || !record(0))
		return;

	c::Test_assert(t, "rebuildQueuesNothing", !pending());

	if(!c::Test_assert(t, "endRebuild", list.end(e_rr)))
		return;

	if(!c::Test_assert(t, "beginDropped", list.begin(true, e_rr)) || !record(2))
		return;

	c::Test_assert(t, "droppedQueued", pending() == TRIANGLES);

	if(!c::Test_assert(t, "beginAgain", list.end(e_rr) && list.begin(true, e_rr)))
		return;

	c::Test_assert(t, "droppedGivenBack", !pending());

	if (
		!c::Test_assert(t, "closeCleared", list.end(e_rr)) ||
		!c::Test_assert(t, "beginTwice", list.begin(true, e_rr)) || !record(TWICE) || !record(TWICE)
	)
		return;

	c::Test_assert(t, "twiceInOneList", pending() == TRIANGLES);

	if(!c::Test_assert(t, "endTwice", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "twiceSubmitted", !pending());

	CommandList second;

	if(!c::Test_assert(t, "createSecond", dev.createCommandList(c::KIBI, 32, 32, second, true, e_rr)))
		return;

	if (
		!c::Test_assert(t, "beginShared", list.begin(true, e_rr) && second.begin(true, e_rr)) ||
		!record(TWO_LISTS) || !recordIn(second, TWO_LISTS)
	)
		return;

	c::Test_assert(t, "sharedCountsOnce", pending() == TRIANGLES);

	if(!c::Test_assert(t, "endShared", list.end(e_rr) && second.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "firstSubmitBuilds", !pending());

	if(!gfxtest::submitAndWait(t, dev, second))
		return;

	c::Test_assert(t, "secondSubmitTakesNothing", !pending());

	if (
		!c::Test_assert(t, "beginCleared", list.begin(true, e_rr) && second.begin(true, e_rr)) ||
		!record(CLEARED) || !recordIn(second, CLEARED)
	)
		return;

	c::Test_assert(t, "clearedCountsOnce", pending() == TRIANGLES);

	if(!c::Test_assert(t, "clearFirst", list.end(e_rr) && list.begin(true, e_rr)))
		return;

	c::Test_assert(t, "clearedStaysWhileHeld", pending() == TRIANGLES);

	if(!c::Test_assert(t, "clearSecond", second.end(e_rr) && second.begin(true, e_rr)))
		return;

	c::Test_assert(t, "clearedLastGivesBack", !pending());

	if(!c::Test_assert(t, "endCleared", list.end(e_rr) && second.end(e_rr)))
		return;

	{
		CommandList doomed;

		if (
			!c::Test_assert(t, "createDoomed", dev.createCommandList(c::KIBI, 32, 32, doomed, true, e_rr)) ||
			!c::Test_assert(t, "beginDoomed", doomed.begin(true, e_rr)) ||
			!recordIn(doomed, LIST_FREED)
		)
			return;

		c::Test_assert(t, "doomedQueued", pending() == TRIANGLES);

		doomed.release();
	}

	c::Test_assert(t, "freedListGivesBack", !pending());

	//A BLAS its owner dropped stays alive in the list, so its build stays queued until the list lets go

	if(!c::Test_assert(t, "beginFreed", list.begin(true, e_rr)) || !record(BLAS_FREED))
		return;

	blases[BLAS_FREED].release();

	c::Test_assert(t, "droppedBlasStaysQueued", pending() == TRIANGLES);

	if(!c::Test_assert(t, "clearFreed", list.end(e_rr) && list.begin(true, e_rr)))
		return;

	c::Test_assert(t, "freedBlasGivesBack", !pending());

	if(!c::Test_assert(t, "endFreed", list.end(e_rr)))
		return;

	//A scope that fails after recording a build is hidden at endScope and takes the build with it

	if(!c::Test_assert(t, "beginHidden", list.begin(true, e_rr)) || !record(KEPT))
		return;

	{
		CommandScope scope = list.scope({}, scopeId++, {}, e_rr);

		if (
			!c::Test_assert(t, "hiddenScope", (c::Bool) scope) ||
			!c::Test_assert(t, "hiddenBuild", scope.updateBlas(blases[HIDDEN], e_rr))
		)
			return;

		c::Test_assert(t, "hiddenQueued", pending() == TRIANGLES * 2);
		c::Test_assert(t, "hiddenRefused", !scope.dispatch1D(1));

		if(!c::Test_assert(t, "endHiddenScope", scope.end(e_rr)))
			return;
	}

	c::Test_assert(t, "hiddenGivesBack", pending() == TRIANGLES);

	if(!c::Test_assert(t, "endHidden", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "hiddenSubmitted", !pending());

	//A BLAS that can update has work at every submit, so a build recorded after it was built counts again

	if(!c::Test_assert(t, "beginUpdatable", list.begin(true, e_rr)) || !record(UPDATABLE))
		return;

	c::Test_assert(t, "updatableQueued", pending() == TRIANGLES);

	if(!c::Test_assert(t, "endUpdatable", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "updatableSubmitted", !pending());

	if(!c::Test_assert(t, "beginRefit", list.begin(true, e_rr)) || !record(UPDATABLE))
		return;

	c::Test_assert(t, "refitQueued", pending() == TRIANGLES);

	if(!c::Test_assert(t, "endRefit", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "refitSubmitted", !pending());

	if (
		!c::Test_assert(t, "beginRefits", list.begin(true, e_rr) && second.begin(true, e_rr)) ||
		!record(UPDATABLE_TWO) || !recordIn(second, UPDATABLE_TWO)
	)
		return;

	c::Test_assert(t, "refitsCountOnce", pending() == TRIANGLES);

	if(!c::Test_assert(t, "endRefits", list.end(e_rr) && second.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
		return;

	c::Test_assert(t, "refitStillHeld", pending() == TRIANGLES);

	if(!gfxtest::submitAndWait(t, dev, second))
		return;

	c::Test_assert(t, "refitsSubmitted", !pending());

	if(!c::Test_assert(t, "beginThreshold", list.begin(true, e_rr)))
		return;

	const ThresholdGuard guard(&device->flushThresholdPrimitives, 6);

	{
		const SplitWatch watch(device);

		for(c::U32 i = 2; i < 5; ++i) {

			if(pending() + TRIANGLES >= dev.submitBudget().thresholdPrimitives) {

				if(!c::Test_assert(t, "endSplit", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
					return;

				if(!c::Test_assert(t, "beginSplit", list.begin(true, e_rr)))
					return;
			}

			if(!record(i))
				return;
		}

		if(!c::Test_assert(t, "endLast", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
			return;

		c::Test_assert(t, "budgetSplitNeverFlushes", !watch.tripped());
	}

	//Three builds in one list, which the submit has to split

	{
		const SplitWatch watch(device);

		if(!c::Test_assert(t, "beginIgnored", list.begin(true, e_rr)))
			return;

		for(c::U32 i = 5; i < 8; ++i)
			if(!record(i))
				return;

		c::Test_assert(t, "ignoredBudgetQueued", pending() == TRIANGLES * 3);

		if(!c::Test_assert(t, "endIgnored", list.end(e_rr)) || !gfxtest::submitAndWait(t, dev, list))
			return;

		c::Test_assert(t, "ignoredBudgetFlushes", watch.tripped());
		c::Test_assert(t, "ignoredBudgetSubmitted", !pending());
	}
}

//A recording that fails after its frame slot was waited on and reset (here: an upload whose source refuses to be
// read) must leave that slot as reusable as a successful frame does.
//The failure is a hang, not an error, so this runs under a watchdog.

extern "C" void Test_graphicsSubmitFailure(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Test_setModule(t, "GraphicsDevice/submitFailure");

	Device dev = Device::share(deviceRef);
	const c::Allocator *alloc = dev.alloc();
	const c::U8 fif = dev.framesInFlight();

	CommandList emptyList;

	if(!makeEmptyList(t, dev, emptyList))
		return;

	//Every slot carries a pending frame first, so the failing frame waits on its slot and resets it

	for(c::U32 i = 0; i < fif; ++i)
		if(!c::Test_assert(t, "warmup", dev.submit({ &emptyList }, {}, 0, 0, &t->err)))
			return;

	constexpr c::U32 elems = 64;
	c::U32 source[elems];

	for(c::U32 i = 0; i < elems; ++i)
		source[i] = 0x5A000000u | (i * 3);

	const c::RefPtrType streamType = c::MemoryStream_makeType(alloc);
	c::MemoryStreamRef *stream = nullptr, *sink = nullptr;
	c::Thread *watchdogThread = nullptr;
	Watchdog watchdog = { {}, 120 * c::SECOND, alloc, "GraphicsDevice/submitFailure" };

	{
		DeviceBuffer buffer;

		if (
			!c::Test_assert(t, "sourceStream", c::MemoryStream_createFromBufferRegion(
				c::Buffer_createRefConst(source, sizeof(source)), 0, sizeof(source),
				c::EMemoryStreamFlags_None, &streamType, &stream, &t->err
			)) ||
			!c::Test_assert(t, "bufferCreate", dev.createBufferStream(
				c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRead,
				"Refused upload", (c::StreamRef*) stream, sizeof(source), buffer, false, nullptr, &t->err
			)) ||
			!c::Test_assert(t, "watchdog", c::Thread_create(alloc, watchdogRun, &watchdog, &watchdogThread, &t->err))
		)
			goto clean;

		{
			c::OxStream *str = RefPtr_data((c::StreamRef*) stream, c::OxStream);
			const c::StreamFunc read = str->read;

			str->read = c::TestGraphics_refusingRead;
			c::TestGraphics_refusedReads = 0;

			c::Error refused = c::Error_none();

			c::Test_assert(t, "failedFrameFails", !dev.submit({}, {}, 0, 0, &refused));
			c::Test_assert(t, "failedInRecording", c::TestGraphics_refusedReads != 0);
			c::Test_assert(t, "failedNotLost", !dev.isLost());

			str->read = read;
		}

		//Breadcrumbs: the failed frame looks as if a flush ran a begin whose end never executed, which reusing the slot
		// must not keep as the frame a later loss happened in.

		c::GraphicsDevice *device = c::deviceOf(dev.handle());
		const c::U8 failedFif = device->fifId;

		const c::Bool planted = device->breadcrumbs && device->breadcrumbScopes[failedFif].length;

		if(planted)
			device->breadcrumbs[(c::U64) failedFif * GRAPHICS_BREADCRUMBS] = 1;

		else c::Test_print(t, "Submit failure: no breadcrumbs for the failed frame, failedNotUnfinished is skipped");

		for(c::U32 i = 0; i < (c::U32) fif + 1; ++i)
			if(!c::Test_assert(t, "submitAfterFailure", dev.submit({ &emptyList }, {}, 0, 0, &t->err)))
				break;

		c::Test_assert(t, "waitAfterFailure", dev.wait(&t->err));
		if(planted)
			c::Test_assert(t, "failedNotUnfinished", !device->breadcrumbUnfinishedScopes.length);

		if(c::Test_assert(t, "sinkStream", c::MemoryStream_create(
			sizeof(source), c::EMemoryStreamFlags_IsWritable, &streamType, &sink, &t->err
		))) {

			c::U32 landed = 0;

			c::Test_assert(t, "queuePull", c::DeviceBufferRef_pullRegionStream(
				buffer.handle(), 0, sizeof(source), (c::StreamRef*) sink, 0, streamPulled, &landed, &t->err
			));

			c::Test_assert(t, "pullSubmit", dev.submit({}, {}, 0, 0, &t->err));
			c::Test_assert(t, "pullWait", dev.wait(&t->err));
			c::Test_assert(t, "pullLanded", landed == 1);

			c::U32 got[elems] = {};
			c::OxStream *out = RefPtr_data((c::StreamRef*) sink, c::OxStream);

			if(c::Test_assert(t, "sinkRead", c::Stream_read(
				out, 0, sizeof(got), c::Buffer_createRef(got, sizeof(got)), alloc, &t->err
			))) {

				c::Bool match = true;

				for(c::U32 i = 0; i < elems; ++i)
					match &= got[i] == source[i];

				c::Test_assert(t, "retriedUploadIntact", match);
			}
		}
	}

clean:

	c::AtomicI64_store(&watchdog.done, 1);

	if(watchdogThread)
		c::Test_assert(t, "watchdogJoin", c::Thread_waitAndCleanup(alloc, &watchdogThread, &t->err));

	//Freed while streamType, which they point at, is still on this stack

	c::RefPtr_dec((c::RefPtr**) &sink);
	c::RefPtr_dec((c::RefPtr**) &stream);
}
