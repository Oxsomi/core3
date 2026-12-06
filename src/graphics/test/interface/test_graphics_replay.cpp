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

//graphics/test/interface/test_graphics_replay.cpp

//Replay/*: Replayable command lists (ECommandListFlags_Replayable). A kept translation runs again in every later submit
// of its recording, in its frame in flight and for its swapchain images, after the transitions to the states of its
// first uses (entry) and leaving the states of its last (exit). So each row submits its list for rounds over every frame
// in flight, with plain lists and uploads before it and pulls after it, checks all rounds once, and checks the counters
// say it was translated once per frame in flight (and image key) and replayed after.
//The rows run on a device of their own (TestGraphics_failingDevice), asking for breadcrumbs so a backend that has them
// keeps translations with their slots baked in. Its allocator fails on demand for Replay/refused.
//What only the GPU would get wrong (an entry transition, an exit state, a translation submitted while pending) is what
// the validation layer reports, so under OXC3_TEST_VALIDATION=1 Replay/validation checks that instance reported nothing.

//Both C++ headers come BEFORE the block below: a standard header included after the C headers landed in oxc::c finds
//its guard already tripped and leaves its symbols in that namespace.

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

using namespace oxc;

namespace {

	//The device the rows run on, a list that submits nothing, and the rounds a row runs: three per frame in flight

	struct ReplayRig {

		c::Test *t;
		gfx::Device dev;
		c::GraphicsDevice *device;
		gfx::CommandList emptyList;

		c::U32 framesInFlight, rounds;

		[[nodiscard]] c::Error *err() const noexcept { return &t->err; }
	};

	//The counters a row reads around its rounds (GraphicsDevice::replayHits, replayMisses, replayUncacheable)

	struct ReplayCounters {

		c::U64 hits, misses, refused;

		explicit ReplayCounters(const c::GraphicsDevice *device) noexcept :
			hits(device->replayHits), misses(device->replayMisses), refused(device->replayUncacheable) {}

		//Translated `misses` times and replayed every other time since, never refused

		[[nodiscard]] c::Bool kept(const c::GraphicsDevice *device, c::U64 uses, c::U64 translated) const noexcept {
			return
				device->replayMisses - misses == translated && device->replayHits - hits == uses - translated &&
				device->replayUncacheable == refused;
		}
	};

	//An 8x8 RGBA8 pull: how often it came back and how many of its texels differ from the expected ones

	struct ReplayPixels {
		c::U32 count;
		c::U32 pixels[64];
	};

	void replayPixelPull(void *resource, void *dataPtr, void *context) {

		(void) resource;

		const c::Buffer *data = (const c::Buffer*) dataPtr;
		ReplayPixels *result = (ReplayPixels*) context;

		++result->count;

		for(c::U64 i = 0; i < 64 && data && (i + 1) * 4 <= c::Buffer_length(*data); ++i)
			result->pixels[i] = ((const c::U32*) data->ptr)[i];
	}

	//A whole image pull of any size: how often it came back, its first texel and how many differ from it

	struct ReplayImagePull {
		c::U32 count, first, mismatches;
	};

	void replayImagePull(void *resource, void *dataPtr, void *context) {

		(void) resource;

		const c::Buffer *data = (const c::Buffer*) dataPtr;
		ReplayImagePull *result = (ReplayImagePull*) context;
		const c::U32 *texels = data ? (const c::U32*) data->ptr : nullptr;

		++result->count;
		result->first = texels ? texels[0] : 0;
		result->mismatches = 0;

		for(c::U64 i = 1; texels && (i + 1) * 4 <= c::Buffer_length(*data); ++i)
			result->mismatches += texels[i] != texels[0];
	}

	void replayCountPull(void *resource, void *context) {
		(void) resource;
		++*(c::U32*) context;
	}

	//The clear color of round n, and how it reads back from RGBA8: every channel is a multiple of 1/255, so it is exact

	c::F32x4 roundColor(c::U32 n) noexcept {
		return c::F32x4_create4((c::F32) (n * 17 % 256) / 255, 0x33 / 255.f, (c::F32) (255 - n * 17 % 256) / 255, 1);
	}

	c::U32 roundTexel(c::U32 n) noexcept {
		return (n * 17 % 256) | (0x33u << 8) | ((255 - n * 17 % 256) << 16) | (0xFFu << 24);
	}
}

// -- Replay/copy: buffers -----------------------------------------------------------------------------------------------

//input -> mid -> output in two scopes, the second reading what the first wrote; swapped moves the halves on the way,
// which a translation of the earlier recording would not

static c::Bool Test_replayRecordChain(
	gfx::CommandList &list, gfx::DeviceBuffer &input, gfx::DeviceBuffer &mid, gfx::DeviceBuffer &output, c::Bool swapped,
	c::Error *e_rr
) {

	const c::U64 len = 16 * sizeof(c::U32);
	c::Bool ok = list.begin(true, e_rr);

	{
		gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);

		ok = ok && (
			swapped ?
			scope.copyBufferRegions(input, mid, { { 0, len / 2, len / 2 }, { len / 2, 0, len / 2 } }, e_rr) :
			scope.copyBuffer(input, mid, { 0, 0, len }, e_rr)
		);
	}

	{
		gfx::CommandScope scope = list.scope({}, 2, {}, e_rr);
		ok = ok && scope.copyBuffer(mid, output, { 0, 0, len }, e_rr);
	}

	return list.end(e_rr) && ok;
}

static void Test_replayCopy(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/copy");

	c::U32 zero[16] = {};
	c::Buffer zeroRef = c::Buffer_createRefConst(zero, sizeof(zero));
	const c::EGraphicsResourceFlag cpu = c::EGraphicsResourceFlag_CPUBacked;
	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;

	gfx::DeviceBuffer input, staged, mid, output;
	gfx::CommandList replay, writer;

	if (
		!c::Test_assert(t, "copyCreate",
			dev.createBufferData(c::EDeviceBufferUsage_None, cpu, "Replay input", &zeroRef, input, nullptr, e_rr) &&
			dev.createBufferData(c::EDeviceBufferUsage_None, cpu, "Replay staged", &zeroRef, staged, nullptr, e_rr) &&
			dev.createBufferData(
				c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Replay mid", &zeroRef, mid, nullptr, e_rr
			) &&
			dev.createBufferData(c::EDeviceBufferUsage_None, cpu, "Replay output", &zeroRef, output, nullptr, e_rr) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, replay, replayable, e_rr) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, writer, c::ECommandListFlags_AllowResize, e_rr)
		)
	)
		return;

	//The list keeps the flags it was made with, and has no recording yet

	c::Test_assert(t, "flagsKept", replay.data()->flags == replayable && !replay.data()->recordId);

	//The writer copies staged into input: a plain list earlier in the same submit writing what the kept one reads

	c::Bool recorded = writer.begin(true, e_rr);

	{
		gfx::CommandScope scope = writer.scope({}, 1, {}, e_rr);
		recorded = recorded && scope.copyBuffer(staged, input, { 0, 0, sizeof(zero) }, e_rr);
	}

	recorded = writer.end(e_rr) && recorded && Test_replayRecordChain(replay, input, mid, output, false, e_rr);

	if(!c::Test_assert(t, "copyRecord", recorded))
		return;

	//One round: an upload of input (or of staged, which the writer copies into input) before the kept list and a pull of
	// output after it, all in one submit; twice submits the kept list twice in it

	c::U32 *outputWords = (c::U32*) output.data()->cpuData.ptrNonConst;

	auto round = [&](c::U32 n, c::Bool viaWriter, c::Bool swapped, c::Bool twice) -> c::Bool {

		gfx::DeviceBuffer &source = viaWriter ? staged : input;
		c::U32 *sourceWords = (c::U32*) source.data()->cpuData.ptrNonConst;

		for(c::U32 i = 0; i < 16; ++i) {
			sourceWords[i] = (n + 1) * 0x10000u + (viaWriter ? 0x8000u : 0) + i;
			outputWords[i] = 0xCCCCCCCCu;
		}

		c::U32 pulled = 0;

		c::Bool ok = source.markDirty(0, 0, e_rr) && output.pullRegion(0, 0, replayCountPull, &pulled, e_rr);

		ok = ok && (
			viaWriter ? dev.submit({ &writer, &replay }, {}, 0, 0, e_rr) :
			twice ? dev.submit({ &replay, &replay }, {}, 0, 0, e_rr) :
			dev.submit({ &replay }, {}, 0, 0, e_rr)
		);

		ok = ok && dev.wait(e_rr) && pulled == 1;

		for(c::U32 i = 0; i < 16; ++i)
			ok = ok && outputWords[i] == sourceWords[swapped ? (i + 8) % 16 : i];

		return ok;
	};

	const c::U32 rounds = rig.rounds, frames = rig.framesInFlight;

	//Every round reads what that round's upload or writer put in, with one translation per frame in flight; with
	// breadcrumbs the writer's scope moves where the kept list's claims start, which takes a translation of its own

	ReplayCounters before(rig.device);
	c::Bool ok = true;
	c::U64 keys[16];
	c::U64 keyCount = 0;

	for (c::U32 n = 0; n < rounds; ++n) {

		ok = ok && round(n, n % 2, false, false);

		const c::U64 key = rig.device->fifId | ((c::U64) (rig.device->breadcrumbs && n % 2) << 8);
		c::Bool known = false;

		for(c::U64 i = 0; i < keyCount; ++i)
			known |= keys[i] == key;

		if(!known && keyCount < 16)
			keys[keyCount++] = key;
	}

	c::Test_assert(t, "copyReplayed", ok && before.kept(rig.device, rounds, keyCount));

	//A new recording retires the kept translations of the old one: its moved halves come out from the first round

	before = ReplayCounters(rig.device);
	ok = Test_replayRecordChain(replay, input, mid, output, true, e_rr);

	for(c::U32 n = 0; n < rounds; ++n)
		ok = ok && round(n, false, true, false);

	c::Test_assert(t, "copyRecordedAgain", ok && before.kept(rig.device, rounds, frames));

	//The same list twice in one submit: the second use takes a translation of its own, as the first is in that submit

	before = ReplayCounters(rig.device);
	ok = true;

	for(c::U32 n = 0; n < rounds; ++n)
		ok = ok && round(n, false, true, true);

	c::Test_assert(t, "copyTwiceInOneSubmit", ok && before.kept(rig.device, 2 * rounds, frames));

	//Freed while its submit may still run: the submit completes, and so do the submits that retire its translations
	// (past the 64 a translation may go unused, VK_REPLAY_MAX_IDLE_SUBMITS and DX_REPLAY_MAX_IDLE_SUBMITS)

	ok = dev.submit({ &replay }, {}, 0, 0, e_rr);
	replay.release();

	for(c::U32 n = 0; n <= 64; ++n)
		ok = ok && dev.submit({ &rig.emptyList }, {}, 0, 0, e_rr);

	c::Test_assert(t, "copyFreedWhilePending", ok && dev.wait(e_rr));
}

// -- Replay/image: an image transition ----------------------------------------------------------------------------------

//A plain list clears a (copy destination) to the round's color, then the kept list copies a into b and b into d, so a's
// entry transition goes at the end of the plain list's command buffer and b changes layout inside the kept translation
// (copy destination, then source): the next round's entry transition of b has to start from that exit state.
//d is pulled after it.

static void Test_replayImage(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/image");

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;

	gfx::RenderTexture a, b, d;
	gfx::CommandList clearList, copyList;

	if (
		!c::Test_assert(t, "imageCreate",
			dev.createRenderTexture(8, 8, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Replay a", a) &&
			dev.createRenderTexture(8, 8, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Replay b", b) &&
			dev.createRenderTexture(8, 8, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Replay d", d) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, clearList, c::ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, copyList, replayable, e_rr)
		)
	)
		return;

	c::Bool ok = copyList.begin(true, e_rr);

	{
		gfx::CommandScope scope = copyList.scope({}, 1, {}, e_rr);
		ok = ok && scope.copyImage(a.handle(), b.handle(), {}, e_rr);
	}

	{
		gfx::CommandScope scope = copyList.scope({}, 2, {}, e_rr);
		ok = ok && scope.copyImage(b.handle(), d.handle(), {}, e_rr);
	}

	if(!c::Test_assert(t, "imageRecord", copyList.end(e_rr) && ok))
		return;

	ReplayCounters before(rig.device);

	for (c::U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = clearList.begin(true, e_rr);

		{
			gfx::CommandScope scope = clearList.scope({}, 1, {}, e_rr);
			ok = ok && scope.clearImagef(roundColor(n), {}, a.handle(), e_rr);
		}

		ReplayPixels pixels {};

		ok =
			clearList.end(e_rr) && ok &&
			d.pullRegion(0, 0, 0, 0, 0, 0, replayPixelPull, &pixels, e_rr) &&
			dev.submit({ &clearList, &copyList }, {}, 0, 0, e_rr) && dev.wait(e_rr) && pixels.count == 1;

		for(c::U32 i = 0; i < 64; ++i)
			ok = ok && pixels.pixels[i] == roundTexel(n);
	}

	//d holds the round's clear every round, through one translation per frame in flight

	c::Test_assert(t, "imageReplayed", ok && before.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/draw: a render pass -----------------------------------------------------------------------------------------

//A plain list clears the target to the round's color, then the kept list draws a constant color over its left half
// (scissor) into the preserved target: the left half has the draw's color and the right half the round's clear.

static void Test_replayDraw(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/draw");

	if (!(dev.info().capabilities.flags.features & c::EGraphicsFeatures_DirectRendering)) {
		c::Test_print(t, "The device lacks direct rendering, so the kept draw isn't checked");
		return;
	}

	c::SHFile files[2] = {};

	struct FileGuard {
		c::SHFile (&files)[2];
		const c::Allocator *alloc;
		~FileGuard() { c::SHFile_free(&files[0], alloc); c::SHFile_free(&files[1], alloc); }
	} fileGuard{ files, dev.alloc() };

	if (
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", files[0]) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH", files[1])
	) {
		c::Test_print(t, "Test shaders unavailable (built without shader compiler), so the kept draw isn't checked");
		return;
	}

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;
	const c::PipelineLayoutInfo layoutInfo {};
	const c::PipelineGraphicsInfo flatInfo = { .attachmentFormatsExt = { c::ETextureFormatId_RGBA8 }, .attachmentCountExt = 1 };

	gfx::PipelineLayout layout;
	gfx::Pipeline flat;
	gfx::RenderTexture target;
	gfx::CommandList clearList, drawList;

	if (
		!c::Test_assert(t, "drawCreate",
			dev.createPipelineLayout(layoutInfo, "Replay draw layout", layout, e_rr) &&
			gfxtest::entry(t, dev, files[0], "main") != c::U32_MAX &&
			gfxtest::entry(t, dev, files[1], "main") != c::U32_MAX &&
			dev.createGraphicsPipeline(
				flatInfo, files, 2, { { "main", 0 }, { "main", 1 } }, "Replay draw pipeline", flat, {}, &layout, e_rr
			) &&
			dev.createRenderTexture(8, 8, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Replay target", target) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, clearList, c::ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(8 * c::KIBI, 64, 16, drawList, replayable, e_rr)
		)
	)
		return;

	c::Bool ok = drawList.begin(true, e_rr);

	{
		gfx::CommandScope scope = drawList.scope({}, 1, {}, e_rr);

		const c::AttachmentInfo color = { .image = target.handle(), .load = c::ELoadAttachmentType_Preserve };
		gfx::CommandRender render = scope.render(c::I32x2_zero, c::I32x2_create2(8, 8), { color }, nullptr, e_rr);

		ok =
			ok && (c::Bool) render &&
			render.setViewportAndScissor(c::I32x2_zero, c::I32x2_zero, e_rr) &&
			render.setScissor(c::I32x2_zero, c::I32x2_create2(4, 8), e_rr) &&
			render.setGraphicsPipeline(flat, e_rr) &&
			render.drawUnindexed(3, 1, e_rr) &&
			render.end(e_rr);
	}

	if(!c::Test_assert(t, "drawRecord", drawList.end(e_rr) && ok))
		return;

	ReplayCounters before(rig.device);

	for (c::U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = clearList.begin(true, e_rr);

		{
			gfx::CommandScope scope = clearList.scope({}, 1, {}, e_rr);
			ok = ok && scope.clearImagef(roundColor(n), {}, target.handle(), e_rr);
		}

		ReplayPixels pixels {};

		ok =
			clearList.end(e_rr) && ok &&
			target.pullRegion(0, 0, 0, 0, 0, 0, replayPixelPull, &pixels, e_rr) &&
			dev.submit({ &clearList, &drawList }, {}, 0, 0, e_rr) && dev.wait(e_rr) && pixels.count == 1;

		for(c::U32 i = 0; i < 64; ++i)
			ok = ok && pixels.pixels[i] == (i % 8 < 4 ? 0xFF3366FFu : roundTexel(n));
	}

	//Every round's draw lands on that round's clear, through one translation per frame in flight

	c::Test_assert(t, "drawReplayed", ok && before.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/timing: timed scopes ----------------------------------------------------------------------------------------

//A plain list times scope 100 + n, then the kept list times scope 61, so a round's timings are known to be that frame's:
// the kept translation writes its own query slots, and the frame's timestamp read takes them from there.

static void Test_replayTiming(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/timing");

	if (!(dev.info().capabilities.flags.features2 & c::EGraphicsFeatures2_Timestamps)) {
		c::Test_print(t, "The device has no timestamps, so the kept timed scope isn't checked");
		return;
	}

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;
	const c::U64 len = 16 * sizeof(c::U32);

	gfx::DeviceBuffer source, target;
	gfx::CommandList roundList, timed;

	if (
		!c::Test_assert(t, "timingCreate",
			dev.createBuffer(c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Replay timed source", len, source) &&
			dev.createBuffer(c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Replay timed target", len, target) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, roundList, c::ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, timed, replayable, e_rr)
		)
	)
		return;

	c::Bool ok = timed.begin(true, e_rr) && timed.setScopeTiming(true, e_rr);

	{
		gfx::CommandScope scope = timed.scope({}, 61, {}, e_rr);
		ok = ok && scope.copyBuffer(source, target, { 0, 0, len }, e_rr);
	}

	if(!c::Test_assert(t, "timingRecord", timed.end(e_rr) && ok))
		return;

	c::ListGraphicsTiming timings = {};
	ReplayCounters before(rig.device);

	for (c::U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = roundList.begin(true, e_rr) && roundList.setScopeTiming(true, e_rr);

		{
			gfx::CommandScope scope = roundList.scope({}, 100 + n, {}, e_rr);
			ok = ok && scope.copyBuffer(target, source, { 0, 0, len }, e_rr);
		}

		ok = roundList.end(e_rr) && ok && dev.submit({ &roundList, &timed }, {}, 0, 0, e_rr) && dev.wait(e_rr);

		//The frame's timestamps are read when its frame in flight comes around again

		for(c::U32 i = 0; i < rig.framesInFlight; ++i)
			ok = ok && dev.submit({ &rig.emptyList }, {}, 0, 0, e_rr) && dev.wait(e_rr);

		ok = ok && dev.timings(timings, e_rr);

		c::Bool sawRound = false, sawKept = false;

		for (c::U64 i = 0; ok && i < timings.length; ++i) {
			sawRound |= timings.ptr[i].id == 100 + n;
			sawKept |= timings.ptr[i].id == 61 && timings.ptr[i].gpuNs < c::SECOND;
		}

		ok = ok && sawRound && sawKept;
	}

	c::ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());

	//Every round reports its own scope and the kept one (a span under a second, not an unwritten slot)

	c::Test_assert(t, "timingReplayed", ok && before.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/table: a descriptor table write -----------------------------------------------------------------------------

//The kept list binds a heap and a table and copies (the scope's work; no pipeline, so nothing reads the table). The
// table is in the list's resources, so a write of it (DescriptorTable::writeId) changes the list's stamp and retires
// every kept translation: each frame in flight translates it once more, and replays it again after.
//The layout is the one the test shader reflects (one RW buffer, "output"); the shader itself never runs.

static void Test_replayTable(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/table");

	gfxtest::OwnedSHFile file(dev.alloc());

	if (!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_write.oiSH", file.list)) {
		c::Test_print(t, "Test shaders unavailable (built without shader compiler), so the table write isn't checked");
		return;
	}

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;
	const c::EGraphicsResourceFlag shaderWrite = c::EGraphicsResourceFlag_ShaderWrite;
	const c::DescriptorHeapInfo heapInfo = { .maxBuffersRW = 1, .maxDescriptorTables = 1 };
	const c::U64 len = 16 * sizeof(c::U32);
	const c::U32 entryId = gfxtest::entry(t, dev, file.list, "main");

	gfxtest::OwnedLayoutInfo layoutInfo(dev.alloc());
	gfx::DescriptorLayout layout;
	gfx::DescriptorHeap heap;
	gfx::DescriptorTable table;
	gfx::DeviceBuffer a, b;
	gfx::CommandList bound;

	//The table holds no reference of its own, so its descriptor goes back before the buffers do

	gfxtest::TableGuard tableGuard{ { &table } };

	c::Bool ok =
		c::Test_assert(t, "tableCreate",
			entryId != c::U32_MAX &&
			dev.detectLayout(
				file.list, entryId, layoutInfo.list, nullptr, nullptr, {}, nullptr,
				c::EDescriptorLayoutFlags_None, (c::EDetectDescriptorLayoutFlags) 0, e_rr
			) &&
			dev.createDescriptorLayout(layoutInfo.list, "Replay table layout", layout, e_rr) &&
			dev.createDescriptorHeap(heapInfo, "Replay table heap", heap, e_rr) &&
			heap.createTable(layout, "Replay table", table, c::EDescriptorTableFlags_None, e_rr) &&
			dev.createBuffer(c::EDeviceBufferUsage_None, shaderWrite, "Replay table a", len, a, nullptr, e_rr) &&
			dev.createBuffer(c::EDeviceBufferUsage_None, shaderWrite, "Replay table b", len, b, nullptr, e_rr) &&
			table.setByName("output", c::Descriptor_buffer(a.handle(), 0, 0, nullptr, 0), 0, false, e_rr) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, bound, replayable, e_rr)
		) &&
		bound.begin(true, e_rr);

	{
		gfx::CommandScope scope = bound.scope({}, 1, {}, e_rr);
		ok = ok && scope.bindDescriptorHeap(heap, e_rr) && scope.bindDescriptorTable(table, e_rr);
		ok = ok && scope.copyBuffer(a, b, { 0, 0, len }, e_rr);
	}

	ok = bound.end(e_rr) && ok;

	ReplayCounters before(rig.device);

	for(c::U32 n = 0; n < rig.rounds && ok; ++n)
		ok = dev.submit({ &bound }, {}, 0, 0, e_rr);

	//Nothing in flight may name the table when it is written

	ok = ok && dev.wait(e_rr);

	const c::Bool kept = ok && before.kept(rig.device, rig.rounds, rig.framesInFlight);

	ok = ok && table.setByName("output", c::Descriptor_buffer(b.handle(), 0, 0, nullptr, 0), 0, false, e_rr);

	ReplayCounters written(rig.device);

	for(c::U32 n = 0; n < rig.rounds && ok; ++n)
		ok = dev.submit({ &bound }, {}, 0, 0, e_rr);

	ok = ok && dev.wait(e_rr);

	//Kept before the write; after it, translated once more per frame in flight and replayed again

	c::Test_assert(t, "tableWriteRetires", kept && ok && written.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/breadcrumbs: a kept list's scopes are claimed again ----------------------------------------------------------

//With breadcrumbs a kept translation has the slots of its scopes baked in, so running it again claims the same scopes in
// the same slots (GraphicsDevice_claimBreadcrumb). A plain list's scope (70) and then the kept list's (71, 72) in one
// submit: after every replayed submit the frame's breadcrumbScopes are the ones after its translated submit, and every
// slot reads ended. A device without breadcrumbs skips it.

static void Test_replayBreadcrumbs(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;
	c::GraphicsDevice *device = rig.device;

	c::Test_setModule(t, "Replay/breadcrumbs");

	if (!device->breadcrumbs) {
		c::Test_print(t, "No breadcrumbs on this device, skipped");
		return;
	}

	c::U32 zero[16] = {};
	c::Buffer zeroRef = c::Buffer_createRefConst(zero, sizeof(zero));
	const c::EGraphicsResourceFlag none = c::EGraphicsResourceFlag_None;
	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;

	gfx::DeviceBuffer a, b;
	gfx::CommandList plain, kept;

	c::Bool ok =
		dev.createBufferData(c::EDeviceBufferUsage_None, none, "Replay crumbs a", &zeroRef, a, nullptr, e_rr) &&
		dev.createBufferData(c::EDeviceBufferUsage_None, none, "Replay crumbs b", &zeroRef, b, nullptr, e_rr) &&
		dev.createCommandList(4 * c::KIBI, 16, 16, plain, c::ECommandListFlags_AllowResize, e_rr) &&
		dev.createCommandList(4 * c::KIBI, 16, 16, kept, replayable, e_rr) &&
		plain.begin(true, e_rr);

	{
		gfx::CommandScope scope = plain.scope({}, 70, {}, e_rr);
		ok = ok && scope.copyBuffer(a, b, { 0, 0, sizeof(zero) }, e_rr);
	}

	ok = plain.end(e_rr) && ok && kept.begin(true, e_rr);

	for (c::U32 id = 71; id <= 72; ++id) {
		gfx::CommandScope scope = kept.scope({}, id, {}, e_rr);
		ok = ok && scope.copyBuffer(id == 71 ? b : a, id == 71 ? a : b, { 0, 0, sizeof(zero) }, e_rr);
	}

	ok = kept.end(e_rr) && ok;

	if(!c::Test_assert(t, "breadcrumbsRecord", ok))
		return;

	//The scopes each frame in flight claimed in its translated submit, which has 70, 71 and 72 in a row

	c::U32 translated[MAX_FRAMES_IN_FLIGHT][16] = {};
	c::U64 translatedLength[MAX_FRAMES_IN_FLIGHT] = {};
	c::Bool same = true, ended = true;

	ReplayCounters before(device);

	for (c::U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = dev.submit({ &plain, &kept }, {}, 0, 0, e_rr) && dev.wait(e_rr);

		const c::U32 f = device->fifId;
		const c::ListU32 scopes = device->breadcrumbScopes[f];

		for(c::U64 j = 0; j < scopes.length; ++j)
			ended &= device->breadcrumbs[(c::U64) f * GRAPHICS_BREADCRUMBS + j] == 2;

		if (!translatedLength[f]) {

			c::Bool inRow = false;

			for(c::U64 j = 0; j + 2 < scopes.length; ++j)
				inRow |= scopes.ptr[j] == 70 && scopes.ptr[j + 1] == 71 && scopes.ptr[j + 2] == 72;

			ok = ok && inRow && scopes.length <= 16;

			for(c::U64 j = 0; j < scopes.length && ok; ++j)
				translated[f][j] = scopes.ptr[j];

			translatedLength[f] = ok ? scopes.length : 0;
			continue;
		}

		same &= scopes.length == translatedLength[f];

		for(c::U64 j = 0; j < scopes.length && same; ++j)
			same &= scopes.ptr[j] == translated[f][j];
	}

	c::Test_assert(t, "breadcrumbsClaimedAgain",
		ok && same && ended && before.kept(device, rig.rounds, rig.framesInFlight)
	);
}

// -- Replay/swapchain: one translation per swapchain image ---------------------------------------------------------------

//Two virtual swapchains: a plain list clears both to the round's color, then the kept list clears a to one color and b to
// another, and a pull of each reads its current image after that. Extra submits move a's image without b's and the frame
// in flight without either, so a frame in flight meets other images: a translation reused for another image clears that
// one instead, and the pull reads the plain list's clear. One translation per frame in flight and image pair.

static void Test_replaySwapchain(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/swapchain");

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;
	const c::I32x2 size = c::EResolution_get(c::EResolution_SD);
	const c::CharString title = c::CharString_createRefCStrConst("Replay swapchain test");

	c::WindowManager manager = {};
	c::WindowRef *windowRefs[2] = {};

	if(!c::Test_assert(t, "swapchainManager", c::WindowManager_create({}, 0, &manager, e_rr)))
		return;

	c::Bool ok = true;

	for(c::U32 i = 0; i < 2; ++i)
		ok = ok && c::WindowManager_createWindow(
			&manager, c::EWindowType_Virtual, c::I32x2_zero, size, size, c::I32x2_create2(4096, 4096),
			c::EWindowHint_None, title, {}, c::EWindowFormat_AutoRGBA8, 0, &windowRefs[i], e_rr
		);

	{
		gfx::Swapchain a, b;
		gfx::CommandList clearList, keptList;

		ok =
			c::Test_assert(t, "swapchainCreate", ok &&
				dev.createSwapchain(RefPtr_data(windowRefs[0], c::Window), false, a, {}, e_rr) &&
				dev.createSwapchain(RefPtr_data(windowRefs[1], c::Window), false, b, {}, e_rr) &&
				dev.createCommandList(4 * c::KIBI, 16, 16, clearList, c::ECommandListFlags_AllowResize, e_rr) &&
				dev.createCommandList(4 * c::KIBI, 16, 16, keptList, replayable, e_rr)
			) &&
			keptList.begin(true, e_rr);

		const c::F32x4 keptColors[2] = { c::F32x4_create4(1, 0, 0, 1), c::F32x4_create4(0, 0, 1, 1) };
		const c::U32 keptTexels[2] = { 0xFF0000FFu, 0xFFFF0000u };

		{
			gfx::CommandScope scope = keptList.scope({}, 1, {}, e_rr);
			ok = ok && scope.clearImagef(keptColors[0], {}, a.handle(), e_rr);
			ok = ok && scope.clearImagef(keptColors[1], {}, b.handle(), e_rr);
		}

		ok = keptList.end(e_rr) && ok;

		//The frame in flight and both images each kept submit ran with; each distinct one takes a translation

		c::U64 seen[64];
		c::U64 seenCount = 0;
		ReplayCounters before(rig.device);

		for (c::U32 n = 0; n < 3 * rig.rounds && ok; ++n) {

			ok = clearList.begin(true, e_rr);

			{
				gfx::CommandScope scope = clearList.scope({}, 1, {}, e_rr);
				ok = ok && scope.clearImagef(roundColor(n), {}, a.handle(), e_rr);
				ok = ok && scope.clearImagef(roundColor(n), {}, b.handle(), e_rr);
			}

			ReplayImagePull pulls[2] = {};

			ok =
				clearList.end(e_rr) && ok &&
				c::TextureRef_pullRegion(a.handle(), 0, 0, 0, 0, 0, 0, 0, replayImagePull, &pulls[0], e_rr) &&
				c::TextureRef_pullRegion(b.handle(), 0, 0, 0, 0, 0, 0, 0, replayImagePull, &pulls[1], e_rr) &&
				dev.submit({ &clearList, &keptList }, { &a, &b }, 0, 0, e_rr);

			const c::U64 key =
				rig.device->fifId |
				(c::U64) c::TextureRef_getUnifiedTexture(a.handle(), nullptr).currentImageId << 8 |
				(c::U64) c::TextureRef_getUnifiedTexture(b.handle(), nullptr).currentImageId << 16;

			c::Bool known = false;

			for(c::U64 i = 0; i < seenCount; ++i)
				known |= seen[i] == key;

			if(!known && seenCount < 64)
				seen[seenCount++] = key;

			ok = ok && (n % 2 || dev.submit({ &rig.emptyList }, { &a }, 0, 0, e_rr));
			ok = ok && (n % 3 || dev.submit({ &rig.emptyList }, {}, 0, 0, e_rr));
			ok = ok && dev.wait(e_rr);

			for(c::U32 i = 0; i < 2; ++i)
				ok = ok && pulls[i].count == 1 && !pulls[i].mismatches && pulls[i].first == keptTexels[i];
		}

		//Each image pair a frame in flight met took a translation of its own, more than one per frame in flight

		ok = dev.wait(e_rr) && ok;

		c::Test_assert(t, "swapchainReplayed",
			ok && seenCount > rig.framesInFlight && before.kept(rig.device, 3 * rig.rounds, seenCount)
		);
	}

	for(c::U32 i = 0; i < 2; ++i)
		c::RefPtr_dec(&windowRefs[i]);

	c::WindowManager_free(&manager);
}

// -- Replay/warning: a recording that can't be kept ---------------------------------------------------------------------

//A push descriptor takes a descriptor out of a per frame pool, so a recording with one can't be kept: it is translated at
// every submit, counted, and reported by a performance warning at most once a second (GraphicsDevice_logThrottled).
//The copy is the scope's work: a scope without any is dropped, push descriptors included.

static void Test_replayWarning(ReplayRig &rig) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/warning");

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;

	gfx::DeviceBuffer buffer, target;
	gfx::CommandList blocked;

	c::Bool ok =
		c::Test_assert(t, "warningCreate",
			dev.createBuffer(c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Replay pushed", 64, buffer) &&
			dev.createBuffer(c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Replay target", 64, target) &&
			dev.createCommandList(4 * c::KIBI, 16, 16, blocked, replayable, e_rr)
		) &&
		blocked.begin(true, e_rr);

	{
		gfx::CommandScope scope = blocked.scope({}, 1, {}, e_rr);
		ok = ok && scope.setPushDescriptors({ c::Descriptor{ .resource = buffer.handle() } }, e_rr);
		ok = ok && scope.copyBuffer(buffer, target, { 0, 0, 64 }, e_rr);
	}

	ok = blocked.end(e_rr) && ok;

	//The recording names what keeps it from being kept

	const c::C8 *blockerName = blocked.data()->replayBlocker;
	const c::CharString blocker = c::CharString_createRefCStrConst(blockerName ? blockerName : "");

	c::Test_assert(t, "warningBlocker", ok && blockerName && c::CharString_equalsCString(
		&blocker, "SetPushDescriptors", c::EStringCase_Sensitive
	));

	//The slot GraphicsDevice_logThrottled files the warning under, cleared so the first refusal below reports

	c::U8 slot = 0;

	for(c::U64 bit = (c::U64) c::EGraphicsDeviceMessage_ReplayRefused; bit > 1; bit >>= 1)
		++slot;

	c::AtomicI64_store(&rig.device->logLast[slot], 0);
	c::AtomicI64_store(&rig.device->logFolded[slot], 0);

	const c::U64 refused = rig.device->replayUncacheable;
	const c::Ns start = c::Time_now();

	//The first refusal reports (it claims the window), and is counted

	ok = ok && dev.submit({ &blocked }, {}, 0, 0, e_rr);
	const c::I64 reported = c::AtomicI64_load(&rig.device->logLast[slot]);

	c::Test_assert(t, "warningReported", ok && reported && rig.device->replayUncacheable == refused + 1);

	//The second, within the second, is counted and folded into the next report instead

	ok = ok && dev.submit({ &blocked }, {}, 0, 0, e_rr) && dev.wait(e_rr);

	if(c::Time_now() - start < c::SECOND)
		c::Test_assert(t, "warningRateLimited", ok &&
			rig.device->replayUncacheable == refused + 2 &&
			c::AtomicI64_load(&rig.device->logLast[slot]) == reported &&
			c::AtomicI64_load(&rig.device->logFolded[slot]) == 1
		);

	else c::Test_print(t, "The two refusals were over a second apart, so the rate limit isn't checked");
}

// -- Replay/refused: an allocation that fails in a kept list's submit ---------------------------------------------------

//A submit of a kept list that fails at one of its allocations, whichever one, leaves the state of the list's buffers as
// it was, and nothing that the next submits trip over.
//Before each failing submit a plain list writes the kept list's source without a wait, so that write may still run when
// the failure happens; a plain list reading the source next has to be ordered after that write by the source's state.
//The kept list is recorded again before every failing submit, so each of them translates it anew.

static void Test_replayRefused(ReplayRig &rig, c::FailingAllocator *failing) {

	c::Test *t = rig.t;
	c::Error *e_rr = rig.err();
	gfx::Device &dev = rig.dev;

	c::Test_setModule(t, "Replay/refused");

	const c::ECommandListFlags replayable = c::ECommandListFlags_AllowResize | c::ECommandListFlags_Replayable;
	const c::EGraphicsResourceFlag cpu = c::EGraphicsResourceFlag_CPUBacked;
	const c::U64 len = 16 * sizeof(c::U32);

	gfx::DeviceBuffer seed, source, target;
	gfx::CommandList replay, writer, reader;

	auto recordCopy = [&](gfx::CommandList &list, gfx::DeviceBuffer &src, gfx::DeviceBuffer &dst) -> c::Bool {

		c::Bool ok = list.begin(true, e_rr);

		{
			gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);
			ok = ok && scope.copyBuffer(src, dst, { 0, 0, len }, e_rr);
		}

		return list.end(e_rr) && ok;
	};

	if (
		!c::Test_assert(t, "refusedCreate",
			dev.createBuffer(c::EDeviceBufferUsage_None, cpu, "Replay seed", len, seed) &&
			dev.createBuffer(c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Replay source", len, source) &&
			dev.createBuffer(c::EDeviceBufferUsage_None, cpu, "Replay target", len, target) &&
			dev.createCommandList(c::KIBI, 16, 8, replay, replayable, e_rr) &&
			dev.createCommandList(c::KIBI, 16, 8, writer, c::ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(c::KIBI, 16, 8, reader, c::ECommandListFlags_AllowResize, e_rr) &&
			recordCopy(writer, seed, source) &&
			recordCopy(reader, source, target)
		)
	)
		return;

	c::U32 *seedWords = (c::U32*) seed.data()->cpuData.ptrNonConst;
	const c::U32 *targetWords = (const c::U32*) target.data()->cpuData.ptr;
	c::Bool swept = false, kept = true;

	for(c::U32 failAt = 1; failAt <= 512 && kept; ++failAt) {

		//New words go through the seed into the source, by a write that isn't waited for

		for(c::U32 i = 0; i < 16; ++i)
			seedWords[i] = (failAt << 8) | i;

		kept =
			recordCopy(replay, source, target) && seed.markDirty(0, 0, e_rr) &&
			dev.submit({ &writer }, {}, 0, 0, e_rr);

		const c::U64 misses = rig.device->replayMisses;

		c::FailingAllocator_arm(failing, failAt);

		const c::Bool submitted = dev.submit({ &replay }, {}, 0, 0, nullptr);
		const c::Bool hit = failing->hit;

		c::FailingAllocator_arm(failing, 0);

		//Fewer allocations than failAt: the sweep covered every one, and this submit translated the list

		if (!hit) {
			swept = kept && submitted && rig.device->replayMisses == misses + 1;
			break;
		}

		//The reader copies what the writer put in the source, ordered after that write by the source's state

		c::U32 pulled = 0;

		kept =
			kept && !submitted && target.pullRegion(0, 0, replayCountPull, &pulled, e_rr) &&
			dev.submit({ &reader }, {}, 0, 0, e_rr) && dev.wait(e_rr) && pulled == 1;

		for(c::U32 i = 0; i < 16; ++i)
			kept = kept && targetWords[i] == ((failAt << 8) | i);
	}

	//Every refused submit left the source's state usable, and the sweep reached a submit that went through

	c::Test_assert(t, "refusedLeavesState", kept && swept);
}

// -- Entry ---------------------------------------------------------------------------------------------------------------

extern "C" void Test_graphicsReplay(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "Replay/device");

	//The allocator and the instance's type outlive the instance, which outlives the device, which outlives the rig

	c::FailingAllocator failing {};
	c::RefPtrType instanceType {};
	c::GraphicsInstanceRef *rawInstance = nullptr;
	c::GraphicsDeviceRef *rawDevice = nullptr;

	if(!c::TestGraphics_failingDevice(
		t, deviceRef, &failing, &instanceType, c::EGraphicsDeviceFlags_Breadcrumbs, &rawInstance, &rawDevice
	))
		return;

	RefPtr<c::GraphicsInstance> instance = RefPtr<c::GraphicsInstance>::adopt(rawInstance);
	RefPtr<c::GraphicsDevice> device = RefPtr<c::GraphicsDevice>::adopt(rawDevice);

	{
		ReplayRig rig { t, gfx::Device::share(rawDevice), device.data(), {}, device->framesInFlight, 0 };
		rig.rounds = 3 * rig.framesInFlight;

		c::GraphicsInstance *instancePtr = instance.data();
		const c::U64 errorsBefore = c::GraphicsInstance_getValidationErrors(instancePtr);
		const c::U64 warningsBefore = c::GraphicsInstance_getValidationWarnings(instancePtr);

		const c::Bool ready =
			c::Test_assert(t, "emptyList", rig.dev.createCommandList(
				c::KIBI, 16, 8, rig.emptyList, c::ECommandListFlags_AllowResize, &t->err
			) && rig.emptyList.begin(true, &t->err) && rig.emptyList.end(&t->err));

		if (ready) {
			Test_replayCopy(rig);
			Test_replayImage(rig);
			Test_replayDraw(rig);
			Test_replayTiming(rig);
			Test_replayTable(rig);
			Test_replayBreadcrumbs(rig);
			Test_replaySwapchain(rig);
			Test_replayWarning(rig);
			Test_replayRefused(rig, &failing);
		}

		//Only counts under OXC3_TEST_VALIDATION=1; this instance is not the one the suite checks at its end

		c::Test_setModule(t, "Replay/validation");

		c::Test_assert(t, "validationClean", rig.dev.wait(&t->err) &&
			c::GraphicsInstance_getValidationErrors(instancePtr) == errorsBefore &&
			c::GraphicsInstance_getValidationWarnings(instancePtr) == warningsBefore
		);
	}
}
