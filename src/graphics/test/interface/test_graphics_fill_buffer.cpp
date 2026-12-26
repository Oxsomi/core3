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

	const EGraphicsResourceFlag fillFlags =
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked);

	//The counting pattern every row starts from, and the word the copy destination is checked against
	const U32 pattern[16] = {
		0xF0000000u, 0xF0000001u, 0xF0000002u, 0xF0000003u, 0xF0000004u, 0xF0000005u, 0xF0000006u, 0xF0000007u,
		0xF0000008u, 0xF0000009u, 0xF000000Au, 0xF000000Bu, 0xF000000Cu, 0xF000000Du, 0xF000000Eu, 0xF000000Fu
	};

	void pullCount(void *, void *context) {
		++*(U32*) context;
	}

	//One refusal row: scoped false records outside any scope through the C function, twice fills once first,
	// bindHeap false leaves the scope without a descriptor heap.
	const struct FillRefusal {
		const C8 *name;
		::std::initializer_list<FillBufferRange> ranges;
		EGenericError kind;
		U32 paramId, subId;
		EGraphicsResourceFlag flags;
		Bool scoped, twice;
		U64 bytes = 64;
		EDeviceBufferUsage usage = EDeviceBufferUsage_None;
		Bool bindHeap = true;
	} refused[] = {
		{ "fillEmpty", {}, EGenericError_NullPointer, 2, 0, fillFlags, true, false },
		{ "fillUnalignedOffset", { { 2, 16 } }, EGenericError_InvalidParameter, 2, 0, fillFlags, true, false },
		{ "fillUnalignedLength", { { 0, 6 } }, EGenericError_InvalidParameter, 2, 1, fillFlags, true, false },
		{ "fillOffsetPastEnd", { { 68, 16 } }, EGenericError_OutOfBounds, 2, 0, fillFlags, true, false },
		{ "fillLengthPastEnd", { { 32, 36 } }, EGenericError_OutOfBounds, 2, 0, fillFlags, true, false },
		{ "fillZeroAtEnd", { { 64, 0 } }, EGenericError_InvalidParameter, 2, 2, fillFlags, true, false },
		{ "fillUnalignedRest", { { 4, 0 } }, EGenericError_InvalidParameter, 2, 3, fillFlags, true, false, 66 },
		{ "fillOverlap", { { 32, 8 }, { 0, 4 }, { 28, 8 } }, EGenericError_InvalidParameter, 2, 4, fillFlags, true, false },
		{ "fillOverlapToEnd", { { 8, 0 }, { 12, 4 } }, EGenericError_InvalidParameter, 2, 4, fillFlags, true, false },
		{ "fillReadOnly", { { 0, 16 } }, EGenericError_InvalidParameter, 1, 3, EGraphicsResourceFlag_ShaderRead, true, false },
		{ "fillOutsideScope", { { 0, 16 } }, EGenericError_InvalidOperation, 0, 0, fillFlags, false, false },
		{ "fillTwiceSameScope", { { 16, 16 } }, EGenericError_InvalidOperation, 0, 5, fillFlags, true, true }
	};

	Bool fillRefused(Test *t, Device &dev, gfx::DescriptorHeap &heap, const FillRefusal &r) {

		gfx::DeviceBuffer buffer;
		gfx::CommandList list;
		Error err = Error_none();

		if(!Test_assert(t, "refusalSetup",
			dev.createBuffer(r.usage, r.flags, "Fill refusal", r.bytes, buffer, nullptr, &t->err) &&
			dev.createCommandList(4 * KIBI, 16, 16, list, true, &t->err) && list.begin(true, &t->err)
		))
			return false;

		Bool recorded = false;

		if(r.scoped) {
			gfx::CommandScope scope = list.scope({}, 1, {}, &t->err);

			if(!Test_assert(t, "refusalScope", (Bool) scope &&
				(!r.bindHeap || scope.bindDescriptorHeap(heap, &t->err)) &&
				(!r.twice || scope.fillBuffer(buffer, 0, 16, 0x11111111u, &t->err))
			))
				return false;

			recorded = scope.fillBuffer(buffer, r.ranges, 0xA5A5A5A5u, &err);
		}

		else {
			ListFillBufferRange ranges{};

			if(!Test_assert(t, "refusalRanges", ListFillBufferRange_createRefConst(
				r.ranges.begin(), r.ranges.size(), &ranges, &t->err
			)))
				return false;

			recorded = CommandListRef_fillBuffer(list.handle(), buffer.handle(), ranges, 0xA5A5A5A5u, &err);
		}

		Test_assert(t, r.name, !recorded &&
			err.genericError == r.kind && err.paramId == r.paramId && err.errorSubId == r.subId
		);

		(void) list.end(nullptr);
		return true;
	}

	//Recorded, submitted, cpuData scribbled over, then pulled back so only the fill can match
	template<typename F>
	Bool fillRun(
		Test *t,
		Device &dev,
		gfx::DescriptorHeap &heap,
		const C8 *name,
		::std::initializer_list<FillBufferRange> ranges,
		U32 value,
		F expected,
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
			fillFlags, "Fill copy dst", &srcRef, *copyDst, nullptr, &t->err
		)))
			return false;

		if(!Test_assert(t, "fillList", dev.createCommandList(4 * KIBI, 16, 16, list, true, &t->err)))
			return false;

		if(!Test_assert(t, "fillBegin", list.begin(true, &t->err)))
			return false;

		{
			gfx::CommandScope scope = list.scope({}, 1, {}, &t->err);

			if(!Test_assert(t, "fillBindHeap", scope.bindDescriptorHeap(heap, &t->err)))
				return false;

			const U64 start = list.data()->next;
			const U64 firstOffset = ranges.begin()->offset;
			const Bool filled = ranges.size() == 1 ?
				scope.fillBuffer(buffer, ranges.begin()->offset, ranges.begin()->length, value, &t->err) :
				scope.fillBuffer(buffer, ranges, value, &t->err);

			if(!Test_assert(t, "fillRecord", filled))
				return false;

			if(ranges.size() > 1) {

				const auto *cmd = (const FillBufferCmd*) (list.data()->data.ptr + start);
				const auto *sorted = (const FillBufferRange*) (cmd + 1);
				Bool ordered = cmd->rangeCount == ranges.size();

				for(U32 i = 1; i < cmd->rangeCount && ordered; ++i)
					ordered &= sorted[i - 1].offset < sorted[i].offset;

				Test_assert(t, "fillSorted", ordered && ranges.begin()->offset == firstOffset);
			}

			if(copyDst)
				Test_assert(t, "fillConsecutive", scope.fillBuffer(*copyDst, 0, 0, 0x87654321u, &t->err));
		}

		Test_assert(t, "fillOneTransition", list.data()->transitions.length == (copyDst ? 3u : 2u) &&
			list.data()->transitions.ptr[0].type == ETransitionType_KeepAlive &&
			list.data()->transitions.ptr[1].type == ETransitionType_FillWrite &&
			(!copyDst || list.data()->transitions.ptr[2].type == ETransitionType_FillWrite)
		);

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

	gfx::DescriptorHeap heap;
	const DescriptorHeapInfo heapInfo{ .maxDescriptorTables = 1, .maxPushDescriptors = 2 };

	if(!Test_assert(t, "fillHeapCreate", dev.createDescriptorHeap(heapInfo, "Fill heap", heap, &t->err)))
		return;

	for(const auto &r : refused)
		fillRefused(t, dev, heap, r);

	if(dev.info().capabilities.flags.features & EGraphicsFeatures_Raytracing)
		fillRefused(t, dev, heap, {
			"fillAccelerationStructure", { { 0, 0 } }, EGenericError_InvalidParameter, 1, 2, EGraphicsResourceFlag_None,
			true, false, 256, EDeviceBufferUsage_ASExt
		});

	fillRefused(t, dev, heap, {
		"fillWithoutHeap", { { 0, 16 } }, EGenericError_InvalidOperation, 0, 7, fillFlags,
		true, false, 64, EDeviceBufferUsage_None, false
	});

	//begin(false) keeps the push slots used by the recording before it, begin(true) restarts the count.
	for(const Bool beginClear : { false, true }) {

		gfx::CommandList list;
		gfx::DeviceBuffer a, b;
		Error err = Error_none();

		if(!Test_assert(t, "budgetSetup",
			dev.createBuffer(EDeviceBufferUsage_None, fillFlags, "Fill budget A", 64, a, nullptr, &t->err) &&
			dev.createBuffer(EDeviceBufferUsage_None, fillFlags, "Fill budget B", 64, b, nullptr, &t->err) &&
			dev.createCommandList(4 * KIBI, 16, 16, list, true, &t->err) && list.begin(true, &t->err)
		))
			continue;

		//Two fills of two buffers use exactly the heap's 2 push slots

		{
			gfx::CommandScope scope = list.scope({}, 1, {}, &t->err);

			if(!Test_assert(t, "budgetFillsFit", (Bool) scope && scope.bindDescriptorHeap(heap, &t->err) &&
				scope.fillBuffer(a, 0, 0, 0x11111111u, &t->err) &&
				scope.fillBuffer(b, 0, 0, 0x22222222u, &t->err) &&
				scope.end(&t->err)
			))
				continue;
		}

		if(!Test_assert(t, "budgetRebegin", list.end(&t->err) && list.begin(beginClear, &t->err)))
			continue;

		//Scope id 2, since begin(false) also keeps the scope ids of the first recording

		{
			gfx::CommandScope scope = list.scope({}, 2, {}, &t->err);
			Bool filled = (Bool) scope && scope.bindDescriptorHeap(heap, &t->err) &&
				scope.fillBuffer(a, 0, 0, 0x33333333u, &err);

			if(beginClear)
				Test_assert(t, "clearResetsBudget", filled && scope.end(&t->err));

			else Test_assert(t, "beginKeepsBudget", !filled && err.genericError == EGenericError_OutOfBounds &&
				err.paramId == 0 && err.errorSubId == 0
			);
		}

		(void) list.end(nullptr);
	}

	//Both lists fit the heap's 2 slots alone, but together they need 4 of them.

	gfx::CommandList first, second;
	gfx::DeviceBuffer a, b;
	Error err = Error_none();

	if(!Test_assert(t, "submitBudgetSetup",
		dev.createBuffer(EDeviceBufferUsage_None, fillFlags, "Submit budget A", 64, a, nullptr, &t->err) &&
		dev.createBuffer(EDeviceBufferUsage_None, fillFlags, "Submit budget B", 64, b, nullptr, &t->err) &&
		dev.createCommandList(4 * KIBI, 16, 16, first, true, &t->err) && first.begin(true, &t->err) &&
		dev.createCommandList(4 * KIBI, 16, 16, second, true, &t->err) && second.begin(true, &t->err)
	))
		return;

	for(gfx::CommandList *list : { &first, &second }) {

		gfx::CommandScope scope = list->scope({}, 1, {}, &t->err);

		if(!Test_assert(t, "submitBudgetRecord", (Bool) scope && scope.bindDescriptorHeap(heap, &t->err) &&
			scope.fillBuffer(a, 0, 0, 0x11111111u, &t->err) && scope.fillBuffer(b, 0, 0, 0x22222222u, &t->err) &&
			scope.end(&t->err) && list->end(&t->err)
		))
			return;
	}

	Test_assert(t, "submitPushBudgetExceeded", !dev.submit({ &first, &second }, {}, 0, 0, &err) &&
		err.genericError == EGenericError_OutOfBounds && err.paramId == 1
	);

	Test_assert(t, "submitPushBudgetFits", dev.submit({ &first }, {}, 0, 0, &t->err));
	Test_assert(t, "submitBudgetWait", dev.wait(&t->err));

	//A list may take each heap's own slots (2 + 1 here), and a second list's slot of the 1 slot heap is one too many.

	gfx::DescriptorHeap oneSlotHeap;
	gfx::CommandList twoHeaps, oneSlot;
	const DescriptorHeapInfo oneSlotInfo{ .maxDescriptorTables = 1, .maxPushDescriptors = 1 };

	if(!Test_assert(t, "twoHeapsSetup",
		dev.createDescriptorHeap(oneSlotInfo, "Fill one slot heap", oneSlotHeap, &t->err) &&
		dev.createCommandList(4 * KIBI, 16, 16, twoHeaps, true, &t->err) && twoHeaps.begin(true, &t->err) &&
		dev.createCommandList(4 * KIBI, 16, 16, oneSlot, true, &t->err) && oneSlot.begin(true, &t->err)
	))
		return;

	{
		gfx::CommandScope scope = twoHeaps.scope({}, 1, {}, &t->err);

		if(!Test_assert(t, "twoHeapsFirst", (Bool) scope && scope.bindDescriptorHeap(heap, &t->err) &&
			scope.fillBuffer(a, 0, 0, 0x11111111u, &t->err) && scope.fillBuffer(b, 0, 0, 0x22222222u, &t->err) &&
			scope.end(&t->err)
		))
			return;
	}

	for(gfx::CommandList *list : { &twoHeaps, &oneSlot }) {

		gfx::CommandScope scope = list->scope({}, 2, {}, &t->err);

		if(!Test_assert(t, "twoHeapsRecord", (Bool) scope && scope.bindDescriptorHeap(oneSlotHeap, &t->err) &&
			scope.fillBuffer(a, 0, 0, 0x33333333u, &t->err) && scope.end(&t->err) && list->end(&t->err)
		))
			return;
	}

	err = Error_none();

	Test_assert(t, "twoHeapsOverLimit", !dev.submit({ &twoHeaps, &oneSlot }, {}, 0, 0, &err) &&
		err.genericError == EGenericError_OutOfBounds && err.paramId == 1
	);

	Test_assert(t, "twoHeapsSubmit", dev.submit({ &twoHeaps }, {}, 0, 0, &t->err) && dev.wait(&t->err));

	fillRun(t, dev, heap, "fillWindow", { { 16, 16 } }, 0x12345678u, [](U32 i) {
		return i >= 4 && i < 8 ? 0x12345678u : pattern[i];
	});

	fillRun(t, dev, heap, "fillToEnd", { { 32, 0 } }, 0x9abcdef0u, [](U32 i) { return i >= 8 ? 0x9abcdef0u : pattern[i]; });
	fillRun(t, dev, heap, "fillZero", { { 0, 0 } }, 0, [](U32) { return 0u; });

	fillRun(t, dev, heap, "fillUnsortedAdjacent", { { 52, 0 }, { 12, 8 }, { 4, 8 } }, 0xFF812345u, [](U32 i) {
		return (i >= 1 && i < 5) || i >= 13 ? 0xFF812345u : pattern[i];
	});

	fillRun(t, dev, heap, "fillGapped", { { 44, 12 }, { 4, 32 } }, 0x31415926u, [](U32 i) {
		return (i >= 1 && i < 9) || (i >= 11 && i < 14) ? 0x31415926u : pattern[i];
	});

	gfx::DeviceBuffer copyDst;

	fillRun(t, dev, heap, "fillThenCopy", { { 0, 16 } }, 0x5a5a5a5au, [](U32 i) {
		return i < 4 ? 0x5a5a5a5au : 0x87654321u;
	}, &copyDst);
}
