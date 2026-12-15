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

//GraphicsDevice/descriptorAccounting: per-type descriptor accounting on table create: the refusal fields,
// the give-back on free, the two thread race, the overflow rows, and the bindless reserved interplay.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/base/thread.h"
	#include "graphics/generic/descriptor_heap_internal.h"
	#include "test_graphics_shared.h"
}}

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	//A binding of this type, count and slot; the same shape the descriptor tests build theirs with

	DescriptorBinding makeAccountBinding(
		EGfxRegisterType registerType, U32 count, U32 space, U32 binding
	) noexcept {

		DescriptorBinding out{};

		out.registerType = registerType;
		out.count = count;
		out.binding.space = space;
		out.binding.binding = binding;
		out.visibility = 1 << EGfxPipelineStage_Compute;

		return out;
	}

	//The refusal is the out-of-bounds error on the layout parameter carrying these values; the text is never read

	Bool accountRefusedIs(const Error &err, U32 subId, U64 requested, U64 remaining) noexcept {
		return err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && err.errorSubId == subId &&
			err.paramValue0 == requested && err.paramValue1 == remaining;
	}

	//A layout of these bindings; the info ref-lists the caller's stack, so a refused create has nothing to leak

	Bool accountLayout(
		Test *t, Device &dev, const DescriptorBinding *bindings, U64 count, gfx::DescriptorLayout &layout
	) {

		DescriptorLayoutInfo info{};

		if(!ListDescriptorBinding_createRefConst(bindings, count, &info.bindings, &t->err))
			return false;

		return dev.createDescriptorLayout(info, "account layout", layout, &t->err);
	}

	//A device of this info with these reserved descriptors on top of the bindless set, or an empty handle
	// on failure; the caller owns it through the wrapper

	Device makeAccountDevice(
		Test *t, GraphicsInstanceRef *instRef, const GraphicsDeviceInfo *info,
		const DescriptorHeapInfo *reserve, const C8 *name
	) {

		GraphicsDeviceInfo selected = *info;
		GraphicsDeviceRef *deviceRef = nullptr;

		if(!Test_assert(t, name, GraphicsDeviceRef_create(
			instRef, &selected, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, nullptr,
			reserve, &deviceRef, &t->err
		)))
			return Device();

		Device dev = Device::share(deviceRef);
		RefPtr_dec(&deviceRef);
		return dev;
	}

	//One type's row: a heap holding exactly 2 of the type plus filler for another type, a table of 3, and
	// the refusal naming the type; the gates skip the rows a device cannot express at all
	Bool accountTypeRow(Test *t, Device &dev, U32 typeIndex, const C8 *name) {

		const Bool hasRaytracing =
			(dev.info().capabilities.flags.features & EGraphicsFeatures_Raytracing) != 0;

		if(typeIndex == EDescriptorAccount_AccelerationStructures && !hasRaytracing)
			return true;

		//SubpassInput has no D3D12 descriptor type, so the row exists on Vulkan only

		if(typeIndex == EDescriptorAccount_InputAttachments && dev.api() != EGraphicsApi_Vulkan)
			return true;

		DescriptorHeapInfo heapInfo{};
		DescriptorBinding binding{};

		switch (typeIndex) {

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

				//CombinedSamplers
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

		//One assert for the whole row: the heap, the layout, the refusal and its fields
		const Bool ok = dev.createDescriptorHeap(heapInfo, "account heap", heap, &t->err) &&
			accountLayout(t, dev, &binding, 1, layout) &&
			!heap.createTable(layout, "account table", refusedTable, EDescriptorTableFlags_None, &refused) &&
			accountRefusedIs(refused, typeIndex, 3, 2);

		return Test_assert(t, name, ok);
	}

	//One side of the two thread row: the heap, the layout, the start gate, and what came of it

	struct AccountRacer {
		gfx::DescriptorHeap *heap = nullptr;
		gfx::DescriptorLayout *layout = nullptr;
		AtomicI64 *arrived = nullptr;
		AtomicI64 *go = nullptr;
		gfx::DescriptorTable table;
		Bool succeeded = false;
		Error err = Error_none();
	};

	void accountRaceRun(void *ptr) {
		AccountRacer *racer = (AccountRacer*) ptr;

		//Count in at the gate, then wait for the release, so both racers start their create together

		AtomicI64_inc(racer->arrived);

		while(AtomicI64_load(racer->go) == 0) { }

		racer->succeeded = racer->heap->createTable(
			*racer->layout, "account race", racer->table, EDescriptorTableFlags_None, &racer->err
		);
	}
}

extern "C" void Test_graphicsDescriptorAccounting(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/descriptorAccounting");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	//A heap of exactly N textures takes a table of N, the next table of 1 is refused naming textures,
	// and freeing the first table gives the count back so the next table of 1 creates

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

				//Freeing the first table gives its 8 textures back, so a table of 1 now creates

				first.release();

				//Pairs with accountMainOver on this heap: the free gives back the 8 the fits row above reserved
				Test_assert(t, "accountMainAfterFree", heap.createTable(
					extraLayout, "account after", third, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	//A refused create leaves the counters unchanged: the same table refused twice, then one that fits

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

				//Pairs with the three refusals above: none of them reserved anything
				Test_assert(t, "accountUnchangedFits", heap.createTable(
					fitsLayout, "account fits", fitting, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	//A mixed table is refused on the sampler alone when the samplers are exhausted while textures remain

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

			const DescriptorBinding textures[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 2, 0, 0) };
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

				//Textures pass with 4 in hand; the sampler is what ran out

				Test_assert(t, "accountMixedRefused", !over && accountRefusedIs(refused, EDescriptorAccount_Samplers, 1, 0));

				//Pairs with accountMixedRefused on this heap: the textures still fit after the sampler refusal
				Test_assert(t, "accountMixedTextures", heap.createTable(
					textureLayout, "account textures", third, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	//Every type separately: a heap of 2, a table of 3, the refusal naming the type, one assert per type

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

	//Two threads race for the one table that fits: a shared gate releases them together and the row checks
	// the one-winner invariant under contention, exactly one succeeds each round and the counters reset

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 8;
		heapInfo.maxDescriptorTables = 2;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountRaceHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding full = makeAccountBinding(EGfxRegisterType_Texture2D, 8, 0, 0);
			gfx::DescriptorLayout fullLayout;
			AccountRacer racers[2];
			Thread *threads[2] = {};
			AtomicI64 arrived{}, go{};

			if(accountLayout(t, dev, &full, 1, fullLayout)) {

				for(U32 i = 0; i < 2; ++i) {
					racers[i].heap = &heap;
					racers[i].layout = &fullLayout;
					racers[i].arrived = &arrived;
					racers[i].go = &go;
				}

				Bool roundsOk = true;

				for(U32 round = 0; round < 256; ++round) {

					racers[0].succeeded = false;
					racers[0].err = Error_none();
					racers[1].succeeded = false;
					racers[1].err = Error_none();

					AtomicI64_store(&arrived, 0);
					AtomicI64_store(&go, 0);

					Bool created[2] = {};
					U32 started = 0;

					for(U32 i = 0; i < 2; ++i) {
						created[i] = Thread_create(t->alloc, accountRaceRun, &racers[i], &threads[i], e_rr);

						if(created[i])
							++started;
					}

					roundsOk &= created[0] && created[1];

					//The gate waits for the racers that started, so a failed Thread_create cannot leave
					// one spinning; the started racers are then released together

					while((U32) AtomicI64_load(&arrived) < started) { }

					AtomicI64_store(&go, 1);

					if(created[0])
						roundsOk &= Thread_waitAndCleanup(t->alloc, &threads[0], e_rr);

					if(created[1])
						roundsOk &= Thread_waitAndCleanup(t->alloc, &threads[1], e_rr);

					const Bool oneWon = racers[0].succeeded != racers[1].succeeded;

					roundsOk &= oneWon;

					if(oneWon) {

						const U32 winner = racers[0].succeeded ? 0 : 1;

						racers[winner].table.release();

						roundsOk &= accountRefusedIs(racers[1 - winner].err, EDescriptorAccount_Textures, 8, 0);
					}
				}

				Test_assert(t, "accountRaceRounds", roundsOk);
				Test_assert(t, "accountRaceCounters",
					AtomicI64_load(&heap.data()->reservedByTables[EDescriptorAccount_Textures]) == 0 &&
					AtomicI64_load(&heap.data()->descriptorTableCount) == 0
				);
			}
		}
	}

	//The named rows: samplers and constant buffers refused with their numbers, then a fitting table

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxSamplers = 2;
		heapInfo.maxDescriptorTables = 2;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountSamplerHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding over[1] = { makeAccountBinding(EGfxRegisterType_Sampler, 3, 0, 0) };
			const DescriptorBinding fits[1] = { makeAccountBinding(EGfxRegisterType_Sampler, 2, 0, 0) };
			gfx::DescriptorLayout overLayout, fitsLayout;
			gfx::DescriptorTable refusedTable, fittingTable;
			Error refused = Error_none();

			if(accountLayout(t, dev, over, 1, overLayout) && accountLayout(t, dev, fits, 1, fitsLayout)) {

				const Bool refusedCreate = heap.createTable(
					overLayout, "account samplerOver", refusedTable, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountSamplerRefused", !refusedCreate &&
					accountRefusedIs(refused, EDescriptorAccount_Samplers, 3, 2)
				);

				//Pairs with accountSamplerRefused on this heap: the fits row shows the 2 samplers are still there
				Test_assert(t, "accountSamplerFits", heap.createTable(
					fitsLayout, "account samplerFits", fittingTable, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxConstantBuffers = 2;
		heapInfo.maxDescriptorTables = 2;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountConstantHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			DescriptorBinding over = makeAccountBinding(EGfxRegisterType_ConstantBuffer, 3, 0, 0);
			over.constantBufferSize = 256;

			DescriptorBinding fits = makeAccountBinding(EGfxRegisterType_ConstantBuffer, 2, 0, 0);
			fits.constantBufferSize = 256;

			gfx::DescriptorLayout overLayout, fitsLayout;
			gfx::DescriptorTable refusedTable, fittingTable;
			Error refused = Error_none();

			if(accountLayout(t, dev, &over, 1, overLayout) && accountLayout(t, dev, &fits, 1, fitsLayout)) {

				const Bool refusedCreate = heap.createTable(
					overLayout, "account constantOver", refusedTable, EDescriptorTableFlags_None, &refused
				);

				Test_assert(t, "accountConstantRefused", !refusedCreate &&
					accountRefusedIs(refused, EDescriptorAccount_ConstantBuffers, 3, 2)
				);

				//Pairs with accountConstantRefused on this heap: the fits row shows the 2 buffers are still there
				Test_assert(t, "accountConstantFits", heap.createTable(
					fitsLayout, "account constantFits", fittingTable, EDescriptorTableFlags_None, e_rr
				));
			}
		}
	}

	//A layout with no descriptors at all creates its table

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

	//The overflow row: a count near U32_MAX is refused without wrapping, where a 32-bit sum of the used
	// count and the request would come out small and let the table through

	{
		DescriptorHeapInfo heapInfo{};
		heapInfo.maxTextures = 4;
		heapInfo.maxDescriptorTables = 4;

		gfx::DescriptorHeap heap;

		if(Test_assert(t, "accountOverflowHeap", dev.createDescriptorHeap(heapInfo, "account heap", heap, e_rr))) {

			const DescriptorBinding small[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 2, 0, 0) };

			//U32_MAX is D3D12's unbounded-range marker; the row asks for U32_MAX - 1, no marker on
			// either API but still far above any heap
			const DescriptorBinding huge[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, U32_MAX - 1, 0, 0) };
			gfx::DescriptorLayout smallLayout, hugeLayout;
			gfx::DescriptorTable first, second;
			Error refused = Error_none();

			//A validating backend may refuse the huge layout first; the row is then skipped with a line

			const Bool hugeLayoutOk = accountLayout(t, dev, huge, 1, hugeLayout);

			if(!hugeLayoutOk) {
				Test_print(t, "The backend refused the huge layout, the overflow row is skipped");
				t->err = Error_none();
			}

			//The fits row pairs with accountOverflowRefused on this heap: the 4 textures are still there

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
}

extern "C" void Test_graphicsDescriptorAccountingBindless(
	Test *t, GraphicsInstanceRef *instRef, const GraphicsDeviceInfo *info
) {

	Test_setModule(t, "GraphicsDevice/descriptorAccountingBindless");

	//The reserved-descriptor interplay lives entirely in the device's default bindless heap, which the
	// device only builds where the Bindless feature is present; elsewhere there is nothing to reserve on

	if(!(info->capabilities.flags.features & EGraphicsFeatures_Bindless)) {
		Test_print(t, "Device has no bindless descriptors, skipping bindless accounting tests");
		return;
	}

	//The reserved descriptors raise the heap size, and the accounting accepts exactly heap + reserved:
	//the default bindless layout takes the whole texture pool, so the reserve is what is left for a table

	{
		DescriptorHeapInfo reserve{};
		reserve.maxTextures = 4;
		reserve.maxDescriptorTables = 2;

		Device dev = makeAccountDevice(t, instRef, info, &reserve, "accountBindlessDevice");

		if(dev) {

			gfx::DescriptorHeap heap = dev.defaultHeap();
			const DescriptorHeapInfo &heapInfo = heap.data()->info;

			//The default table reserved the bindless set; the heap holds that plus exactly the reserve
			const U64 bindlessTextures = (U64) AtomicI64_load(&heap.data()->reservedByTables[EDescriptorAccount_Textures]);

			Test_assert(t, "accountBindlessRaised", heapInfo.maxTextures == bindlessTextures + reserve.maxTextures);
			Test_assert(t, "accountBindlessSlots", heapInfo.maxDescriptorTables == 3);

			const DescriptorBinding four[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 4, 0, 0) };
			const DescriptorBinding one[1] = { makeAccountBinding(EGfxRegisterType_Texture2D, 1, 0, 0) };
			gfx::DescriptorLayout fourLayout, oneLayout;
			gfx::DescriptorTable first, second;
			Error refused = Error_none();

			if(accountLayout(t, dev, four, 1, fourLayout) && accountLayout(t, dev, one, 1, oneLayout)) {

				//Pairs with accountBindlessOver: the fits row takes the 4 that row is then refused for
				Test_assert(t, "accountBindlessFits", heap.createTable(
					fourLayout, "account reservedFits", first, EDescriptorTableFlags_None, &t->err
				));

				const Bool over = heap.createTable(
					oneLayout, "account reservedOver", second, EDescriptorTableFlags_None, &refused
				);

				//The default table took the bindless set, so nothing of the 4 reserved is left

				Test_assert(t, "accountBindlessOver", !over && accountRefusedIs(refused, EDescriptorAccount_Textures, 1, 0));
			}
		}
	}

	//The U16 cap row: a reservation at the U16 maximum, with the bindless layout's 16 acceleration
	// structures on top, clamps to U16_MAX instead of wrapping to 15

	if(info->capabilities.flags.features & EGraphicsFeatures_Raytracing) {

		DescriptorHeapInfo reserve{};
		reserve.maxAccelerationStructures = U16_MAX;
		reserve.maxDescriptorTables = 2;

		//A driver may refuse a heap of 65535 acceleration structures for its own reasons; that refusal
		// is a printed skip, not a failure of the clamp

		GraphicsDeviceInfo selected = *info;
		GraphicsDeviceRef *deviceRef = nullptr;

		if(GraphicsDeviceRef_create(
			instRef, &selected, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, nullptr,
			&reserve, &deviceRef, &t->err
		)) {

			Device dev = Device::share(deviceRef);

			RefPtr_dec(&deviceRef);

			gfx::DescriptorHeap heap = dev.defaultHeap();

			Test_assert(t, "accountCapClamped", heap.data()->info.maxAccelerationStructures == U16_MAX);

			//The accounting accepts tables out of the clamped capacity: 16 are taken by the default
			// table, so a table of 3 still fits inside the U16_MAX that survived the clamp

			const DescriptorBinding three[1] = { makeAccountBinding(EGfxRegisterType_AccelerationStructure, 3, 0, 0) };
			gfx::DescriptorLayout threeLayout;
			gfx::DescriptorTable first;

			//Pairs with accountCapClamped: this row proves the clamped heap still serves tables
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

	//Zero reserved: the heap holds exactly the bindless set, so a second table is refused on the table
	// slots, which the accounting checks before any type; a zero-descriptor layout reaches that check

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
