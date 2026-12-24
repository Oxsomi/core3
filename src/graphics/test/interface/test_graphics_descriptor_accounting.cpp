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

//graphics/test/interface/test_graphics_descriptor_accounting.cpp

#include <stdlib.h>

#include "types/base/lock.hpp"
#include "types/base/thread.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/base/time.h"
	#include "graphics/generic/descriptor_heap_internal.h"
	#include "test_graphics_shared.h"
}}

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	DescriptorBinding makeAccountBinding(
		EGfxRegisterType registerType,
		U32 count,
		U32 space,
		U32 binding
	) noexcept {

		DescriptorBinding out{};

		out.registerType = registerType;
		out.count = count;
		out.binding.space = space;
		out.binding.binding = binding;
		out.visibility = 1 << EGfxPipelineStage_Compute;

		return out;
	}

	Bool accountRefusedIs(const Error &err, U32 subId, U64 requested, U64 remaining) noexcept {
		return err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && err.errorSubId == subId &&
			err.paramValue0 == requested && err.paramValue1 == remaining;
	}

	Bool accountLayout(
		Test *t,
		Device &dev,
		const DescriptorBinding *bindings,
		U64 count,
		gfx::DescriptorLayout &layout
	) {

		DescriptorLayoutInfo info{};

		if(!Test_assert(t, "accountBindings", ListDescriptorBinding_createRefConst(
			bindings, count, &info.bindings, &t->err
		)))
			return false;

		return dev.createDescriptorLayout(info, "account layout", layout, &t->err);
	}

	Device makeAccountDevice(
		Test *t,
		GraphicsInstanceRef *instRef,
		const GraphicsDeviceInfo *info,
		const DescriptorHeapInfo *reserve,
		const C8 *name
	) {

		GraphicsDeviceInfo selected = *info;
		GraphicsDeviceRef *deviceRef = nullptr;

		if(!Test_assert(t, name, GraphicsDeviceRef_create(
			instRef, &selected, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, nullptr,
			reserve, nullptr, &deviceRef, &t->err
		)))
			return Device();

		const auto owned = oxc::RefPtr<GraphicsDevice>::adopt(deviceRef);
		return Device::share(owned.handle());
	}

	Bool accountTypeRow(Test *t, Device &dev, U32 typeIndex, const C8 *name) {

		const Bool hasRaytracing =
			(dev.info().capabilities.flags.features & EGraphicsFeatures_Raytracing) != 0;

		if(typeIndex == EDescriptorAccount_AccelerationStructures && !hasRaytracing)
			return true;

		if(typeIndex == EDescriptorAccount_InputAttachments && dev.api() != EGraphicsApi_Vulkan)
			return true;

		DescriptorHeapInfo heapInfo{};
		DescriptorBinding binding{};

		switch(typeIndex) {

			case EDescriptorAccount_Textures:
				heapInfo.maxTextures = 2;
				binding = makeAccountBinding(EGfxRegisterType_Texture2D, 3, 0, 0);
				break;

			case EDescriptorAccount_TexturesRW:
				heapInfo.maxTexturesRW = 2;
				binding = makeAccountBinding(
					(EGfxRegisterType) (EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite), 3, 0, 0
				);

				break;

			case EDescriptorAccount_BuffersRW:
				heapInfo.maxBuffersRW = 2;
				binding = makeAccountBinding(EGfxRegisterType_ByteAddressBuffer, 3, 0, 0);
				break;

			case EDescriptorAccount_ConstantBuffers:
				heapInfo.maxConstantBuffers = 2;
				binding = makeAccountBinding(EGfxRegisterType_ConstantBuffer, 3, 0, 0);
				binding.constantBufferSize = 256;
				break;

			case EDescriptorAccount_Samplers:
				heapInfo.maxSamplers = 2;
				binding = makeAccountBinding(EGfxRegisterType_Sampler, 3, 0, 0);
				break;

			case EDescriptorAccount_AccelerationStructures:
				heapInfo.maxAccelerationStructures = 2;
				binding = makeAccountBinding(EGfxRegisterType_AccelerationStructure, 3, 0, 0);
				break;

			case EDescriptorAccount_InputAttachments:
				heapInfo.maxInputAttachments = 2;
				heapInfo.maxTextures = 2;    //Filler: a heap with nothing in its srv/cbv/uav total is refused
				binding = makeAccountBinding(EGfxRegisterType_SubpassInput, 3, 0, 0);
				binding.visibility = 1 << EGfxPipelineStage_Pixel;    //Input attachments are pixel-stage only
				break;

			default:

				heapInfo.maxCombinedSamplers = 2;
				heapInfo.maxTextures = 10;   //Filler: the double add would otherwise refuse on textures first
				binding = makeAccountBinding(
					(EGfxRegisterType) (EGfxRegisterType_Texture2D | EGfxRegisterType_IsCombinedSampler), 3, 0, 0
				);

				break;
		}

		heapInfo.maxDescriptorTables = 1;

		gfx::DescriptorHeap heap;
		gfx::DescriptorLayout layout;
		gfx::DescriptorTable refusedTable;
		Error refused = Error_none();

		const Bool ok = dev.createDescriptorHeap(heapInfo, "account heap", heap, &t->err) &&
			accountLayout(t, dev, &binding, 1, layout) &&
			!heap.createTable(layout, "account table", refusedTable, EDescriptorTableFlags_None, &refused) &&
			accountRefusedIs(refused, typeIndex, 3, 2);

		if(!Test_assert(t, name, ok))
			return false;

		if(typeIndex == EDescriptorAccount_Samplers || typeIndex == EDescriptorAccount_ConstantBuffers) {

			binding.count = 2;
			gfx::DescriptorLayout fits;

			return Test_assert(t, name, accountLayout(t, dev, &binding, 1, fits) && heap.createTable(
				fits, "account fits", refusedTable, EDescriptorTableFlags_None, &t->err
			));
		}

		return true;
	}

	struct AccountRacer {
		gfx::DescriptorHeap *heap = nullptr;
		gfx::DescriptorLayout *layout = nullptr;
		AtomicI64 *arrived = nullptr;
		AtomicI64 *go = nullptr;
		AtomicI64 *finished = nullptr;
		gfx::DescriptorTable table;
		Bool succeeded = false;
		Error err = Error_none();
	};

	void accountRaceRun(void *ptr) {
		AccountRacer *racer = (AccountRacer*) ptr;

		AtomicI64_inc(racer->arrived);

		while(AtomicI64_load(racer->go) == 0) { }

		if(racer->table) {
			racer->table.release();
			racer->succeeded = true;
		}

		else racer->succeeded = racer->heap->createTable(
			*racer->layout, "account race", racer->table, EDescriptorTableFlags_None, &racer->err
		);

		AtomicI64_inc(racer->finished);
	}

	void accountRace(
		Test *t,
		gfx::DescriptorHeap &heap,
		gfx::DescriptorLayout &layout,
		const C8 *label,
		Bool contested,
		Bool freeFirst
	) {

		//The two table operations must run concurrently.
		#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
			Test_print(t, "Web without pthreads, skipping the descriptor heap race");
			return;
		#endif

		for(U32 round = 0; round < (contested ? 256u : 32u); ++round) {

			AtomicI64 arrived{}, go{}, finished{};
			AccountRacer racers[2];
			oxc::Thread threads[2];
			U32 started = 0;

			if(freeFirst && !Test_assert(t, label, heap.createTable(
				layout, "account existing", racers[0].table, EDescriptorTableFlags_None, &t->err
			)))
				return;

			for(U32 i = 0; i < 2; ++i) {

				racers[i].heap = &heap;
				racers[i].layout = &layout;
				racers[i].arrived = &arrived;
				racers[i].go = &go;
				racers[i].finished = &finished;

				if(!oxc::Thread::init(threads[i], t->alloc, accountRaceRun, &racers[i], &t->err))
					break;

				++started;
			}

			const Ns start = Time_now();

			while((U32) AtomicI64_load(&arrived) < started && Time_now() - start < 10 * SECOND) { }

			AtomicI64_store(&go, 1);

			while((U32) AtomicI64_load(&finished) < started && Time_now() - start < 10 * SECOND) { }

			if(!Test_assert(t, "accountRaceFinished", (U32) AtomicI64_load(&finished) == started))
				_Exit(1);

			const Bool firstJoined = threads[0].join(&t->err);
			const Bool secondJoined = threads[1].join(&t->err);

			if(!Test_assert(t, "accountRaceThreads", started == 2 && firstJoined && secondJoined))
				return;

			const Bool oneWon = racers[0].succeeded != racers[1].succeeded;
			const U32 loser = racers[0].succeeded ? 1 : 0;

			if(!Test_assert(t, label, contested ?
				oneWon && accountRefusedIs(racers[loser].err, EDescriptorAccount_Textures, 8, 0) :
				racers[0].succeeded && racers[1].succeeded
			))
				return;
		}

		Test_assert(t, "accountRaceCounters", (
			AtomicI64_load(&heap.data()->reservedByTables[EDescriptorAccount_Textures]) == 0 &&
			AtomicI64_load(&heap.data()->descriptorTableCount) == 0
		));
	}
}

extern "C" void Test_graphicsDescriptorAccounting(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/descriptorAccounting");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 8;
		heapInfo.maxDescriptorTables = 3;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountMainHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding full = makeAccountBinding(EGfxRegisterType_Texture2D, 8, 0, 0);
			const DescriptorBinding extra = makeAccountBinding(EGfxRegisterType_Texture2D, 1, 0, 0);
			gfx::DescriptorLayout fullLayout, extraLayout;
			gfx::DescriptorTable first, second, third;
			Error refused = Error_none();

			if (
				accountLayout(t, dev, &full, 1, fullLayout) &&
				Test_assert(t, "accountMainFits", heap.createTable(
					fullLayout, "account first", first, EDescriptorTableFlags_None, e_rr
				)) &&
				accountLayout(t, dev, &extra, 1, extraLayout)
			) {

				const Bool over = heap.createTable(
					extraLayout, "account over", second, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountMainOver", !over && accountRefusedIs(refused, EDescriptorAccount_Textures, 1, 0));

				Test_assert(t, "accountRetainsLayout", AtomicI64_load(&fullLayout.handle()->refCount) == 2);
				fullLayout.release();
				first.release();

				Test_assert(t, "accountMainAfterFree", heap.createTable(
					extraLayout, "account after", third, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 8;
		heapInfo.maxDescriptorTables = 3;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountUnchangedHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding over = makeAccountBinding(EGfxRegisterType_Texture2D, 9, 0, 0);
			const DescriptorBinding fits = makeAccountBinding(EGfxRegisterType_Texture2D, 8, 0, 0);
			gfx::DescriptorLayout overLayout, fitsLayout;
			gfx::DescriptorTable first, second, fitting;
			gfx::DescriptorTable third;
			Error refused = Error_none();

			if (
				accountLayout(t, dev, &over, 1, overLayout) &&
				accountLayout(t, dev, &fits, 1, fitsLayout)
			) {

				const Bool firstOver = heap.createTable(
					overLayout, "account firstOver", first, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountUnchangedFirst", !firstOver &&
					accountRefusedIs(refused, EDescriptorAccount_Textures, 9, 8)
				);

				refused = Error_none();

				const Bool secondOver = heap.createTable(
					overLayout, "account secondOver", second, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountUnchangedSecond", !secondOver &&
					accountRefusedIs(refused, EDescriptorAccount_Textures, 9, 8)
				);

				const Bool thirdOver = heap.createTable(
					overLayout, "account thirdOver", third, EDescriptorTableFlags_None, nullptr
				);

				Test_assert(t, "accountUnchangedNullError", !thirdOver);

				Test_assert(t, "accountUnchangedFits", heap.createTable(
					fitsLayout, "account fits", fitting, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 4;
		heapInfo.maxSamplers = 2;
		heapInfo.maxDescriptorTables = 4;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountMixedHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding samplers[1] = { makeAccountBinding(EGfxRegisterType_Sampler, 2, 0, 0) };

			const DescriptorBinding mixed[2] = {
				makeAccountBinding(EGfxRegisterType_Texture2D, 2, 0, 0),
				makeAccountBinding(EGfxRegisterType_Sampler, 1, 0, 1)
			};

			const DescriptorBinding textures[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 4, 0, 0) };
			gfx::DescriptorLayout samplerLayout, mixedLayout, textureLayout;
			gfx::DescriptorTable first, second, third;
			Error refused = Error_none();

			if (
				accountLayout(t, dev, samplers, 1, samplerLayout) &&
				Test_assert(t, "accountMixedSamplers", heap.createTable(
					samplerLayout, "account samplers", first, EDescriptorTableFlags_None, e_rr
				)) &&
				accountLayout(t, dev, mixed, 2, mixedLayout) &&
				accountLayout(t, dev, textures, 1, textureLayout)
			) {

				const Bool over = heap.createTable(
					mixedLayout, "account mixed", second, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountMixedRefused", !over && accountRefusedIs(refused, EDescriptorAccount_Samplers, 1, 0));

				Test_assert(t, "accountMixedTextures", heap.createTable(
					textureLayout, "account textures", third, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	static const C8 *const accountTypeNames[EDescriptorAccount_Count] = {
		"accountTypeTextures",
		"accountTypeTexturesRW",
		"accountTypeBuffersRW",
		"accountTypeConstantBuffers",
		"accountTypeSamplers",
		"accountTypeAccelerationStructures",
		"accountTypeInputAttachments",
		"accountTypeCombinedSamplers"
	};

	for(U32 i = 0; i < EDescriptorAccount_Count; ++i)
		accountTypeRow(t, dev, i, accountTypeNames[i]);

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 8;
		heapInfo.maxDescriptorTables = 2;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountRaceHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding full = makeAccountBinding(EGfxRegisterType_Texture2D, 8, 0, 0);
			const DescriptorBinding half = makeAccountBinding(EGfxRegisterType_Texture2D, 4, 0, 0);
			gfx::DescriptorLayout fullLayout, halfLayout;

			if(Test_assert(t, "accountFullLayout", accountLayout(t, dev, &full, 1, fullLayout)))
				accountRace(t, heap, fullLayout, "accountConcurrentLimit", true, false);

			if(Test_assert(t, "accountHalfLayout", accountLayout(t, dev, &half, 1, halfLayout))) {
				accountRace(t, heap, halfLayout, "accountConcurrentAlloc", false, false);
				accountRace(t, heap, halfLayout, "accountConcurrentFree", false, true);
			}
		}
	}

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 2;
		heapInfo.maxDescriptorTables = 1;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountZeroHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			DescriptorLayoutInfo info{};
			gfx::DescriptorLayout layout;
			gfx::DescriptorTable table;

			if(Test_assert(t, "accountZeroLayout", dev.createDescriptorLayout(info, "account zero layout", layout, e_rr)))
				Test_assert(t, "accountZeroTable", heap.createTable(
					layout, "account zero table", table, EDescriptorTableFlags_None, e_rr
				));
		}
	}

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 4;
		heapInfo.maxDescriptorTables = 4;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountOverflowHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding small[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 2, 0, 0) };

			const DescriptorBinding huge[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, U32_MAX - 1, 0, 0) };
			gfx::DescriptorLayout smallLayout, hugeLayout;
			gfx::DescriptorTable first, second;
			Error refused = Error_none();

			const Bool hugeLayoutOk = accountLayout(t, dev, huge, 1, hugeLayout);

			if(!hugeLayoutOk) {
				Test_print(t, "The backend refused the huge layout, the overflow row is skipped");
				t->err = Error_none();
			}

			if (
				accountLayout(t, dev, small, 1, smallLayout) &&
				Test_assert(t, "accountOverflowFits", heap.createTable(
					smallLayout, "account overflowFirst", first, EDescriptorTableFlags_None, e_rr
				)) &&
				hugeLayoutOk
			) {

				const Bool over = heap.createTable(
					hugeLayout, "account overflow", second, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountOverflowRefused", !over &&
					accountRefusedIs(refused, EDescriptorAccount_Textures, U32_MAX - 1, 2)
				);
			}
		}
	}

	{
		//The Vulkan pool sizes its sets as maxDescriptorTables * 4, so past U32_MAX / 4 the create is refused
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 1;
		heapInfo.maxDescriptorTables = U32_MAX;

		gfx::DescriptorHeap heap;
		Error refused = Error_none();

		const Bool created = dev.createDescriptorHeap(heapInfo, "account huge tables", heap, &refused);

		if(dev.api() == EGraphicsApi_Vulkan)
			Test_assert(t, "accountHugeTablesRefused", !created && refused.genericError == EGenericError_OutOfBounds &&
				refused.paramId == 1 && refused.paramValue0 == U32_MAX && refused.paramValue1 == U32_MAX / 4
			);

		else Test_print(t, "maxDescriptorTables past U32_MAX / 4 is only refused on Vulkan, the row is skipped");
	}
}

extern "C" void Test_graphicsDescriptorAccountingBindless(
	Test *t,
	GraphicsInstanceRef *instRef,
	const GraphicsDeviceInfo *info
) {

	Test_setModule(t, "GraphicsDevice/descriptorAccountingBindless");

	if(!(info->capabilities.flags.features & EGraphicsFeatures_Bindless)) {
		Test_print(t, "Device has no bindless descriptors, skipping bindless accounting tests");
		return;
	}

	{
		DescriptorHeapInfo reserve{};
		reserve.maxTextures = 4;
		reserve.maxDescriptorTables = 2;

		Device dev = makeAccountDevice(t, instRef, info, &reserve, "accountBindlessDevice");

		if(dev) {

			gfx::DescriptorHeap heap = dev.defaultHeap();
			const DescriptorHeapInfo &heapInfo = heap.data()->info;

			const U64 bindlessTextures = (U64) AtomicI64_load(&heap.data()->reservedByTables[EDescriptorAccount_Textures]);

			Test_assert(t, "accountBindlessRaised", heapInfo.maxTextures == bindlessTextures + reserve.maxTextures);
			Test_assert(t, "accountBindlessSlots", heapInfo.maxDescriptorTables == 3);

			const DescriptorBinding four[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 4, 0, 0) };
			const DescriptorBinding one[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 1, 0, 0) };
			gfx::DescriptorLayout fourLayout, oneLayout;
			gfx::DescriptorTable first, second;
			Error refused = Error_none();

			if(accountLayout(t, dev, four, 1, fourLayout) && accountLayout(t, dev, one, 1, oneLayout)) {

				Test_assert(t, "accountBindlessFits", heap.createTable(
					fourLayout, "account reservedFits", first, EDescriptorTableFlags_None, &t->err
				));

				const Bool over = heap.createTable(
					oneLayout, "account reservedOver", second, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountBindlessOver", !over && accountRefusedIs(refused, EDescriptorAccount_Textures, 1, 0));
			}
		}
	}

	if(info->capabilities.flags.features & EGraphicsFeatures_Raytracing) {

		DescriptorHeapInfo reserve{};
		reserve.maxAccelerationStructures = U16_MAX;
		reserve.maxDescriptorTables = 2;

		GraphicsDeviceInfo selected = *info;
		GraphicsDeviceRef *deviceRef = nullptr;

		if(GraphicsDeviceRef_create(
			instRef, &selected, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, nullptr,
			&reserve, nullptr, &deviceRef, &t->err
		)) {

			const auto owned = oxc::RefPtr<GraphicsDevice>::adopt(deviceRef);
			Device dev = Device::share(owned.handle());

			gfx::DescriptorHeap heap = dev.defaultHeap();

			Test_assert(t, "accountCapClamped", heap.data()->info.maxAccelerationStructures == U16_MAX);

			const DescriptorBinding three[1] = { makeAccountBinding(EGfxRegisterType_AccelerationStructure, 3, 0, 0) };
			gfx::DescriptorLayout threeLayout;
			gfx::DescriptorTable first;

			if(accountLayout(t, dev, three, 1, threeLayout))
				Test_assert(t, "accountCapFits", heap.createTable(
					threeLayout, "account capFits", first, EDescriptorTableFlags_None, &t->err
				));
		}

		else {
			Test_print(t, "The driver refused a heap of 65535 acceleration structures, the cap rows are skipped");
			t->err = Error_none();
		}
	}

	{
		Device dev = makeAccountDevice(t, instRef, info, nullptr, "accountZeroReservedDevice");

		if(dev) {

			gfx::DescriptorHeap heap = dev.defaultHeap();

			DescriptorLayoutInfo layoutInfo{};
			gfx::DescriptorLayout layout;
			gfx::DescriptorTable second;
			Error refused = Error_none();

			if(Test_assert(t, "accountZeroReservedLayout",
				dev.createDescriptorLayout(layoutInfo, "account zero layout", layout, &t->err)
			)) {

				const Bool over = heap.createTable(
					layout, "account zero reserved", second, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountZeroReserved", !over && refused.genericError == EGenericError_OutOfBounds &&
					refused.paramId == 0
				);
			}
		}
	}
}
