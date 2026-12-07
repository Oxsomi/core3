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

//GraphicsDevice/smallDedicated: buffers smaller than the driver's alignment get a block of their own

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/buffer.h"
	#include "graphics/generic/device_allocator.h"
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc;
using namespace oxc::gfx;
using namespace oxc::c;

namespace {

	constexpr U64 smallSizes[3] = { 1, 4, 16 };
	constexpr const C8 *smallNames[3] = { "smallDedicated1", "smallDedicated4", "smallDedicated16" };
	constexpr const C8 *smallPlainNames[3] = { "smallPlain1", "smallPlain4", "smallPlain16" };

	U8 smallByte(U32 seed, U64 i) noexcept {
		return (U8) ((i * 131u) ^ seed);
	}

	const DeviceMemoryBlock &smallBlock(Device &dev, const gfx::DeviceBuffer &buffer) {
		return deviceOf(dev.handle())->allocator.blocks.ptr[buffer.data()->resource.blockId];
	}
}

extern "C" void Test_graphicsSmallDedicated(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/smallDedicated");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	for(U64 s = 0; s < 3; ++s) {

		const U64 bytes = smallSizes[s];
		const U32 seed = 0x5A11CE00u + (U32) s;
		const C8 *name = smallNames[s];

		//The dedicated leg: a HostMemoryRead buffer gets a block of its own and its bytes come back through the CPU view

		{
			c::Buffer data = Buffer_createNull();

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

			if(!Test_assert(t, name, created))
				continue;

			Test_assert(t, "smallDedicatedBlock", smallBlock(dev, buffer).isDedicated);

			//The submit carries no command list: the queued upload is pending data, which an empty submit moves

			if(
				!Test_assert(t, "smallUpload", dev.submit({}, {}, 0, 0, e_rr)) ||
				!Test_assert(t, "smallUploadWait", dev.wait(e_rr))
			)
				return;

			//The CPU view reads the pattern back; a driver without a host cached memory type has no view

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

		//The shared leg: a CPUBacked buffer of the same sizes shares a block

		{
			c::Buffer data = Buffer_createNull();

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
