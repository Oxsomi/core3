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

//GraphicsDeviceRef_waitFrame, _frameDone and _setWaitSpin end to end, and the submit getTimings names.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/atomic.h"
	#include "types/base/thread.h"
	#include "types/base/time.h"
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc::c;

//The three D3D12 helpers below: the backend's commit fence values and a held graphics queue; they return false
// where the D3D12 backend is out of reach and those rows skip

//TestGraphics_dxFences reads the commit fence values: the last one handed out, the frame's, the most recent mid
// submit flush's and the one the device completed; false where the backend is out of reach

extern "C" Bool TestGraphics_dxFences(
	GraphicsDeviceRef *deviceRef, U8 slot, U64 *fenceId, U64 *frameFence,
	U64 *flushFence, U64 *completed
);

//Holds the D3D12 graphics queue behind a fence of the test's own (a queue side Wait) and releases it, where the helper
// reaches the backend; false elsewhere

extern "C" Bool TestGraphics_dxHoldQueue(GraphicsDeviceRef *deviceRef, void **hold);
extern "C" void TestGraphics_dxReleaseQueue(void *hold);

namespace {

	using namespace oxc;
	using namespace oxc::gfx;

	void countFramePull(void *resource, void *context) {
		(void) resource;

		++*(U32*) context;
	}

	//The span of the timing with this id in the device's current timings (0 when it is absent) and the submit they are of

	U64 timingOf(Device &dev, U32 id, Bool *found, U64 *submitId, Error *e_rr) {

		ListGraphicsTiming timings = {};
		U64 ns = 0, of = 0;
		*found = false;

		if(dev.timings(timings, of, e_rr))
			for(U64 i = 0; i < timings.length; ++i)
				if(timings.ptr[i].id == id) {
					*found = true;
					ns = timings.ptr[i].gpuNs;
				}

		if(submitId)
			*submitId = of;

		ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());
		return ns;
	}

	Bool hasTiming(Device &dev, U32 id, Error *e_rr) {
		Bool found = false;
		(void) timingOf(dev, id, &found, nullptr, e_rr);
		return found;
	}

	//The submit the device's current timings are of

	U64 timedSubmitOf(Device &dev, Error *e_rr) {
		Bool found = false;
		U64 of = 0;
		(void) timingOf(dev, 0, &found, &of, e_rr);
		return of;
	}

	//Cross-check of frameDone where a CPU adapter may have finished the long frame before the query: a frame it calls
	// done must fit its GPU time (its timed scopes) in the host time from before its submit to after the query.

	void stallDoneConsistent(
		Test *t, Device &dev, const C8 *row, U64 stallSubmit, Ns hostNs, Error *e_rr
	) {

		const Bool timestamps = dev.info().capabilities.flags.features2 & EGraphicsFeatures2_Timestamps;

		ListGraphicsTiming timings = {};
		U64 gpuNs = 0, of = 0;

		const Bool read = timestamps && dev.waitFrame(stallSubmit, e_rr) && dev.timings(timings, of, e_rr);

		for(U64 i = 0; read && i < timings.length; ++i)
			gpuNs += timings.ptr[i].gpuNs;

		const Bool known = read && of == stallSubmit && timings.length;

		ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());

		if(known)
			Test_assert(t, row, gpuNs <= 2 * (U64) hostNs + 1000000);

		else
			Test_print(t, "The stall frame's GPU time is unavailable (no timestamps), its done report was not checked");
	}

	void poison(gfx::DeviceBuffer &buffer) {

		auto *data = buffer.data();

		for(U64 j = 0; j < Buffer_length(data->cpuData); ++j)
			data->cpuData.ptrNonConst[j] = 0xCC;
	}

	//Whether the buffer's first words hold what test_write writes: base plus the thread id

	Bool written(gfx::DeviceBuffer &buffer, U32 base, U32 words) {

		const U32 *data = (const U32*) buffer.data()->cpuData.ptr;
		Bool equal = true;

		for(U32 j = 0; j < words; ++j)
			equal &= data[j] == base + j;

		return equal;
	}

	//A list whose scope id runs test_write over groups of 64 threads into output; the list's scopes are timed when timed

	Bool recordWrite(
		Test *t, gfx::CommandList &list, gfx::Pipeline &pipeline, gfx::DeviceBuffer &output,
		U32 base, U32 id, U32 groups, Bool timed, Error *e_rr
	) {

		const Transition write = { .resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true };
		U32 pushData[4] = { output.writeHandle(), base, 0, 0 };

		Bool ok = Test_assert(t, "begin", list.begin(true, e_rr));
		ok &= Test_assert(t, "scopeTiming", list.setScopeTiming(timed, e_rr));

		{
			gfx::CommandScope scope = list.scope({ .transitions = { write }, .id = id }, e_rr);
			ok &= Test_assert(t, "scope", (Bool) scope);
			ok &= Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
			ok &= Test_assert(t, "push", scope.setPushConstants(pushData, e_rr));
			ok &= Test_assert(t, "dispatch", scope.dispatch1D(groups, e_rr));
			ok &= Test_assert(t, "scopeEnd", scope.end(e_rr));
		}

		return ok && Test_assert(t, "end", list.end(e_rr));
	}

	//A long frame to wait behind: scopes over a big buffer, a write after write barrier each. The list is new, so its
	// scopes are untimed.

	Bool recordStall(
		Test *t, Device &dev, gfx::Pipeline &pipeline, gfx::DeviceBuffer &big, gfx::CommandList &list,
		Error *e_rr
	) {

		const Bool cpu = dev.info().type == EGraphicsDeviceType_CPU;
		const U32 stallScopes = cpu ? 32 : 6000, stallGroups = cpu ? 16384 : 60000;

		if (
			!Test_assert(t, "createStallBig", dev.createBuffer(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderWriteBindless, "Wait frame stall output",
				(U64) stallGroups * 64 * sizeof(U32), big, nullptr, e_rr
			)) ||
			!Test_assert(t, "createStallList", dev.createCommandList(4 * KIBI, 64, 16, list, true, e_rr))
		)
			return false;

		const Transition bigWrite = { .resource = big.handle(), .stage = EPipelineStage_Compute, .isWrite = true };
		U32 bigPush[4] = { big.writeHandle(), 0xD0000000u, 0, 0 };
		Bool recorded = Test_assert(t, "stallBegin", list.begin(true, e_rr));

		//On a CPU adapter the scopes are timed (without a row of their own): the busy rows' skip checks them

		if(cpu && (dev.info().capabilities.flags.features2 & EGraphicsFeatures2_Timestamps))
			recorded = recorded && list.setScopeTiming(true, e_rr);

		//One assert for all scopes, so the count doesn't depend on the device

		Bool scopes = recorded;

		for(U32 j = 0; scopes && j < stallScopes; ++j) {
			gfx::CommandScope scope = list.scope({ .transitions = { bigWrite }, .id = j + 1 }, e_rr);
			scopes = (Bool) scope && scope.setComputePipeline(pipeline, e_rr) && scope.setPushConstants(bigPush, e_rr);
			scopes = scopes && scope.dispatch1D(stallGroups, e_rr) && scope.end(e_rr);
		}

		return recorded && Test_assert(t, "stallScopes", scopes) && Test_assert(t, "stallEnd", list.end(e_rr));
	}

	//The waiter of the held frame (D3D12 only): waitFrame on a second thread, which notes when it returned

	struct HeldWait {
		GraphicsDeviceRef *deviceRef;
		U64 submitId;
		AtomicI64 returned, waited;
	};

	void heldWaitRun(void *ptr) {
		HeldWait *held = (HeldWait*) ptr;
		AtomicI64_store(&held->waited, GraphicsDeviceRef_waitFrame(held->deviceRef, held->submitId, nullptr));
		AtomicI64_store(&held->returned, 1);
	}

	//The rows that need no shader: refused ids, devices and outputs, with the outputs left as they were

	void refusals(Test *t, GraphicsDeviceRef *deviceRef) {

		GraphicsDevice *device = deviceOf(deviceRef);
		const U64 last = device->submitId, completed = device->completedSubmitId;
		Error err = Error_none();

		//waitFrame: no device, an id of 0, one past the last submit and far past it (paramValue0 the id, paramValue1 the
		// last)

		Test_assert(
			t, "waitFrameNullDevice",
			!GraphicsDeviceRef_waitFrame(nullptr, 1, &err) &&
			err.genericError == EGenericError_NullPointer && !err.paramId
		);

		Test_assert(t, "waitFrameNullDeviceNoError", !GraphicsDeviceRef_waitFrame(nullptr, 1, nullptr));

		err = Error_none();

		Test_assert(
			t, "waitFrameRefusesZero",
			!GraphicsDeviceRef_waitFrame(deviceRef, 0, &err) && err.genericError == EGenericError_OutOfBounds &&
			err.paramId == 1 && !err.paramValue0 && err.paramValue1 == last
		);

		err = Error_none();

		Test_assert(
			t, "waitFrameRefusesUnsubmitted",
			!GraphicsDeviceRef_waitFrame(deviceRef, last + 1, &err) && err.genericError == EGenericError_OutOfBounds &&
			err.paramId == 1 && err.paramValue0 == last + 1 && err.paramValue1 == last
		);

		err = Error_none();

		Test_assert(
			t, "waitFrameRefusesFar",
			!GraphicsDeviceRef_waitFrame(deviceRef, U64_MAX, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramValue0 == U64_MAX && err.paramValue1 == last
		);

		Test_assert(
			t, "waitFrameRefusedUntouched", device->submitId == last && device->completedSubmitId == completed
		);

		//frameDone: the same ids, a missing device or done; done keeps what it held (true in some rows, false in others)

		Bool done = true;
		err = Error_none();

		Test_assert(
			t, "frameDoneNullDevice",
			!GraphicsDeviceRef_frameDone(nullptr, 1, &done, &err) && err.genericError == EGenericError_NullPointer &&
			!err.paramId && done
		);

		err = Error_none();

		Test_assert(
			t, "frameDoneNullDone",
			!GraphicsDeviceRef_frameDone(deviceRef, last ? last : 1, nullptr, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 2
		);

		err = Error_none();

		Test_assert(
			t, "frameDoneRefusesZero",
			!GraphicsDeviceRef_frameDone(deviceRef, 0, &done, &err) && err.genericError == EGenericError_OutOfBounds &&
			err.paramId == 1 && !err.paramValue0 && err.paramValue1 == last && done
		);

		done = false;
		err = Error_none();

		Test_assert(
			t, "frameDoneRefusesUnsubmitted",
			!GraphicsDeviceRef_frameDone(deviceRef, last + 1, &done, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && err.paramValue0 == last + 1 &&
			err.paramValue1 == last && !done
		);

		err = Error_none();

		Test_assert(
			t, "frameDoneRefusesFar",
			!GraphicsDeviceRef_frameDone(deviceRef, U64_MAX, &done, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramValue0 == U64_MAX && !done
		);

		Test_assert(t, "frameDoneRefusedNoError", !GraphicsDeviceRef_frameDone(deviceRef, 0, &done, nullptr) && !done);

		//setWaitSpin: off by default; 1 s is the limit (taken), 1 s and 1 ns or far more is refused, which keeps what was
		// set

		AtomicI64 *spin = &device->waitSpin;

		Test_assert(t, "spinDefaultOff", !AtomicI64_load(spin));

		err = Error_none();

		Test_assert(
			t, "spinNullDevice",
			!GraphicsDeviceRef_setWaitSpin(nullptr, MS, &err) && err.genericError == EGenericError_NullPointer &&
			!err.paramId && !AtomicI64_load(spin)
		);

		err = Error_none();

		Test_assert(
			t, "spinAtLimit",
			GraphicsDeviceRef_setWaitSpin(deviceRef, SECOND, &err) && err.genericError == EGenericError_None &&
			AtomicI64_load(spin) == (I64) SECOND
		);

		err = Error_none();

		Test_assert(
			t, "spinPastLimit",
			!GraphicsDeviceRef_setWaitSpin(deviceRef, SECOND + 1, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramId == 1 &&
			err.paramValue0 == SECOND + 1 && err.paramValue1 == SECOND && AtomicI64_load(spin) == (I64) SECOND
		);

		err = Error_none();

		Test_assert(
			t, "spinFarRefused",
			!GraphicsDeviceRef_setWaitSpin(deviceRef, U64_MAX, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramValue0 == U64_MAX &&
			AtomicI64_load(spin) == (I64) SECOND
		);

		Test_assert(
			t, "spinOffNoError", GraphicsDeviceRef_setWaitSpin(deviceRef, 0, nullptr) && !AtomicI64_load(spin)
		);

		//getTimings: no device or no list is refused and leaves submitId alone; a NULL submitId and e_rr are fine

		ListGraphicsTiming timings = {};
		U64 of = 0x5A5A;
		err = Error_none();

		Test_assert(
			t, "timingsNullDevice",
			!GraphicsDeviceRef_getTimings(nullptr, &timings, &of, &err) &&
			err.genericError == EGenericError_NullPointer && !err.paramId && of == 0x5A5A
		);

		err = Error_none();

		Test_assert(
			t, "timingsNullList",
			!GraphicsDeviceRef_getTimings(deviceRef, nullptr, &of, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 1 && of == 0x5A5A
		);

		Test_assert(t, "timingsNoSubmitIdNoError", GraphicsDeviceRef_getTimings(deviceRef, &timings, nullptr, nullptr));
		ListGraphicsTiming_freeUnderlying(&timings, GraphicsDeviceRef_getAlloc(deviceRef));
	}
}

// -- 70. Waiting for one frame ---------------------------------------------------

extern "C" void Test_graphicsWaitFrame(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	Error *e_rr = &t->err;

	Test_setModule(t, "GraphicsDevice/waitFrame");

	Device dev = Device::share(deviceRef);
	GraphicsDevice *device = deviceOf(deviceRef);

	refusals(t, deviceRef);

	if(!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping");
		return;
	}

	OwnedSHFile writeFile(dev.alloc());

	if(!loadFile(t, "//OxC3_gtest/test_shaders/test_write.oiSH", writeFile.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	gfx::Pipeline pipelineWrite;
	gfx::PipelineLayout writeLayout;

	if(!computePipelinePush(t, dev, writeFile.list, pipelineWrite, writeLayout))
		return;

	//Each frame has its own list and output, so no frame's commands touch what another's pull reads

	gfx::DeviceBuffer outputs[3];
	gfx::CommandList lists[3];
	gfx::DeviceBuffer pullSource;

	for(U32 i = 0; i < 3; ++i)
		if (
			!Test_assert(t, "createOutput", dev.createBuffer(
				EDeviceBufferUsage_None,
				(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
				"Wait frame output", 64 * sizeof(U32), outputs[i], nullptr, e_rr
			)) ||
			!Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, lists[i], true, e_rr))
		)
			return;

	if(!Test_assert(t, "createPullSource", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, "Wait frame pull source",
		64 * sizeof(U32), pullSource, nullptr, e_rr
	)))
		return;

	//Every slot recycled once by a data-only submit, so the timed frames of earlier modules are read
	// before these start; each submit carries a pull of pullSource, the pending data a submit needs

	U32 pullSourcePulled = 0;

	for(U32 i = 0; i < device->framesInFlight; ++i)
		if (
			!Test_assert(t, "drainPull", pullSource.pullRegion(0, 0, countFramePull, &pullSourcePulled, e_rr)) ||
			!Test_assert(t, "drainSubmit", dev.submit({}, {}, 0, 0, e_rr))
		)
			return;

	//1, the oldest id there is, is taken: that frame is done and its wait succeeds

	Bool oldestDone = false;

	Test_assert(
		t, "waitFrameOldest",
		GraphicsDeviceRef_waitFrame(deviceRef, 1, e_rr) &&
		GraphicsDeviceRef_frameDone(deviceRef, 1, &oldestDone, e_rr) && oldestDone
	);

	//Frame i writes 0xA0000000 + i * 0x10000 plus the thread id to its output in a scope timed as 60 + i, and pulls
	// the output back; cpuData is poisoned first, so a pull that has not landed shows.

	U32 pulled[3] = { 0, 0, 0 };
	U64 frames[3] = { 0, 0, 0 };
	const U32 bases[3] = { 0xA0000000u, 0xA0010000u, 0xA0020000u };

	for(U32 i = 0; i < 2; ++i) {

		if(!recordWrite(t, lists[i], pipelineWrite, outputs[i], bases[i], 60 + i, 1, true, e_rr))
			return;

		poison(outputs[i]);

		if (
			!Test_assert(t, "queuePull", outputs[i].pullRegion(0, 0, countFramePull, &pulled[i], e_rr)) ||
			!Test_assert(t, "submit", dev.submit({ &lists[i] }, {}, 0, 0, e_rr))
		)
			return;

		frames[i] = dev.submitId();
	}

	const Bool timestamps = dev.info().capabilities.flags.features2 & EGraphicsFeatures2_Timestamps;

	//The query completes nothing: whatever it answers, the frame's pull lands only with its wait.
	//The newest submit is the exact fit of the id's bound.

	Bool done = false;

	Test_assert(
		t, "frameDoneNewest",
		frames[1] == dev.submitId() && GraphicsDeviceRef_frameDone(deviceRef, frames[1], &done, e_rr)
	);

	Test_assert(t, "frameDoneCompletesNothing", !pulled[0] && !pulled[1]);

	for(U32 i = 0; i < 2; ++i) {

		//The frame alone: its pull landed with what its dispatch wrote, a later frame's pull has not

		if(!Test_assert(t, "waitFrame", dev.waitFrame(frames[i], e_rr)))
			return;

		done = false;

		Test_assert(t, "ownPullLanded", pulled[i] == 1);
		Test_assert(t, "laterPullPending", i == 1 || !pulled[1]);
		Test_assert(t, "frameDoneAfterWait", GraphicsDeviceRef_frameDone(deviceRef, frames[i], &done, e_rr) && done);
		Test_assert(t, "completedSubmit", device->completedSubmitId >= frames[i]);

		done = false;
		Test_assert(t, "frameDoneNoError", GraphicsDeviceRef_frameDone(deviceRef, frames[i], &done, nullptr) && done);
		Test_assert(t, "pulledData", written(outputs[i], bases[i], 64));

		//Its timed scope is the frame getTimings describes now, of its submit; the other frame's is not

		if(!timestamps)
			continue;

		Bool own = false, other = false;
		U64 timedSubmit = 0;
		const U64 ns = timingOf(dev, 60 + i, &own, &timedSubmit, e_rr);
		(void) timingOf(dev, 61 - i, &other, nullptr, e_rr);

		Test_assert(t, "ownTiming", own && ns > 0 && timedSubmit == frames[i]);
		Test_assert(t, "otherTimingAbsent", !other);
	}

	if(!timestamps)
		Test_print(t, "Device has no Timestamps capability, the timing checks were skipped");

	//A frame waited for already returns at once: no pull fires twice and the timings are still its own.
	//e_rr may be NULL.

	Test_assert(
		t, "waitAgain",
		GraphicsDeviceRef_waitFrame(deviceRef, frames[1], nullptr) && pulled[1] == 1 && pulled[0] == 1 &&
		(!timestamps || timedSubmitOf(dev, e_rr) == frames[1])
	);

	//GraphicsDeviceRef_setWaitSpin: a long spin and a near zero one (which falls back to the blocking wait at once) both
	// return with the frame's pull landed; the frames are untimed, so the timings stay frame 1's

	for(U32 spinCase = 0; spinCase < 2; ++spinCase) {

		const U32 base = 0xB0000000u + spinCase * 0x10000u;
		U32 spinPulled = 0;

		if(!recordWrite(t, lists[0], pipelineWrite, outputs[0], base, 70 + spinCase, 1, false, e_rr))
			return;

		poison(outputs[0]);

		const Bool spun =
			Test_assert(t, "spinSet", GraphicsDeviceRef_setWaitSpin(deviceRef, spinCase ? 1 : 50 * MS, e_rr)) &&
			Test_assert(t, "spinPull", outputs[0].pullRegion(0, 0, countFramePull, &spinPulled, e_rr)) &&
			Test_assert(t, "spinSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr)) &&
			Test_assert(t, "spinWait", dev.waitFrame(dev.submitId(), e_rr));

		Test_assert(t, "spinReset", GraphicsDeviceRef_setWaitSpin(deviceRef, 0, e_rr));

		const Bool landed = spun && spinPulled == 1 && written(outputs[0], base, 64);
		Test_assert(t, spinCase ? "spinShortLanded" : "spinLongLanded", landed);

		//With at most 3 frames in flight one of these submits recycles the slot of frame 0, whose waitFrame read its
		// timestamps already: that read is the only one, so the timings stay frame 1's

		if(timestamps)
			Test_assert(
				t, "spinTimingsKept", timedSubmitOf(dev, e_rr) == frames[1] && !hasTiming(dev, 60, e_rr)
			);
	}

	//Frame 2's slot is only recycled by later submits: the recycle completes its pull and timestamps, so its waitFrame
	// returns at once; the other slots' recycles read nothing, so the timings stay frame 1's

	if(!recordWrite(t, lists[2], pipelineWrite, outputs[2], bases[2], 62, 1, true, e_rr))
		return;

	poison(outputs[2]);

	if (
		!Test_assert(t, "queuePull", outputs[2].pullRegion(0, 0, countFramePull, &pulled[2], e_rr)) ||
		!Test_assert(t, "submit", dev.submit({ &lists[2] }, {}, 0, 0, e_rr))
	)
		return;

	frames[2] = dev.submitId();

	Bool readOnce = !hasTiming(dev, 60, e_rr) && (!timestamps || timedSubmitOf(dev, e_rr) == frames[1]);

	for(U32 i = 0; i < device->framesInFlight; ++i) {

		if (
			!Test_assert(t, "recyclePull", pullSource.pullRegion(0, 0, countFramePull, &pullSourcePulled, e_rr)) ||
			!Test_assert(t, "recycleSubmit", dev.submit({}, {}, 0, 0, e_rr))
		)
			return;

		readOnce &= !hasTiming(dev, 60, e_rr);

		if(timestamps && i + 1 < device->framesInFlight)
			readOnce &= timedSubmitOf(dev, e_rr) == frames[1] && pulled[2] == 0;
	}

	if(timestamps) {

		Bool recycled = false;
		U64 timedSubmit = 0;
		const U64 ns = timingOf(dev, 62, &recycled, &timedSubmit, e_rr);

		Test_assert(t, "timingsReadOnce", readOnce);
		Test_assert(t, "recycledTiming", recycled && ns > 0 && timedSubmit == frames[2]);
	}

	done = false;

	Test_assert(
		t, "frameDoneRecycled", GraphicsDeviceRef_frameDone(deviceRef, frames[2], &done, e_rr) && done
	);

	Test_assert(
		t, "waitRecycled",
		dev.waitFrame(frames[2], e_rr) && pulled[2] == 1 && written(outputs[2], bases[2], 64) &&
		device->completedSubmitId >= frames[2]
	);

	//Slot-recycle boundary: B is the newest id whose slot a later submit took, the long frame the oldest in flight, and
	// the newest frame (behind the long one) takes B's slot. B is untimed: a timestamp read would idle the queue first.

	const U32 boundaryBase = 0xA0060000u, newestBase = 0xA0040000u;
	U32 boundaryPulled = 0, stallPulled = 0, newestPulled = 0;

	gfx::DeviceBuffer recycleStallBig;
	gfx::CommandList recycleStall;

	if (
		!recordStall(t, dev, pipelineWrite, recycleStallBig, recycleStall, e_rr) ||
		!recordWrite(t, lists[2], pipelineWrite, outputs[2], boundaryBase, 66, 1, false, e_rr) ||
		!recordWrite(t, lists[1], pipelineWrite, outputs[1], newestBase, 63, 1, false, e_rr)
	)
		return;

	poison(outputs[2]);
	poison(outputs[1]);

	if (
		!Test_assert(t, "boundaryPull", outputs[2].pullRegion(0, 0, countFramePull, &boundaryPulled, e_rr)) ||
		!Test_assert(t, "boundarySubmit", dev.submit({ &lists[2] }, {}, 0, 0, e_rr))
	)
		return;

	const U64 boundaryFrame = dev.submitId(), nextFrame = boundaryFrame + 1;

	Ns stallStart = 0;

	for(U32 i = 0; i < device->framesInFlight; ++i) {

		const Bool stall = !i, newest = i + 1 == device->framesInFlight;
		gfx::CommandList *list = stall ? &recycleStall : newest ? &lists[1] : nullptr;
		Bool pullOk = true;

		if(stall)
			stallStart = Time_now();

		if(stall)
			pullOk = Test_assert(t, "stallPull", outputs[0].pullRegion(0, 0, countFramePull, &stallPulled, e_rr));

		else if(newest)
			pullOk = Test_assert(t, "newestPull", outputs[1].pullRegion(0, 0, countFramePull, &newestPulled, e_rr));

		else
			pullOk = Test_assert(t, "middlePull", pullSource.pullRegion(0, 0, countFramePull, &pullSourcePulled, e_rr));

		if(!Test_assert(t, "boundaryNextSubmit", pullOk && (
			list ? dev.submit({ list }, {}, 0, 0, e_rr) : dev.submit({}, {}, 0, 0, e_rr)
		)))
			return;
	}

	const U64 newestFrame = dev.submitId();

	//Asked while the long frame runs: B is done (its slot was recycled, the frame now in it is not), the newest frame and
	// the next one are not

	Bool boundaryDone = false, newestDone = true, nextDone = true;

	const Bool queried =
		GraphicsDeviceRef_frameDone(deviceRef, boundaryFrame, &boundaryDone, e_rr) &&
		GraphicsDeviceRef_frameDone(deviceRef, newestFrame, &newestDone, e_rr) &&
		GraphicsDeviceRef_frameDone(deviceRef, nextFrame, &nextDone, e_rr);

	const Ns queryEnd = Time_now();

	//waitFrame of B returns at once with its pull there, and completes nothing of the frames after it

	const Bool boundaryWaited = dev.waitFrame(boundaryFrame, e_rr);
	const Bool othersPending = !stallPulled && !newestPulled;

	Test_assert(t, "frameDoneBoundary", queried && boundaryDone);

	//A CPU adapter can finish the long frame before the busy query, so those rows run only while it was still busy;
	//a GPU adapter keeps both strict. One queue completes frames in submit order, so this holds at any speed.

	const Bool cpuAdapter = dev.info().type == EGraphicsDeviceType_CPU;

	const Bool nextSkipped = cpuAdapter && queried && nextDone;

	if(nextSkipped)
		Test_print(
			t, "The CPU adapter finished the stall frame before frameDone was asked, so the busy rows are skipped "
			"(frames complete in order; the queue hold covers busy where the test links the D3D12 backend)"
		);

	else {
		Test_assert(t, "frameDoneNewestBusy", queried && !newestDone);
		Test_assert(t, "frameDoneNextBusy", queried && !nextDone);
	}

	Test_assert(
		t, "waitBoundary",
		boundaryWaited && boundaryPulled == 1 && written(outputs[2], boundaryBase, 64) &&
		device->completedSubmitId >= boundaryFrame
	);

	Test_assert(t, "waitBoundaryLeavesNewer", boundaryWaited && othersPending);

	//The next id waits for the long frame: its pull lands, frameDone turns true, and the newest frame's pull still waits

	Bool nextDoneAfter = false;

	Test_assert(
		t, "waitFrameNext",
		dev.waitFrame(nextFrame, e_rr) && GraphicsDeviceRef_frameDone(deviceRef, nextFrame, &nextDoneAfter, e_rr) &&
		nextDoneAfter && stallPulled == 1 && !newestPulled
	);

	//On the skip path the clock vouches for the done report of the long frame

	if(nextSkipped)
		stallDoneConsistent(t, dev, "frameDoneNextConsistent", nextFrame, queryEnd - stallStart, e_rr);

	Bool newestDoneAfter = false;

	Test_assert(
		t, "waitFrameNewest",
		dev.waitFrame(newestFrame, e_rr) &&
		GraphicsDeviceRef_frameDone(deviceRef, newestFrame, &newestDoneAfter, e_rr) && newestDoneAfter &&
		newestPulled == 1 && written(outputs[1], newestBase, 64)
	);

	//Waiting for an older frame that already finished, after the newest, leaves completedSubmitId where the newest
	// frame's wait put it: the id is only ever raised

	const U64 completedNewest = device->completedSubmitId;

	Test_assert(
		t, "waitOlderKeepsCompleted",
		dev.waitFrame(boundaryFrame, e_rr) && completedNewest >= newestFrame && device->completedSubmitId == completedNewest
	);

	//The readback ring peak counts a frame whose pull only waitFrame completed: after a drain and with the peak cleared,
	// the frame's submit still counts the frame its slot held, and the peak returns to at least what it was.

	const U32 peakBase = 0xA0050000u, peakBefore = device->stagingReadbackPeakKiB;
	U32 peakPulled = 0;

	if (
		!Test_assert(t, "peakDrain", dev.wait(e_rr)) ||
		!recordWrite(t, lists[0], pipelineWrite, outputs[0], peakBase, 65, 1, false, e_rr)
	)
		return;

	device->stagingReadbackPeakKiB = 0;
	poison(outputs[0]);

	const Bool peakSubmitted =
		Test_assert(t, "peakPull", outputs[0].pullRegion(0, 0, countFramePull, &peakPulled, e_rr)) &&
		Test_assert(t, "peakSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr));

	const U32 peakAfterSubmit = device->stagingReadbackPeakKiB;

	const Bool peakWaited =
		peakSubmitted && dev.waitFrame(dev.submitId(), e_rr) && peakPulled == 1 && written(outputs[0], peakBase, 64);

	const U32 peakAfterWait = device->stagingReadbackPeakKiB;

	Test_assert(t, "readbackPeakNotBySubmit", peakSubmitted && !peakAfterSubmit);
	Test_assert(t, "readbackPeakByWaitFrame", peakWaited && peakAfterWait > 0);

	device->stagingReadbackPeakKiB = peakBefore > peakAfterWait ? peakBefore : peakAfterWait;

	//A frame queued behind a long one (recordStall): frameDone is false right after its submit, waitFrame returns only
	// once it finished (a wait that did not wait would find the poison in its pull), frameDone true after

	{
		gfx::DeviceBuffer stallBig;
		gfx::CommandList stallList;

		if(!recordStall(t, dev, pipelineWrite, stallBig, stallList, e_rr))
			return;

		const U32 behindBase = 0xC0000000u;
		U32 behindPulled = 0;

		if(!recordWrite(t, lists[0], pipelineWrite, outputs[0], behindBase, 80, 1, false, e_rr))
			return;

		poison(outputs[0]);

		Bool busy = true, stallDone = true;
		done = true;

		const Ns behindStart = Time_now();
		const Bool stallSubmitted = Test_assert(t, "stallSubmit", dev.submit({ &stallList }, {}, 0, 0, e_rr));
		const U64 stallId = dev.submitId();

		const Bool behindQueued =
			stallSubmitted &&
			Test_assert(t, "behindPull", outputs[0].pullRegion(0, 0, countFramePull, &behindPulled, e_rr)) &&
			Test_assert(t, "behindSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr));

		const Bool behindAsked =
			behindQueued &&
			Test_assert(
				t, "frameDoneBehind",
				GraphicsDeviceRef_frameDone(deviceRef, dev.submitId(), &busy, e_rr) &&
				GraphicsDeviceRef_frameDone(deviceRef, stallId, &stallDone, e_rr)
			);

		const Ns behindEnd = Time_now();

		const Bool waited =
			behindAsked &&
			Test_assert(t, "behindWait", dev.waitFrame(dev.submitId(), e_rr)) &&
			Test_assert(t, "frameDoneAfterBehind", GraphicsDeviceRef_frameDone(deviceRef, dev.submitId(), &done, e_rr));

		//The behind frame was asked first; on a CPU adapter the long frame may already be done by then, so the busy row runs
		// only while it was still running (a frame submitted after it cannot be done earlier)

		const Bool behindSkipped = dev.info().type == EGraphicsDeviceType_CPU && waited && stallDone;

		if(behindSkipped)
			Test_print(
				t, "The CPU adapter finished the stall frame before frameDone was asked, so the busy row is skipped "
				"(frames complete in order; the queue hold covers busy where the test links the D3D12 backend)"
			);

		else Test_assert(t, "frameDoneFalseBehindStall", waited && !busy);

		Test_assert(t, "frameDoneTrueAfterWait", waited && done);
		Test_assert(t, "waitFrameBehindStall", waited && behindPulled == 1 && written(outputs[0], behindBase, 64));

		//On the skip path the clock vouches for the done report of the long frame

		if(behindSkipped)
			stallDoneConsistent(t, dev, "frameDoneBehindConsistent", stallId, behindEnd - behindStart, e_rr);

		//On D3D12, where the fences are in reach: the commit fence reached the frame's value

		U64 fenceId = 0, frameFence = 0, flushFence = 0, completed = 0;

		if(waited && TestGraphics_dxFences(deviceRef, device->fifId, &fenceId, &frameFence, &flushFence, &completed))
			Test_assert(t, "behindFenceReached", completed >= frameFence);

		Test_assert(t, "behindDrain", dev.wait(e_rr));
	}

	//A frame whose upload crosses the flush threshold is split mid submit (the flush submits and waits for the upload,
	// then the rest is recorded); waitFrame waits for that rest too, so its pull holds the dispatch's write.

	const U32 groups = 16384, words = groups * 64, flushBase = 0xA0030000u;
	gfx::DeviceBuffer big;
	gfx::CommandList bigList;
	U32 bigPulled = 0;

	if (
		!Test_assert(t, "createFlushed", dev.createBuffer(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
			"Wait frame flushed output", (U64) words * sizeof(U32), big, nullptr, e_rr
		)) ||
		!Test_assert(t, "createFlushedList", dev.createCommandList(4 * KIBI, 64, 16, bigList, true, e_rr)) ||
		!recordWrite(t, bigList, pipelineWrite, big, flushBase, 64, groups, false, e_rr)
	)
		return;

	c::DeviceBuffer *bigData = big.data();

	for(U64 j = 0; j < Buffer_length(bigData->cpuData); ++j)
		bigData->cpuData.ptrNonConst[j] = 0x5A;

	const U64 threshold = device->flushThreshold;

	Bool ok =
		Test_assert(t, "markFlushedDirty", big.markDirty(0, 0, e_rr)) &&
		Test_assert(t, "queueFlushedPull", big.pullRegion(0, 0, countFramePull, &bigPulled, e_rr));

	U64 fenceBefore = 0, frameFence = 0, flushFence = 0, completed = 0;
	const Bool dx = TestGraphics_dxFences(deviceRef, 0, &fenceBefore, &frameFence, &flushFence, &completed);

	device->flushThreshold = 1;
	ok = ok && Test_assert(t, "flushedSubmit", dev.submit({ &bigList }, {}, 0, 0, e_rr));
	device->flushThreshold = threshold;

	U64 fenceAfter = 0;
	const U64 bigFrame = dev.submitId();
	const Bool staged = dev.info().type == EGraphicsDeviceType_Dedicated;

	if (
		dx && ok && staged &&
		TestGraphics_dxFences(deviceRef, device->fifId, &fenceAfter, &frameFence, &flushFence, &completed)
	)
		Test_assert(t, "flushedFenceAhead", flushFence > fenceBefore && frameFence > flushFence);

	poison(big);

	Test_assert(
		t, "flushedPulledData",
		ok && dev.waitFrame(bigFrame, e_rr) && bigPulled == 1 && written(big, flushBase, words)
	);

	if(!staged)
		Test_print(t, "The adapter maps its buffers, so the upload was a CPU copy and nothing flushed");

	else if(!dx)
		Test_print(t, "The flushed frame's fence value is checked where the test links the D3D12 backend");

	Test_assert(t, "idle", dev.wait(e_rr));

	//D3D12 only: the queue holds the frame behind the test's fence, so frameDone is false and a second thread's waitFrame
	// cannot return until the fence is signalled. frameDone is asked first: the waiter holds the device's lock while it waits.

	//Web without pthreads can't spawn the waiting thread.

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
		return;
	#endif

	void *hold = nullptr;

	if(!TestGraphics_dxHoldQueue(deviceRef, &hold)) {
		Test_print(t, "The queue hold (frame busy for certain) is checked where the test links the D3D12 backend");
		return;
	}

	U32 heldPulled = 0;
	const U32 heldBase = 0xC1000000u;

	Bool heldOk = recordWrite(t, lists[0], pipelineWrite, outputs[0], heldBase, 81, 1, true, e_rr);

	poison(outputs[0]);

	Bool heldDone = true;

	heldOk = heldOk &&
		Test_assert(t, "heldPull", outputs[0].pullRegion(0, 0, countFramePull, &heldPulled, e_rr)) &&
		Test_assert(t, "heldSubmit", dev.submit({ &lists[0] }, {}, 0, 0, e_rr)) &&
		Test_assert(t, "heldFrameDone", GraphicsDeviceRef_frameDone(deviceRef, dev.submitId(), &heldDone, e_rr));

	Test_assert(t, "heldNotDone", heldOk && !heldDone);

	HeldWait held = { .deviceRef = deviceRef, .submitId = dev.submitId(), .returned = { 0 }, .waited = { 0 } };
	Thread *waiter = nullptr;

	if(!heldOk || !Test_assert(t, "heldWaiter", Thread_create(dev.alloc(), heldWaitRun, &held, &waiter, e_rr))) {
		TestGraphics_dxReleaseQueue(hold);
		Test_assert(t, "heldIdle", dev.wait(e_rr));
		return;
	}

	Thread_sleep(150 * MS);
	Test_assert(t, "heldWaitBlocks", !AtomicI64_load(&held.returned));

	TestGraphics_dxReleaseQueue(hold);
	Test_assert(t, "heldWaiterJoin", Thread_waitAndCleanup(dev.alloc(), &waiter, e_rr));

	Test_assert(t, "heldWaitReturns", AtomicI64_load(&held.returned) && AtomicI64_load(&held.waited));
	Test_assert(t, "heldPullLanded", heldPulled == 1 && written(outputs[0], heldBase, 64));
	Test_assert(t, "heldTiming", !timestamps || timedSubmitOf(dev, e_rr) == held.submitId);
	Test_assert(t, "heldIdle", dev.wait(e_rr));
}
