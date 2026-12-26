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

	{
		using namespace oxc::c;

		if(!Test_assert(t, "createVirtualWindow", WindowManager_createWindow(
			&manager, EWindowType_Virtual, pos, size, size, maxSize,
			EWindowHint_None, title, windowCallbacks, EWindowFormat_AutoRGBA8, 2, &windowRef, e_rr
		)))
			goto clean;
	}

	{
		c::Window *window = RefPtr_data(windowRef, c::Window);

		{
			using namespace oxc::c;

			window->callbacks.onResize = [](Window *w, Error *err) -> Bool {

				if(w->extendedData.ptrNonConst[0]++)
					return true;

				if(err)
					*err = Error_invalidState(7, "resize refused");

				return false;
			};

			window->callbacks.onDraw = [](Window *w) {
				++w->extendedData.ptrNonConst[1];
			};

			window->requireResize = true;
			Error local = Error_none();
			Test_assert(t, "failed resize stays pending",
				!WindowManager_step(&manager, NULL, &local) && local.genericError == EGenericError_InvalidState &&
				!local.paramId && local.errorSubId == 7 && window->requireResize &&
				window->extendedData.ptr[0] == 1 && !window->extendedData.ptr[1]
			);

			Test_assert(t, "retry before drawing", WindowManager_step(&manager, NULL, e_rr) &&
				!window->requireResize && window->extendedData.ptr[0] == 2 && !window->extendedData.ptr[1]
			);

			Test_assert(t, "drawing resumed", WindowManager_step(&manager, NULL, e_rr) &&
				window->extendedData.ptr[0] == 2 && window->extendedData.ptr[1] == 1
			);

			window->callbacks.onDraw = nullptr;
			window->callbacks.onResize = nullptr;
		}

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
				c::Test_print(t, "Device lacks direct rendering, skipping the swapchain render rows");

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
	using namespace oxc::c;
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

	c::WindowManager manager = {};
	c::WindowRef *windowRef = NULL;

	const c::WindowManagerCallbacks managerCallbacks = {};

	if(!c::Test_assert(t, "createManager", c::WindowManager_create(managerCallbacks, 0, &manager, e_rr)))
		return;

	WindowCallbacks windowCallbacks{};

	windowCallbacks.onResize = [](Window *w, Error *err) -> Bool {
		SwapchainRef *sc = nullptr;
		Buffer_memcpy(Buffer_createRef(&sc, sizeof(sc)), w->extendedData);
		return !sc || SwapchainRef_resize(sc, err);
	};

	const c::CharString title = c::CharString_createRefCStrConst("Physical swapchain test");

	const c::I32x2 pos = c::I32x2_create2(0, 0);
	const c::I32x2 size = c::EResolution_get(c::EResolution_SD);
	const c::I32x2 maxSize = c::I32x2_create2(4096, 4096);

	//A refusal here is the expected result on a machine with no display,
	// so the error is swallowed rather than asserted on:
	// it is the difference between "cannot run" and "ran and failed".

	if(!c::WindowManager_createWindow(
		&manager, c::EWindowType_Physical, pos, size, size, maxSize,
		EWindowHint_None, title, windowCallbacks, EWindowFormat_AutoRGBA8, sizeof(SwapchainRef *), &windowRef, NULL
	)) {
		c::Test_print(t, "No physical window available, skipping the presented swapchain leg");
		c::WindowManager_free(&manager);
		return;
	}

	{
		c::Window *window = RefPtr_data(windowRef, c::Window);

		gfx::Swapchain swapchain;

		if(!c::Test_assert(t, "createSwapchain", dev.createSwapchain(window, false, swapchain, {}, e_rr)))
			goto clean;

		{
			const c::UnifiedTexture tex = c::TextureRef_getUnifiedTexture(swapchain.handle(), NULL);

			//The mirror of the virtual assert: these images came from a presentation engine,
			// so the device does not own them and must not free them.

			c::Test_assert(t, "swapchainBorrowsImages", !(tex.resource.flags & c::EGraphicsResourceFlag_InternalOwnsImages));

			gfx::CommandList commandList;

			if(c::Test_assert(t, "createList", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr))) {

				const c::ImageRange all = {};

				c::Test_assert(t, "begin", commandList.begin(true, e_rr));

				{
					gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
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

				GraphicsDevice *device = deviceOf(dev.handle());

				if(instanceOf(device->instance)->api == EGraphicsApi_Vulkan) {

					SwapchainRef *sc = swapchain.handle();
					Buffer_memcpy(window->extendedData, Buffer_createRefConst(&sc, sizeof(sc)));

					const U64 versionBeforeAcquire = swapchain.data()->versionId;

					device->acquireOutOfDate = 1;

					Error outOfDateErr = Error_none();

					Test_assert(t, "submitOutOfDate",
						!dev.submit({ &commandList }, { &swapchain }, 0, 0, &outOfDateErr) &&
						outOfDateErr.genericError == EGenericError_InvalidState && !outOfDateErr.paramId &&
						outOfDateErr.errorSubId == 4 &&
						!dev.isLost()
					);

					//Unset in case the submit failed before the acquire consumed the flag.

					device->acquireOutOfDate = 0;

					Test_assert(t, "outOfDateRequireResize", window->requireResize);

					Test_assert(t, "step", WindowManager_step(&manager, NULL, e_rr));
					Test_assert(t, "stepConsumedRequireResize", !window->requireResize);

					Test_assert(t, "acquireOutOfDateRecreates",
						!swapchain.data()->invalidated && swapchain.data()->versionId != versionBeforeAcquire
					);

					Test_assert(t, "submitAfterOutOfDate", dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr));
					Test_assert(t, "waitAfterOutOfDate", dev.wait(e_rr));

					const U64 versionBeforePresent = swapchain.data()->versionId;

					device->presentOutOfDate = true;

					Test_assert(t, "submitPresentOutOfDate",
						dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr) && window->requireResize
					);

					device->presentOutOfDate = false;

					Test_assert(t, "stepAfterPresent", WindowManager_step(&manager, NULL, e_rr));

					Test_assert(t, "presentOutOfDateRecreates",
						!swapchain.data()->invalidated && swapchain.data()->versionId != versionBeforePresent
					);

					Test_assert(t, "submitAfterPresentOutOfDate",
						dev.submit({ &commandList }, { &swapchain }, 0, 0, e_rr)
					);

					Test_assert(t, "waitAfterPresentOutOfDate", dev.wait(e_rr));

					if(!manager.isSingleWindow) {

						WindowRef *secondRef = nullptr;
						const Bool created = WindowManager_createWindow(
							&manager, EWindowType_Physical, pos, size, size, maxSize, EWindowHint_None, title,
							windowCallbacks, EWindowFormat_AutoRGBA8, sizeof(SwapchainRef *), &secondRef, e_rr
						);

						if(Test_assert(t, "second window", created)) {

							auto second = oxc::RefPtr<Window>::adopt(secondRef);
							gfx::Swapchain other;

							if(Test_assert(t, "second swapchain", dev.createSwapchain(second.data(), false, other, {}, e_rr))) {

								SwapchainRef *otherRef = other.handle();
								Buffer_memcpy(second->extendedData, Buffer_createRefConst(&otherRef, sizeof(otherRef)));
								const U64 firstVersion = swapchain.data()->versionId;
								const U64 otherVersion = other.data()->versionId;
								Error local = Error_none();
								device->acquireOutOfDate = 2;
								const Bool submitted = dev.submit({}, { &swapchain, &other }, 0, 0, &local);
								device->acquireOutOfDate = 0;

								Test_assert(t, "second acquire refused",
									!submitted && local.genericError == EGenericError_InvalidState &&
									!local.paramId && local.errorSubId == 4 && !dev.isLost() &&
									swapchain.data()->invalidated && other.data()->invalidated &&
									window->requireResize && second->requireResize
								);

								Test_assert(t, "both physical images recreated",
									WindowManager_step(&manager, NULL, e_rr) &&
									!window->requireResize && !second->requireResize &&
									!swapchain.data()->invalidated && !other.data()->invalidated &&
									swapchain.data()->versionId != firstVersion && other.data()->versionId != otherVersion
								);

								Test_assert(t, "both physical images available",
									dev.submit({}, { &swapchain, &other }, 0, 0, e_rr)
								);

								Test_assert(t, "wait for both windows", dev.wait(e_rr));
								second->callbacks.onResize = nullptr;
							}
						}
					}

					window->callbacks.onResize = nullptr;
				}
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
