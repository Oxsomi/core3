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
//
//The staging buffer's size rule (GraphicsDeviceRef_stagingSizeFor) and the on demand shrink
//(GraphicsDeviceRef_shrinkStagingBuffer) that ends a load's staging without waiting for 64 quiet frames.
//Written against the C++ layer (graphics/graphics.hpp) rather than the C API: the references this test holds are
//oxc::RefPtr and gfx handles that release themselves, so there is no clean label and no ordered list of RefPtr_dec
//calls to keep in step with the locals. The submit stays on the C API (submitCommands) because the frame it leaves
//in flight is what the in flight release is checked against, and submitAndWait would let that frame finish first.
//The device and its own staging buffer are inspected through c::deviceOf / c::bufferOf, which wrap the _ptr macros
//(a macro cannot be reached through a namespace qualifier) without taking a reference, so the refcount checks below
//see exactly the references the device and the in flight frame hold.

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

//GraphicsDevice/stagingCap: GraphicsDeviceRef_stagingSizeFor grows a staging buffer as before (twice its size plus three
// times the need), caps it at the device's largest buffer in 4096 aligned thirds, and returns 0 for a need that does not
// fit a third of that, which the flush reports instead of resizing into a buffer the device refuses.

extern "C" void Test_graphicsStagingCap(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/stagingCap");

	const c::GraphicsDevice *device = c::deviceOf(deviceRef);
	const c::U64 cap = ((device->info.capabilities.maxBufferSize / 3) &~ 4095) * 3;

	c::Test_assert(t, "stagingNull", !c::GraphicsDeviceRef_stagingSizeFor(NULL, 0, 1));
	c::Test_assert(t, "stagingGrows", c::GraphicsDeviceRef_stagingSizeFor(deviceRef, 4 * c::MIBI, c::MIBI) == 11 * c::MIBI);
	c::Test_assert(t, "stagingCapped", c::GraphicsDeviceRef_stagingSizeFor(deviceRef, cap, c::MIBI) == cap);
	c::Test_assert(t, "stagingCappedBig", c::GraphicsDeviceRef_stagingSizeFor(deviceRef, cap / 2 + c::MIBI, cap / 3) == cap);
	c::Test_assert(t, "stagingOverflow", c::GraphicsDeviceRef_stagingSizeFor(deviceRef, c::U64_MAX / 2, c::MIBI) == cap);
	c::Test_assert(t, "stagingFitsThird", c::GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3) == cap);
	c::Test_assert(t, "stagingTooBig", !c::GraphicsDeviceRef_stagingSizeFor(deviceRef, 0, cap / 3 + 1));
}

//GraphicsDevice/stagingShrink: GraphicsDeviceRef_shrinkStagingBuffer shrinks a staging buffer a load grew to three
// regions of 4 MiB doubled until each holds twice the frame's stated need, and stores that size as the floor; it does
// not wait, the old buffer is released once no frame in flight uses it; the test checks this by holding a frame in
// flight over the old buffer, shrinking under it, and then waiting for the frame to clear. It never grows the
// buffer, the largest size asked for stays its floor, and an upload through the shrunk buffer still lands. The
// automatic shrink after 64 quiet frames is checked both ways: the floor keeps a buffer that the peak alone would
// shrink, and a floor below the peak's region lets the shrink follow the peak.

extern "C" void Test_graphicsStagingShrink(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/stagingShrink");

	gfx::Device dev = gfx::Device::share(deviceRef);
	c::GraphicsDevice *device = c::deviceOf(deviceRef);
	const c::Allocator *deviceAlloc = dev.alloc();

	c::Buffer data = c::Buffer_createNull();
	c::ListCommandListRef lists{};
	const c::ListSwapchainRef swapchains{};

	oxc::RefPtr<c::DeviceBuffer> oldRef;
	gfx::DeviceBuffer buffer, after;
	gfx::CommandList list;
	c::CommandListRef *listRaw = nullptr;

	//The floor and the wait are the test's, not the next test's, and a frame left in flight must be done before the
	//references above are released; the guard runs on every return path, the references release themselves

	struct ShrinkCleanup {
		c::GraphicsDevice *device;
		gfx::Device *dev;
		const c::Allocator *alloc;
		c::Buffer *data;
		~ShrinkCleanup() {
			device->stagingFloor = 0;
			(void) dev->wait(nullptr);
			c::Buffer_free(data, alloc);
		}
	} cleanup = { device, &dev, deviceAlloc, &data };

	c::Test_assert(t, "shrinkNull", !c::GraphicsDeviceRef_shrinkStagingBuffer(nullptr, 0, nullptr));
	c::Test_assert(t, "shrinkTooBig", !c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, c::TIBI + 1, nullptr));
	c::Test_assert(t, "shrinkTooBigState", !device->stagingFloor);
	c::Test_assert(t, "shrinkU64Max", !c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, c::U64_MAX, nullptr));

	//The load: a staging buffer of 3 x 64 MiB, then a frame that copies a MiB out of it (on a device that uploads
	// through staging)

	const c::ELockAcquire acq = c::SpinLock_lock(&device->lock, c::U64_MAX);
	const c::Bool grown = acq >= c::ELockAcquire_Success &&
		c::GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 192 * c::MIBI, &t->err);

	if(acq == c::ELockAcquire_Acquired)
		c::SpinLock_unlock(&device->lock);

	if (
		!c::Test_assert(t, "shrinkGrow", grown && c::bufferOf(device->staging)->resource.size == 192 * c::MIBI) ||
		!c::Test_assert(t, "shrinkData", c::Buffer_createEmptyBytes(c::MIBI, deviceAlloc, &data, &t->err)) ||
		!c::Test_assert(t, "shrinkBuffer", dev.createBufferData(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRead, "stagingShrinkBuffer",
			&data, buffer, nullptr, &t->err
		)) ||
		!c::Test_assert(t, "shrinkList", dev.createCommandList(4 * c::KIBI, 4, 4, list, true, &t->err)) ||
		!c::Test_assert(t, "shrinkBegin", list.begin(true, &t->err)) ||
		!c::Test_assert(t, "shrinkEnd", list.end(&t->err)) ||
		!c::Test_assert(t, "shrinkLists", (listRaw = list.handle(),
			c::ListCommandListRef_createRefConst(&listRaw, 1, &lists, &t->err)
		)) ||
		!c::Test_assert(t, "shrinkSubmit", c::GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err))
	)
		return;

	//Let that frame finish first: on a device that uploads through staging it holds the staging buffer in flight too,
	//a reference the rows below do not count. After the wait the hold below is the only frame reference, on any adapter

	if(!c::Test_assert(t, "shrinkLoadWait", dev.wait(&t->err)))
		return;

	oldRef = oxc::RefPtr<c::DeviceBuffer>::share(device->staging);

	//Hold a frame in flight over the old buffer, the way a submit that copies out of it does: reserve a slot in the
	//current frame's in flight set, add the buffer to it, and take the frame's own reference, the three steps
	//submitCommands runs for each resource it records. Under the device lock, as a submit holds it. The old buffer now
	//has three references: the device's, this test's oldRef, and the frame's

	const c::ELockAcquire holdAcq = c::SpinLock_lock(&device->lock, c::U64_MAX);
	const c::Bool held = holdAcq >= c::ELockAcquire_Success &&
		c::GraphicsDevice_reserveInFlight(device, deviceAlloc, &t->err) &&
		c::GraphicsDevice_addInFlight(device, oldRef.handle(), deviceAlloc, &t->err) &&
		c::RefPtr_inc(oldRef.handle());

	if(holdAcq == c::ELockAcquire_Acquired)
		c::SpinLock_unlock(&device->lock);

	//A MiB a frame: 4 MiB regions. The shrink row also carries the hold: without a frame in flight the release rows
	//below have nothing to check, so it fails here rather than the test passing without having checked them

	if(!c::Test_assert(t, "shrink", held && c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, c::MIBI, &t->err)))
		return;

	c::Test_assert(t, "shrinkSize", c::bufferOf(device->staging)->resource.size == 12 * c::MIBI);

	//The shrink swaps in a new buffer and the device drops its reference to the old one, but the frame still holds its
	//own, so the old buffer lives on: this test's oldRef and the frame, two references, no device reference

	c::Test_assert(t, "shrinkNewBuffer", device->staging != oldRef.handle());
	c::Test_assert(t, "shrinkReleasedInFlight", c::AtomicI64_load(&oldRef.handle()->refCount) == 2);

	//The wait clears every frame, releasing the frame's reference; only this test's oldRef is left

	c::Test_assert(t, "shrinkReleasedWait", dev.wait(&t->err));
	c::Test_assert(t, "shrinkReleasedOut", c::AtomicI64_load(&oldRef.handle()->refCount) == 1);

	c::Test_assert(t, "shrinkCounters", !device->stagingQuietFrames && !device->stagingPeakKiB);

	//A byte a frame still maps to the 4 MiB minimum region, and the floor it settled on stays

	c::Test_assert(t, "shrinkOne", c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 1, &t->err));
	c::Test_assert(t, "shrinkOneFloor", device->stagingFloor == 4 * c::MIBI);

	//Never grows; the largest need stays the floor (10 MiB a frame: 32 MiB regions), also for a later smaller call

	c::Test_assert(t, "shrinkNoGrow", c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 10 * c::MIBI, &t->err));
	c::Test_assert(t, "shrinkNoGrowSize", c::bufferOf(device->staging)->resource.size == 12 * c::MIBI);
	c::Test_assert(t, "shrinkFloor", device->stagingFloor == 32 * c::MIBI);
	c::Test_assert(t, "shrinkFloorKept", c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 0, &t->err));
	c::Test_assert(t, "shrinkFloorKeptSize", device->stagingFloor == 32 * c::MIBI);

	//An upload through the shrunk buffer (the first buffer took the data's bytes)

	if (
		!c::Test_assert(t, "shrinkAfterData", c::Buffer_createEmptyBytes(c::MIBI, deviceAlloc, &data, &t->err)) ||
		!c::Test_assert(t, "shrinkAfterBuffer", dev.createBufferData(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRead, "stagingShrinkBuffer",
			&data, after, nullptr, &t->err
		)) ||
		!c::Test_assert(t, "shrinkAfterBegin", list.begin(true, &t->err)) ||
		!c::Test_assert(t, "shrinkAfterEnd", list.end(&t->err)) ||
		!c::Test_assert(t, "shrinkAfterSubmit", c::GraphicsDeviceRef_submitCommands(
			deviceRef, &lists, &swapchains, 0, 0, &t->err
		)) ||
		!c::Test_assert(t, "shrinkAfterWait", dev.wait(&t->err))
	)
		return;

	c::Test_assert(t, "shrinkAfterSize", c::bufferOf(device->staging)->resource.size == 12 * c::MIBI);

	//The limit itself: TIBI passes the > TIBI check, and e_rr stays nullptr through the success. The 2 TiB regions
	//are far above the buffer, so nothing resizes and the floor just moves up

	c::Test_assert(t, "shrinkLimitNoRR", c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, c::TIBI, nullptr));
	c::Test_assert(t, "shrinkLimitSize", c::bufferOf(device->staging)->resource.size == 12 * c::MIBI);
	c::Test_assert(t, "shrinkLimitFloor", device->stagingFloor == 2 * c::TIBI);

	//The automatic shrink: after 64 quiet frames the device shrinks staging to the window peak's region, but never
	// below the floor. A fresh floor starts at 0 (the row above settled on 2 TiB, which would hold the buffer for
	// good), and the buffer grows back to 192 MiB

	device->stagingFloor = 0;

	const c::ELockAcquire autoAcq = c::SpinLock_lock(&device->lock, c::U64_MAX);
	const c::Bool autoLocked = autoAcq >= c::ELockAcquire_Success;
	const c::Bool autoGrown = autoLocked && c::GraphicsDeviceRef_resizeStagingBuffer(deviceRef, 192 * c::MIBI, &t->err);

	if(autoAcq == c::ELockAcquire_Acquired)
		c::SpinLock_unlock(&device->lock);

	if(!c::Test_assert(t, "shrinkAutoGrow", autoGrown && c::bufferOf(device->staging)->resource.size == 192 * c::MIBI))
		return;

	//Ten MiB a frame: 32 MiB regions, so the buffer becomes three of them (96 MiB) and the floor is 32 MiB

	if(!c::Test_assert(t, "shrinkAutoCall", c::GraphicsDeviceRef_shrinkStagingBuffer(deviceRef, 10 * c::MIBI, &t->err)))
		return;

	c::Test_assert(t, "shrinkAutoFloor", device->stagingFloor == 32 * c::MIBI);
	c::Test_assert(t, "shrinkAutoShrunk", c::bufferOf(device->staging)->resource.size == 96 * c::MIBI);

	//70 quiet empty frames: the 64th would shrink to the 4 MiB region the window's peak (no uploads here) asks for,
	// but the floor holds the buffer at 96 MiB

	c::Bool autoOk = true;

	for(c::U64 i = 0; autoOk && i < 70; ++i)
		autoOk = c::GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err);

	autoOk = c::Test_assert(t, "shrinkAutoFrames", autoOk);
	autoOk = autoOk && c::Test_assert(t, "shrinkAutoWait", dev.wait(&t->err));

	c::Test_assert(t, "shrinkAutoKept", autoOk && c::bufferOf(device->staging)->resource.size == 96 * c::MIBI);

	//The other direction: a floor below what the peak needs, and the automatic shrink follows the peak. The API only
	// raises the floor, so a smaller one is written directly; an upload over a quarter of the buffer would go through
	// a temporary one and note its bytes to the peak, which GraphicsDevice_noteStagingBypass does here (on lavapipe
	// the CPU writes buffers in place, so no upload notes one)

	device->stagingFloor = 4 * c::MIBI;

	c::GraphicsDevice_noteStagingBypass(device, 4 * c::MIBI);

	autoOk = true;

	for(c::U64 i = 0; autoOk && i < 70; ++i)
		autoOk = c::GraphicsDeviceRef_submitCommands(deviceRef, &lists, &swapchains, 0, 0, &t->err);

	autoOk = c::Test_assert(t, "shrinkAutoPeakFrames", autoOk);
	autoOk = autoOk && c::Test_assert(t, "shrinkAutoPeakWait", dev.wait(&t->err));

	//Four MiB a frame's peak: 8 MiB regions, above the 4 MiB floor, so the 96 MiB buffer shrinks to three of them

	c::Test_assert(t, "shrinkAutoFollowsPeak", autoOk && c::bufferOf(device->staging)->resource.size == 24 * c::MIBI);
}
