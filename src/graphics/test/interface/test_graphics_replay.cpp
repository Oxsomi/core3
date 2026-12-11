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

//Replay/*: Replayable command lists (ECommandListFlags_Replayable); a kept translation runs again in every later
// submit of its recording.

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
	#include "graphics/generic/blas.h"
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

// -- Replay/copy: buffers -----------------------------------------------------------------------------------------------

//input -> mid -> output in two scopes, the second reading what the first wrote; swapped moves the halves on the way

static Bool Test_replayRecordChain(
	oxc::gfx::CommandList &list,
	oxc::gfx::DeviceBuffer &input,
	oxc::gfx::DeviceBuffer &mid,
	oxc::gfx::DeviceBuffer &output,
	Bool swapped,
	Error *e_rr
) {

	const U64 len = 16 * sizeof(U32);
	Bool ok = list.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);

		ok = ok && (
			swapped ?
			scope.copyBufferRegions(input, mid, { { 0, len / 2, len / 2 }, { len / 2, 0, len / 2 } }, e_rr) :
			scope.copyBuffer(input, mid, { 0, 0, len }, e_rr)
		);
	}

	{
		oxc::gfx::CommandScope scope = list.scope({}, 2, {}, e_rr);
		ok = ok && scope.copyBuffer(mid, output, { 0, 0, len }, e_rr);
	}

	return list.end(e_rr) && ok;
}

static Bool recordCopy(
	oxc::gfx::CommandList &list,
	oxc::gfx::DeviceBuffer &src,
	oxc::gfx::DeviceBuffer &dst,
	U64 len,
	Error *e_rr
) {

	Bool ok = list.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);
		ok = ok && scope.copyBuffer(src, dst, { 0, 0, len }, e_rr);
	}

	return list.end(e_rr) && ok;
}

static void Test_replayCopy(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/copy");

	U32 zero[16] = {};
	Buffer zeroRef = Buffer_createRefConst(zero, sizeof(zero));
	const EGraphicsResourceFlag cpu = EGraphicsResourceFlag_CPUBacked;

	oxc::gfx::DeviceBuffer input, staged, mid, output;
	oxc::gfx::DeviceBuffer pullSource;
	oxc::gfx::CommandList replay, writer;

	if (
		!Test_assert(t, "copyCreate",
			dev.createBufferData(EDeviceBufferUsage_None, cpu, "Replay input", &zeroRef, input, nullptr, e_rr) &&
			dev.createBufferData(EDeviceBufferUsage_None, cpu, "Replay staged", &zeroRef, staged, nullptr, e_rr) &&
			dev.createBufferData(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay mid", &zeroRef, mid, nullptr, e_rr
			) &&
			dev.createBufferData(EDeviceBufferUsage_None, cpu, "Replay output", &zeroRef, output, nullptr, e_rr) &&
			dev.createCommandList(4 * KIBI, 16, 16, replay, REPLAYABLE, e_rr) &&
			dev.createCommandList(4 * KIBI, 16, 16, writer, ECommandListFlags_AllowResize, e_rr) &&
			dev.createBuffer(
				EDeviceBufferUsage_None, cpu, "Replay pull source", 16 * sizeof(U32), pullSource, nullptr, e_rr
			)
		)
	)
		return;

	//A plain list earlier in the same submit writes what the kept list reads

	Bool recorded = recordCopy(writer, staged, input, sizeof(zero), e_rr) &&
		Test_replayRecordChain(replay, input, mid, output, false, e_rr);

	if(!Test_assert(t, "copyRecord", recorded))
		return;

	U32 *outputWords = (U32*) output.data()->cpuData.ptrNonConst;

	auto round = [&](U32 n, Bool viaWriter, Bool swapped, Bool twice) -> Bool {

		oxc::gfx::DeviceBuffer &source = viaWriter ? staged : input;
		U32 *sourceWords = (U32*) source.data()->cpuData.ptrNonConst;

		for(U32 i = 0; i < 16; ++i) {
			sourceWords[i] = (n + 1) * 0x10000u + (viaWriter ? 0x8000u : 0) + i;
			outputWords[i] = 0xCCCCCCCCu;
		}

		U32 pulled = 0;

		Bool ok = source.markDirty(0, 0, e_rr) && output.pullRegion(0, 0, replayCountPull, &pulled, e_rr);

		ok = ok && (
			viaWriter ? dev.submit({ &writer, &replay }, {}, 0, 0, e_rr) :
			twice ? dev.submit({ &replay, &replay }, {}, 0, 0, e_rr) :
			dev.submit({ &replay }, {}, 0, 0, e_rr)
		);

		ok = ok && dev.wait(e_rr) && pulled == 1;

		for(U32 i = 0; i < 16; ++i)
			ok = ok && outputWords[i] == sourceWords[swapped ? (i + 8) % 16 : i];

		return ok;
	};

	const U32 rounds = rig.rounds, frames = rig.framesInFlight;

	//With breadcrumbs the writer's scope moves where the kept list's claims start, which takes a translation of its own

	ReplayCounters before(rig.device);
	Bool ok = true;
	U64 keys[16];
	U64 keyCount = 0;

	for (U32 n = 0; n < rounds; ++n) {

		ok = ok && round(n, n % 2, false, false);

		const U64 key = rig.device->fifId | ((U64) (rig.device->breadcrumbs && n % 2) << 8);
		Bool known = false;

		for(U64 i = 0; i < keyCount; ++i)
			known |= keys[i] == key;

		if(!known && keyCount < 16)
			keys[keyCount++] = key;
	}

	Test_assert(t, "copyReplayed", ok && before.kept(rig.device, rounds, keyCount));

	//A new recording retires the kept translations of the old one: its moved halves come out from the first round

	before = ReplayCounters(rig.device);
	ok = Test_replayRecordChain(replay, input, mid, output, true, e_rr);

	for(U32 n = 0; n < rounds; ++n)
		ok = ok && round(n, false, true, false);

	Test_assert(t, "copyRecordedAgain", ok && before.kept(rig.device, rounds, frames));

	//The same list twice in one submit: the second use takes a translation of its own, as the first is in that submit

	before = ReplayCounters(rig.device);
	ok = true;

	for(U32 n = 0; n < rounds; ++n)
		ok = ok && round(n, false, true, true);

	Test_assert(t, "copyTwiceInOneSubmit", ok && before.kept(rig.device, 2 * rounds, frames));

	//Freed while its submit may still run: the submit completes, and so do the submits that retire its translations
	// (past GRAPHICS_REPLAY_MAX_IDLE_SUBMITS a translation may go unused)

	ok = dev.submit({ &replay }, {}, 0, 0, e_rr);
	replay.release();

	U32 advanced = 0;

	for(U32 n = 0; n <= GRAPHICS_REPLAY_MAX_IDLE_SUBMITS; ++n)
		ok = ok && pullSource.pullRegion(0, 0, replayCountPull, &advanced, e_rr) &&
			dev.submit({}, {}, 0, 0, e_rr);

	Test_assert(t, "copyFreedWhilePending", ok && dev.wait(e_rr));
}

// -- Replay/image: an image transition ----------------------------------------------------------------------------------

//A plain list clears a, then the kept list copies a into b and b into d; d is pulled after it

static void Test_replayImage(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/image");

	oxc::gfx::RenderTexture a, b, d;
	oxc::gfx::CommandList clearList, copyList;

	if (
		!Test_assert(t, "imageCreate",
			dev.createRenderTexture(8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Replay a", a) &&
			dev.createRenderTexture(8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Replay b", b) &&
			dev.createRenderTexture(8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Replay d", d) &&
			dev.createCommandList(4 * KIBI, 16, 16, clearList, ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(4 * KIBI, 16, 16, copyList, REPLAYABLE, e_rr)
		)
	)
		return;

	Bool ok = copyList.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = copyList.scope({}, 1, {}, e_rr);
		ok = ok && scope.copyImage(a.handle(), b.handle(), {}, e_rr);
	}

	{
		oxc::gfx::CommandScope scope = copyList.scope({}, 2, {}, e_rr);
		ok = ok && scope.copyImage(b.handle(), d.handle(), {}, e_rr);
	}

	if(!Test_assert(t, "imageRecord", copyList.end(e_rr) && ok))
		return;

	ReplayCounters before(rig.device);

	for (U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = clearList.begin(true, e_rr);

		{
			oxc::gfx::CommandScope scope = clearList.scope({}, 1, {}, e_rr);
			ok = ok && scope.clearImagef(roundColor(n), {}, a.handle(), e_rr);
		}

		ReplayPixels pixels{};

		ok =
			clearList.end(e_rr) && ok &&
			d.pullRegion(0, 0, 0, 0, 0, 0, replayPixelPull, &pixels, e_rr) &&
			dev.submit({ &clearList, &copyList }, {}, 0, 0, e_rr) && dev.wait(e_rr) && pixels.count == 1;

		for(U32 i = 0; i < 64; ++i)
			ok = ok && pixels.pixels[i] == roundTexel(n);
	}

	Test_assert(t, "imageReplayed", ok && before.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/timing: timed scopes ----------------------------------------------------------------------------------------

//A plain list times scope 100 + n and the kept list times scope 61, so a round's timings are that frame's

static void Test_replayTiming(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/timing");

	if (!(dev.info().capabilities.flags.features2 & EGraphicsFeatures2_Timestamps)) {
		Test_print(t, "The device has no timestamps, so the kept timed scope isn't checked");
		return;
	}

	const U64 len = 16 * sizeof(U32);

	oxc::gfx::DeviceBuffer source, target;
	oxc::gfx::DeviceBuffer pullSource;
	oxc::gfx::CommandList roundList, timed;

	if (
		!Test_assert(t, "timingCreate",
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay timed source", len, source) &&
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay timed target", len, target) &&
			dev.createCommandList(4 * KIBI, 16, 16, roundList, ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(4 * KIBI, 16, 16, timed, REPLAYABLE, e_rr) &&
			dev.createBuffer(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Replay pull source",
				16 * sizeof(U32), pullSource, nullptr, e_rr
			)
		)
	)
		return;

	Bool ok = timed.begin(true, e_rr) && timed.setScopeTiming(true, e_rr);

	{
		oxc::gfx::CommandScope scope = timed.scope({}, 61, {}, e_rr);
		ok = ok && scope.copyBuffer(source, target, { 0, 0, len }, e_rr);
	}

	if(!Test_assert(t, "timingRecord", timed.end(e_rr) && ok))
		return;

	ListGraphicsTiming timings = {};
	ReplayCounters before(rig.device);
	U32 advanced = 0;

	for (U32 n = 0; n < rig.rounds && ok; ++n) {

		ok = roundList.begin(true, e_rr) && roundList.setScopeTiming(true, e_rr);

		{
			oxc::gfx::CommandScope scope = roundList.scope({}, 100 + n, {}, e_rr);
			ok = ok && scope.copyBuffer(target, source, { 0, 0, len }, e_rr);
		}

		ok = roundList.end(e_rr) && ok && dev.submit({ &roundList, &timed }, {}, 0, 0, e_rr) && dev.wait(e_rr);

		//The frame's timestamps are read when its frame in flight comes around again

		for(U32 i = 0; i < rig.framesInFlight; ++i)
			ok = ok && pullSource.pullRegion(0, 0, replayCountPull, &advanced, e_rr) &&
				dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);

		ok = ok && dev.timings(timings, e_rr);

		Bool sawRound = false, sawKept = false;

		for (U64 i = 0; ok && i < timings.length; ++i) {
			sawRound |= timings.ptr[i].id == 100 + n;
			sawKept |= timings.ptr[i].id == 61 && timings.ptr[i].gpuNs < SECOND;
		}

		ok = ok && sawRound && sawKept;
	}

	ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());

	Test_assert(t, "timingReplayed", ok && before.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/table: a descriptor table write -----------------------------------------------------------------------------

//The kept list binds a heap and a table and copies; a table write retires every kept translation

static void Test_replayTable(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/table");

	OwnedSHFile file(dev.alloc());

	if(!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_write.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), so the table write isn't checked");
		return;
	}

	const EGraphicsResourceFlag shaderWrite = EGraphicsResourceFlag_ShaderWrite;
	const DescriptorHeapInfo heapInfo = { .maxBuffersRW = 1, .maxDescriptorTables = 1 };
	const U64 len = 16 * sizeof(U32);
	const U32 entryId = entry(t, dev, file.list, "main");

	OwnedLayoutInfo layoutInfo(dev.alloc());
	oxc::gfx::DescriptorLayout layout;
	oxc::gfx::DescriptorHeap heap;
	oxc::gfx::DescriptorTable table;
	oxc::gfx::DeviceBuffer a, b;
	oxc::gfx::CommandList bound;

	//The table holds no reference of its own, so its descriptor goes back before the buffers do

	TableGuard tableGuard{ { &table } };

	Bool ok =
		Test_assert(t, "tableCreate",
			entryId != U32_MAX &&
			dev.detectLayout(
				file.list, entryId, layoutInfo.list, nullptr, nullptr, {}, nullptr,
				EDescriptorLayoutFlags_None, (EDetectDescriptorLayoutFlags) 0, e_rr
			) &&
			dev.createDescriptorLayout(layoutInfo.list, "Replay table layout", layout, e_rr) &&
			dev.createDescriptorHeap(heapInfo, "Replay table heap", heap, e_rr) &&
			heap.createTable(layout, "Replay table", table, EDescriptorTableFlags_None, e_rr) &&
			dev.createBuffer(EDeviceBufferUsage_None, shaderWrite, "Replay table a", len, a, nullptr, e_rr) &&
			dev.createBuffer(EDeviceBufferUsage_None, shaderWrite, "Replay table b", len, b, nullptr, e_rr) &&
			table.setByName("output", Descriptor_buffer(a.handle(), 0, 0, nullptr, 0), 0, false, e_rr) &&
			dev.createCommandList(4 * KIBI, 16, 16, bound, REPLAYABLE, e_rr)
		) &&
		bound.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = bound.scope({}, 1, {}, e_rr);
		ok = ok && scope.bindDescriptorHeap(heap, e_rr) && scope.bindDescriptorTable(table, e_rr);
		ok = ok && scope.copyBuffer(a, b, { 0, 0, len }, e_rr);
	}

	ok = bound.end(e_rr) && ok;

	ReplayCounters before(rig.device);

	for(U32 n = 0; n < rig.rounds && ok; ++n)
		ok = dev.submit({ &bound }, {}, 0, 0, e_rr);

	//Nothing in flight may name the table when it is written

	ok = ok && dev.wait(e_rr);

	const Bool kept = ok && before.kept(rig.device, rig.rounds, rig.framesInFlight);

	ok = ok && table.setByName("output", Descriptor_buffer(b.handle(), 0, 0, nullptr, 0), 0, false, e_rr);

	ReplayCounters written(rig.device);

	for(U32 n = 0; n < rig.rounds && ok; ++n)
		ok = dev.submit({ &bound }, {}, 0, 0, e_rr);

	ok = ok && dev.wait(e_rr);

	Test_assert(t, "tableWriteRetires", kept && ok && written.kept(rig.device, rig.rounds, rig.framesInFlight));
}

// -- Replay/warning: a recording that can't be kept ---------------------------------------------------------------------

//A recording with a push descriptor can't be kept: it is translated at every submit and warned about, at most once a second

static void Test_replayWarning(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/warning");

	oxc::gfx::DeviceBuffer buffer, target;
	oxc::gfx::CommandList blocked;

	Bool ok =
		Test_assert(t, "warningCreate",
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay pushed", 64, buffer) &&
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay target", 64, target) &&
			dev.createCommandList(4 * KIBI, 16, 16, blocked, REPLAYABLE, e_rr)
		) &&
		blocked.begin(true, e_rr);

	{
		oxc::gfx::CommandScope scope = blocked.scope({}, 1, {}, e_rr);
		ok = ok && scope.setPushDescriptors({ Descriptor{ .resource = buffer.handle() } }, e_rr);
		ok = ok && scope.copyBuffer(buffer, target, { 0, 0, 64 }, e_rr);
	}

	ok = blocked.end(e_rr) && ok;

	const C8 *blockerName = blocked.data()->replayBlocker;
	const CharString blocker = CharString_createRefCStrConst(blockerName ? blockerName : "");

	Test_assert(t, "warningBlocker", ok && blockerName && CharString_equalsCString(
		&blocker, "SetPushDescriptors", EStringCase_Sensitive
	));

	//The slot GraphicsDevice_logThrottled files the warning under, cleared so the first refusal below reports

	const U8 slot = U64_bitScan((U64) EGraphicsDeviceMessage_ReplayRefused);

	AtomicI64_store(&rig.device->logLast[slot], 0);
	AtomicI64_store(&rig.device->logFolded[slot], 0);

	const U64 refused = rig.device->replayUncacheable;

	//The first refusal reports (it claims the window), and is counted

	ok = ok && dev.submit({ &blocked }, {}, 0, 0, e_rr);
	const I64 reported = AtomicI64_load(&rig.device->logLast[slot]);

	Test_assert(t, "warningReported", ok && reported && rig.device->replayUncacheable == refused + 1);

	//Open the window yourself so the second refusal certainly lands inside it: it is counted and folded into the
	// next report instead

	AtomicI64_store(&rig.device->logLast[slot], (I64) Time_now());

	ok = ok && dev.submit({ &blocked }, {}, 0, 0, e_rr) && dev.wait(e_rr);

	Test_assert(t, "warningRateLimited", ok &&
		rig.device->replayUncacheable == refused + 2 &&
		AtomicI64_load(&rig.device->logFolded[slot]) == 1
	);
}

// -- Replay/refused: an allocation that fails in a kept list's submit ---------------------------------------------------

//A submit that fails at one of its allocations leaves the buffers' state as it was

static void Test_replayRefused(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;
	FailingAllocator *failing = rig.failing;

	Test_setModule(t, "Replay/refused");

	const EGraphicsResourceFlag cpu = EGraphicsResourceFlag_CPUBacked;
	const U64 len = 16 * sizeof(U32);

	oxc::gfx::DeviceBuffer seed, source, target;
	oxc::gfx::CommandList replay, writer, reader;

	if (
		!Test_assert(t, "refusedCreate",
			dev.createBuffer(EDeviceBufferUsage_None, cpu, "Replay seed", len, seed) &&
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay source", len, source) &&
			dev.createBuffer(EDeviceBufferUsage_None, cpu, "Replay target", len, target) &&
			dev.createCommandList(KIBI, 16, 8, replay, REPLAYABLE, e_rr) &&
			dev.createCommandList(KIBI, 16, 8, writer, ECommandListFlags_AllowResize, e_rr) &&
			dev.createCommandList(KIBI, 16, 8, reader, ECommandListFlags_AllowResize, e_rr) &&
			recordCopy(writer, seed, source, len, e_rr) &&
			recordCopy(reader, source, target, len, e_rr)
		)
	)
		return;

	U32 *seedWords = (U32*) seed.data()->cpuData.ptrNonConst;
	const U32 *targetWords = (const U32*) target.data()->cpuData.ptr;
	Bool swept = false, kept = true;

	for(U32 failAt = 1; failAt <= 512 && kept; ++failAt) {

		//New words go through the seed into the source, by a write that isn't waited for

		for(U32 i = 0; i < 16; ++i)
			seedWords[i] = (failAt << 8) | i;

		kept =
			recordCopy(replay, source, target, len, e_rr) && seed.markDirty(0, 0, e_rr) &&
			dev.submit({ &writer }, {}, 0, 0, e_rr);

		const U64 misses = rig.device->replayMisses;

		FailingAllocator_arm(failing, failAt);

		const Bool submitted = dev.submit({ &replay }, {}, 0, 0, nullptr);
		const Bool hit = failing->hit;

		FailingAllocator_arm(failing, 0);

		//Fewer allocations than failAt: the sweep covered every one, and this submit translated the list

		if (!hit) {
			swept = kept && submitted && rig.device->replayMisses == misses + 1;
			break;
		}

		//The reader copies what the writer put in the source, ordered after that write by the source's state

		U32 pulled = 0;

		kept =
			kept && !submitted && target.pullRegion(0, 0, replayCountPull, &pulled, e_rr) &&
			dev.submit({ &reader }, {}, 0, 0, e_rr) && dev.wait(e_rr) && pulled == 1;

		for(U32 i = 0; i < 16; ++i)
			kept = kept && targetWords[i] == ((failAt << 8) | i);
	}

	Test_assert(t, "refusedLeavesState", kept && swept);
}

// -- Replay/blas: a BLAS update riding a split frame ---------------------------------------------------------------------

//A kept list replays in the same submit as a BLAS update, so the update's threshold flush finds the frame already split

static void Test_replayBlas(ReplayRig &rig) {

	Test *t = rig.t;
	Error *e_rr = rig.err();
	Device &dev = rig.dev;

	Test_setModule(t, "Replay/blas");

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_Raytracing)) {
		Test_print(t, "The device has no raytracing, so the BLAS update in a split frame isn't checked");
		return;
	}

	//One triangle, and two buffers for the kept list to copy between

	F32 verts[12] = { 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f };

	Buffer positionsData = Buffer_createRef(verts, sizeof(verts));

	oxc::gfx::DeviceBuffer positions, source, target;
	Blas blas;
	oxc::gfx::CommandList replay, updater;

	if (
		!Test_assert(t, "blasResources",
			dev.createBufferData(EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
				"Replay BLAS positions", &positionsData, positions, nullptr, e_rr
			) &&
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay blas source", 64, source) &&
			dev.createBuffer(EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Replay blas target", 64, target) &&
			dev.createCommandList(KIBI, 16, 8, replay, REPLAYABLE, e_rr) &&
			dev.createCommandList(KIBI, 16, 8, updater, ECommandListFlags_AllowResize, e_rr)
		)
	)
		return;

	const BLASGeometry geometry = BLASGeometry_unindexed(ETextureFormatId_RGBA32f, 0, 16, positions.region());
	const BLASCreateInfo info = BLASCreateInfo_single(ERTASBuildFlags_None, &geometry);

	Bool ok = Test_assert(t, "blasCreate", dev.createBlas(info, "Replay BLAS", blas, e_rr)) &&
		recordCopy(replay, source, target, 64, e_rr);

	if (ok) {

		ok = updater.begin(true, e_rr);

		{
			oxc::gfx::CommandScope scope = updater.scope({}, 1, {}, e_rr);
			ok = ok && scope.updateBlas(blas, e_rr);
		}

		ok = updater.end(e_rr) && ok;
	}

	if(!Test_assert(t, "blasRecorded", ok))
		return;

	//One translation per frame in flight, so the submit below replays the list, and its recording splits the frame

	for(U32 n = 0; n < rig.framesInFlight && ok; ++n)
		ok = dev.submit({ &replay }, {}, 0, 0, e_rr);

	if(!Test_assert(t, "blasReplayReady", ok))
		return;

	const ReplayCounters before(rig.device);

	const U64 threshold = rig.device->flushThresholdPrimitives;
	rig.device->flushThresholdPrimitives = 1;

	const Bool submitted = dev.submit({ &replay, &updater }, {}, 0, 0, e_rr);

	rig.device->flushThresholdPrimitives = threshold;

	Test_assert(t, "blasSubmitted", submitted && dev.wait(e_rr));
	Test_assert(t, "blasBuilt", before.kept(rig.device, 1, 0) && blas.data()->base.isCompleted);
}

// -- Entry ---------------------------------------------------------------------------------------------------------------

extern "C" void Test_graphicsReplay(Test *t, GraphicsDeviceRef *deviceRef) {

	const ReplayRow rows[] = {
		Test_replayCopy, Test_replayImage, Test_replayTiming, Test_replayTable, Test_replayWarning,
		Test_replayRefused, Test_replayBlas, Test_replayDraw, Test_replaySwapchain, Test_replayBreadcrumbs
	};

	replayDeviceRows(t, deviceRef, rows, sizeof(rows) / sizeof(rows[0]));
}
