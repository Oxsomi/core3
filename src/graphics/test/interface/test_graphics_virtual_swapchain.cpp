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

//graphics/test/interface/test_graphics_virtual_swapchain.cpp

//A swapchain over a VIRTUAL window: no surface, no presentation engine, images this device owns,
// and a frame that ends in memory rather than on a screen.
//That is what a machine with GPUs and no display can run, and it is the same thing an encoder or an image sequence
// consumes.
//
//What this proves is that nothing above the backend has to know:
// the swapchain is created, cleared and read back through the ordinary swapchain calls,
// and the pixels that come back are the ones the frame wrote.

#include <stdlib.h>

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/error.h"
	#include "types/base/string_base.h"
	#include "types/container/buffer.h"
	#include "types/container/texture_format.h"
	#include "types/container/memory_stream.h"
	#include "types/container/ref_ptr.h"
	#include "types/test/test.h"
	#include "platforms/platform.h"
	#include "platforms/window.h"
	#include "platforms/window_manager.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/swapchain.h"
	#include "graphics/generic/texture.h"
}}

namespace {

	//The pull hands over a tight row buffer of the whole image, so the check is every texel rather than a sample.

	struct PullResult {
		oxc::c::U32 count;
		oxc::c::U32 mismatches;
		oxc::c::U32 first;
		oxc::c::U64 length;
	};

	//The stream twin reports whether the write landed instead of handing a buffer over, since a stream write
	//runs after the GPU is done and can fail where a copy into a buffer cannot.

	struct StreamPullResult {
		oxc::c::U32 count;
		oxc::c::Bool ok;
	};

	void onStreamPulled(void *resource, oxc::c::Bool ok, void *context) {
		(void) resource;
		StreamPullResult *result = (StreamPullResult*) context;
		++result->count;
		result->ok = ok;
	}

	void onPulled(void *resource, void *dataPtr, void *context) {

		(void) resource;

		const oxc::c::Buffer *data = (const oxc::c::Buffer*) dataPtr;
		PullResult *result = (PullResult*) context;
		++result->count;

		if(!data) {
			result->length = 0;
			return;
		}

		result->length = oxc::c::Buffer_length(*data);

		const oxc::c::U32 *texels = (const oxc::c::U32*) data->ptr;

		result->first = result->length >= 4 ? texels[0] : 0;

		for(oxc::c::U64 i = 0; i * 4 + 4 <= result->length; ++i)
			result->mismatches += texels[i] != texels[0];
	}

	void onCounted(void *resource, void *context) {
		(void) resource;
		++*(oxc::c::U32*) context;
	}

	void testResizePulls(
		oxc::c::Test *t, oxc::gfx::Device &dev, oxc::gfx::Swapchain &swapchain, oxc::c::Window *window
	) {

		using namespace oxc::c;

		Error *e_rr = &t->err;

		const I32x2 oldSize = window->size;
		const U64 frameBytes = (U64) I32x2_x(oldSize) * I32x2_y(oldSize) * 4;

		const RefPtrType streamType = MemoryStream_makeType(dev.alloc());
		MemoryStreamRef *sink = NULL;

		const Bool streamCreated = MemoryStream_create(
			frameBytes, EMemoryStreamFlags_IsWritable, &streamType, &sink, e_rr
		);

		if(!Test_assert(t, "resizeStreamCreate", streamCreated))
			return;

		StreamRef *stream = (StreamRef*) sink;

		//Already recorded: the resize waits for it

		StreamPullResult recorded = {};

		const Bool recordedQueued = TextureRef_pullRegionStream(
			swapchain.handle(), 0, 0, 0, 0, 0, 0, 0, stream, 0, onStreamPulled, &recorded, e_rr
		);

		Test_assert(t, "resizeQueueRecorded", recordedQueued);

		const Bool recordedSubmitted = dev.submit({}, {}, 0, 0, e_rr);
		Test_assert(t, "resizeSubmitRecorded", recordedSubmitted);

		window->size = I32x2_create2(32, 32);

		const Bool shrunk = swapchain.resize(e_rr);
		Test_assert(t, "resizeShrink", shrunk);
		Test_assert(t, "resizeRecordedLanded", recorded.count == 1 && recorded.ok);

		//Still queued: dropped, while the pull of another resource between them stays

		U32 texels[4] = { 1, 2, 3, 4 };
		Buffer texelsRef = Buffer_createRefConst(texels, sizeof(texels));
		oxc::gfx::DeviceBuffer buffer;

		const Bool bufferCreated = dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Resize pulls buffer",
			&texelsRef, buffer, nullptr, e_rr
		);

		Test_assert(t, "resizeCreateBuffer", bufferCreated);

		StreamPullResult droppedStream = {};
		PullResult dropped = {};
		U32 bufferPulls = 0;

		const Bool streamQueued = TextureRef_pullRegionStream(
			swapchain.handle(), 0, 0, 0, 0, 0, 0, 0, stream, 0, onStreamPulled, &droppedStream, e_rr
		);

		const Bool bufferQueued = bufferCreated && buffer.pullRegion(0, sizeof(texels), onCounted, &bufferPulls, e_rr);

		const Bool textureQueued = TextureRef_pullRegion(
			swapchain.handle(), 0, 0, 0, 0, 0, 0, 0, onPulled, &dropped, e_rr
		);

		Test_assert(t, "resizeQueueStream", streamQueued);
		Test_assert(t, "resizeQueueBuffer", bufferQueued);
		Test_assert(t, "resizeQueueTexture", textureQueued);

		window->size = I32x2_create2(16, 16);

		const Bool shrunkAgain = swapchain.resize(e_rr);
		Test_assert(t, "resizeShrinkAgain", shrunkAgain);
		Test_assert(t, "resizeStreamDropped", droppedStream.count == 1 && !droppedStream.ok);

		const Bool submitted = dev.submit({}, {}, 0, 0, e_rr);
		Test_assert(t, "resizeSubmit", submitted);

		const Bool waited = dev.wait(e_rr);
		Test_assert(t, "resizeWait", waited);

		Test_assert(t, "resizeStreamDroppedOnce", droppedStream.count == 1);
		Test_assert(t, "resizeTextureDropped", !dropped.count);
		Test_assert(t, "resizeBufferKept", bufferPulls == 1);

		//Freed while streamType is still on this stack

		RefPtr_dec((RefPtr**) &sink);
	}
}

extern "C" void Test_graphicsVirtualSwapchain(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsDevice/virtualSwapchain");

	Device dev = Device::share(deviceRef);

	c::WindowManager manager = {};
	c::WindowRef *windowRef = NULL;

	const c::WindowManagerCallbacks managerCallbacks = {};

	if(!c::Test_assert(t, "createManager", c::WindowManager_create(managerCallbacks, 0, &manager, e_rr)))
		return;

	//A virtual window is always available, which is the whole point: no display server has to exist.

	const c::WindowCallbacks windowCallbacks = {};
	const c::CharString title = c::CharString_createRefCStrConst("Virtual swapchain test");

	const c::I32x2 pos = c::I32x2_create2(0, 0);
	const c::I32x2 size = c::EResolution_get(c::EResolution_SD);
	const c::I32x2 maxSize = c::I32x2_create2(4096, 4096);

	if(!c::Test_assert(t, "createVirtualWindow", c::WindowManager_createWindow(
		&manager, c::EWindowType_Virtual, pos, size, size, maxSize,
		c::EWindowHint_None, title, windowCallbacks, c::EWindowFormat_AutoRGBA8, 0, &windowRef, e_rr
	)))
		goto clean;

	{
		c::Window *window = RefPtr_data(windowRef, c::Window);

		Swapchain swapchain;

		//The call a windowed app already makes; a virtual window simply has no native handle to acquire from.

		if(!c::Test_assert(t, "createSwapchain", dev.createSwapchain(window, false, swapchain, {}, e_rr)))
			goto clean;

		{
			using namespace oxc::c;

			gfx::Swapchain refused;
			Error err = Error_none();
			const Bool invalidMode = dev.createSwapchain(
				window, false, refused, { ESwapchainPresentMode_Fifo, ESwapchainPresentMode_Count }, &err
			);

			Test_assert(t, "invalidPresentMode", !invalidMode && !refused);
			Test_assert(t, "invalidPresentModeError", err.genericError == EGenericError_InvalidParameter && err.paramId == 1);
		}

		const c::UnifiedTexture tex = c::TextureRef_getUnifiedTexture(swapchain.handle(), NULL);

		c::Test_assert(t, "swapchainSized",
			tex.width == (c::U16) c::I32x2_x(window->size) && tex.height == (c::U16) c::I32x2_y(window->size)
		);

		//A ring, so frames in flight do not write the image a previous frame is still reading.
		//A virtual swapchain owns its images rather than taking them from a presentation engine, so it holds
		// EXACTLY framesInFlight of them, one per frame that can be in flight, with no driver to add slack.

		c::Test_assert(t, "swapchainRing", tex.images == RefPtr_data(deviceRef, c::GraphicsDevice)->framesInFlight);
		c::Test_assert(t, "swapchainOwnsImages", !!(tex.resource.flags & c::EGraphicsResourceFlag_InternalOwnsImages));

		//Always an RGBA order for a virtual swapchain, never a BGR one, so a pull reads back in natural channel
		// order and can be compared to a clear byte for byte rather than against both orderings.

		c::Test_assert(t, "swapchainRGBA8", tex.textureFormatId == c::ETextureFormatId_RGBA8);

		CommandList commandList;

		if(c::Test_assert(t, "createList", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr))) {

			const c::ImageRange all = {};

			c::Test_assert(t, "begin", commandList.begin(true, e_rr));

			{
				CommandScope scope = commandList.scope({}, 1, {}, e_rr);
				c::Test_assert(t, "scope", (c::Bool) scope);

				c::Test_assert(t, "clear", scope.clearImagef(
					c::F32x4_create4(1, 0, 0, 1), all, swapchain.handle(), e_rr
				));

				c::Test_assert(t, "scopeEnd", scope.end(e_rr));
			}

			c::Test_assert(t, "end", commandList.end(e_rr));

			//Submitted WITH the swapchain, which is the path that acquires and presents for a physical one.
			//Twice, so the ring advances and the second frame lands on a different image than the first.

			c::Test_assert(t, "submit", dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr));

			//And the frame is readable, which is what makes this an output rather than a discard:
			// the same pull an encoder or an image writer would use.

			//Queued BEFORE the submit it is meant to observe, which is the only way a pull reaches a rendered
			// swapchain image: GraphicsDeviceRef_flushPendingPulls records the copy after that submit's own
			// commands, reading whichever image the ring is on, and the present at the end of the same submit
			// then advances past it.
			//Queuing it after both submits instead copies the image the NEXT frame would write, which nothing has
			// drawn to yet; that reads back uniform, so only the comparison against the clear catches it.

			PullResult pulled = {};

			c::Test_assert(t, "queuePull", c::TextureRef_pullRegion(
				swapchain.handle(), 0, 0, 0, 0, 0, 0, 0, onPulled, &pulled, e_rr
			));

			//So the second frame is both the one that proves the ring moved and the one the pull carries back.
			//Waiting completes every frame in flight, which is what lets the recorded readback land and report.

			c::Test_assert(t, "submitAgain", dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr));
			c::Test_assert(t, "wait", dev.wait(e_rr));

			c::Test_assert(t, "pullCompleted", pulled.count == 1);
			c::Test_assert(t, "pullSized", pulled.length == (c::U64) c::I32x2_x(size) * c::I32x2_y(size) * 4);
			c::Test_assert(t, "pullUniform", !pulled.mismatches);

			//Against the CLEAR, rather than merely against itself: an image nothing ever wrote reads back uniform too,
			// and that is exactly the result this test exists to refuse.
			//A virtual swapchain is RGBA8, so opaque red reads back in exactly one channel order and the other is
			// no longer accepted, which is what owning the format rather than taking a surface's buys.

			c::Test_assert(t, "pullIsClearColor", pulled.first == 0xFF0000FFu);

			//The same frame again, taken through a STREAM rather than a buffer the runtime allocates to hand
			//over. That is the shape an encoder or an image sequence wants: the pixels go straight to where
			// they are kept, and nothing the size of a frame is allocated to pass them along.

			const c::U64 frameBytes = (c::U64) c::I32x2_x(size) * c::I32x2_y(size) * 4;
			const c::RefPtrType streamType = c::MemoryStream_makeType(dev.alloc());
			c::MemoryStreamRef *sink = NULL;

			if(c::Test_assert(t, "streamCreate", c::MemoryStream_create(
				frameBytes, c::EMemoryStreamFlags_IsWritable, &streamType, &sink, e_rr
			))) {

				StreamPullResult streamed = {};

				//Queued before the submit it observes, for the reason the buffer pull above is

				c::Test_assert(t, "queueStreamPull", c::TextureRef_pullRegionStream(
					swapchain.handle(), 0, 0, 0, 0, 0, 0, 0,
					(c::StreamRef*) sink, 0, onStreamPulled, &streamed, e_rr
				));

				c::Test_assert(t, "submitStreamPull", dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr));
				c::Test_assert(t, "waitStreamPull", dev.wait(e_rr));

				c::Test_assert(t, "streamPullCompleted", streamed.count == 1);
				c::Test_assert(t, "streamPullLanded", streamed.ok);

				//Read back out of the stream and held to the same clear the buffer pull was

				c::U32 firstTexel = 0;
				c::OxStream *str = RefPtr_data((c::StreamRef*) sink, c::OxStream);

				if(c::Test_assert(t, "streamPullRead", c::Stream_read(
					str, 0, sizeof(firstTexel), c::Buffer_createRef(&firstTexel, sizeof(firstTexel)),
					dev.alloc(), e_rr
				)))
					c::Test_assert(t, "streamPullIsClearColor", firstTexel == 0xFF0000FFu);

				//Freed while streamType, which it points at, is still on this stack

				c::RefPtr_dec((c::RefPtr**) &sink);
			}

			//Another color every frame, so drawing to the wrong image of the swapchain is visible

			if(!(dev.info().capabilities.flags.features & c::EGraphicsFeatures_DirectRendering))
				c::Test_print(t, "Device lacks direct rendering, skipping the per frame render rows");

			else {
				using namespace oxc::c;

				for(U8 i = 0; i < 4; ++i) {

					AttachmentInfo color = { .image = swapchain.handle(), .load = ELoadAttachmentType_Clear };
					color.color.colorf[0] = (F32) (i & 1);
					color.color.colorf[1] = (F32) (i >> 1);
					color.color.colorf[3] = 1;

					Test_assert(t, "beginRender", commandList.begin(true, e_rr));

					{
						gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
						CommandRender render = scope.render(I32x2_zero, size, { color }, NULL, e_rr);
						Test_assert(t, "render", (Bool) render);
					}

					PullResult rendered = {};

					const Bool submitted =
						commandList.end(e_rr) &&
						TextureRef_pullRegion(swapchain.handle(), 0, 0, 0, 0, 0, 0, 0, onPulled, &rendered, e_rr) &&
						dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr) && dev.wait(e_rr);

					const U32 expected = 0xFF000000 | (i & 1 ? 0xFF : 0) | (i >> 1 ? 0xFF00 : 0);
					Test_assert(t, "submitRender", submitted && rendered.count == 1);
					Test_assert(t, "renderCurrentImage", !rendered.mismatches && rendered.first == expected);
				}
			}
		}

		testResizePulls(t, dev, swapchain, window);

		//Before the window, since the swapchain holds a WEAK reference to it.

		swapchain.release();
	}

clean:

	if(windowRef)
		RefPtr_dec(&windowRef);

	c::WindowManager_free(&manager);
}

//A PHYSICAL swapchain acquires from and presents to a presentation engine.
//
//Nothing else in this suite creates one, so this is the only guard over the physical acquire and present paths.
//
//OPT IN, through OXC3_TEST_PRESENT=1, because presenting means a real window appears and takes the keyboard from
// whoever is typing.
//The rest of this suite is headless-safe and stays that way.
//Leaving the variable clear is not a way of detecting a headless machine either,
// since the backend falls back to the default display socket when WAYLAND_DISPLAY is unset and would open a window
// anyway.

extern "C" void Test_graphicsPhysicalSwapchain(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsDevice/physicalSwapchain");

	c::Bool present = false;
	c::Platform_getEnvBool(c::CharString_createRefCStrConst("OXC3_TEST_PRESENT"), t->alloc, &present, NULL);

	if(!present) {
		c::Test_print(t, "OXC3_TEST_PRESENT is unset, skipping the leg that opens a window and presents");
		return;
	}

	Device dev = Device::share(deviceRef);

	if(!(dev.info().capabilities.flags.features & c::EGraphicsFeatures_DirectRendering)) {
		c::Test_print(t, "Device lacks direct rendering, skipping the presented swapchain leg");
		return;
	}

	c::WindowManager manager = {};
	c::WindowRef *windowRef = NULL;

	const c::WindowManagerCallbacks managerCallbacks = {};

	if(!c::Test_assert(t, "createManager", c::WindowManager_create(managerCallbacks, 0, &manager, e_rr)))
		return;

	const c::WindowCallbacks windowCallbacks = {};
	const c::CharString title = c::CharString_createRefCStrConst("Physical swapchain test");

	const c::I32x2 pos = c::I32x2_create2(0, 0);
	const c::I32x2 size = c::EResolution_get(c::EResolution_SD);
	const c::I32x2 maxSize = c::I32x2_create2(4096, 4096);

	//A refusal here is the expected result on a machine with no display,
	// so the error is swallowed rather than asserted on:
	// it is the difference between "cannot run" and "ran and failed".

	if(!c::WindowManager_createWindow(
		&manager, c::EWindowType_Physical, pos, size, size, maxSize,
		c::EWindowHint_None, title, windowCallbacks, c::EWindowFormat_AutoRGBA8, 0, &windowRef, NULL
	)) {
		c::Test_print(t, "No physical window available, skipping the presented swapchain leg");
		c::WindowManager_free(&manager);
		return;
	}

	{
		c::Window *window = RefPtr_data(windowRef, c::Window);

		Swapchain swapchain;

		if(!c::Test_assert(t, "createSwapchain", dev.createSwapchain(window, false, swapchain, {}, e_rr)))
			goto clean;

		{
			const c::UnifiedTexture tex = c::TextureRef_getUnifiedTexture(swapchain.handle(), NULL);

			//The mirror of the virtual assert: these images came from a presentation engine,
			// so the device does not own them and must not free them.

			c::Test_assert(t, "swapchainBorrowsImages", !(tex.resource.flags & c::EGraphicsResourceFlag_InternalOwnsImages));

			CommandList commandList;

			if(c::Test_assert(t, "createList", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr))) {

				const c::ImageRange all = {};

				c::Test_assert(t, "begin", commandList.begin(true, e_rr));

				{
					CommandScope scope = commandList.scope({}, 1, {}, e_rr);
					c::Test_assert(t, "scope", (c::Bool) scope);

					c::Test_assert(t, "clear", scope.clearImagef(
						c::F32x4_create4(0, 0, 1, 1), all, swapchain.handle(), e_rr
					));

					c::Test_assert(t, "scopeEnd", scope.end(e_rr));
				}

				c::Test_assert(t, "end", commandList.end(e_rr));

				//Several frames, so acquire actually cycles the presentation engine's images rather than handing back
				// the same one, and the present semaphore is signalled and waited more than once.

				for(c::U32 i = 0; i < 4; ++i)
					c::Test_assert(t, "submit", dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr));

				c::Test_assert(t, "wait", dev.wait(e_rr));
			}
		}

		//Before the window, since the swapchain holds a WEAK reference to it.

		swapchain.release();
	}

clean:

	if(windowRef)
		RefPtr_dec(&windowRef);

	c::WindowManager_free(&manager);
}

//Only the private device sees the allocation refusal during resize.

namespace oxc { namespace c {
	namespace {

		Bool resizeErrorIs(const Error &err, EGenericError kind, U32 paramId, U32 subId) noexcept {
			return err.genericError == kind && err.paramId == paramId && err.errorSubId == subId;
		}

		Bool resizeRecord(Test *t, gfx::CommandList &commandList, const gfx::Swapchain &swapchain) {

			Error *e_rr = &t->err;

			const AttachmentInfo color = { .image = swapchain.handle(), .load = ELoadAttachmentType_Clear };

			if(!Test_assert(t, "begin", commandList.begin(true, e_rr)))
				return false;

			gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);

			if(!Test_assert(t, "scope", (Bool) scope))
				return false;

			auto render = scope.render(I32x2_zero, I32x2_zero, { color }, NULL, e_rr);

			if(!Test_assert(t, "render", (Bool) render))
				return false;

			return Test_assert(t, "renderEnd", render.end(e_rr)) && Test_assert(t, "scopeEnd", scope.end(e_rr)) &&
				Test_assert(t, "end", commandList.end(e_rr));
		}

		//Submits a list recorded before the resize, with its swapchain, and expects the stale refusal.

		void staleSubmitRefused(
			Test *t,
			const C8 *name,
			const C8 *errorName,
			gfx::Device &dev,
			gfx::CommandList &list,
			gfx::Swapchain &swapchain
		) {

			Error err = Error_none();
			const Bool submitted = dev.submit({ &list }, { &swapchain }, 0, 0, &err);

			Test_assert(t, name, !submitted);
			Test_assert(t, errorName, resizeErrorIs(err, EGenericError_InvalidState, 0, 0));
		}
	}

	extern "C" void Test_graphicsSwapchainResizeVersion(Test *t, GraphicsDeviceRef *deviceRef, FailingAllocator *failing) {

		using namespace oxc::gfx;

		Error *e_rr = &t->err;

		Test_setModule(t, "GraphicsDevice/swapchainResizeVersion");

		Device dev = Device::share(deviceRef);

		if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
			Test_print(t, "Device lacks direct rendering, skipping the swapchain resize version tests");
			return;
		}

		WindowManager manager = {};
		WindowRef *windowRef = NULL;

		if(!Test_assert(t, "createManager", WindowManager_create({}, 0, &manager, e_rr)))
			return;

		const CharString title = name("Swapchain resize test");

		const I32x2 size = EResolution_get(EResolution_SD);

		//Request a fresh block so the first allocation can be refused.

		const I32x2 otherSize = I32x2_create2(4096, 2048);
		const I32x2 maxSize = I32x2_create2(4096, 4096);

		if(!Test_assert(t, "createVirtualWindow", WindowManager_createWindow(
			&manager, EWindowType_Virtual, I32x2_zero, size, size, maxSize,
			EWindowHint_None, title, {}, EWindowFormat_AutoRGBA8, 0, &windowRef, e_rr
		))) {
			WindowManager_free(&manager);
			return;
		}

		auto window = oxc::RefPtr<Window>::adopt(windowRef);

		gfx::Swapchain swapchain;
		gfx::CommandList commandList;

		const Bool recorded =
			Test_assert(t, "createSwapchain", dev.createSwapchain(window.data(), false, swapchain, {}, e_rr)) &&
			Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)) &&
			resizeRecord(t, commandList, swapchain);

		if(recorded) {

			const U64 versionBefore = swapchain.data()->versionId;
			const ListDeviceResourceVersion &pins = commandList.data()->activeSwapchains;

			if(Test_assert(t, "oneSwapchain", pins.length == 1)) {
				const DeviceResourceVersion pin = pins.ptr[0];
				Test_assert(t, "pinnedSwapchain", pin.resource == swapchain.handle());
				Test_assert(t, "pinnedVersion", pin.version == versionBefore);
			}

			for(const Bool restoreOriginal : { true, false }) {

				Test_setModule(t, restoreOriginal ? "Swapchain/restoreSize" : "Swapchain/retrySize");
				window->size = otherSize;
				const U64 before = swapchain.data()->versionId;

				FailingAllocator_arm(failing, 1);
				Error refusal = Error_none();
				const Bool resized = swapchain.resize(&refusal);
				const Bool refused = failing->hit;
				FailingAllocator_arm(failing, 0);

				const U64 failedVersion = swapchain.data()->versionId;
				const Bool allocated = swapchain.data()->base.resource.allocated;
				Test_assert(t, "allocationRefused", refused);
				Test_assert(t, "resizeRefused", !resized);
				Test_assert(t, "outOfMemory", resizeErrorIs(refusal, EGenericError_OutOfMemory, 0, 0));
				Test_assert(t, "viewsRetired", !allocated);
				Test_assert(t, "versionInvalidated", failedVersion == before + 1);

				Error pending = Error_none();
				const Bool submitted = dev.submit({}, { &swapchain }, 0, 0, &pending);
				Test_assert(t, "unfinishedSubmitRefused", !submitted);
				Test_assert(t, "unfinishedError", resizeErrorIs(pending, EGenericError_InvalidState, 0, 3));

				if(restoreOriginal)
					window->size = size;

				const Bool retried = swapchain.resize(e_rr);

				if(!Test_assert(t, "resizeSucceeded", retried))
					break;

				const UnifiedTexture tex = TextureRef_getUnifiedTexture(swapchain.handle(), NULL);
				const U64 version = swapchain.data()->versionId;
				Test_assert(t, "viewsAllocated", tex.resource.allocated);
				Test_assert(t, "versionAdvanced", version == failedVersion + 1);
				Test_assert(t, "width", tex.width == (U16) I32x2_x(window->size));
				Test_assert(t, "height", tex.height == (U16) I32x2_y(window->size));
			}

			Test_setModule(t, "Swapchain/afterRetry");
			const U64 version = swapchain.data()->versionId;

			if(version != versionBefore && swapchain.data()->base.resource.allocated) {
				Error err = Error_none();
				const Bool submitted = dev.submit({ &commandList }, { &swapchain }, 0, 0, &err);
				Test_assert(t, "staleSubmitRefused", !submitted);
				Test_assert(t, "staleError", resizeErrorIs(err, EGenericError_InvalidState, 0, 0));
			}

			const Bool noop = swapchain.resize(e_rr);
			Test_assert(t, "noopSucceeded", noop);
			Test_assert(t, "noopKeepsVersion", swapchain.data()->versionId == version);

			//A list that only clears, only copies or only transitions the swapchain pins its version like the
			// rendered list above does, so a resize stales each of them the same way.

			Test_setModule(t, "Swapchain/staleLists");

			const UnifiedTexture swapTex = swapchain.unifiedTexture();

			gfx::RenderTexture copyTarget;
			gfx::CommandList clearList;
			gfx::CommandList copyList;
			gfx::CommandList scopeList;

			if(!Test_assert(t, "copyTargetCreate", dev.createRenderTexture(
				(U16) I32x2_x(window->size), (U16) I32x2_y(window->size),
				(ETextureFormatId) swapTex.textureFormatId, EGraphicsResourceFlag_ShaderWrite,
				"Stale lists copy target", copyTarget, EMSAASamples_Off, nullptr, e_rr
			))) {
				copyTarget.release();
				swapchain.release();
				commandList.release();
				window.release();
				WindowManager_free(&manager);
				return;
			}

			if(!Test_assert(t, "clearListCreate", dev.createCommandList(4 * KIBI, 64, 16, clearList, true, e_rr))) {
				copyTarget.release();
				swapchain.release();
				commandList.release();
				window.release();
				WindowManager_free(&manager);
				return;
			}

			if(!Test_assert(t, "copyListCreate", dev.createCommandList(4 * KIBI, 64, 16, copyList, true, e_rr))) {
				copyTarget.release();
				clearList.release();
				swapchain.release();
				commandList.release();
				window.release();
				WindowManager_free(&manager);
				return;
			}

			if(!Test_assert(t, "scopeListCreate", dev.createCommandList(4 * KIBI, 64, 16, scopeList, true, e_rr))) {
				copyTarget.release();
				clearList.release();
				copyList.release();
				swapchain.release();
				commandList.release();
				window.release();
				WindowManager_free(&manager);
				return;
			}

			{

				const ImageRange all = {};
				const oxc::F32x4 black = oxc::F32x4(0, 0, 0, 1);

				Test_assert(t, "clearBegin", clearList.begin(true, e_rr));
				gfx::CommandScope clearScope = clearList.scope({}, 1, {}, e_rr);
				Test_assert(t, "clearScope", (Bool) clearScope);
				const Bool clearImage = clearScope.clearImagef(black.handle(), all, swapchain.handle(), e_rr);
				Test_assert(t, "clearImage", clearImage);
				Test_assert(t, "clearScopeEnd", clearScope.end(e_rr));
				Test_assert(t, "clearEnd", clearList.end(e_rr));

				Test_assert(t, "copyBegin", copyList.begin(true, e_rr));
				gfx::CommandScope copyScope = copyList.scope({}, 2, {}, e_rr);
				Test_assert(t, "copyScope", (Bool) copyScope);
				Test_assert(t, "copyImage", copyScope.copyImage(swapchain.handle(), copyTarget.handle(), { 0 }, e_rr));
				Test_assert(t, "copyScopeEnd", copyScope.end(e_rr));
				Test_assert(t, "copyEnd", copyList.end(e_rr));

				const Transition trans = { .resource = swapchain.handle(), .stage = EPipelineStage_Pixel };
				Test_assert(t, "scopeBegin", scopeList.begin(true, e_rr));
				gfx::CommandScope transScope = scopeList.scope({ trans }, 3, {}, e_rr);
				Test_assert(t, "transScope", (Bool) transScope);
				Test_assert(t, "transScopeEnd", transScope.end(e_rr));
				Test_assert(t, "scopeEnd", scopeList.end(e_rr));

				window->size = size;
				const Bool resized = swapchain.resize(e_rr);
				Test_assert(t, "staleResize", resized);

				staleSubmitRefused(t, "clearStaleRefused", "clearStaleError", dev, clearList, swapchain);
				staleSubmitRefused(t, "copyStaleRefused", "copyStaleError", dev, copyList, swapchain);
				staleSubmitRefused(t, "transStaleRefused", "transitionStaleError", dev, scopeList, swapchain);

				//The clear list's swapchain is not passed, so only the pins over every list catch it

				Error notPassed = Error_none();
				const Bool clearSubmittedNotPassed = dev.submit({ &clearList }, {}, 0, 0, &notPassed);
				Test_assert(t, "clearNotPassedRefused", !clearSubmittedNotPassed);
				Test_assert(t, "clearNotPassedError", resizeErrorIs(notPassed, EGenericError_InvalidState, 0, 0));

				Error reopenError = Error_none();
				const Bool reopened = clearList.begin(false, &reopenError);
				Test_assert(t, "clearReopenRefused", !reopened);
				Test_assert(t, "clearReopenError", resizeErrorIs(reopenError, EGenericError_InvalidOperation, 0, 1));

				Test_assert(t, "reclearBegin", clearList.begin(true, e_rr));
				gfx::CommandScope reclearScope = clearList.scope({}, 4, {}, e_rr);
				Test_assert(t, "reclearScope", (Bool) reclearScope);
				const Bool recleared = reclearScope.clearImagef(black.handle(), all, swapchain.handle(), e_rr);
				Test_assert(t, "reclearImage", recleared);
				Test_assert(t, "reclearScopeEnd", reclearScope.end(e_rr));
				Test_assert(t, "reclearEnd", clearList.end(e_rr));

				const Bool freshSubmitted = dev.submit({ &clearList }, { &swapchain }, 0, 0, e_rr);
				Test_assert(t, "freshSubmit", freshSubmitted);
				Test_assert(t, "freshWait", dev.wait(e_rr));

				//A failed resize keeps resizePending up, so a list recorded after it is refused at a submit
				// that does not pass the swapchain. The size has to change or the resize exits early.

				window->size = otherSize;
				FailingAllocator_arm(failing, 1);
				Error pendingRefusal = Error_none();
				const Bool pendingResize = swapchain.resize(&pendingRefusal);
				FailingAllocator_arm(failing, 0);
				Test_assert(t, "pendingResizeFailed", !pendingResize);

				const Bool pendingBegin = clearList.begin(true, e_rr);
				gfx::CommandScope pendingScope = clearList.scope({}, 5, {}, e_rr);
				const Bool pendingScopeOk = (Bool) pendingScope;
				const Bool pendingImage = pendingScope.clearImagef(black.handle(), all, swapchain.handle(), e_rr);
				const Bool pendingScopeEnd = pendingScope.end(e_rr);
				const Bool pendingEnd = clearList.end(e_rr);

				Test_assert(t, "pendingBegin", pendingBegin);
				Test_assert(t, "pendingScope", pendingScopeOk);
				Test_assert(t, "pendingImage", pendingImage);
				Test_assert(t, "pendingScopeEnd", pendingScopeEnd);
				Test_assert(t, "pendingEnd", pendingEnd);

				Error notPassedPending = Error_none();
				const Bool pendingSubmittedNotPassed = dev.submit({ &clearList }, {}, 0, 0, &notPassedPending);
				Test_assert(t, "pendingNotPassedRefused", !pendingSubmittedNotPassed);
				Test_assert(t, "pendingNotPassedError", resizeErrorIs(notPassedPending, EGenericError_InvalidState, 0, 4));

				copyTarget.release();
				clearList.release();
				copyList.release();
				scopeList.release();
			}
		}

		//The swapchain before the window it holds weakly, and before the device that owns its images

		swapchain.release();
		commandList.release();
		window.release();
		WindowManager_free(&manager);
	}
}}
