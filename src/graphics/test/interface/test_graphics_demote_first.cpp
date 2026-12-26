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

//GraphicsDevice/demoteFirst: the DemoteFirst flag on buffers and app-created textures: refusals, block, priority, data.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/base/atomic.h"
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
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	constexpr U64 demoteSmallBytes = 4096;
	constexpr U64 demoteLargeBytes = (U64) 65 << 20;        //Past the 64 MiB dedicated threshold of D3D12

	//The error is the refusal with these three values; the debugging text is never read here

	Bool demoteErrorIs(const Error &err, EGenericError kind, U32 paramId, U32 subId) noexcept {
		return err.genericError == kind && err.paramId == paramId && err.errorSubId == subId;
	}

	//The block a resource's memory lives in

	const DeviceMemoryBlock &demoteBlockId(Device &dev, U32 blockId) {
		return deviceOf(dev.handle())->allocator.blocks.ptr[blockId];
	}

	const DeviceMemoryBlock &demoteBlock(Device &dev, const gfx::DeviceBuffer &buffer) {
		return demoteBlockId(dev, buffer.data()->resource.blockId);
	}

	//A buffer of data with these flags is refused with the DemoteFirst refusal, and nothing was made

	void demoteRefusedData(Test *t, Device &dev, const C8 *name, EGraphicsResourceFlag flags) {

		static const U32 words[64] = {};
		auto data = Buffer_createRefConst(words, sizeof(words));
		gfx::DeviceBuffer refused;
		Error err = Error_none();
		const Bool created = dev.createBufferData(EDeviceBufferUsage_None, flags, name, &data, refused, nullptr, &err);

		Test_assert(t, name, !created && !refused.data() && demoteErrorIs(err, EGenericError_InvalidState, 0, 6));
	}

	//A buffer without data with these flags is refused with the DemoteFirst refusal

	void demoteRefused(Test *t, Device &dev, const C8 *name, EGraphicsResourceFlag flags) {

		gfx::DeviceBuffer refused;
		Error err = Error_none();
		const Bool created =
			dev.createBuffer(EDeviceBufferUsage_None, flags, name, demoteSmallBytes, refused, nullptr, &err);

		Test_assert(t, name, !created && !refused.data() && demoteErrorIs(err, EGenericError_InvalidState, 0, 6));
	}

	//A 4x4 texture of data with these flags is refused with the texture DemoteFirst CPU refusal

	void demoteTextureRefused(Test *t, Device &dev, const C8 *name, EGraphicsResourceFlag flags) {

		static const U32 texels[16] = {};
		auto texelRef = Buffer_createRefConst(texels, sizeof(texels));
		gfx::DeviceTexture refused;
		Error err = Error_none();

		const Bool created = dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, flags, 4, 4, 1, name, &texelRef, refused, nullptr, &err
		);

		Test_assert(
			t, name, !created && !refused.data() && demoteErrorIs(err, EGenericError_InvalidParameter, 1, 3)
		);
	}

	void demotePulled(void *resource, void *context) {
		(void) resource;
		++*(U32*) context;
	}

	//Byte i of the readback buffer; a closed form that doesn't come from the code under test

	U8 demoteByte(U64 i) noexcept {
		return (U8) ((i * 7 + 3) % 251);
	}

	void internalRenderRefused(
		Test *t, oxc::gfx::Device &dev, const C8 *name, EGraphicsResourceFlag flags, U32 paramId, U32 subId
	) {

		oxc::gfx::RenderTexture refused;
		Error err = Error_none();
		const Bool created = dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, flags, name, refused, EMSAASamples_Off, nullptr, &err
		);

		Test_assert(t, name, !created);
		Test_assert(t, name, !refused.data());
		Test_assert(t, name, demoteErrorIs(err, EGenericError_InvalidParameter, paramId, subId));
	}

	void internalTextureRefused(
		Test *t, oxc::gfx::Device &dev, const C8 *name, EGraphicsResourceFlag flags, U32 paramId, U32 subId
	) {

		static const U32 texels[16] = {};
		auto texelRef = Buffer_createRefConst(texels, sizeof(texels));
		oxc::gfx::DeviceTexture refused;
		Error err = Error_none();
		const Bool created = dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, flags, 4, 4, 1, name, &texelRef, refused, nullptr, &err
		);

		Test_assert(t, name, !created);
		Test_assert(t, name, !refused.data());
		Test_assert(t, name, demoteErrorIs(err, EGenericError_InvalidParameter, paramId, subId));
	}

	void internalBufferRefused(
		Test *t, oxc::gfx::Device &dev, const C8 *name, EGraphicsResourceFlag flags, U32 paramId, U32 subId
	) {

		oxc::gfx::DeviceBuffer refused;
		Error err = Error_none();
		const Bool created = dev.createBuffer(EDeviceBufferUsage_None, flags, name, 4096, refused, nullptr, &err);

		Test_assert(t, name, !created);
		Test_assert(t, name, !refused.data());
		Test_assert(t, name, demoteErrorIs(err, EGenericError_InvalidParameter, paramId, subId));
	}

	//The internal flags are refused by the public creators before anything is allocated or referenced

	void internalFlagRefusals(Test *t, GraphicsDeviceRef *deviceRef) {

		Test_setModule(t, "GraphicsDevice/internalResourceFlags");

		oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
		const I64 refCountBefore = AtomicI64_load(&dev.handle()->refCount);
		internalRenderRefused(t, dev, "internalRenderWeak", EGraphicsResourceFlag_InternalWeakDeviceRef, 6, 1);
		const I64 refCountAfter = AtomicI64_load(&dev.handle()->refCount);
		Test_assert(t, "internalRenderWeakNoDeviceRefLeak", refCountBefore == refCountAfter);

		internalRenderRefused(t, dev, "internalRenderOwns", EGraphicsResourceFlag_InternalOwnsImages, 6, 2);
		internalTextureRefused(t, dev, "internalTextureWeak", EGraphicsResourceFlag_InternalWeakDeviceRef, 3, 1);
		internalTextureRefused(t, dev, "internalTextureOwns", EGraphicsResourceFlag_InternalOwnsImages, 3, 2);
		internalBufferRefused(t, dev, "internalBufferOwns", EGraphicsResourceFlag_InternalOwnsImages, 2, 7);
	}
}

extern "C" void Test_graphicsDemoteFirst(Test *t, GraphicsDeviceRef *deviceRef) {

	internalFlagRefusals(t, deviceRef);

	Test_setModule(t, "GraphicsDevice/demoteFirst");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;
	const Bool dedicatedDevice = dev.info().type == EGraphicsDeviceType_Dedicated;
	const EGraphicsResourceFlag shaderRead = EGraphicsResourceFlag_ShaderRead;

	const EGraphicsResourceFlag demote = (EGraphicsResourceFlag) (EGraphicsResourceFlag_DemoteFirst | shaderRead);

	//The refusals: the three error values, not the text

	demoteRefused(
		t, dev, "demoteCPUAllocated",
		(EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_CPUAllocated)
	);

	demoteRefused(
		t, dev, "demoteCPUAllocatedBit",
		(EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_CPUAllocatedBit)
	);

	demoteRefused(t, dev, "demoteCPURead", (EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_CPUReadBit));

	demoteRefusedData(
		t, dev, "demoteHostMemory", (EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_HostMemory)
	);

	demoteRefusedData(
		t, dev, "demoteHostMemoryRead", (EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_HostMemoryRead)
	);

	demoteTextureRefused(
		t, dev, "demoteTextureCPUAllocated", (EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_CPUAllocatedBit)
	);

	demoteTextureRefused(
		t, dev, "demoteTextureCPURead", (EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_CPUReadBit)
	);

	//The buffer with the flag: a block of its own at the low priority, whatever its size, with the data at its start

	const U64 sizes[2] = { demoteSmallBytes, demoteLargeBytes };
	const C8 *names[2] = { "demoteSmall", "demoteLarge" };

	for(U32 i = 0; i < 2; ++i) {

		gfx::DeviceBuffer buffer;

		if(!Test_assert(t, names[i], dev.createBuffer(
			EDeviceBufferUsage_None, demote, names[i], sizes[i], buffer, nullptr, e_rr
		)))
			continue;

		const DeviceMemoryBlock &block = demoteBlock(dev, buffer);
		Test_assert(t, "demoteDedicated", block.isDedicated && block.isActive);
		Test_assert(t, "demotePriority", block.priority == EDeviceMemoryPriority_Low);
		Test_assert(t, "demoteOffset", buffer.data()->resource.blockOffset == 0);
	}

	//The textures with the flag: the same block of their own at the same low priority

	{
		U32 texels[16] = {};
		auto texelRef = Buffer_createRefConst(texels, sizeof(texels));
		gfx::DeviceTexture texture;

		if(Test_assert(t, "demoteTextureDevice", dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, demote, 4, 4, 1, "demoteTextureDevice",
			&texelRef, texture, nullptr, e_rr
		))) {

			const DeviceMemoryBlock &block = demoteBlockId(dev, texture.data()->base.resource.blockId);

			Test_assert(t, "demoteTextureDedicated", block.isDedicated && block.isActive);
			Test_assert(t, "demoteTexturePriority", block.priority == EDeviceMemoryPriority_Low);
			Test_assert(t, "demoteTextureOffset", texture.data()->base.resource.blockOffset == 0);
		}
	}

	{
		gfx::RenderTexture texture;

		if(Test_assert(t, "demoteTextureRender", dev.createRenderTexture(
			4, 4, ETextureFormatId_RGBA8, demote, "demoteTextureRender", texture, EMSAASamples_Off, nullptr, e_rr
		))) {

			const DeviceMemoryBlock &block = demoteBlockId(dev, texture.data()->resource.blockId);

			Test_assert(t, "demoteTextureRenderDedicated", block.isDedicated && block.isActive);
			Test_assert(t, "demoteTextureRenderPriority", block.priority == EDeviceMemoryPriority_Low);
			Test_assert(t, "demoteTextureRenderOffset", texture.data()->resource.blockOffset == 0);
		}
	}

	//Two of them never share a block, and neither shares with a buffer without the flag. demoteControlShared checks
	//nothing on a device without dedicated memory (lavapipe)

	{
		gfx::DeviceBuffer first, second, control;

		if (
			Test_assert(t, "demoteFirstA", dev.createBuffer(
				EDeviceBufferUsage_None, demote, "demoteFirstA", demoteSmallBytes, first, nullptr, e_rr
			)) &&
			Test_assert(t, "demoteSecondA", dev.createBuffer(
				EDeviceBufferUsage_None, demote, "demoteSecondA", demoteSmallBytes, second, nullptr, e_rr
			)) &&
			Test_assert(t, "demoteControl", dev.createBuffer(
				EDeviceBufferUsage_None, shaderRead, "demoteControl", demoteSmallBytes, control, nullptr, e_rr
			))
		) {

			const U32 firstId = first.data()->resource.blockId;
			const U32 secondId = second.data()->resource.blockId;
			const U32 controlId = control.data()->resource.blockId;

			Test_assert(t, "demoteSeparate", firstId != secondId && firstId != controlId && secondId != controlId);

			Test_assert(t, "demoteControlPriority", demoteBlock(dev, control).priority == EDeviceMemoryPriority_Normal);

			Test_assert(
				t, "demoteControlShared", !dedicatedDevice || !demoteBlock(dev, control).isDedicated
			);
		}
	}

	//The same textures without the flag record Normal

	{
		U32 texels[16] = {};
		auto texelRef = Buffer_createRefConst(texels, sizeof(texels));
		gfx::DeviceTexture controlTexture;
		gfx::RenderTexture controlRender;

		if (
			Test_assert(t, "demoteControlTexture", dev.createTexture(
				ETextureType_2D, ETextureFormatId_RGBA8, shaderRead, 4, 4, 1, "demoteControlTexture",
				&texelRef, controlTexture, nullptr, e_rr
			)) &&
			Test_assert(t, "demoteControlRender", dev.createRenderTexture(
				4, 4, ETextureFormatId_RGBA8, shaderRead, "demoteControlRender", controlRender, EMSAASamples_Off,
				nullptr, e_rr
			))
		) {

			Test_assert(
				t, "demoteControlTexturePriority",
				demoteBlockId(dev, controlTexture.data()->base.resource.blockId).priority == EDeviceMemoryPriority_Normal
			);

			Test_assert(
				t, "demoteControlRenderPriority",
				demoteBlockId(dev, controlRender.data()->resource.blockId).priority == EDeviceMemoryPriority_Normal
			);
		}
	}

	//Upload and readback through a buffer with the flag

	{
		gfx::DeviceBuffer buffer;
		auto data = Buffer_createNull();

		if(!Test_assert(t, "demoteData", Buffer_createUninitializedBytes(demoteSmallBytes, dev.alloc(), &data, e_rr)))
			return;

		for(U64 i = 0; i < demoteSmallBytes; ++i)
			data.ptrNonConst[i] = demoteByte(i);

		const Bool created = dev.createBufferData(
			EDeviceBufferUsage_None, (EGraphicsResourceFlag) (demote | EGraphicsResourceFlag_CPUBacked),
			"demoteReadback", &data, buffer, nullptr, e_rr
		);

		if(!created)
			Buffer_free(&data, dev.alloc());

		if(!Test_assert(t, "demoteReadbackCreate", created))
			return;

		Test_assert(t, "demoteReadbackPriority", demoteBlock(dev, buffer).priority == EDeviceMemoryPriority_Low);

		//The submits carry no command list: the device still holds the upload and the pull as pending data,
		//which is all an empty submit moves

		if(
			!Test_assert(t, "demoteUpload", dev.submit({}, {}, 0, 0, e_rr)) ||
			!Test_assert(t, "demoteUploadWait", dev.wait(e_rr))
		)
			return;

		U8 *bytes = buffer.data()->cpuData.ptrNonConst;

		for(U64 i = 0; i < demoteSmallBytes; ++i)
			bytes[i] = 0xCC;

		U32 pulled = 0;
		Test_assert(t, "demotePull", buffer.pullRegion(0, 0, demotePulled, &pulled, e_rr));

		if(
			!Test_assert(t, "demotePullSubmit", dev.submit({}, {}, 0, 0, e_rr)) ||
			!Test_assert(t, "demotePullWait", dev.wait(e_rr))
		)
			return;

		Bool equal = true;

		for(U64 i = 0; i < demoteSmallBytes; ++i)
			equal &= buffer.data()->cpuData.ptr[i] == demoteByte(i);

		Test_assert(t, "demoteReadback", equal && pulled == 1);
	}
}
