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

//graphics/test/interface/test_graphics_staging.cpp

//The staging size rule, the on demand shrink, and submits with empty lists that move pending data.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/base/atomic.h"
	#include "types/base/error.h"
	#include "types/base/lock.h"
	#include "types/base/allocator.h"
	#include "types/container/buffer.h"
	#include "graphics/generic/device_internal.h"
}}

using namespace oxc;
using namespace oxc::c;

namespace {

	void submitEmptyPulled(void *resource, void *context) {
		(void) resource;
		++*(U32*) context;
	}

}

//GraphicsDevice/stagingCap: the staging size rule: growth, the cap, and the refusal of a need over a third of it.

extern "C" void Test_graphicsStagingCap(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/stagingCap");

	const GraphicsDevice *device = deviceOf(deviceRef);
	const U64 cap = ((device->info.capabilities.maxBufferSize / 3) &~ 4095) * 3;

	Test_assert(t, "stagingNull", !GraphicsDeviceRef_stagingSizeFor(NULL, 0, 1));
	Test_assert(t, "stagingGrows", GraphicsDeviceRef_stagingSizeFor(deviceRef, 4 * MIBI, MIBI) == 11 * MIBI);
	Test_assert(t, "stagingCapped", GraphicsDeviceRef_stagingSizeFor(deviceRef, cap, MIBI) == cap);
	Test_assert(t, "stagingCappedBig", GraphicsDeviceRef_stagingSizeFor(deviceRef, cap / 2 + MIBI, cap / 3) == cap);
	Test_assert(t, "stagingOverflow", GraphicsDeviceRef_stagingSizeFor(deviceRef, U64_MAX / 2, MIBI) == cap);
	Test_assert(t, "stagingFitsThird", GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3) == cap);
	Test_assert(t, "stagingTooBig", !GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3 + 1));

	//The flush range of a mapped write packs to whole atoms

	DeviceFlushRange flushRange{};
	const Bool flushOk = DeviceMemoryBlock_flushRange(4096, 64, 0, 340, &flushRange, nullptr);

	Test_assert(t, "flushPackedMipBytesCall", flushOk);
	Test_assert(t, "flushPackedMipBytesOffset", flushRange.offset == 0);
	Test_assert(t, "flushPackedMipBytesSize", flushRange.size == 384);

	//The rounding rows: one interval per row, the aligned one with a null error sink

	Test_assert(t, "flushPacksOffsetUpToAtom",
		DeviceMemoryBlock_flushRange(4096, 64, 340, 4, &flushRange, nullptr) &&
		flushRange.offset == 320 && flushRange.size == 64
	);

	Test_assert(t, "flushAlignedNeedsNoPad",
		DeviceMemoryBlock_flushRange(4096, 64, 64, 64, &flushRange, nullptr) &&
		flushRange.offset == 64 && flushRange.size == 64
	);

	Test_assert(t, "flushCapsAtAllocationEnd",
		DeviceMemoryBlock_flushRange(1000, 256, 990, 10, &flushRange, nullptr) &&
		flushRange.offset == 768 && flushRange.size == 232
	);

	Test_assert(t, "flushU64MaxTail",
		DeviceMemoryBlock_flushRange(U64_MAX, 256, U64_MAX - 1, 1, &flushRange, nullptr) &&
		flushRange.offset == U64_MAX - 255 && flushRange.size == 255
	);

	//The refusals: each with a fresh error, checking the three error fields

	Error flushErrNullOut = Error_none();
	Test_assert(t, "flushRefusesNullOut",
		!DeviceMemoryBlock_flushRange(4096, 64, 0, 1, nullptr, &flushErrNullOut) &&
		flushErrNullOut.genericError == EGenericError_NullPointer && flushErrNullOut.paramId == 4 &&
		flushErrNullOut.errorSubId == 0
	);

	Error flushErrZeroAllocation = Error_none();
	Test_assert(t, "flushRefusesZeroAllocation",
		!DeviceMemoryBlock_flushRange(0, 64, 0, 1, &flushRange, &flushErrZeroAllocation) &&
		flushErrZeroAllocation.genericError == EGenericError_InvalidParameter &&
		flushErrZeroAllocation.paramId == 0 && flushErrZeroAllocation.errorSubId == 0
	);

	Error flushErrZeroAtom = Error_none();
	Test_assert(t, "flushRefusesZeroAtom",
		!DeviceMemoryBlock_flushRange(4096, 0, 0, 1, &flushRange, &flushErrZeroAtom) &&
		flushErrZeroAtom.genericError == EGenericError_InvalidParameter &&
		flushErrZeroAtom.paramId == 1 && flushErrZeroAtom.errorSubId == 0
	);

	Error flushErrOddAtom = Error_none();
	Test_assert(t, "flushRefusesOddAtom",
		!DeviceMemoryBlock_flushRange(4096, 3, 0, 1, &flushRange, &flushErrOddAtom) &&
		flushErrOddAtom.genericError == EGenericError_InvalidParameter &&
		flushErrOddAtom.paramId == 1 && flushErrOddAtom.errorSubId == 0
	);

	Error flushErrOffsetEnd = Error_none();
	Test_assert(t, "flushRefusesOffsetAtEnd",
		!DeviceMemoryBlock_flushRange(4096, 64, 4096, 1, &flushRange, &flushErrOffsetEnd) &&
		flushErrOffsetEnd.genericError == EGenericError_OutOfBounds && flushErrOffsetEnd.paramId == 2 &&
		flushErrOffsetEnd.errorSubId == 0
	);

	Error flushErrZeroBytes = Error_none();
	Test_assert(t, "flushRefusesZeroBytes",
		!DeviceMemoryBlock_flushRange(4096, 64, 0, 0, &flushRange, &flushErrZeroBytes) &&
		flushErrZeroBytes.genericError == EGenericError_InvalidParameter &&
		flushErrZeroBytes.paramId == 3 && flushErrZeroBytes.errorSubId == 0
	);

	Error flushErrBytesOver = Error_none();
	Test_assert(t, "flushRefusesBytesOverEnd",
		!DeviceMemoryBlock_flushRange(U64_MAX, 256, U64_MAX - 1, 2, &flushRange, &flushErrBytesOver) &&
		flushErrBytesOver.genericError == EGenericError_OutOfBounds && flushErrBytesOver.paramId == 3 &&
		flushErrBytesOver.errorSubId == 0
	);
}

//GraphicsDevice/stagingShrink: the shrink shrinks to the stated need's regions, never grows, keeps the floor, and
//releases the old buffer once no frame in flight holds it; the automatic shrink follows the peak but never below it.

extern "C" void Test_graphicsStagingShrink(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/stagingShrink");

	gfx::Device dev = gfx::Device::share(deviceRef);
	GraphicsDevice *device = deviceOf(deviceRef);
	const Allocator *deviceAlloc = dev.alloc();

	oxc::c::Buffer data = Buffer_createNull();
	ListCommandListRef lists{};
	const ListSwapchainRef swapchains{};

	oxc::RefPtr<DeviceBuffer> oldRef;
	gfx::DeviceBuffer buffer, after;
	gfx::CommandList list;
	CommandListRef *listRaw = nullptr;

	//The floor and the wait are the test's, not the next test's, and a frame left in flight must be done before the
	//references above are released; the guard runs on every return path, the references release themselves

	struct ShrinkCleanup {
		GraphicsDevice *device;
		gfx::Device *dev;
		const Allocator *alloc;
		oxc::c::Buffer *data;
		~ShrinkCleanup() {
			device->stagingFloor = 0;
			(void) dev->wait(nullptr);
			Buffer_free(data, alloc);
		}
	} cleanup = { device, &dev, deviceAlloc, &data };

	Test_assert(t, "shrinkNull", !GraphicsDeviceRef_shrinkStagingBuffer(nullptr, 0, nullptr));
	Test_assert(t, "shrinkTooBig", !GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, TIBI + 1, nullptr));
	Test_assert(t, "shrinkTooBigState", !device->stagingFloor);
	Test_assert(t, "shrinkU64Max", !GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, U64_MAX, nullptr));

	//The load: a staging buffer of 3 x 64 MiB, then a frame that copies a MiB out of it (on a device that uploads
	// through staging)

	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	//The automatic shrink is due on the next frame, unless the grow restarts its count

	if(acq >= ELockAcquire_Success) {
		device->stagingQuietFrames = 63;
		device->stagingPeakKiB = 0;
	}

	const Bool grown = acq >= ELockAcquire_Success &&
		GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 192 * MIBI, &t->err);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	if (
		!Test_assert(t, "shrinkGrow", grown && bufferOf(device->staging)->resource.size == 192 * MIBI) ||
		!Test_assert(t, "shrinkData", Buffer_createEmptyBytes(MIBI, deviceAlloc, &data, &t->err)) ||
		!Test_assert(t, "shrinkBuffer", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, "stagingShrinkBuffer",
			&data, buffer, nullptr, &t->err
		)) ||
		!Test_assert(t, "shrinkList", dev.createCommandList(4 * KIBI, 4, 4, list, true, &t->err)) ||
		!Test_assert(t, "shrinkBegin", list.begin(true, &t->err)) ||
		!Test_assert(t, "shrinkEnd", list.end(&t->err)) ||
		!Test_assert(t, "shrinkLists", (listRaw = list.handle(),
			ListCommandListRef_createRefConst(&listRaw, 1, &lists, &t->err)
		)) ||
		!Test_assert(t, "shrinkSubmit", GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err))
	)
		return;

	//Let that frame finish first: on a device that uploads through staging it holds the staging buffer in flight too,
	//a reference the rows below do not count. After the wait the hold below is the only frame reference, on any adapter

	if(!Test_assert(t, "shrinkLoadWait", dev.wait(&t->err)))
		return;

	const Bool loadKept = bufferOf(device->staging)->resource.size == 192 * MIBI;

	if(!Test_assert(t, "shrinkLoadKept", loadKept))
		return;

	oldRef = oxc::RefPtr<DeviceBuffer>::share(device->staging);

	//Hold a frame in flight over the old buffer, the way a submit does: reserve a slot, add the buffer to the
	//frame's set, and take the frame's reference, under the device lock

	const ELockAcquire holdAcq = SpinLock_lock(&device->lock, U64_MAX);
	const Bool held = holdAcq >= ELockAcquire_Success &&
		GraphicsDevice_reserveInFlight(device, deviceAlloc, &t->err) &&
		GraphicsDevice_addInFlight(device, oldRef.handle(), deviceAlloc, &t->err) &&
		RefPtr_inc(oldRef.handle());

	if(holdAcq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	//A MiB a frame: 4 MiB regions. The shrink row also carries the hold: without a frame in flight the release rows
	//below have nothing to check, so it fails here rather than the test passing without having checked them

	if(!Test_assert(t, "shrink", held && GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, MIBI, &t->err)))
		return;

	Test_assert(t, "shrinkSize", bufferOf(device->staging)->resource.size == 12 * MIBI);

	//The shrink swaps in a new buffer and the device drops its reference to the old one, but the frame still holds its
	//own, so the old buffer lives on: this test's oldRef and the frame, two references, no device reference

	Test_assert(t, "shrinkNewBuffer", device->staging != oldRef.handle());
	Test_assert(t, "shrinkReleasedInFlight", AtomicI64_load(&oldRef.handle()->refCount) == 2);

	//The wait clears every frame, releasing the frame's reference; only this test's oldRef is left

	Test_assert(t, "shrinkReleasedWait", dev.wait(&t->err));
	Test_assert(t, "shrinkReleasedOut", AtomicI64_load(&oldRef.handle()->refCount) == 1);

	Test_assert(t, "shrinkCounters", !device->stagingQuietFrames && !device->stagingPeakKiB);

	//A byte a frame still maps to the 4 MiB minimum region, and the floor it settled on stays

	Test_assert(t, "shrinkOne", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 1, &t->err));
	Test_assert(t, "shrinkOneFloor", device->stagingFloor == 4 * MIBI);

	//Never grows; the largest need stays the floor (10 MiB a frame: 32 MiB regions), also for a later smaller call

	Test_assert(t, "shrinkNoGrow", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 10 * MIBI, &t->err));
	Test_assert(t, "shrinkNoGrowSize", bufferOf(device->staging)->resource.size == 12 * MIBI);
	Test_assert(t, "shrinkFloor", device->stagingFloor == 32 * MIBI);
	Test_assert(t, "shrinkFloorKept", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 0, &t->err));
	Test_assert(t, "shrinkFloorKeptSize", device->stagingFloor == 32 * MIBI);

	//An upload through the shrunk buffer, submitted with empty lists: the pending upload is what this submit moves

	if (
		!Test_assert(t, "shrinkAfterData", Buffer_createEmptyBytes(MIBI, deviceAlloc, &data, &t->err)) ||
		!Test_assert(t, "shrinkAfterBuffer", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, "stagingShrinkBuffer",
			&data, after, nullptr, &t->err
		)) ||
		!Test_assert(t, "shrinkAfterSubmit", GraphicsDeviceRef_submitCommands(
			deviceRef, NULL, NULL, 0, 0, &t->err
		)) ||
		!Test_assert(t, "shrinkAfterWait", dev.wait(&t->err))
	)
		return;

	Test_assert(t, "shrinkAfterSize", bufferOf(device->staging)->resource.size == 12 * MIBI);

	//The limit itself: TIBI passes the > TIBI check, and e_rr stays nullptr through the success. The 2 TiB regions
	//are far above the buffer, so nothing resizes and the floor just moves up

	Test_assert(t, "shrinkLimitNoRR", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, TIBI, nullptr));
	Test_assert(t, "shrinkLimitSize", bufferOf(device->staging)->resource.size == 12 * MIBI);
	Test_assert(t, "shrinkLimitFloor", device->stagingFloor == 2 * TIBI);

	//The automatic shrink: after 64 quiet frames the device shrinks staging to the window peak's region, but never
	//below the floor. The floor starts at 0 here, and the buffer grows back to 192 MiB

	device->stagingFloor = 0;

	const ELockAcquire autoAcq = SpinLock_lock(&device->lock, U64_MAX);
	const Bool autoLocked = autoAcq >= ELockAcquire_Success;
	const Bool autoGrown = autoLocked && GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 192 * MIBI, &t->err);

	if(autoAcq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	if(!Test_assert(t, "shrinkAutoGrow", autoGrown && bufferOf(device->staging)->resource.size == 192 * MIBI))
		return;

	//Ten MiB a frame: 32 MiB regions, so the buffer becomes three of them (96 MiB) and the floor is 32 MiB

	if(!Test_assert(t, "shrinkAutoCall", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 10 * MIBI, &t->err)))
		return;

	Test_assert(t, "shrinkAutoFloor", device->stagingFloor == 32 * MIBI);
	Test_assert(t, "shrinkAutoShrunk", bufferOf(device->staging)->resource.size == 96 * MIBI);

	//70 quiet empty frames: the 64th would shrink to the 4 MiB region the window's peak (no uploads here) asks for,
	// but the floor holds the buffer at 96 MiB

	Bool autoOk = true;

	for(U64 i = 0; autoOk && i < 70; ++i)
		autoOk = GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err);

	autoOk = Test_assert(t, "shrinkAutoFrames", autoOk);
	autoOk = autoOk && Test_assert(t, "shrinkAutoWait", dev.wait(&t->err));

	Test_assert(t, "shrinkAutoKept", autoOk && bufferOf(device->staging)->resource.size == 96 * MIBI);

	//The other direction: a floor below what the peak needs, and the automatic shrink follows the peak. The API only
	//raises the floor, so a smaller one is written directly, and the bypass bytes are noted with noteStagingBypass

	device->stagingFloor = 4 * MIBI;

	GraphicsDevice_noteStagingBypass(device, 4 * MIBI);

	autoOk = true;

	for(U64 i = 0; autoOk && i < 70; ++i)
		autoOk = GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err);

	autoOk = Test_assert(t, "shrinkAutoPeakFrames", autoOk);
	autoOk = autoOk && Test_assert(t, "shrinkAutoPeakWait", dev.wait(&t->err));

	//Four MiB a frame's peak: 8 MiB regions, above the 4 MiB floor, so the 96 MiB buffer shrinks to three of them

	Test_assert(t, "shrinkAutoFollowsPeak", autoOk && bufferOf(device->staging)->resource.size == 24 * MIBI);

	//The readback buffer's grow restarts its count as well. The reservation that grows it also raises the floor, which
	// is cleared so only the count keeps the buffer

	const U64 readbackFloor = device->stagingReadbackFloor;

	device->stagingReadbackQuietFrames = 63;
	device->stagingReadbackPeakKiB = 0;

	const Bool readbackGrown = dev.reserveReadback(64 * MIBI, &t->err);

	device->stagingReadbackFloor = 0;

	if (
		Test_assert(t, "readbackGrow", readbackGrown) &&
		Test_assert(t, "readbackFrame", GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err)) &&
		Test_assert(t, "readbackWait", dev.wait(&t->err))
	)
		Test_assert(t, "readbackKept", bufferOf(device->stagingReadback)->resource.size == 192 * MIBI);

	device->stagingReadbackFloor = readbackFloor;
}

//GraphicsDevice/submitEmpty: empty lists are accepted only while the submit still has work to move, and are
//refused when nothing is pending.

extern "C" void Test_graphicsSubmitEmpty(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/submitEmpty");

	gfx::Device dev = gfx::Device::share(deviceRef);
	GraphicsDevice *device = deviceOf(deviceRef);

	//Nothing pending: the empty lists are refused, InvalidOperation, and the submit id does not move

	Test_assert(t, "emptyIdle", dev.wait(&t->err));
	Test_assert(t, "emptyNonePending", !device->pendingResources.length && !device->pendingPulls.length);

	const U64 submitId = device->submitId;

	//Expected refusal: its error goes to a local Error, not t->err
	Error submitErr = Error_none();
	const Bool refused = !GraphicsDeviceRef_submitCommands(deviceRef, NULL, NULL, 0, 0, &submitErr);

	Test_assert(t, "emptyRefused", refused);
	Test_assert(t, "emptyRefusedKind", submitErr.genericError == EGenericError_InvalidOperation);
	Test_assert(t, "emptyRefusedId", device->submitId == submitId);

	//A pending upload: the same empty lists are accepted and move the data to the device

	gfx::DeviceBuffer buffer;
	const EGraphicsResourceFlag flags =
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked);

	if(!Test_assert(t, "emptyBuffer", dev.createBuffer(
		EDeviceBufferUsage_None, flags, "submitEmptyBuffer", 64, buffer, nullptr, &t->err
	)))
		return;

	const U64 first = 0x0123456789ABCDEFull, second = 0xFEDCBA9876543210ull;
	U64 *words = (U64*) buffer.data()->cpuData.ptrNonConst;

	words[0] = first;
	words[1] = second;

	if(!Test_assert(t, "emptyMark", buffer.markDirty(0, 16, &t->err)))
		return;

	if(!Test_assert(t, "emptyUploadSubmit", dev.submit({}, {}, 0, 0, &t->err)))
		return;

	if(!Test_assert(t, "emptyUploadWait", dev.wait(&t->err)))
		return;

	Test_assert(t, "emptyUploadPendingCleared", !device->pendingResources.length);

	//The same empty lists carry the pull back: the data lands in cpuData again

	U8 *bytes = (U8*) buffer.data()->cpuData.ptrNonConst;

	for(U32 j = 0; j < 16; ++j)
		bytes[j] = 0xCC;

	U32 pulled = 0;

	if (
		!Test_assert(t, "emptyPull", buffer.pullRegion(0, 0, submitEmptyPulled, &pulled, &t->err)) ||
		!Test_assert(t, "emptyPullSubmit", dev.submit({}, {}, 0, 0, &t->err)) ||
		!Test_assert(t, "emptyPullWait", dev.wait(&t->err))
	)
		return;

	Test_assert(t, "emptyPullCount", pulled == 1);

	U64 *back = (U64*) buffer.data()->cpuData.ptr;
	Test_assert(t, "emptyPullData", back[0] == first && back[1] == second);
}
