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

//graphics/test/interface/test_graphics_replay_swapchain.cpp

//Replay/draw, /swapchain and /breadcrumbs: a kept render pass, a kept swapchain clear and a kept list's breadcrumb claims.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/string_base.h"
	#include "types/base/string_read.h"
	#include "types/base/atomic.h"
	#include "types/base/time.h"
	#include "types/container/buffer.h"
	#include "types/test/test.h"
	#include "platforms/platform.h"
	#include "platforms/window_manager.h"
	#include "platforms/window.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/instance.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/swapchain.h"
	#include "graphics/generic/texture.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc::gfx;
using namespace oxc::c;

#include "test_graphics_replay_shared.hpp"

using namespace oxc::gfxtest;

namespace {

	//A whole image pull of any size: how often it came back, its first texel and how many differ from it

	struct ReplayImagePull {
		U32 count, first, mismatches;
	};

	void replayImagePull(void *resource, void *dataPtr, void *context) {

		(void) resource;
		const Buffer *data = (const Buffer*) dataPtr;
		ReplayImagePull *result = (ReplayImagePull*) context;
		const U32 *texels = data ? (const U32*) data->ptr : nullptr;

		++result->count;
		result->first = texels ? texels[0] : 0;
		result->mismatches = 0;

		for(U64 i = 1; texels && (i + 1) * 4 <= Buffer_length(*data); ++i)
			result->mismatches += texels[i] != texels[0];
	}
}
// -- Replay/draw: a render pass -----------------------------------------------------------------------------------------

//A plain list clears the target to the round's color, then the kept list draws over its left half into the preserved target

void oxc::gfxtest::Test_replayDraw(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/draw");

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "The device lacks direct rendering, so the kept draw isn't checked");
		return;
	}

	SHFile files[2] = {};

	struct FileGuard {
		SHFile (&files)[2];
		const Allocator *alloc;
		~FileGuard() { SHFile_free(&files[0], alloc); SHFile_free(&files[1], alloc); }
	} fileGuard{ files, dev.alloc() };

	if (
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", files[0]) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH", files[1])
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), so the kept draw isn't checked");
		return;
	}

	const PipelineLayoutInfo layoutInfo{};
	const PipelineGraphicsInfo flatInfo = { .attachmentFormatsExt = { ETextureFormatId_RGBA8 }, .attachmentCountExt = 1 };

	oxc::gfx::PipelineLayout layout;
	oxc::gfx::Pipeline flat;
	oxc::gfx::RenderTexture target;
	oxc::gfx::CommandList clearList, drawList;

	if (
		!Test_assert(t, "drawCreate",
			dev.createPipelineLayout(layoutInfo, "Replay draw layout", layout, e_rr) &&
			gfxtest::entry(t, dev, files[0], "main") != U32_MAX &&
			gfxtest::entry(t, dev, files[1], "main") != U32_MAX &&
			dev.createGraphicsPipeline(
				flatInfo, files, 2, { { "main", 0 }, { "main", 1 } }, "Replay draw pipeline", flat, {}, &layout, e_rr
			) &&
			dev.createRenderTexture(8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Replay target", target) &&
			dev.createCommandList(4 * KIBI, 16, 16, clearList, ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(8 * KIBI, 64, 16, drawList, REPLAYABLE, e_rr)
		)
	)
		return;

	Bool ok = drawList.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = drawList.scope({}, 1, {}, e_rr);

		const AttachmentInfo color = { .image = target.handle(), .load = ELoadAttachmentType_Preserve };
		CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, nullptr, e_rr);

		ok =
			ok && (Bool) render &&
			render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr) &&
			render.setScissor(I32x2_zero, I32x2_create2(4, 8), e_rr) &&
			render.setGraphicsPipeline(flat, e_rr) &&
			render.drawUnindexed(3, 1, e_rr) &&
			render.end(e_rr);
	}

	if(!Test_assert(t, "drawRecord", drawList.end(e_rr) && ok))
		return;

	ReplayCounters before(rig.device);

	for (U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = clearList.begin(true, e_rr);

		{
			oxc::gfx::CommandScope scope = clearList.scope({}, 1, {}, e_rr);
			ok = ok && scope.clearImagef(roundColor(n), {}, target.handle(), e_rr);
		}

		ReplayPixels pixels{};

		ok =
			clearList.end(e_rr) && ok &&
			target.pullRegion(0, 0, 0, 0, 0, 0, replayPixelPull, &pixels, e_rr) &&
			dev.submit({ &clearList, &drawList }, {}, 0, 0, e_rr) && dev.wait(e_rr) && pixels.count == 1;

		for(U32 i = 0; i < 64; ++i)
			ok = ok && pixels.pixels[i] == (i % 8 < 4 ? 0xFF3366FFu : roundTexel(n));
	}

	Test_assert(t, "drawReplayed", ok && before.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/swapchain: one translation per swapchain image ---------------------------------------------------------------

//Two virtual swapchains; one-image or frame-in-flight submits meet other images, which the kept translation clears instead

void oxc::gfxtest::Test_replaySwapchain(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/swapchain");

	const I32x2 size = EResolution_get(EResolution_SD);
	const CharString title = CharString_createRefCStrConst("Replay swapchain test");

	WindowManager manager = {};
	WindowRef *windowRefs[2] = {};

	if(!Test_assert(t, "swapchainManager", WindowManager_create({}, 0, &manager, e_rr)))
		return;

	Bool ok = true;

	for(U32 i = 0; i < 2; ++i)
		ok = ok && WindowManager_createWindow(
			&manager, EWindowType_Virtual, I32x2_zero, size, size, I32x2_create2(4096, 4096),
			EWindowHint_None, title, {}, EWindowFormat_AutoRGBA8, 0, &windowRefs[i], e_rr
		);

	{
		oxc::gfx::Swapchain a, b;
		oxc::gfx::DeviceBuffer pullSource;
		oxc::gfx::CommandList clearList, keptList;

		ok =
			Test_assert(t, "swapchainCreate", ok &&
				dev.createSwapchain(RefPtr_data(windowRefs[0], Window), false, a, {}, e_rr) &&
				dev.createSwapchain(RefPtr_data(windowRefs[1], Window), false, b, {}, e_rr) &&
				dev.createCommandList(4 * KIBI, 16, 16, clearList, ECommandListFlags_AllowResize, e_rr) &&
				dev.createCommandList(4 * KIBI, 16, 16, keptList, REPLAYABLE, e_rr) &&
				dev.createBuffer(
					EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Replay pull source",
					16 * sizeof(U32), pullSource, nullptr, e_rr
				)
			) &&
			keptList.begin(true, e_rr);

		const oxc::F32x4 keptColors[2] = { oxc::F32x4(1, 0, 0, 1), oxc::F32x4(0, 0, 1, 1) };
		const U32 keptTexels[2] = { 0xFF0000FFu, 0xFFFF0000u };

		{
			oxc::gfx::CommandScope scope = keptList.scope({}, 1, {}, e_rr);
			ok = ok && scope.clearImagef(keptColors[0].handle(), {}, a.handle(), e_rr);
			ok = ok && scope.clearImagef(keptColors[1].handle(), {}, b.handle(), e_rr);
		}

		ok = keptList.end(e_rr) && ok;

		//The frame in flight and both images each kept submit ran with; each distinct one takes a translation

		U64 seen[64];
		U64 seenCount = 0;
		U32 advanced = 0;
		ReplayCounters before(rig.device);

		for (U32 n = 0; n < 3 * rig.rounds && ok; ++n) {

			ok = clearList.begin(true, e_rr);

			{
				oxc::gfx::CommandScope scope = clearList.scope({}, 1, {}, e_rr);
				ok = ok && scope.clearImagef(roundColor(n), {}, a.handle(), e_rr);
				ok = ok && scope.clearImagef(roundColor(n), {}, b.handle(), e_rr);
			}

			ReplayImagePull pulls[2] = {};

			ok =
				clearList.end(e_rr) && ok &&
				TextureRef_pullRegion(a.handle(), 0, 0, 0, 0, 0, 0, 0, replayImagePull, &pulls[0], e_rr) &&
				TextureRef_pullRegion(b.handle(), 0, 0, 0, 0, 0, 0, 0, replayImagePull, &pulls[1], e_rr) &&
				dev.submit({ &clearList, &keptList }, { &a, &b }, 0, 0, e_rr);

			const U64 key =
				rig.device->fifId |
				(U64) TextureRef_getUnifiedTexture(a.handle(), nullptr).currentImageId << 8 |
				(U64) TextureRef_getUnifiedTexture(b.handle(), nullptr).currentImageId << 16;

			Bool known = false;

			for(U64 i = 0; i < seenCount; ++i)
				known |= seen[i] == key;

			if(!known && seenCount < 64)
				seen[seenCount++] = key;

			ok = ok && (n % 2 || dev.submit({}, { &a }, 0, 0, e_rr));
			ok = ok && (n % 3 || (
				pullSource.pullRegion(0, 0, replayCountPull, &advanced, e_rr) && dev.submit({}, {}, 0, 0, e_rr)
			));

			ok = ok && dev.wait(e_rr);

			for(U32 i = 0; i < 2; ++i)
				ok = ok && pulls[i].count == 1 && !pulls[i].mismatches && pulls[i].first == keptTexels[i];
		}

		ok = dev.wait(e_rr) && ok;

		Test_assert(t, "swapchainReplayed",
			ok && seenCount > rig.framesInFlight && before.kept(rig.device, 3 * rig.rounds, seenCount)
		);
	}

	for(U32 i = 0; i < 2; ++i)
		RefPtr_dec(&windowRefs[i]);

	WindowManager_free(&manager);
}

// -- Replay/breadcrumbs: a kept list's scopes are claimed again ----------------------------------------------------------

//With breadcrumbs a kept translation re-claims the same scope slots on every replay; a device without breadcrumbs skips it

void oxc::gfxtest::Test_replayBreadcrumbs(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;
	GraphicsDevice *device = rig.device;

	Test_setModule(t, "Replay/breadcrumbs");

	if (!device->breadcrumbs) {
		Test_print(t, "No breadcrumbs on this device, skipped");
		return;
	}

	U32 zero[16] = {};
	::Buffer zeroRef = Buffer_createRefConst(zero, sizeof(zero));
	const EGraphicsResourceFlag none = EGraphicsResourceFlag_None;

	oxc::gfx::DeviceBuffer a, b;
	oxc::gfx::CommandList plain, kept;

	Bool ok =
		dev.createBufferData(EDeviceBufferUsage_None, none, "Replay crumbs a", &zeroRef, a, nullptr, e_rr) &&
		dev.createBufferData(EDeviceBufferUsage_None, none, "Replay crumbs b", &zeroRef, b, nullptr, e_rr) &&
		dev.createCommandList(4 * KIBI, 16, 16, plain, ECommandListFlags_AllowResize, e_rr) &&
		dev.createCommandList(4 * KIBI, 16, 16, kept, REPLAYABLE, e_rr) &&
		plain.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = plain.scope({}, 70, {}, e_rr);
		ok = ok && scope.copyBuffer(a, b, { 0, 0, sizeof(zero) }, e_rr);
	}

	ok = plain.end(e_rr) && ok && kept.begin(true, e_rr);

	for (U32 id = 71; id <= 72; ++id) {
		oxc::gfx::CommandScope scope = kept.scope({}, id, {}, e_rr);
		ok = ok && scope.copyBuffer(id == 71 ? b : a, id == 71 ? a : b, { 0, 0, sizeof(zero) }, e_rr);
	}

	ok = kept.end(e_rr) && ok;

	if(!Test_assert(t, "breadcrumbsRecord", ok))
		return;

	U32 translated[MAX_FRAMES_IN_FLIGHT][16] = {};
	U64 translatedLength[MAX_FRAMES_IN_FLIGHT] = {};
	Bool same = true, ended = true;

	ReplayCounters before(device);

	for (U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = dev.submit({ &plain, &kept }, {}, 0, 0, e_rr) && dev.wait(e_rr);

		const U32 f = device->fifId;
		const ListU32 scopes = device->breadcrumbScopes[f];

		for(U64 j = 0; j < scopes.length; ++j)
			ended &= device->breadcrumbs[(U64) f * GRAPHICS_BREADCRUMBS + j] == 2;

		if (!translatedLength[f]) {

			Bool inRow = false;

			for(U64 j = 0; j + 2 < scopes.length; ++j)
				inRow |= scopes.ptr[j] == 70 && scopes.ptr[j + 1] == 71 && scopes.ptr[j + 2] == 72;

			ok = ok && inRow && scopes.length <= 16;

			for(U64 j = 0; j < scopes.length && ok; ++j)
				translated[f][j] = scopes.ptr[j];

			translatedLength[f] = ok ? scopes.length : 0;
			continue;
		}

		same &= scopes.length == translatedLength[f];

		for(U64 j = 0; j < scopes.length && same; ++j)
			same &= scopes.ptr[j] == translated[f][j];
	}

	Test_assert(t, "breadcrumbsClaimedAgain",
		ok && same && ended && before.kept(device, rig.rounds, rig.framesInFlight)
	);
}
