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

//graphics/test/interface/test_graphics_demote_first.cpp
//
//GraphicsDevice/demoteFirst: EGraphicsResourceFlag_DemoteFirst, a device local buffer the OS may demote before the rest.
//Refused, each naming the flag: with CPUAllocatedBit, with CPUReadBit, with HostMemory and HostMemoryRead (through
// createBufferData) and on a texture.
//A buffer with it gets a block of its own whose recorded priority is EDeviceMemoryPriority_Low (demoteDedicated,
// demotePriority), also at a size that would otherwise share a block and at one past the dedicated threshold; two of them
// do not share a block (demoteSeparate). The same buffer without it records Normal and, on a dedicated device, shares a
// block (demoteControlPriority, demoteControlShared).
//demoteControlShared only asserts on a dedicated device; on an integrated or software device (lavapipe) it checks nothing.
//Neither api has a getter, so the priority is what the allocator asked of the api and not what the OS does with it.
//The buffer still works: its upload lands and a pull reads back every byte (demoteReadback).
//Both Vulkan and D3D12 build the block through their allocator; the D3D12 half needs a Windows run.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/container/buffer.h"
	#include "types/test/test.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_allocator.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;

namespace {

	constexpr c::U64 demoteSmallBytes = 4096;
	constexpr c::U64 demoteLargeBytes = (c::U64) 65 << 20;        //Past the 64 MiB dedicated threshold of D3D12

	//The text of the error holds needle

	c::Bool demoteErrorHas(const c::Error &err, const c::C8 *needle) noexcept {

		if(!err.errorStr)
			return false;

		for (c::U64 i = 0; err.errorStr[i]; ++i) {

			c::U64 j = 0;

			while(needle[j] && err.errorStr[i + j] == needle[j])
				++j;

			if(!needle[j])
				return true;
		}

		return false;
	}

	//The block a buffer's memory lives in

	const c::DeviceMemoryBlock &demoteBlock(gfx::Device &dev, const gfx::DeviceBuffer &buffer) {
		return c::deviceOf(dev.handle())->allocator.blocks.ptr[buffer.data()->resource.blockId];
	}

	//A buffer of data with these flags is refused, naming DemoteFirst, and nothing was made

	void demoteRefusedData(c::Test *t, gfx::Device &dev, const c::C8 *name, c::EGraphicsResourceFlag flags) {

		static const c::U32 words[64] = {};
		c::Buffer data = c::Buffer_createRefConst(words, sizeof(words));
		gfx::DeviceBuffer refused;
		c::Error err = c::Error_none();
		const c::Bool created = dev.createBufferData(c::EDeviceBufferUsage_None, flags, name, &data, refused, nullptr, &err);

		c::Test_assert(t, name, !created && !refused.data() && demoteErrorHas(err, "DemoteFirst"));
	}

	//A buffer without data with these flags is refused, naming DemoteFirst

	void demoteRefused(c::Test *t, gfx::Device &dev, const c::C8 *name, c::EGraphicsResourceFlag flags) {

		gfx::DeviceBuffer refused;
		c::Error err = c::Error_none();
		const c::Bool created =
			dev.createBuffer(c::EDeviceBufferUsage_None, flags, name, demoteSmallBytes, refused, nullptr, &err);

		c::Test_assert(t, name, !created && !refused.data() && demoteErrorHas(err, "DemoteFirst"));
	}

	void demotePulled(void *resource, void *context) {
		(void) resource;
		++*(c::U32*) context;
	}

	//Byte i of the readback buffer; a closed form that doesn't come from the code under test

	c::U8 demoteByte(c::U64 i) noexcept {
		return (c::U8) ((i * 7 + 3) % 251);
	}
}

extern "C" void Test_graphicsDemoteFirst(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/demoteFirst");

	gfx::Device dev = gfx::Device::share(deviceRef);
	c::Error *e_rr = &t->err;
	const c::Bool dedicatedDevice = dev.info().type == c::EGraphicsDeviceType_Dedicated;
	const c::EGraphicsResourceFlag shaderRead = c::EGraphicsResourceFlag_ShaderRead;

	const c::EGraphicsResourceFlag demote =
		(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_DemoteFirst | shaderRead);

	//The refusals

	demoteRefused(
		t, dev, "demoteCPUAllocated",
		(c::EGraphicsResourceFlag) (demote | c::EGraphicsResourceFlag_CPUAllocated)
	);

	demoteRefused(
		t, dev, "demoteCPUAllocatedBit",
		(c::EGraphicsResourceFlag) (demote | c::EGraphicsResourceFlag_CPUAllocatedBit)
	);

	demoteRefused(t, dev, "demoteCPURead", (c::EGraphicsResourceFlag) (demote | c::EGraphicsResourceFlag_CPUReadBit));

	demoteRefusedData(
		t, dev, "demoteHostMemory", (c::EGraphicsResourceFlag) (demote | c::EGraphicsResourceFlag_HostMemory)
	);

	demoteRefusedData(
		t, dev, "demoteHostMemoryRead", (c::EGraphicsResourceFlag) (demote | c::EGraphicsResourceFlag_HostMemoryRead)
	);

	{
		c::U32 texels[16] = {};
		c::Buffer texelRef = c::Buffer_createRefConst(texels, sizeof(texels));
		gfx::DeviceTexture texture;
		c::Error err = c::Error_none();

		const c::Bool created = dev.createTexture(
			c::ETextureType_2D, c::ETextureFormatId_RGBA8, demote, 4, 4, 1, "demoteTexture", &texelRef, texture, nullptr, &err
		);

		c::Test_assert(t, "demoteTexture", !created && !texture.data() && demoteErrorHas(err, "DemoteFirst"));
	}

	//The buffer with the flag: a block of its own at the low priority, whatever its size, with the data at its start

	const c::U64 sizes[2] = { demoteSmallBytes, demoteLargeBytes };
	const c::C8 *names[2] = { "demoteSmall", "demoteLarge" };

	for(c::U32 i = 0; i < 2; ++i) {

		gfx::DeviceBuffer buffer;

		if(!c::Test_assert(t, names[i], dev.createBuffer(
			c::EDeviceBufferUsage_None, demote, names[i], sizes[i], buffer, nullptr, e_rr
		)))
			continue;

		const c::DeviceMemoryBlock &block = demoteBlock(dev, buffer);
		c::Test_assert(t, "demoteDedicated", block.isDedicated && block.isActive);
		c::Test_assert(t, "demotePriority", block.priority == c::EDeviceMemoryPriority_Low);
		c::Test_assert(t, "demoteOffset", buffer.data()->resource.blockOffset == 0);
	}

	//Two of them never share a block, and neither shares with a buffer without the flag

	{
		gfx::DeviceBuffer first, second, control;

		if (
			c::Test_assert(t, "demoteFirstA", dev.createBuffer(
				c::EDeviceBufferUsage_None, demote, "demoteFirstA", demoteSmallBytes, first, nullptr, e_rr
			)) &&
			c::Test_assert(t, "demoteSecondA", dev.createBuffer(
				c::EDeviceBufferUsage_None, demote, "demoteSecondA", demoteSmallBytes, second, nullptr, e_rr
			)) &&
			c::Test_assert(t, "demoteControl", dev.createBuffer(
				c::EDeviceBufferUsage_None, shaderRead, "demoteControl", demoteSmallBytes, control, nullptr, e_rr
			))
		) {

			const c::U32 firstId = first.data()->resource.blockId;
			const c::U32 secondId = second.data()->resource.blockId;
			const c::U32 controlId = control.data()->resource.blockId;

			c::Test_assert(t, "demoteSeparate", firstId != secondId && firstId != controlId && secondId != controlId);

			c::Test_assert(t, "demoteControlPriority", demoteBlock(dev, control).priority == c::EDeviceMemoryPriority_Normal);

			c::Test_assert(
				t, "demoteControlShared", !dedicatedDevice || !demoteBlock(dev, control).isDedicated
			);
		}
	}

	//Upload and readback through a buffer with the flag

	{
		gfx::CommandList emptyList;
		gfx::DeviceBuffer buffer;
		c::Buffer data = c::Buffer_createNull();

		if (
			!c::Test_assert(t, "demoteList", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr)) ||
			!c::Test_assert(t, "demoteListBegin", emptyList.begin(true, e_rr)) ||
			!c::Test_assert(t, "demoteListEnd", emptyList.end(e_rr)) ||
			!c::Test_assert(t, "demoteData", c::Buffer_createUninitializedBytes(demoteSmallBytes, dev.alloc(), &data, e_rr))
		)
			return;

		for(c::U64 i = 0; i < demoteSmallBytes; ++i)
			data.ptrNonConst[i] = demoteByte(i);

		const c::Bool created = dev.createBufferData(
			c::EDeviceBufferUsage_None, (c::EGraphicsResourceFlag) (demote | c::EGraphicsResourceFlag_CPUBacked),
			"demoteReadback", &data, buffer, nullptr, e_rr
		);

		if(!created)
			c::Buffer_free(&data, dev.alloc());

		if(!c::Test_assert(t, "demoteReadbackCreate", created))
			return;

		c::Test_assert(t, "demoteReadbackPriority", demoteBlock(dev, buffer).priority == c::EDeviceMemoryPriority_Low);

		if(
			!c::Test_assert(t, "demoteUpload", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) ||
			!c::Test_assert(t, "demoteUploadWait", dev.wait(e_rr))
		)
			return;

		c::U8 *bytes = buffer.data()->cpuData.ptrNonConst;

		for(c::U64 i = 0; i < demoteSmallBytes; ++i)
			bytes[i] = 0xCC;

		c::U32 pulled = 0;
		c::Test_assert(t, "demotePull", buffer.pullRegion(0, 0, demotePulled, &pulled, e_rr));

		if(
			!c::Test_assert(t, "demotePullSubmit", dev.submit({ &emptyList }, {}, 0, 0, e_rr)) ||
			!c::Test_assert(t, "demotePullWait", dev.wait(e_rr))
		)
			return;

		c::Bool equal = true;

		for(c::U64 i = 0; i < demoteSmallBytes; ++i)
			equal &= buffer.data()->cpuData.ptr[i] == demoteByte(i);

		c::Test_assert(t, "demoteReadback", equal && pulled == 1);
	}
}
