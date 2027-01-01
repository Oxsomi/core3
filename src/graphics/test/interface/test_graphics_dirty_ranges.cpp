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

//graphics/test/interface/test_graphics_dirty_ranges.cpp
//
//GraphicsDevice/dirtyRanges: markDirty on a range that rounds out to the whole resource.
//A buffer rounds its ranges to 256 bytes and a texture its regions to 4 pixels,
// so a mark inside a small resource covers all of it after rounding.
//The resource then has one full pending copy and later marks are skipped as already covered,
// so that one pending range has to be the whole resource and not the caller's range.
//The buffer is 200 bytes and the texture 4 x 4: two marks far apart are made after one upload,
// the resource is submitted, poisoned and pulled back, and every byte is compared
// (the marked ones with what was written, the rest with what the first upload left).

#include "types/base/lock.hpp"
#include "types/base/thread.hpp"
#include <stdlib.h>
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/time.h"
	#include "types/container/buffer.h"
	#include "types/test/test.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;

namespace {

	template<class Resource>
	struct PendingFree {
		Resource *resource;
		AtomicI64 entered;
		AtomicI64 done;
	};

	template<class Resource>
	void dropLastRef(void *ptr) {
		auto *f = (PendingFree<Resource>*) ptr;
		AtomicI64_store(&f->entered, 1);
		f->resource->release();
		AtomicI64_store(&f->done, 1);
	}

	template<class Resource>
	void checkPendingFree(Test *t, gfx::Device &dev, Resource &resource, const char *row) {

		//The last reference must be released on a worker.
		#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
			Test_print(t, "Web without pthreads, skipping the pending free lock order check");
			return;
		#endif

		GraphicsDevice *device = deviceOf(dev.handle());
		auto *data = resource.data();
		PendingFree<Resource> pending{ &resource, {}, {} };
		oxc::Thread worker;

		const ELockAcquire acq = SpinLock_lock(&device->lock, 5 * SECOND);

		if(!Test_assert(t, "pendingFreeDeviceLock", acq == ELockAcquire_Acquired))
			return;

		const Bool started = Test_assert(
			t, "pendingFreeWorker", oxc::Thread::init(worker, dev.alloc(), dropLastRef<Resource>, &pending, &t->err)
		);

		if(started) {
			const Ns enteredDeadline = Time_now() + 10 * SECOND;

			while(!AtomicI64_load(&pending.entered) && Time_now() < enteredDeadline)
				(void) oxc::Thread::sleep(10 * MS);

			if(Test_assert(t, "freeWorkerEntered", AtomicI64_load(&pending.entered))) {
				(void) oxc::Thread::sleep(100 * MS);
				Test_assert(t, row, !AtomicI64_load(&pending.done) && !AtomicI64_load(&data->lock.lockedThreadId));
			}
		}

		SpinLock_unlock(&device->lock);

		if(!started)
			return;

		const Ns deadline = Time_now() + 10 * SECOND;

		while(!AtomicI64_load(&pending.done) && Time_now() < deadline)
			(void) oxc::Thread::sleep(10 * MS);

		if(!Test_assert(t, "freeFinishes", AtomicI64_load(&pending.done)))
			_Exit(1);

		Test_assert(t, "freeJoined", worker.join(&t->err));
	}

	void countDirtyPull(void *resource, void *context) {
		(void) resource;
		++*(oxc::c::U32*) context;
	}
}

extern "C" void Test_graphicsDirtyRanges(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/dirtyRanges");

	gfx::Device dev = gfx::Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	gfx::CommandList emptyList;

	if (
		!c::Test_assert(t, "dirtyList", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr)) ||
		!c::Test_assert(t, "dirtyListBegin", emptyList.begin(true, e_rr)) ||
		!c::Test_assert(t, "dirtyListEnd", emptyList.end(e_rr))
	)
		return;

	//---- The buffer

	{
		gfx::DeviceBuffer buffer;

		if(!c::Test_assert(t, "dirtyBuffer", dev.createBuffer(
			c::EDeviceBufferUsage_None,
			(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderRead | c::EGraphicsResourceFlag_CPUBacked),
			"Dirty range buffer", 200, buffer, nullptr, e_rr
		)))
			return;

		//The first upload: 200 zero bytes

		if(
			!c::Test_assert(t, "dirtyBufferUpload", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) ||
			!c::Test_assert(t, "dirtyBufferUploadWait", dev.wait(e_rr))
		)
			return;

		c::U8 *bytes = buffer.data()->cpuData.ptrNonConst;

		for(c::U32 j = 10; j < 30; ++j)
			bytes[j] = (c::U8) (0xA0 + j);

		for(c::U32 j = 100; j < 120; ++j)
			bytes[j] = (c::U8) (0xB0 + j);

		//Two marks far apart: the first rounds to the whole buffer, the second must still reach the device

		c::U32 pulled = 0;

		const c::Bool marked =
			c::Test_assert(t, "dirtyMarkFirst", buffer.markDirty(10, 20, e_rr)) &&
			c::Test_assert(t, "dirtyMarkSecond", buffer.markDirty(100, 20, e_rr)) &&
			c::Test_assert(t, "dirtyBufferSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) &&
			c::Test_assert(t, "dirtyBufferWait", dev.wait(e_rr));

		for(c::U32 j = 0; j < 200; ++j)
			bytes[j] = 0xCC;

		const c::Bool back =
			marked &&
			c::Test_assert(t, "dirtyBufferPull", buffer.pullRegion(0, 0, countDirtyPull, &pulled, e_rr)) &&
			c::Test_assert(t, "dirtyBufferPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) &&
			c::Test_assert(t, "dirtyBufferPullWait", dev.wait(e_rr));

		c::Bool equal = back && pulled == 1;

		for(c::U32 j = 0; back && j < 200; ++j) {

			c::U8 expected = 0;

			if(j >= 10 && j < 30)
				expected = (c::U8) (0xA0 + j);

			else if(j >= 100 && j < 120)
				expected = (c::U8) (0xB0 + j);

			equal &= buffer.data()->cpuData.ptr[j] == expected;
		}

		c::Test_assert(t, "dirtyBufferFullRange", equal);
	}

	//---- The texture: 4 x 4 pixels, two marks of one pixel each in opposite corners

	{
		gfx::DeviceTexture texture;
		c::Buffer texData = c::Buffer_createNull();

		if(!c::Test_assert(t, "dirtyTexData", c::Buffer_createEmptyBytes(4 * 4 * 4, dev.alloc(), &texData, e_rr)))
			return;

		const c::Bool created = c::Test_assert(t, "dirtyTexture", dev.createTexture(
			c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_CPUBacked, 4, 4, 1,
			"Dirty range texture", &texData, texture, nullptr, e_rr
		));

		c::Buffer_free(&texData, dev.alloc());

		if(!created)
			return;

		if(
			!c::Test_assert(t, "dirtyTextureUpload", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) ||
			!c::Test_assert(t, "dirtyTextureUploadWait", dev.wait(e_rr))
		)
			return;

		c::U32 *pixels = (c::U32*) texture.data()->cpuData.ptrNonConst;
		pixels[0] = 0xAABBCCDDu;
		pixels[3 * 4 + 3] = 0x11223344u;

		c::U32 pulled = 0;

		const c::Bool marked =
			c::Test_assert(t, "dirtyTexMarkFirst", texture.markDirty(0, 0, 0, 1, 1, 1, e_rr)) &&
			c::Test_assert(t, "dirtyTexMarkSecond", texture.markDirty(3, 3, 0, 1, 1, 1, e_rr)) &&
			c::Test_assert(t, "dirtyTexSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) &&
			c::Test_assert(t, "dirtyTexWait", dev.wait(e_rr));

		for(c::U32 j = 0; j < 16; ++j)
			pixels[j] = 0x5C5C5C5Cu;

		const c::Bool back =
			marked &&
			c::Test_assert(t, "dirtyTexPull", texture.pullRegion(0, 0, 0, 4, 4, 1, countDirtyPull, &pulled, e_rr)) &&
			c::Test_assert(t, "dirtyTexPullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) &&
			c::Test_assert(t, "dirtyTexPullWait", dev.wait(e_rr));

		c::Bool equal = back && pulled == 1;

		for(c::U32 j = 0; back && j < 16; ++j) {

			const c::U32 expected = j == 0 ? 0xAABBCCDDu : (j == 15 ? 0x11223344u : 0);
			equal &= ((const c::U32*) texture.data()->cpuData.ptr)[j] == expected;
		}

		c::Test_assert(t, "dirtyTextureFullRange", equal);
	}

	//---- Multi-range disjoint dirty buffer and texture flushes (two separate pendingChanges entries)

	{
		gfx::DeviceBuffer buf;
		U32 pulled = 0;

		if(Test_assert(t, "multiDirtyBuf", dev.createBuffer(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked),
			"MultiBuf", 4096, buf, nullptr, e_rr
		) && dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr))) {
			U8 *b = buf.data()->cpuData.ptrNonConst;

			for(U32 j = 0; j < 64; ++j) { b[j] = (U8) (0x40 + j); b[2048 + j] = (U8) (0x80 + j); }

			Bool ok = buf.markDirty(0, 64, e_rr) && buf.markDirty(2048, 64, e_rr) &&
				dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);

			for(U32 j = 0; j < 4096; ++j) b[j] = 0xCC;

			ok &= buf.pullRegion(0, 0, countDirtyPull, &pulled, e_rr) && dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);
			ok &= pulled == 1;

			for(U32 j = 0; ok && j < 4096; ++j)
				ok &= b[j] == (j < 64 ? (U8) (0x40 + j) : (j >= 2048 && j < 2112 ? (U8) (0x80 + j - 2048) : 0));

			Test_assert(t, "multiDirtyBufRanges", ok);
		}

		gfx::DeviceTexture tex;
		oxc::Buffer texData(*dev.alloc());
		pulled = 0;

		if(Test_assert(t, "multiDirtyTex", texData.createEmptyBytes(16 * 16 * 4, e_rr) && dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_CPUBacked, 16, 16, 1,
			"MultiTex", &texData.handle(), tex, nullptr, e_rr
		) && dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr))) {
			U32 *px = (U32*) tex.data()->cpuData.ptrNonConst;

			for(U32 y = 0; y < 4; ++y)
				for(U32 x = 0; x < 4; ++x) { px[y * 16 + x] = 0xAABBCCDDu; px[(y + 12) * 16 + x + 12] = 0x11223344u; }

			Bool ok = tex.markDirty(0, 0, 0, 4, 4, 1, e_rr) && tex.markDirty(12, 12, 0, 4, 4, 1, e_rr) &&
				dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);

			for(U32 j = 0; j < 256; ++j) px[j] = 0x5C5C5C5Cu;

			ok &= tex.pullRegion(0, 0, 0, 16, 16, 1, countDirtyPull, &pulled, e_rr) &&
				dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr) && pulled == 1;

			for(U32 y = 0; ok && y < 16; ++y)
				for(U32 x = 0; x < 16; ++x)
					ok &= px[y * 16 + x] == ((x < 4 && y < 4) ? 0xAABBCCDDu : (x >= 12 && y >= 12 ? 0x11223344u : 0));

			Test_assert(t, "multiDirtyTexRanges", ok);
		}
	}

	gfx::DeviceBuffer pendingBuffer;
	gfx::DeviceTexture pendingTexture;
	oxc::Buffer pixels(*dev.alloc());

	if(!Test_assert(t, "pendingFreeBuffer", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked),
		"Pending free buffer", 256, pendingBuffer, nullptr, e_rr
	) && pendingBuffer.markDirty(0, 64, e_rr)))
		return;

	checkPendingFree(t, dev, pendingBuffer, "freeKeepsBufferUnlocked");

	if(!Test_assert(t, "pendingFreeTexture", pixels.createEmptyBytes(64, e_rr) && dev.createTexture(
		ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_CPUBacked, 4, 4, 1,
		"Pending free texture", &pixels.handle(), pendingTexture, nullptr, e_rr
	)))
		return;

	checkPendingFree(t, dev, pendingTexture, "freeKeepsTextureUnlocked");
}
