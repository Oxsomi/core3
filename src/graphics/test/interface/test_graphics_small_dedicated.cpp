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

//GraphicsDevice/smallDedicated: 1, 4 and 16 byte HostMemoryRead buffers each get their own block, with the alignment
// capped to the block's size; CPUBacked buffers of the same sizes share a block.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/container/buffer.h"
	#include "graphics/generic/device_allocator.h"
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc;
using namespace oxc::c;

namespace {

	//The smallest buffers the API takes, in bytes. Each is allocated rounded to 4 (DeviceBuffer_allocSize), so the
	// dedicated blocks are 4, 4 and 16 bytes against the alignment of 64 the probe measured on lavapipe
	constexpr U64 smallSizes[3] = { 1, 4, 16 };

	//The name of each size, so a failure says which buffer it is
	constexpr const C8 *smallNames[3] = { "smallDedicated1", "smallDedicated4", "smallDedicated16" };
	constexpr const C8 *smallPlainNames[3] = { "smallPlain1", "smallPlain4", "smallPlain16" };

	//Byte i of the pattern of this seed
	U8 smallByte(U32 seed, U64 i) noexcept {
		return (U8) ((i * 131u) ^ seed);
	}

	//The block a buffer's memory lives in
	const DeviceMemoryBlock &smallBlock(gfx::Device &dev, const gfx::DeviceBuffer &buffer) {
		return deviceOf(dev.handle())->allocator.blocks.ptr[buffer.data()->resource.blockId];
	}
}

extern "C" void Test_graphicsSmallDedicated(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/smallDedicated");

	gfx::Device dev = gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	//One recorded empty list moves the queued uploads and waits for them
	gfx::CommandList emptyList;

	if (
		!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)) ||
		!Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr)) ||
		!Test_assert(t, "endEmpty", emptyList.end(e_rr))
	)
		return;

	for(U64 s = 0; s < 3; ++s) {

		const U64 bytes = smallSizes[s];
		const U32 seed = 0x5A11CE00u + (U32) s;
		const C8 *name = smallNames[s];

		//The dedicated leg: a HostMemoryRead buffer of a block of its own, filled through the upload path and read
		// back through the CPU view

		{
			oxc::c::Buffer data = Buffer_createNull();

			if(!Test_assert(t, "smallData", Buffer_createUninitializedBytes(bytes, dev.alloc(), &data, &t->err)))
				return;

			U8 *pattern = (U8*) data.ptrNonConst;

			for(U64 i = 0; i < bytes; ++i)
				pattern[i] = smallByte(seed, i);

			gfx::DeviceBuffer buffer;

			const Bool created = dev.createBufferData(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_HostMemoryRead, name, &data, buffer, nullptr, e_rr
			);

			Buffer_free(&data, dev.alloc());

			//Without the alignment cap this is the assertion that fails: the allocation buffer refuses alignment 64
			// in a dedicated block of 4 or 16 bytes

			if(!Test_assert(t, name, created))
				continue;

			Test_assert(t, "smallDedicatedBlock", smallBlock(dev, buffer).isDedicated);

			if(!gfxtest::submitAndWait(t, dev, emptyList))
				return;

			//The CPU view reads the pattern back. A driver without a host cached memory type has no view, and the
			// creation and the dedicated block above still prove the fix

			const Bool cachedRead = !buffer.data()->resource.hostUncached;

			if(cachedRead) {

				const U8 *view = (const U8*) buffer.hostMemory();
				Bool equal = !!view;

				for(U64 i = 0; view && i < bytes; ++i)
					equal &= view[i] == smallByte(seed, i);

				Test_assert(t, "smallDedicatedCpuRead", equal);
			}

			else {
				Test_assert(t, "smallDedicatedNoView", !buffer.hostMemory());
				Test_print(t, "No host cached memory type: the CPU view is absent, skipping the CPU read");
			}
		}

		//The shared leg: a plain CPUBacked buffer of the same sizes shares a block, so the cap never applies to it

		{
			oxc::c::Buffer data = Buffer_createNull();

			if(!Test_assert(t, "smallPlainData", Buffer_createUninitializedBytes(bytes, dev.alloc(), &data, &t->err)))
				return;

			U8 *pattern = (U8*) data.ptrNonConst;

			for(U64 i = 0; i < bytes; ++i)
				pattern[i] = smallByte(seed, i);

			gfx::DeviceBuffer buffer;

			const Bool created = dev.createBufferData(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked, smallPlainNames[s], &data, buffer,
				nullptr, e_rr
			);

			Buffer_free(&data, dev.alloc());

			if(!Test_assert(t, "smallPlainCreated", created))
				continue;

			Test_assert(t, "smallPlainShared", !smallBlock(dev, buffer).isDedicated);
		}
	}
}
