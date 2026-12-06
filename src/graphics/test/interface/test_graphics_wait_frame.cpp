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

//graphics/test/interface/test_graphics_wait_frame.cpp
//
//GraphicsDeviceRef_waitFrame, _frameDone and _setWaitSpin end to end, and the submit getTimings names:
// two frames are submitted back to back, each a timed scope whose dispatch writes a buffer of its own and a pull of
// that buffer; waiting for the first frame returns with its pull landed and its scope in getTimings (which names its
// submit) while the second frame's pull has not landed, then waiting for the second does the same for it.
//A frame waited for already returns at once, and so does one never waited for whose slot later submits recycled: that
// recycling completed its pull and read its timestamps, while the timestamps of the frames waited for are never read
// again.
//The ids that name no submit, a NULL device or output and a spin past its limit are refused, the outputs untouched.
//frameDone completes nothing, is true once a frame was waited for, and is false for a frame queued behind a long one.
//A frame whose upload crosses the flush threshold is split by a flush mid submit; its waitFrame still waits for the
// work recorded after the flush.
//Where the test links the D3D12 backend (test_graphics_wait_frame_dx.c), a frame held behind a fence of the test's own
// is busy for certain: frameDone is false and waitFrame blocks until the fence is signalled.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/atomic.h"
	#include "types/base/thread.h"
	#include "types/base/time.h"
	#include "graphics/generic/device_buffer.h"
}}

//The commit fence values (the last one handed out, the one the frame in this slot signals, the one the most recent mid
// submit flush signalled, the one the device completed), where the test links the D3D12 backend and the device runs on
// it (test_graphics_wait_frame_dx.c); false elsewhere

extern "C" oxc::c::Bool TestGraphics_dxFences(
	oxc::c::GraphicsDeviceRef *deviceRef, oxc::c::U8 slot, oxc::c::U64 *fenceId, oxc::c::U64 *frameFence,
	oxc::c::U64 *flushFence, oxc::c::U64 *completed
);

//Holds the D3D12 graphics queue behind a fence of the test's own (a queue side Wait) and releases it, where the test
// links the backend (test_graphics_wait_frame_dx.c); false elsewhere

extern "C" oxc::c::Bool TestGraphics_dxHoldQueue(oxc::c::GraphicsDeviceRef *deviceRef, void **hold);
extern "C" void TestGraphics_dxReleaseQueue(void *hold);

namespace {

	using namespace oxc;

	void countFramePull(void *resource, void *context) {
		(void) resource;
		++*(c::U32*) context;
	}

	//The span of the timing with this id in the device's current timings (0 when it is absent) and the submit they are of

	c::U64 timingOf(gfx::Device &dev, c::U32 id, c::Bool *found, c::U64 *submitId, c::Error *e_rr) {

		c::ListGraphicsTiming timings = {};
		c::U64 ns = 0, of = 0;
		*found = false;

		if(dev.timings(timings, of, e_rr))
			for(c::U64 i = 0; i < timings.length; ++i)
				if(timings.ptr[i].id == id) {
					*found = true;
					ns = timings.ptr[i].gpuNs;
				}

		if(submitId)
			*submitId = of;

		c::ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());
		return ns;
	}

	c::Bool hasTiming(gfx::Device &dev, c::U32 id, c::Error *e_rr) {
		c::Bool found = false;
		(void) timingOf(dev, id, &found, nullptr, e_rr);
		return found;
	}

	//The submit the device's current timings are of

	c::U64 timedSubmitOf(gfx::Device &dev, c::Error *e_rr) {
		c::Bool found = false;
		c::U64 of = 0;
		(void) timingOf(dev, 0, &found, &of, e_rr);
		return of;
	}

	//The skip paths of the busy rows, where a CPU adapter finished the long frame before frameDone was asked: that frameDone
	// said "done" is then checked against the clock. A correct frameDone reports a frame done only after its GPU work
	// finished, so the frame's GPU time (the sum of its timed scopes) fits in the host time from before its submit to
	// after the query, up to the clock conversion (twice, plus a millisecond). A frameDone that always says done fails.
	//The timings are of the frame only once waitFrame read it back; the adapter needs timestamps for this.

	void stallDoneConsistent(
		c::Test *t, gfx::Device &dev, const c::C8 *row, c::U64 stallSubmit, c::Ns hostNs, c::Error *e_rr
	) {

		const c::Bool timestamps = dev.info().capabilities.flags.features2 & c::EGraphicsFeatures2_Timestamps;

		c::ListGraphicsTiming timings = {};
		c::U64 gpuNs = 0, of = 0;

		const c::Bool read = timestamps && dev.waitFrame(stallSubmit, e_rr) && dev.timings(timings, of, e_rr);

		for(c::U64 i = 0; read && i < timings.length; ++i)
			gpuNs += timings.ptr[i].gpuNs;

		const c::Bool known = read && of == stallSubmit && timings.length;

		c::ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());

		if(known)
			c::Test_assert(t, row, gpuNs <= 2 * (c::U64) hostNs + 1000000);

		else
			c::Test_print(t, "The stall frame's GPU time is unavailable (no timestamps), its done report was not checked");
	}

	void poison(gfx::DeviceBuffer &buffer) {

		c::DeviceBuffer *data = buffer.data();

		for(c::U64 j = 0; j < c::Buffer_length(data->cpuData); ++j)
			data->cpuData.ptrNonConst[j] = 0xCC;
	}

	//Whether the buffer's first words hold what test_write writes: base plus the thread id

	c::Bool written(gfx::DeviceBuffer &buffer, c::U32 base, c::U32 words) {

		const c::U32 *data = (const c::U32*) buffer.data()->cpuData.ptr;
		c::Bool equal = true;

		for(c::U32 j = 0; j < words; ++j)
			equal &= data[j] == base + j;

		return equal;
	}

	//A list whose scope id runs test_write over groups of 64 threads into output; the list's scopes are timed when timed

	c::Bool recordWrite(
		c::Test *t, gfx::CommandList &list, gfx::Pipeline &pipeline, gfx::DeviceBuffer &output,
		c::U32 base, c::U32 id, c::U32 groups, c::Bool timed, c::Error *e_rr
	) {

		const c::Transition write = { .resource = output.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true };
		c::U32 pushData[4] = { output.writeHandle(), base, 0, 0 };

		c::Bool ok = c::Test_assert(t, "begin", list.begin(true, e_rr));
		ok &= c::Test_assert(t, "scopeTiming", list.setScopeTiming(timed, e_rr));

		{
			gfx::CommandScope scope = list.scope({ .transitions = { write }, .id = id }, e_rr);
			ok &= c::Test_assert(t, "scope", (c::Bool) scope);
			ok &= c::Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
			ok &= c::Test_assert(t, "push", scope.setPushConstants(pushData, e_rr));
			ok &= c::Test_assert(t, "dispatch", scope.dispatch1D(groups, e_rr));
			ok &= c::Test_assert(t, "scopeEnd", scope.end(e_rr));
		}

		return ok && c::Test_assert(t, "end", list.end(e_rr));
	}

	//A long frame: scopes over a big buffer, a write after write barrier each, sized to the device: tens of milliseconds
	// on a GPU, and on a CPU device (lavapipe) fewer threads, which still take that long. The list is new, so its scopes
	// are untimed.

	c::Bool recordStall(
		c::Test *t, gfx::Device &dev, gfx::Pipeline &pipeline, gfx::DeviceBuffer &big, gfx::CommandList &list,
		c::Error *e_rr
	) {

		const c::Bool cpu = dev.info().type == c::EGraphicsDeviceType_CPU;
		const c::U32 stallScopes = cpu ? 32 : 6000, stallGroups = cpu ? 16384 : 60000;

		if (
			!c::Test_assert(t, "createStallBig", dev.createBuffer(
				c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderWriteBindless, "Wait frame stall output",
				(c::U64) stallGroups * 64 * sizeof(c::U32), big, nullptr, e_rr
			)) ||
			!c::Test_assert(t, "createStallList", dev.createCommandList(4 * c::KIBI, 64, 16, list, true, e_rr))
		)
			return false;

		const c::Transition bigWrite = { .resource = big.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true };
		c::U32 bigPush[4] = { big.writeHandle(), 0xD0000000u, 0, 0 };
		c::Bool recorded = c::Test_assert(t, "stallBegin", list.begin(true, e_rr));

		//On a CPU adapter the scopes are timed (without a row of their own): the busy rows' skip checks them

		if(cpu && (dev.info().capabilities.flags.features2 & c::EGraphicsFeatures2_Timestamps))
			recorded = recorded && list.setScopeTiming(true, e_rr);

		//One assert for all scopes, so the count doesn't depend on the device

		c::Bool scopes = recorded;

		for(c::U32 j = 0; scopes && j < stallScopes; ++j) {
			gfx::CommandScope scope = list.scope({ .transitions = { bigWrite }, .id = j + 1 }, e_rr);
			scopes = (c::Bool) scope && scope.setComputePipeline(pipeline, e_rr) && scope.setPushConstants(bigPush, e_rr);
			scopes = scopes && scope.dispatch1D(stallGroups, e_rr) && scope.end(e_rr);
		}

		return recorded && c::Test_assert(t, "stallScopes", scopes) && c::Test_assert(t, "stallEnd", list.end(e_rr));
	}

	//The waiter of the held frame (D3D12 only): waitFrame on a second thread, which notes when it returned

	struct HeldWait {
		c::GraphicsDeviceRef *deviceRef;
		c::U64 submitId;
		c::AtomicI64 returned, waited;
	};

	void heldWaitRun(void *ptr) {
		HeldWait *held = (HeldWait*) ptr;
		c::AtomicI64_store(&held->waited, c::GraphicsDeviceRef_waitFrame(held->deviceRef, held->submitId, nullptr));
		c::AtomicI64_store(&held->returned, 1);
	}

	//The rows that need no shader: refused ids, devices and outputs, with the outputs left as they were

	void refusals(c::Test *t, c::GraphicsDeviceRef *deviceRef) {

		c::GraphicsDevice *device = c::deviceOf(deviceRef);
		const c::U64 last = device->submitId, completed = device->completedSubmitId;
		c::Error err = c::Error_none();

		//waitFrame: no device, an id of 0, one past the last submit and far past it (paramValue0 the id, paramValue1 the
		// last)

		const c::U64 farIds[] = { (c::U64) 1 << 63, c::U64_MAX - 1, c::U64_MAX };

		c::Test_assert(
			t, "waitFrameNullDevice",
			!c::GraphicsDeviceRef_waitFrame(nullptr, 1, &err) &&
			err.genericError == c::EGenericError_NullPointer && !err.paramId
		);

		c::Test_assert(t, "waitFrameNullDeviceNoError", !c::GraphicsDeviceRef_waitFrame(nullptr, 1, nullptr));

		err = c::Error_none();

		c::Test_assert(
			t, "waitFrameRefusesZero",
			!c::GraphicsDeviceRef_waitFrame(deviceRef, 0, &err) && err.genericError == c::EGenericError_OutOfBounds &&
			err.paramId == 1 && !err.paramValue0 && err.paramValue1 == last
		);

		err = c::Error_none();

		c::Test_assert(
			t, "waitFrameRefusesUnsubmitted",
			!c::GraphicsDeviceRef_waitFrame(deviceRef, last + 1, &err) && err.genericError == c::EGenericError_OutOfBounds &&
			err.paramId == 1 && err.paramValue0 == last + 1 && err.paramValue1 == last
		);

		for(c::U64 i = 0; i < sizeof(farIds) / sizeof(farIds[0]); ++i) {

			err = c::Error_none();

			c::Test_assert(
				t, "waitFrameRefusesFar",
				!c::GraphicsDeviceRef_waitFrame(deviceRef, farIds[i], &err) &&
				err.genericError == c::EGenericError_OutOfBounds && err.paramValue0 == farIds[i] && err.paramValue1 == last
			);
		}

		c::Test_assert(
			t, "waitFrameRefusedUntouched", device->submitId == last && device->completedSubmitId == completed
		);

		//frameDone: the same ids, a missing device or done; done keeps what it held (true in some rows, false in others)

		c::Bool done = true;
		err = c::Error_none();

		c::Test_assert(
			t, "frameDoneNullDevice",
			!c::GraphicsDeviceRef_frameDone(nullptr, 1, &done, &err) && err.genericError == c::EGenericError_NullPointer &&
			!err.paramId && done
		);

		err = c::Error_none();

		c::Test_assert(
			t, "frameDoneNullDone",
			!c::GraphicsDeviceRef_frameDone(deviceRef, last ? last : 1, nullptr, &err) &&
			err.genericError == c::EGenericError_NullPointer && err.paramId == 2
		);

		err = c::Error_none();

		c::Test_assert(
			t, "frameDoneRefusesZero",
			!c::GraphicsDeviceRef_frameDone(deviceRef, 0, &done, &err) && err.genericError == c::EGenericError_OutOfBounds &&
			err.paramId == 1 && !err.paramValue0 && err.paramValue1 == last && done
		);

		done = false;
		err = c::Error_none();

		c::Test_assert(
			t, "frameDoneRefusesUnsubmitted",
			!c::GraphicsDeviceRef_frameDone(deviceRef, last + 1, &done, &err) &&
			err.genericError == c::EGenericError_OutOfBounds && err.paramId == 1 && err.paramValue0 == last + 1 &&
			err.paramValue1 == last && !done
		);

		for(c::U64 i = 0; i < sizeof(farIds) / sizeof(farIds[0]); ++i) {

			err = c::Error_none();

			c::Test_assert(
				t, "frameDoneRefusesFar",
				!c::GraphicsDeviceRef_frameDone(deviceRef, farIds[i], &done, &err) &&
				err.genericError == c::EGenericError_OutOfBounds && err.paramValue0 == farIds[i] && !done
			);
		}

		c::Test_assert(t, "frameDoneRefusedNoError", !c::GraphicsDeviceRef_frameDone(deviceRef, 0, &done, nullptr) && !done);

		//setWaitSpin: off by default; 1 s is the limit (taken), 1 s and 1 ns or far more is refused, which keeps what was
		// set

		c::AtomicI64 *spin = &device->waitSpin;

		c::Test_assert(t, "spinDefaultOff", !c::AtomicI64_load(spin));

		err = c::Error_none();

		c::Test_assert(
			t, "spinNullDevice",
			!c::GraphicsDeviceRef_setWaitSpin(nullptr, c::MS, &err) && err.genericError == c::EGenericError_NullPointer &&
			!err.paramId && !c::AtomicI64_load(spin)
		);

		err = c::Error_none();

		c::Test_assert(
			t, "spinAtLimit",
			c::GraphicsDeviceRef_setWaitSpin(deviceRef, c::SECOND, &err) && err.genericError == c::EGenericError_None &&
			c::AtomicI64_load(spin) == (c::I64) c::SECOND
		);

		err = c::Error_none();

		c::Test_assert(
			t, "spinPastLimit",
			!c::GraphicsDeviceRef_setWaitSpin(deviceRef, c::SECOND + 1, &err) &&
			err.genericError == c::EGenericError_OutOfBounds && err.paramId == 1 &&
			err.paramValue0 == c::SECOND + 1 && err.paramValue1 == c::SECOND && c::AtomicI64_load(spin) == (c::I64) c::SECOND
		);

		for(c::U64 i = 0; i < sizeof(farIds) / sizeof(farIds[0]); ++i) {

			err = c::Error_none();

			c::Test_assert(
				t, "spinFarRefused",
				!c::GraphicsDeviceRef_setWaitSpin(deviceRef, farIds[i], &err) &&
				err.genericError == c::EGenericError_OutOfBounds && err.paramValue0 == farIds[i] &&
				c::AtomicI64_load(spin) == (c::I64) c::SECOND
			);
		}

		c::Test_assert(
			t, "spinOffNoError", c::GraphicsDeviceRef_setWaitSpin(deviceRef, 0, nullptr) && !c::AtomicI64_load(spin)
		);

		//getTimings: no device or no list is refused and leaves submitId alone; a NULL submitId and e_rr are fine

		c::ListGraphicsTiming timings = {};
		c::U64 of = 0x5A5A;
		err = c::Error_none();

		c::Test_assert(
			t, "timingsNullDevice",
			!c::GraphicsDeviceRef_getTimings(nullptr, &timings, &of, &err) &&
			err.genericError == c::EGenericError_NullPointer && !err.paramId && of == 0x5A5A
		);

		err = c::Error_none();

		c::Test_assert(
			t, "timingsNullList",
			!c::GraphicsDeviceRef_getTimings(deviceRef, nullptr, &of, &err) &&
			err.genericError == c::EGenericError_NullPointer && err.paramId == 1 && of == 0x5A5A
		);

		c::Test_assert(t, "timingsNoSubmitIdNoError", c::GraphicsDeviceRef_getTimings(deviceRef, &timings, nullptr, nullptr));
		c::ListGraphicsTiming_freeUnderlying(&timings, c::GraphicsDeviceRef_getAlloc(deviceRef));
	}
}

// -- 70. Waiting for one frame ---------------------------------------------------

extern "C" void Test_graphicsWaitFrame(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsDevice/waitFrame");

	Device dev = Device::share(deviceRef);
	c::GraphicsDevice *device = c::deviceOf(deviceRef);

	refusals(t, deviceRef);

	if(!dev.hasBindlessTable()) {
		c::Test_print(t, "Device has no bindless descriptor table, skipping");
		return;
	}

	OwnedSHFile writeFile(dev.alloc());

	if(!loadFile(t, "//OxC3_gtest/test_shaders/test_write.oiSH", writeFile.list)) {
		c::Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	Pipeline pipelineWrite;
	PipelineLayout writeLayout;

	if(!computePipelinePush(t, dev, writeFile.list, pipelineWrite, writeLayout))
		return;

	//Each frame has its own list and output, so no frame's commands touch what another's pull reads

	DeviceBuffer outputs[3];
	CommandList lists[3], emptyList;

	for(c::U32 i = 0; i < 3; ++i)
		if (
			!c::Test_assert(t, "createOutput", dev.createBuffer(
				c::EDeviceBufferUsage_None,
				(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderWriteBindless | c::EGraphicsResourceFlag_CPUBacked),
				"Wait frame output", 64 * sizeof(c::U32), outputs[i], nullptr, e_rr
			)) ||
			!c::Test_assert(t, "createList", dev.createCommandList(4 * c::KIBI, 64, 16, lists[i], true, e_rr))
		)
			return;

	if (
		!c::Test_assert(t, "createEmptyList", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr)) ||
		!c::Test_assert(t, "beginEmptyList", emptyList.begin(true, e_rr)) ||
		!c::Test_assert(t, "endEmptyList", emptyList.end(e_rr))
	)
		return;

	//Every slot recycled once by an empty frame, so the timed frames of earlier modules are read before these start

	for(c::U32 i = 0; i < device->framesInFlight; ++i)
		if(!c::Test_assert(t, "drainSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)))
			return;

	//1, the oldest id there is, is taken: that frame is done and its wait succeeds

	c::Bool oldestDone = false;

	c::Test_assert(
		t, "waitFrameOldest",
		c::GraphicsDeviceRef_waitFrame(deviceRef, 1, e_rr) &&
		c::GraphicsDeviceRef_frameDone(deviceRef, 1, &oldestDone, e_rr) && oldestDone
	);

	//Frame i writes 0xA0000000 + i * 0x10000 plus the thread id to its output in a scope timed as 60 + i, and pulls
	// the output back; cpuData is poisoned first, so a pull that has not landed shows.

	c::U32 pulled[3] = { 0, 0, 0 };
	c::U64 frames[3] = { 0, 0, 0 };
	const c::U32 bases[3] = { 0xA0000000u, 0xA0010000u, 0xA0020000u };

	for(c::U32 i = 0; i < 2; ++i) {

		if(!recordWrite(t, lists[i], pipelineWrite, outputs[i], bases[i], 60 + i, 1, true, e_rr))
			return;

		poison(outputs[i]);

		if (
			!c::Test_assert(t, "queuePull", outputs[i].pullRegion(0, 0, countFramePull, &pulled[i], e_rr)) ||
			!c::Test_assert(t, "submit", dev.submit({ &lists[i] }, {}, 0, 0, e_rr))
		)
			return;

		frames[i] = dev.submitId();
	}

	const c::Bool timestamps = dev.info().capabilities.flags.features2 & c::EGraphicsFeatures2_Timestamps;

	//The query completes nothing: whatever it answers, the frame's pull lands only with its wait.
	//The newest submit is the exact fit of the id's bound.

	c::Bool done = false;

	c::Test_assert(
		t, "frameDoneNewest",
		frames[1] == dev.submitId() && c::GraphicsDeviceRef_frameDone(deviceRef, frames[1], &done, e_rr)
	);

	c::Test_assert(t, "frameDoneCompletesNothing", !pulled[0] && !pulled[1]);

	for(c::U32 i = 0; i < 2; ++i) {

		//The frame alone: its pull landed with what its dispatch wrote, a later frame's pull has not

		if(!c::Test_assert(t, "waitFrame", dev.waitFrame(frames[i], e_rr)))
			return;

		done = false;

		c::Test_assert(t, "ownPullLanded", pulled[i] == 1);
		c::Test_assert(t, "laterPullPending", i == 1 || !pulled[1]);
		c::Test_assert(t, "frameDoneAfterWait", c::GraphicsDeviceRef_frameDone(deviceRef, frames[i], &done, e_rr) && done);
		c::Test_assert(t, "completedSubmit", device->completedSubmitId >= frames[i]);

		done = false;
		c::Test_assert(t, "frameDoneNoError", c::GraphicsDeviceRef_frameDone(deviceRef, frames[i], &done, nullptr) && done);
		c::Test_assert(t, "pulledData", written(outputs[i], bases[i], 64));

		//Its timed scope is the frame getTimings describes now, of its submit; the other frame's is not

		if(!timestamps)
			continue;

		c::Bool own = false, other = false;
		c::U64 timedSubmit = 0;
		const c::U64 ns = timingOf(dev, 60 + i, &own, &timedSubmit, e_rr);
		(void) timingOf(dev, 61 - i, &other, nullptr, e_rr);

		c::Test_assert(t, "ownTiming", own && ns > 0 && timedSubmit == frames[i]);
		c::Test_assert(t, "otherTimingAbsent", !other);
	}

	if(!timestamps)
		c::Test_print(t, "Device has no Timestamps capability, the timing checks were skipped");

	//A frame waited for already returns at once: no pull fires twice and the timings are still its own.
	//e_rr may be NULL.

	c::Test_assert(
		t, "waitAgain",
		c::GraphicsDeviceRef_waitFrame(deviceRef, frames[1], nullptr) && pulled[1] == 1 && pulled[0] == 1 &&
		(!timestamps || timedSubmitOf(dev, e_rr) == frames[1])
	);

	//GraphicsDeviceRef_setWaitSpin: a wait that polls the fence first (for a time far above the frame's, then for next to
	// none, which falls back to the blocking wait at once) returns with the frame's pull landed and its data there.
	//The frames are untimed, so the timings stay those of frame 1.

	for(c::U32 spinCase = 0; spinCase < 2; ++spinCase) {

		const c::U32 base = 0xB0000000u + spinCase * 0x10000u;
		c::U32 spinPulled = 0;

		if(!recordWrite(t, lists[0], pipelineWrite, outputs[0], base, 70 + spinCase, 1, false, e_rr))
			return;

		poison(outputs[0]);

		const c::Bool spun =
			c::Test_assert(t, "spinSet", c::GraphicsDeviceRef_setWaitSpin(deviceRef, spinCase ? 1 : 50 * c::MS, e_rr)) &&
			c::Test_assert(t, "spinPull", outputs[0].pullRegion(0, 0, countFramePull, &spinPulled, e_rr)) &&
			c::Test_assert(t, "spinSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr)) &&
			c::Test_assert(t, "spinWait", dev.waitFrame(dev.submitId(), e_rr));

		c::Test_assert(t, "spinReset", c::GraphicsDeviceRef_setWaitSpin(deviceRef, 0, e_rr));

		const c::Bool landed = spun && spinPulled == 1 && written(outputs[0], base, 64);
		c::Test_assert(t, spinCase ? "spinShortLanded" : "spinLongLanded", landed);

		//With at most 3 frames in flight one of these submits recycles the slot of frame 0, whose waitFrame read its
		// timestamps already: that read is the only one, so the timings stay frame 1's

		if(timestamps)
			c::Test_assert(
				t, "spinTimingsKept", timedSubmitOf(dev, e_rr) == frames[1] && !hasTiming(dev, 60, e_rr)
			);
	}

	//Frame 2 is never waited for until framesInFlight later submits recycled its slot, which completed its pull and read
	// its timestamps; waitFrame of it then returns at once with both there.
	//The recycles of the other slots read nothing, so the timings stay frame 1's until the recycle of frame 2's slot.

	if(!recordWrite(t, lists[2], pipelineWrite, outputs[2], bases[2], 62, 1, true, e_rr))
		return;

	poison(outputs[2]);

	if (
		!c::Test_assert(t, "queuePull", outputs[2].pullRegion(0, 0, countFramePull, &pulled[2], e_rr)) ||
		!c::Test_assert(t, "submit", dev.submit({ &lists[2] }, {}, 0, 0, e_rr))
	)
		return;

	frames[2] = dev.submitId();

	c::Bool readOnce = !hasTiming(dev, 60, e_rr) && (!timestamps || timedSubmitOf(dev, e_rr) == frames[1]);

	for(c::U32 i = 0; i < device->framesInFlight; ++i) {

		if(!c::Test_assert(t, "recycleSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)))
			return;

		readOnce &= !hasTiming(dev, 60, e_rr);

		if(timestamps && i + 1 < device->framesInFlight)
			readOnce &= timedSubmitOf(dev, e_rr) == frames[1] && pulled[2] == 0;
	}

	if(timestamps) {

		c::Bool recycled = false;
		c::U64 timedSubmit = 0;
		const c::U64 ns = timingOf(dev, 62, &recycled, &timedSubmit, e_rr);

		c::Test_assert(t, "timingsReadOnce", readOnce);
		c::Test_assert(t, "recycledTiming", recycled && ns > 0 && timedSubmit == frames[2]);
	}

	done = false;

	c::Test_assert(
		t, "frameDoneRecycled", c::GraphicsDeviceRef_frameDone(deviceRef, frames[2], &done, e_rr) && done
	);

	c::Test_assert(
		t, "waitRecycled",
		dev.waitFrame(frames[2], e_rr) && pulled[2] == 1 && written(outputs[2], bases[2], 64) &&
		device->completedSubmitId >= frames[2]
	);

	//The boundary of the recycle, with the frames after it still running. Frame B (untimed, with a pull) is followed by a
	// long frame (recordStall, with a pull of its own), empty frames, and last the newest frame, which takes B's slot: a
	// write with a pull, queued behind the long frame.
	//So B is the newest id whose slot a later submit took and the long frame, the next id, the oldest one in flight.
	//B is untimed: reading a frame's timestamps (the newest submit would read B's) returns on lavapipe only once the
	// queue is idle, which would end the long frame before anything is asked.

	const c::U32 boundaryBase = 0xA0060000u, newestBase = 0xA0040000u;
	c::U32 boundaryPulled = 0, stallPulled = 0, newestPulled = 0;

	DeviceBuffer recycleStallBig;
	CommandList recycleStall;

	if (
		!recordStall(t, dev, pipelineWrite, recycleStallBig, recycleStall, e_rr) ||
		!recordWrite(t, lists[2], pipelineWrite, outputs[2], boundaryBase, 66, 1, false, e_rr) ||
		!recordWrite(t, lists[1], pipelineWrite, outputs[1], newestBase, 63, 1, false, e_rr)
	)
		return;

	poison(outputs[2]);
	poison(outputs[1]);

	if (
		!c::Test_assert(t, "boundaryPull", outputs[2].pullRegion(0, 0, countFramePull, &boundaryPulled, e_rr)) ||
		!c::Test_assert(t, "boundarySubmit", dev.submit({ &lists[2] }, {}, 0, 0, e_rr))
	)
		return;

	const c::U64 boundaryFrame = dev.submitId(), nextFrame = boundaryFrame + 1;

	c::Ns stallStart = 0;

	for(c::U32 i = 0; i < device->framesInFlight; ++i) {

		const c::Bool stall = !i, newest = i + 1 == device->framesInFlight;
		CommandList *list = stall ? &recycleStall : newest ? &lists[1] : &emptyList;

		if(stall)
			stallStart = c::Time_now();

		if (
			(stall && !c::Test_assert(t, "stallPull", outputs[0].pullRegion(0, 0, countFramePull, &stallPulled, e_rr))) ||
			(newest && !c::Test_assert(t, "newestPull", outputs[1].pullRegion(0, 0, countFramePull, &newestPulled, e_rr))) ||
			!c::Test_assert(t, "boundaryNextSubmit", dev.submit({ list }, {}, 0, 0, e_rr))
		)
			return;
	}

	const c::U64 newestFrame = dev.submitId();

	//Asked while the long frame runs: B is done (its slot was recycled, the frame now in it is not), the newest frame and
	// the next one are not

	c::Bool boundaryDone = false, newestDone = true, nextDone = true;

	const c::Bool queried =
		c::GraphicsDeviceRef_frameDone(deviceRef, boundaryFrame, &boundaryDone, e_rr) &&
		c::GraphicsDeviceRef_frameDone(deviceRef, newestFrame, &newestDone, e_rr) &&
		c::GraphicsDeviceRef_frameDone(deviceRef, nextFrame, &nextDone, e_rr);

	const c::Ns queryEnd = c::Time_now();

	//waitFrame of B returns at once with its pull there, and completes nothing of the frames after it

	const c::Bool boundaryWaited = dev.waitFrame(boundaryFrame, e_rr);
	const c::Bool othersPending = !stallPulled && !newestPulled;

	c::Test_assert(t, "frameDoneBoundary", queried && boundaryDone);

	//A CPU adapter can finish the long frame before it is asked (a fast many-core one does), so "busy" is only a timing
	// assumption there. Frames of one queue complete in submit order: when the long frame was still busy at the last
	// query, the newest frame, submitted after it and asked before it, was busy at that earlier query too. That holds at
	// any speed. So on a CPU adapter the busy rows run only if the long frame was still busy (frameDoneNextBusy is then
	// true by construction), and a GPU adapter keeps both rows strict. A failed query always fails.

	const c::Bool cpuAdapter = dev.info().type == c::EGraphicsDeviceType_CPU;

	const c::Bool nextSkipped = cpuAdapter && queried && nextDone;

	if (nextSkipped)
		c::Test_print(
			t, "The CPU adapter finished the stall frame before frameDone was asked, so the busy rows are skipped "
			"(frames complete in order; the queue hold covers busy where the test links the D3D12 backend)"
		);

	else {
		c::Test_assert(t, "frameDoneNewestBusy", queried && !newestDone);
		c::Test_assert(t, "frameDoneNextBusy", queried && !nextDone);
	}

	c::Test_assert(
		t, "waitBoundary",
		boundaryWaited && boundaryPulled == 1 && written(outputs[2], boundaryBase, 64) &&
		device->completedSubmitId >= boundaryFrame
	);

	c::Test_assert(t, "waitBoundaryLeavesNewer", boundaryWaited && othersPending);

	//The next id waits for the long frame: its pull lands, frameDone turns true, and the newest frame's pull still waits

	c::Bool nextDoneAfter = false;

	c::Test_assert(
		t, "waitFrameNext",
		dev.waitFrame(nextFrame, e_rr) && c::GraphicsDeviceRef_frameDone(deviceRef, nextFrame, &nextDoneAfter, e_rr) &&
		nextDoneAfter && stallPulled == 1 && !newestPulled
	);

	//On the skip path the clock vouches for the done report of the long frame

	if(nextSkipped)
		stallDoneConsistent(t, dev, "frameDoneNextConsistent", nextFrame, queryEnd - stallStart, e_rr);

	c::Bool newestDoneAfter = false;

	c::Test_assert(
		t, "waitFrameNewest",
		dev.waitFrame(newestFrame, e_rr) &&
		c::GraphicsDeviceRef_frameDone(deviceRef, newestFrame, &newestDoneAfter, e_rr) && newestDoneAfter &&
		newestPulled == 1 && written(outputs[1], newestBase, 64)
	);

	//Waiting for an older frame that already finished, after the newest, leaves completedSubmitId where the newest
	// frame's wait put it: the id is only ever raised

	const c::U64 completedNewest = device->completedSubmitId;

	c::Test_assert(
		t, "waitOlderKeepsCompleted",
		dev.waitFrame(boundaryFrame, e_rr) && completedNewest >= newestFrame && device->completedSubmitId == completedNewest
	);

	//The readback ring's peak (what its shrink sizes the ring to) counts a frame whose pull only waitFrame completed.
	//After a drain (wait completes every pull) and with the peak cleared, the frame's submit counts the frame its slot held
	// before it allocates its own pull in the ring, so only waitFrame of the frame sees that allocation before freeing it.
	//The peak is put back to at least what it was.

	const c::U32 peakBase = 0xA0050000u, peakBefore = device->stagingReadbackPeakKiB;
	c::U32 peakPulled = 0;

	if (
		!c::Test_assert(t, "peakDrain", dev.wait(e_rr)) ||
		!recordWrite(t, lists[0], pipelineWrite, outputs[0], peakBase, 65, 1, false, e_rr)
	)
		return;

	device->stagingReadbackPeakKiB = 0;
	poison(outputs[0]);

	const c::Bool peakSubmitted =
		c::Test_assert(t, "peakPull", outputs[0].pullRegion(0, 0, countFramePull, &peakPulled, e_rr)) &&
		c::Test_assert(t, "peakSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr));

	const c::U32 peakAfterSubmit = device->stagingReadbackPeakKiB;

	const c::Bool peakWaited =
		peakSubmitted && dev.waitFrame(dev.submitId(), e_rr) && peakPulled == 1 && written(outputs[0], peakBase, 64);

	const c::U32 peakAfterWait = device->stagingReadbackPeakKiB;

	c::Test_assert(t, "readbackPeakNotBySubmit", peakSubmitted && !peakAfterSubmit);
	c::Test_assert(t, "readbackPeakByWaitFrame", peakWaited && peakAfterWait > 0);

	device->stagingReadbackPeakKiB = peakBefore > peakAfterWait ? peakBefore : peakAfterWait;

	//A frame queued behind a long one (recordStall): right after its submit frameDone is false, waitFrame returns only
	// once the frame finished (its pull holds what it wrote, a wait that did not wait would find the poison), and
	// frameDone is true after.

	{
		DeviceBuffer stallBig;
		CommandList stallList;

		if(!recordStall(t, dev, pipelineWrite, stallBig, stallList, e_rr))
			return;

		const c::U32 behindBase = 0xC0000000u;
		c::U32 behindPulled = 0;

		if(!recordWrite(t, lists[0], pipelineWrite, outputs[0], behindBase, 80, 1, false, e_rr))
			return;

		poison(outputs[0]);

		c::Bool busy = true, stallDone = true;
		done = true;

		const c::Ns behindStart = c::Time_now();
		const c::Bool stallSubmitted = c::Test_assert(t, "stallSubmit", dev.submit({ &stallList }, {}, 0, 0, e_rr));
		const c::U64 stallId = dev.submitId();

		const c::Bool behindQueued =
			stallSubmitted &&
			c::Test_assert(t, "behindPull", outputs[0].pullRegion(0, 0, countFramePull, &behindPulled, e_rr)) &&
			c::Test_assert(t, "behindSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr));

		const c::Bool behindAsked =
			behindQueued &&
			c::Test_assert(
				t, "frameDoneBehind",
				c::GraphicsDeviceRef_frameDone(deviceRef, dev.submitId(), &busy, e_rr) &&
				c::GraphicsDeviceRef_frameDone(deviceRef, stallId, &stallDone, e_rr)
			);

		const c::Ns behindEnd = c::Time_now();

		const c::Bool waited =
			behindAsked &&
			c::Test_assert(t, "behindWait", dev.waitFrame(dev.submitId(), e_rr)) &&
			c::Test_assert(t, "frameDoneAfterBehind", c::GraphicsDeviceRef_frameDone(deviceRef, dev.submitId(), &done, e_rr));

		//The behind frame was asked first, the long frame after it. On a CPU adapter that finished the long frame by then
		// the behind frame may be done too, so the row runs only while the long frame was still running (a frame
		// submitted after it cannot be done earlier). A GPU adapter keeps it strict.

		const c::Bool behindSkipped = dev.info().type == c::EGraphicsDeviceType_CPU && waited && stallDone;

		if (behindSkipped)
			c::Test_print(
				t, "The CPU adapter finished the stall frame before frameDone was asked, so the busy row is skipped "
				"(frames complete in order; the queue hold covers busy where the test links the D3D12 backend)"
			);

		else c::Test_assert(t, "frameDoneFalseBehindStall", waited && !busy);

		c::Test_assert(t, "frameDoneTrueAfterWait", waited && done);
		c::Test_assert(t, "waitFrameBehindStall", waited && behindPulled == 1 && written(outputs[0], behindBase, 64));

		//On the skip path the clock vouches for the done report of the long frame

		if(behindSkipped)
			stallDoneConsistent(t, dev, "frameDoneBehindConsistent", stallId, behindEnd - behindStart, e_rr);

		//On D3D12, where the fences are in reach: the commit fence reached the frame's value

		c::U64 fenceId = 0, frameFence = 0, flushFence = 0, completed = 0;

		if(waited && TestGraphics_dxFences(deviceRef, device->fifId, &fenceId, &frameFence, &flushFence, &completed))
			c::Test_assert(t, "behindFenceReached", completed >= frameFence);

		c::Test_assert(t, "behindDrain", dev.wait(e_rr));
	}

	//A frame whose upload crosses the flush threshold is split mid submit: the flush submits the upload and waits for
	// it, then the rest of the frame (a dispatch over the whole buffer, and its pull) is recorded and submitted.
	//Only a dedicated adapter uploads through staging, which is what flushes: another maps the buffer and copies on the
	// CPU.
	//waitFrame of it waits for that rest too, so its pull holds what the dispatch wrote over the upload.
	//On D3D12, where the test links the backend, the frame's fence value is above the one the flush signalled (and
	// waited for), so a wait for the frame waits for the work after the flush.

	const c::U32 groups = 16384, words = groups * 64, flushBase = 0xA0030000u;
	DeviceBuffer big;
	CommandList bigList;
	c::U32 bigPulled = 0;

	if (
		!c::Test_assert(t, "createFlushed", dev.createBuffer(
			c::EDeviceBufferUsage_None,
			(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderWriteBindless | c::EGraphicsResourceFlag_CPUBacked),
			"Wait frame flushed output", (c::U64) words * sizeof(c::U32), big, nullptr, e_rr
		)) ||
		!c::Test_assert(t, "createFlushedList", dev.createCommandList(4 * c::KIBI, 64, 16, bigList, true, e_rr)) ||
		!recordWrite(t, bigList, pipelineWrite, big, flushBase, 64, groups, false, e_rr)
	)
		return;

	c::DeviceBuffer *bigData = big.data();

	for(c::U64 j = 0; j < c::Buffer_length(bigData->cpuData); ++j)
		bigData->cpuData.ptrNonConst[j] = 0x5A;

	const c::U64 threshold = device->flushThreshold;

	c::Bool ok =
		c::Test_assert(t, "markFlushedDirty", big.markDirty(0, 0, e_rr)) &&
		c::Test_assert(t, "queueFlushedPull", big.pullRegion(0, 0, countFramePull, &bigPulled, e_rr));

	c::U64 fenceBefore = 0, frameFence = 0, flushFence = 0, completed = 0;
	const c::Bool dx = TestGraphics_dxFences(deviceRef, 0, &fenceBefore, &frameFence, &flushFence, &completed);

	device->flushThreshold = 1;
	ok = ok && c::Test_assert(t, "flushedSubmit", dev.submit({ &bigList }, {}, 0, 0, e_rr));
	device->flushThreshold = threshold;

	c::U64 fenceAfter = 0;
	const c::U64 bigFrame = dev.submitId();
	const c::Bool staged = dev.info().type == c::EGraphicsDeviceType_Dedicated;

	if (
		dx && ok && staged &&
		TestGraphics_dxFences(deviceRef, device->fifId, &fenceAfter, &frameFence, &flushFence, &completed)
	)
		c::Test_assert(t, "flushedFenceAhead", flushFence > fenceBefore && frameFence > flushFence);

	poison(big);

	c::Test_assert(
		t, "flushedPulledData",
		ok && dev.waitFrame(bigFrame, e_rr) && bigPulled == 1 && written(big, flushBase, words)
	);

	if(!staged)
		c::Test_print(t, "The adapter maps its buffers, so the upload was a CPU copy and nothing flushed");

	else if(!dx)
		c::Test_print(t, "The flushed frame's fence value is checked where the test links the D3D12 backend");

	c::Test_assert(t, "idle", dev.wait(e_rr));

	//On D3D12, where the test links the backend: a frame that is busy for certain. The queue waits for a fence of the
	// test's before it runs the frame, so frameDone is false and waitFrame (on a second thread) must not return until
	// the fence is signalled, whatever the speed of the GPU or of the host; once it is, the frame ran and its pull landed.
	//frameDone is asked before the waiter starts: the waiter holds the device's lock for as long as it waits.

	void *hold = nullptr;

	if(!TestGraphics_dxHoldQueue(deviceRef, &hold)) {
		c::Test_print(t, "The queue hold (frame busy for certain) is checked where the test links the D3D12 backend");
		return;
	}

	c::U32 heldPulled = 0;
	const c::U32 heldBase = 0xC1000000u;

	c::Bool heldOk = recordWrite(t, lists[0], pipelineWrite, outputs[0], heldBase, 81, 1, true, e_rr);

	poison(outputs[0]);

	c::Bool heldDone = true;

	heldOk = heldOk &&
		c::Test_assert(t, "heldPull", outputs[0].pullRegion(0, 0, countFramePull, &heldPulled, e_rr)) &&
		c::Test_assert(t, "heldSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr)) &&
		c::Test_assert(t, "heldFrameDone", c::GraphicsDeviceRef_frameDone(deviceRef, dev.submitId(), &heldDone, e_rr));

	c::Test_assert(t, "heldNotDone", heldOk && !heldDone);

	HeldWait held = { .deviceRef = deviceRef, .submitId = dev.submitId(), .returned = { 0 }, .waited = { 0 } };
	c::Thread *waiter = nullptr;

	if(!heldOk || !c::Test_assert(t, "heldWaiter", c::Thread_create(dev.alloc(), heldWaitRun, &held, &waiter, e_rr))) {
		TestGraphics_dxReleaseQueue(hold);
		c::Test_assert(t, "heldIdle", dev.wait(e_rr));
		return;
	}

	c::Thread_sleep(150 * c::MS);
	c::Test_assert(t, "heldWaitBlocks", !c::AtomicI64_load(&held.returned));

	TestGraphics_dxReleaseQueue(hold);
	c::Test_assert(t, "heldWaiterJoin", c::Thread_waitAndCleanup(dev.alloc(), &waiter, e_rr));

	c::Test_assert(t, "heldWaitReturns", c::AtomicI64_load(&held.returned) && c::AtomicI64_load(&held.waited));
	c::Test_assert(t, "heldPullLanded", heldPulled == 1 && written(outputs[0], heldBase, 64));
	c::Test_assert(t, "heldTiming", !timestamps || timedSubmitOf(dev, e_rr) == held.submitId);
	c::Test_assert(t, "heldIdle", dev.wait(e_rr));
}
