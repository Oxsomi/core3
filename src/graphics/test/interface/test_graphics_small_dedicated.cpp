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

//graphics/test/interface/test_graphics_small_dedicated.cpp
//
//GraphicsDevice/smallDedicated: a dedicated block never asks for more alignment than its own size.
//A driver can ask a 16 byte buffer for an alignment past its size (lavapipe and Intel ANV ask 64). The first allocation
//of a block sits at offset 0, so the alignment is capped to the block (vk_allocator.c and dx_allocator.c).
//HostMemoryRead buffers of 1, 4 and 16 bytes get a block of their own; without the cap their create fails on lavapipe.
//CPUBacked buffers of the same sizes share a block, so the cap never applies to them.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/container/buffer.h"
	#include "graphics/generic/device_allocator.h"
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc;

namespace {

	//The smallest buffers the API takes, in bytes. Each is allocated rounded to 4 (DeviceBuffer_allocSize), so the
	//dedicated blocks are 4, 4 and 16 bytes against the alignment of 64 the probe measured on lavapipe
	constexpr c::U64 smallSizes[3] = { 1, 4, 16 };

	//The name of each size, so a failure says which buffer it is
	constexpr const c::C8 *smallNames[3] = { "smallDedicated1", "smallDedicated4", "smallDedicated16" };
	constexpr const c::C8 *smallPlainNames[3] = { "smallPlain1", "smallPlain4", "smallPlain16" };

	//Byte i of the pattern of this seed
	c::U8 smallByte(c::U32 seed, c::U64 i) noexcept {
		return (c::U8) ((i * 131u) ^ seed);
	}

	//The block a buffer's memory lives in
	const c::DeviceMemoryBlock &smallBlock(gfx::Device &dev, const gfx::DeviceBuffer &buffer) {
		return c::deviceOf(dev.handle())->allocator.blocks.ptr[buffer.data()->resource.blockId];
	}
}

extern "C" void Test_graphicsSmallDedicated(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/smallDedicated");

	gfx::Device dev = gfx::Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	//One recorded empty list moves the queued uploads and waits for them
	gfx::CommandList emptyList;

	if (
		!c::Test_assert(t, "emptyListCreate", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr)) ||
		!c::Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr)) ||
		!c::Test_assert(t, "endEmpty", emptyList.end(e_rr))
	)
		return;

	for(c::U64 s = 0; s < 3; ++s) {

		const c::U64 bytes = smallSizes[s];
		const c::U32 seed = 0x5A11CE00u + (c::U32) s;
		const c::C8 *name = smallNames[s];

		//The dedicated leg: a HostMemoryRead buffer of a block of its own, filled through the upload path and read
		//back through the CPU view

		{
			c::Buffer data = c::Buffer_createNull();

			if(!c::Test_assert(t, "smallData", c::Buffer_createUninitializedBytes(bytes, dev.alloc(), &data, &t->err)))
				return;

			c::U8 *pattern = (c::U8*) data.ptrNonConst;

			for(c::U64 i = 0; i < bytes; ++i)
				pattern[i] = smallByte(seed, i);

			gfx::DeviceBuffer buffer;

			const c::Bool created = dev.createBufferData(
				c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_HostMemoryRead, name, &data, buffer, nullptr, e_rr
			);

			c::Buffer_free(&data, dev.alloc());

			//Without the alignment cap this is the assertion that fails: the allocation buffer refuses alignment 64
			//in a dedicated block of 4 or 16 bytes

			if(!c::Test_assert(t, name, created))
				continue;

			c::Test_assert(t, "smallDedicatedBlock", smallBlock(dev, buffer).isDedicated);

			if(!gfxtest::submitAndWait(t, dev, emptyList))
				return;

			//The CPU view reads the pattern back. A driver without a host cached memory type has no view, and the
			//creation and the dedicated block above still prove the fix

			const c::Bool cachedRead = !buffer.data()->resource.hostUncached;

			if(cachedRead) {

				const c::U8 *view = (const c::U8*) buffer.hostMemory();
				c::Bool equal = !!view;

				for(c::U64 i = 0; view && i < bytes; ++i)
					equal &= view[i] == smallByte(seed, i);

				c::Test_assert(t, "smallDedicatedCpuRead", equal);
			}

			else {
				c::Test_assert(t, "smallDedicatedNoView", !buffer.hostMemory());
				c::Test_print(t, "No host cached memory type: the CPU view is absent, skipping the CPU read");
			}
		}

		//The shared leg: a plain CPUBacked buffer of the same sizes shares a block, so the cap never applies to it

		{
			c::Buffer data = c::Buffer_createNull();

			if(!c::Test_assert(t, "smallPlainData", c::Buffer_createUninitializedBytes(bytes, dev.alloc(), &data, &t->err)))
				return;

			c::U8 *pattern = (c::U8*) data.ptrNonConst;

			for(c::U64 i = 0; i < bytes; ++i)
				pattern[i] = smallByte(seed, i);

			gfx::DeviceBuffer buffer;

			const c::Bool created = dev.createBufferData(
				c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_CPUBacked, smallPlainNames[s], &data, buffer,
				nullptr, e_rr
			);

			c::Buffer_free(&data, dev.alloc());

			if(!c::Test_assert(t, "smallPlainCreated", created))
				continue;

			c::Test_assert(t, "smallPlainShared", !smallBlock(dev, buffer).isDedicated);
		}
	}
}
