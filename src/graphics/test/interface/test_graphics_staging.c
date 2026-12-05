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

//graphics/test/interface/test_graphics_staging.c
//
//The staging buffer's size rule (GraphicsDeviceRef_stagingSizeFor) and the on demand shrink
//(GraphicsDeviceRef_shrinkStagingBuffer) that ends a load's staging without waiting for 64 quiet frames.

#include "test_graphics_shared.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "types/container/buffer.h"
#include "types/base/allocator.h"
#include "types/base/atomic.h"
#include "types/base/constants.h"

//GraphicsDevice/stagingCap: GraphicsDeviceRef_stagingSizeFor grows a staging buffer as before (twice its size plus three
// times the need), caps it at the device's largest buffer in 4096 aligned thirds, and returns 0 for a need that does not
// fit a third of that, which the flush reports instead of resizing into a buffer the device refuses.

void Test_graphicsStagingCap(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/stagingCap");

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const U64 cap = ((device->info.capabilities.maxBufferSize / 3) &~ 4095) * 3;

	Test_assert(t, "stagingNull", !GraphicsDeviceRef_stagingSizeFor(NULL, 0, 1));
	Test_assert(t, "stagingGrows", GraphicsDeviceRef_stagingSizeFor(deviceRef, 4 * MIBI, MIBI) == 11 * MIBI);
	Test_assert(t, "stagingCapped", GraphicsDeviceRef_stagingSizeFor(deviceRef, cap, MIBI) == cap);
	Test_assert(t, "stagingCappedBig", GraphicsDeviceRef_stagingSizeFor(deviceRef, cap / 2 + MIBI, cap / 3) == cap);
	Test_assert(t, "stagingOverflow", GraphicsDeviceRef_stagingSizeFor(deviceRef, U64_MAX / 2, MIBI) == cap);
	Test_assert(t, "stagingFitsThird", GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3) == cap);
	Test_assert(t, "stagingTooBig", !GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3 + 1));
}

//GraphicsDevice/stagingShrink: GraphicsDeviceRef_shrinkStagingBuffer shrinks a staging buffer a load grew to three
// regions of 4 MiB doubled until each holds twice the frame's stated need, while a frame that copied from it is still in
// flight: the wait in it lets that frame release the old buffer, so the device's reference was the last and it is gone
// once the call returns (a device whose CPU writes buffers in place has no frame holding one, and that row is skipped
// with a note). It never grows the buffer, the largest size asked for stays its floor, and an upload through the shrunk
// buffer still lands. The automatic shrink after 64 quiet frames is checked both ways: the floor keeps a buffer that the
// peak alone would shrink, and a floor below the peak's region lets the shrink follow the peak.

void Test_graphicsStagingShrink(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/stagingShrink");

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const Allocator *deviceAlloc = GraphicsDeviceRef_getAlloc(deviceRef);

	DeviceBufferRef *old = NULL, *buffer = NULL, *after = NULL;
	CommandListRef *list = NULL;
	Buffer data = Buffer_createNull();
	ListCommandListRef lists = (ListCommandListRef) { 0 };
	const ListSwapchainRef swapchains = (ListSwapchainRef) { 0 };
	CharString name = CharString_createRefCStrConst("stagingShrinkBuffer");

	Test_assert(t, "shrinkNull", !GraphicsDeviceRef_shrinkStagingBuffer(NULL, 0, NULL));
	Test_assert(t, "shrinkTooBig", !GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, TIBI + 1, NULL));
	Test_assert(t, "shrinkTooBigState", !device->stagingFloor);
	Test_assert(t, "shrinkU64Max", !GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, U64_MAX, NULL));
	Test_assert(t, "shrinkU64MaxMinus1", !GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, U64_MAX - 1, NULL));
	Test_assert(t, "shrink2Pow63", !GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, (U64) 1 << 63, NULL));

	//The load: a staging buffer of 3 x 64 MiB, then a frame that copies a MiB out of it (on a device that uploads
	// through staging) and is left in flight

	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);
	const Bool grown = acq >= ELockAcquire_Success && GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 192 * MIBI, &t->err);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	if (
		!Test_assert(t, "shrinkGrow", grown && DeviceBufferRef_ptr(device->staging)->resource.size == 192 * MIBI) ||
		!Test_assert(t, "shrinkData", Buffer_createEmptyBytes(MIBI, deviceAlloc, &data, &t->err)) ||
		!Test_assert(t, "shrinkBuffer", GraphicsDeviceRef_createBufferData(
			deviceRef, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, NULL, &name, &data, &buffer, &t->err
		)) ||
		!Test_assert(t, "shrinkList", GraphicsDeviceRef_createCommandList(deviceRef, 4 * KIBI, 4, 4, true, &list, &t->err)) ||
		!Test_assert(t, "shrinkBegin", CommandListRef_begin(list, true, U64_MAX, &t->err)) ||
		!Test_assert(t, "shrinkEnd", CommandListRef_end(list, &t->err)) ||
		!Test_assert(t, "shrinkLists", ListCommandListRef_createRefConst(&list, 1, &lists, &t->err)) ||
		!Test_assert(t, "shrinkSubmit", GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err))
	)
		goto clean;

	old = device->staging;
	RefPtr_inc(old);

	//The wait's point is that a frame which copied from the old buffer let go of it inside the call. A device whose
	// buffers the CPU writes in place (lavapipe) copies nothing out of staging, so no frame held it and there is
	// nothing for the wait to release: the row is skipped with a note rather than passing without having checked it

	const Bool frameHeld = AtomicI64_load(&old->refCount) > 2;

	if(!frameHeld)
		Test_print(t, "shrinkReleased: no frame held the staging buffer; the wait is checked only on a real GPU");

	//A MiB a frame: 4 MiB regions; the old buffer is released inside the call

	if(!Test_assert(t, "shrink", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, MIBI, &t->err)))
		goto clean;

	Test_assert(t, "shrinkSize", DeviceBufferRef_ptr(device->staging)->resource.size == 12 * MIBI);

	if(frameHeld)
		Test_assert(t, "shrinkReleased", device->staging != old && AtomicI64_load(&old->refCount) == 1);

	Test_assert(t, "shrinkCounters", !device->stagingQuietFrames && !device->stagingPeakKiB);

	//A byte a frame still maps to the 4 MiB minimum region, and the floor it settled on stays

	Test_assert(t, "shrinkOne", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 1, &t->err));
	Test_assert(t, "shrinkOneFloor", device->stagingFloor == 4 * MIBI);

	//Never grows; the largest need stays the floor (10 MiB a frame: 32 MiB regions), also for a later smaller call

	Test_assert(t, "shrinkNoGrow", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 10 * MIBI, &t->err));
	Test_assert(t, "shrinkNoGrowSize", DeviceBufferRef_ptr(device->staging)->resource.size == 12 * MIBI);
	Test_assert(t, "shrinkFloor", device->stagingFloor == 32 * MIBI);
	Test_assert(t, "shrinkFloorKept", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 0, &t->err));
	Test_assert(t, "shrinkFloorKeptSize", device->stagingFloor == 32 * MIBI);

	//An upload through the shrunk buffer (the first buffer took the data's bytes)

	if (
		!Test_assert(t, "shrinkAfterData", Buffer_createEmptyBytes(MIBI, deviceAlloc, &data, &t->err)) ||
		!Test_assert(t, "shrinkAfterBuffer", GraphicsDeviceRef_createBufferData(
			deviceRef, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, NULL, &name, &data, &after, &t->err
		)) ||
		!Test_assert(t, "shrinkAfterBegin", CommandListRef_begin(list, true, U64_MAX, &t->err)) ||
		!Test_assert(t, "shrinkAfterEnd", CommandListRef_end(list, &t->err)) ||
		!Test_assert(t, "shrinkAfterSubmit", GraphicsDeviceRef_submitCommands(
			deviceRef, &lists, &swapchains, 0, 0, &t->err
		)) ||
		!Test_assert(t, "shrinkAfterWait", GraphicsDeviceRef_wait(deviceRef, &t->err))
	)
		goto clean;

	Test_assert(t, "shrinkAfterSize", DeviceBufferRef_ptr(device->staging)->resource.size == 12 * MIBI);

	//The limit itself: TIBI passes the > TIBI check, and e_rr stays NULL through the success. The 2 TiB regions
	//are far above the buffer, so nothing resizes and the floor just moves up

	Test_assert(t, "shrinkLimitNoRR", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, TIBI, NULL));
	Test_assert(t, "shrinkLimitSize", DeviceBufferRef_ptr(device->staging)->resource.size == 12 * MIBI);
	Test_assert(t, "shrinkLimitFloor", device->stagingFloor == 2 * TIBI);

	//The automatic shrink: after 64 quiet frames the device shrinks staging to the window peak's region, but never
	// below the floor. A fresh floor starts at 0 (the row above settled on 2 TiB, which would hold the buffer for
	// good), and the buffer grows back to 192 MiB

	device->stagingFloor = 0;

	const ELockAcquire autoAcq = SpinLock_lock(&device->lock, U64_MAX);
	const Bool autoLocked = autoAcq >= ELockAcquire_Success;
	const Bool autoGrown = autoLocked && GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 192 * MIBI, &t->err);

	if(autoAcq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	if(!Test_assert(t, "shrinkAutoGrow", autoGrown && DeviceBufferRef_ptr(device->staging)->resource.size == 192 * MIBI))
		goto clean;

	//Ten MiB a frame: 32 MiB regions, so the buffer becomes three of them (96 MiB) and the floor is 32 MiB

	if(!Test_assert(t, "shrinkAutoCall", GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 10 * MIBI, &t->err)))
		goto clean;

	Test_assert(t, "shrinkAutoFloor", device->stagingFloor == 32 * MIBI);
	Test_assert(t, "shrinkAutoShrunk", DeviceBufferRef_ptr(device->staging)->resource.size == 96 * MIBI);

	//70 quiet empty frames: the 64th would shrink to the 4 MiB region the window's peak (no uploads here) asks for,
	// but the floor holds the buffer at 96 MiB

	Bool autoOk = true;

	for(U64 i = 0; autoOk && i < 70; ++i)
		autoOk = GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err);

	autoOk = Test_assert(t, "shrinkAutoFrames", autoOk);
	autoOk = autoOk && Test_assert(t, "shrinkAutoWait", GraphicsDeviceRef_wait(deviceRef, &t->err));

	Test_assert(t, "shrinkAutoKept", autoOk && DeviceBufferRef_ptr(device->staging)->resource.size == 96 * MIBI);

	//The other direction: a floor below what the peak needs, and the automatic shrink follows the peak. The API only
	// raises the floor, so a smaller one is written directly; an upload over a quarter of the buffer would go through
	// a temporary one and note its bytes to the peak, which GraphicsDevice_noteStagingBypass does here (on lavapipe
	// the CPU writes buffers in place, so no upload notes one)

	device->stagingFloor = 4 * MIBI;

	GraphicsDevice_noteStagingBypass(device, 4 * MIBI);

	autoOk = true;

	for(U64 i = 0; autoOk && i < 70; ++i)
		autoOk = GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err);

	autoOk = Test_assert(t, "shrinkAutoPeakFrames", autoOk);
	autoOk = autoOk && Test_assert(t, "shrinkAutoPeakWait", GraphicsDeviceRef_wait(deviceRef, &t->err));

	//Four MiB a frame's peak: 8 MiB regions, above the 4 MiB floor, so the 96 MiB buffer shrinks to three of them

	Test_assert(t, "shrinkAutoFollowsPeak", autoOk && DeviceBufferRef_ptr(device->staging)->resource.size == 24 * MIBI);

clean:

	//The floor is the test's, not the next test's

	device->stagingFloor = 0;

	GraphicsDeviceRef_wait(deviceRef, NULL);
	RefPtr_dec(&old);
	RefPtr_dec(&after);
	RefPtr_dec(&buffer);
	RefPtr_dec(&list);
	Buffer_free(&data, deviceAlloc);
}
