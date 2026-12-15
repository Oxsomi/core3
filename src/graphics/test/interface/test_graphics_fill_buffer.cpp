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

//graphics/test/interface/test_graphics_fill_buffer.cpp
//CommandListRef_fillBuffer: the refusal rows and the GPU round trips of the buffer fill command.

#include "test_graphics_shared.hpp"

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	//Bindless writable as the D3D12 half requires, CPU backed so the pulled bytes land in cpuData
	const EGraphicsResourceFlag fillFlags =
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked);

	//The counting pattern every row starts from, and the word the copy destination is checked against
	const U32 pattern[16] = {
		0xF0000000u, 0xF0000001u, 0xF0000002u, 0xF0000003u, 0xF0000004u, 0xF0000005u, 0xF0000006u, 0xF0000007u,
		0xF0000008u, 0xF0000009u, 0xF000000Au, 0xF000000Bu, 0xF000000Cu, 0xF000000Du, 0xF000000Eu, 0xF000000Fu
	};

	void pullCount(void *, void *context) {
		++*(U32*) context;
	}

	//One refusal row: scoped false records outside any scope through the C function, twice fills once first
	const struct FillRefusal {
		const C8 *name;
		U64 offset, length;
		EGenericError kind;
		U32 paramId, subId;
		EGraphicsResourceFlag flags;
		Bool scoped, twice;
	} refused[] = {
		{ "fillUnalignedOffset", 2, 16, EGenericError_InvalidParameter, 2, 0, fillFlags, true, false },
		{ "fillUnalignedLength", 0, 6, EGenericError_InvalidParameter, 3, 3, fillFlags, true, false },
		{ "fillOffsetPastEnd", 68, 16, EGenericError_OutOfBounds, 2, 0, fillFlags, true, false },
		{ "fillLengthPastEnd", 32, 36, EGenericError_OutOfBounds, 3, 0, fillFlags, true, false },
		{ "fillZeroAtEnd", 64, 0, EGenericError_InvalidParameter, 3, 1, fillFlags, true, false },
		{ "fillNotBindless", 0, 16, EGenericError_InvalidParameter, 1, 3, EGraphicsResourceFlag_ShaderWrite, true, false },
		{ "fillOutsideScope", 0, 16, EGenericError_InvalidOperation, 0, 0, fillFlags, false, false },
		{ "fillTwiceSameScope", 16, 16, EGenericError_InvalidOperation, 0, 5, fillFlags, true, true }
	};

	//The same refusal shape with a buffer routed into a table of its own, run with that table below
	const FillRefusal foreign = { "fillForeignTable", 0, 16, EGenericError_InvalidParameter, 1, 4, fillFlags, true, false };

	//A refused recording is invalidated, which can then be neither ended nor begun again
	Bool fillRefused(Test *t, Device &dev, const FillRefusal &r, const gfx::DescriptorTable *table = nullptr) {

		gfx::DeviceBuffer buffer;
		gfx::CommandList list;
		Error err = Error_none();
		auto ok = dev.createBuffer(EDeviceBufferUsage_None, r.flags, "Fill refusal", 64, buffer, table, &t->err);

		if(!Test_assert(t, "refusalBuffer", ok))
			return false;

		if(!Test_assert(t, "refusalList", dev.createCommandList(4 * KIBI, 16, 16, list, true, &t->err)))
			return false;

		Test_assert(t, "refusalBegin", list.begin(true, &t->err));

		if(r.scoped) {
			gfx::CommandScope scope = list.scope({}, 1, {}, &t->err);

			if(r.twice)
				Test_assert(t, "twiceFirst", scope.fillBuffer(buffer, 0, 16, 0x11111111u, &t->err));

			Test_assert(t, r.name, !scope.fillBuffer(buffer, r.offset, r.length, 0xA5A5A5A5u, &err) &&
				err.genericError == r.kind && err.paramId == r.paramId && err.errorSubId == r.subId
			);
		}
		else
			Test_assert(t, r.name, !CommandListRef_fillBuffer(
				list.handle(), buffer.handle(), r.offset, r.length, 0xA5A5A5A5u, &err
			) && err.genericError == r.kind && err.paramId == r.paramId && err.errorSubId == r.subId);

		(void) list.end(nullptr);
		return true;
	}

	//A bindless writable table of its own: one writable byte address binding on its own heap and layout
	Bool fillTargets(
		Test *t, Device &dev, gfx::DescriptorHeap &heap, gfx::DescriptorLayout &layout, gfx::DescriptorTable &table
	) {

		DescriptorBinding binding{};
		binding.registerType = (EGfxRegisterType) (EGfxRegisterType_ByteAddressBuffer | EGfxRegisterType_IsWrite);
		binding.count = 4;
		binding.visibility = 1 << EGfxPipelineStage_Compute;

		CharString names[1] = { name("fillTargets") };

		DescriptorLayoutInfo layoutInfo{};
		layoutInfo.flags = EDescriptorLayoutFlags_AllowBindlessOnArrays;

		if(!Test_assert(t, "targetsBindingsRef",
			ListDescriptorBinding_createRefConst(&binding, 1, &layoutInfo.bindings, &t->err)
		))
			return false;

		if(!Test_assert(t, "targetsNamesRef",
			ListCharString_createRefConst(names, 1, &layoutInfo.bindingNames, &t->err)
		))
			return false;

		DescriptorHeapInfo heapInfo{};
		heapInfo.flags = EDescriptorHeapFlags_AllowBindless;
		heapInfo.maxBuffersRW = 4;
		heapInfo.maxDescriptorTables = 1;

		if(!Test_assert(t, "targetsHeap", dev.createDescriptorHeap(heapInfo, "Fill targets heap", heap, &t->err)))
			return false;

		if(!Test_assert(t, "targetsLayout",
			dev.createDescriptorLayout(layoutInfo, "Fill targets layout", layout, &t->err)
		))
			return false;

		return Test_assert(t, "targetsTable",
			heap.createTable(layout, "Fill targets table", table, EDescriptorTableFlags_None, &t->err)
		);
	}

	//Recorded, submitted, cpuData scribbled over, then pulled back so only the fill can match
	template<typename F>
	Bool fillRun(
		Test *t, Device &dev, const C8 *name, U64 offset, U64 length, U32 value, F expected,
		gfx::DeviceBuffer *copyDst = nullptr
	) {

		auto srcRef = Buffer_createRefConst(pattern, sizeof(pattern));
		gfx::DeviceBuffer buffer;
		gfx::CommandList list;
		U32 pulled = 0;
		auto ok = dev.createBufferData(EDeviceBufferUsage_None, fillFlags, "Fill buffer", &srcRef, buffer, nullptr, &t->err);

		if(!Test_assert(t, "fillBufferCreate", ok))
			return false;

		if(copyDst && !Test_assert(t, "copyFillCreate", dev.createBufferData(EDeviceBufferUsage_None,
			EGraphicsResourceFlag_CPUBacked, "Fill copy dst", &srcRef, *copyDst, nullptr, &t->err
		)))
			return false;

		if(!Test_assert(t, "fillList", dev.createCommandList(4 * KIBI, 16, 16, list, true, &t->err)))
			return false;

		Test_assert(t, "fillBegin", list.begin(true, &t->err));

		{
			gfx::CommandScope scope = list.scope({}, 1, {}, &t->err);
			Test_assert(t, name, scope.fillBuffer(buffer, offset, length, value, &t->err));
		}

		if(copyDst) {
			gfx::CommandScope scope = list.scope({}, 2, {}, &t->err);
			Test_assert(t, "copyFillCopy", scope.copyBuffer(buffer, *copyDst, { 0, 0, 16 }, &t->err));
		}

		Test_assert(t, "fillEnd", list.end(&t->err));
		Test_assert(t, "fillSubmit", dev.submit({ &list }, {}, 0, 0, &t->err));
		Test_assert(t, "fillWait", dev.wait(&t->err));

		gfx::DeviceBuffer &result = copyDst ? *copyDst : buffer;
		auto *ptr = result.data();

		for(U64 i = 0; i < sizeof(pattern); ++i)
			ptr->cpuData.ptrNonConst[i] = 0xCC;

		Test_assert(t, "fillPull", result.pullRegion(0, 0, pullCount, &pulled, &t->err));
		Test_assert(t, "fillPullSubmit", dev.submit({}, {}, 0, 0, &t->err));
		Test_assert(t, "fillPullWait", dev.wait(&t->err));
		Test_assert(t, "fillPulled", pulled == 1);

		const U32 *words = (const U32*) ptr->cpuData.ptr;
		auto matches = Buffer_length(ptr->cpuData) == sizeof(pattern);

		for(U32 i = 0; i < 16 && matches; ++i)
			matches &= words[i] == expected(i);

		return Test_assert(t, name, matches);
	}
}

extern "C" void Test_graphicsFillBuffer(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/fillBuffer");

	Device dev = Device::share(deviceRef);

	//The fill targets need the bindless write handle, which a device without a bindless table cannot make
	if(!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping fill buffer tests");
		return;
	}

	for(const auto &r : refused)
		fillRefused(t, dev, r);

	//The foreign table row routes its buffer into a table of its own, declared so all three outlive the call
	gfx::DescriptorHeap heap;
	gfx::DescriptorLayout layout;
	gfx::DescriptorTable table;

	if(fillTargets(t, dev, heap, layout, table))
		fillRefused(t, dev, foreign, &table);

	fillRun(t, dev, "fillWindow", 16, 16, 0x12345678u, [](U32 i) { return i >= 4 && i < 8 ? 0x12345678u : pattern[i]; });
	fillRun(t, dev, "fillToEnd", 32, 0, 0x9abcdef0u, [](U32 i) { return i >= 8 ? 0x9abcdef0u : pattern[i]; });
	fillRun(t, dev, "fillZero", 0, 64, 0, [](U32) { return 0u; });

	gfx::DeviceBuffer copyDst;
	fillRun(t, dev, "fillThenCopy", 0, 16, 0x5a5a5a5au, [](U32 i) { return i < 4 ? 0x5a5a5a5au : pattern[i]; }, &copyDst);
}
