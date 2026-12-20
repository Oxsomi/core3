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

//graphics/test/interface/test_graphics_descriptors.cpp
//
//Descriptor layout and table modules (11, 40): the API neutral descriptor machinery.
//Written against the C++ layer (graphics/graphics.hpp) rather than the C API.
//Same coverage as the C module it replaces, minus the teardown: every handle here releases itself, so there
//is no clean label, no goto chain and no ordered list of RefPtr_dec calls to keep in step with the locals.
//What is left is the test.
//Bindless lives in test_graphics_bindless.c, bindful in test_graphics_bindful.c.
//These need a live device and are called once per adapter from the device test loop.
//Modules 7 to 10 live in Test_graphicsDeviceForApi (test_graphics_interface.c), which brings up the device
//the rest of these run against.

#include "test_graphics_shared.hpp"

using namespace oxc::c;

namespace {

	//DescriptorBinding is a plain C struct with no wrapper and every binding these modules declare is compute
	//visible, so one maker keeps each declaration to a line rather than four assignments.

	DescriptorBinding Test_makeBinding(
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

	//Allocates until the binding is full, returning a bitmask of the slots it got.
	//A slot that repeats or lands outside the array stops the fill, so a full mask is the only way to pass.

	U64 Test_fillDescriptorBinding(
		Test *t,
		oxc::gfx::DescriptorTable &table,
		const Descriptor &desc,
		Bool maintainRef,
		U64 count
	) noexcept {

		U64 taken = 0;

		for (U64 i = 0; i < count; ++i) {

			U64 arrayId = U64_MAX;

			if(!table.alloc(0, arrayId, desc, maintainRef, &t->err))
				break;

			if(arrayId >= count || ((taken >> arrayId) & 1))
				break;

			taken |= (U64) 1 << arrayId;
		}

		return taken;
	}
}

// -- 11. DescriptorLayout / DescriptorTable --------------------------------------

//Builds a small explicit layout, a heap sized for it and a table on top of both, then checks the invariants the
// headers promise before tearing all of it back down.
//The layout is bindless where the device has the feature and bindful where it doesn't, so whichever adapter CI
// hands us exercises one of the two paths.

extern "C" void Test_graphicsDescriptorTable(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "DescriptorLayout");

	//The harness owns this ref, so it is borrowed rather than adopted.

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	const Bool hasBindless = (dev.info().capabilities.flags.features & EGraphicsFeatures_Bindless) != 0;

	//Declared in the order the destructors have to unwind in reverse.
	//The table reads the layout while it's being freed but never took a ref on it, so it has to go first.

	oxc::gfx::DescriptorHeap heap;
	oxc::gfx::DescriptorLayout layout;
	oxc::gfx::DescriptorTable table;
	oxc::gfx::DeviceBuffer buffer;

	//Two arrays and one single descriptor, all byte address buffers so no texture format rules come into play.
	//SPIRV wants unique binding ids within a set and DXIL wants non overlapping ranges per register type;
	// t0-t3, u4-u7 and t8 satisfies both, so the test doesn't have to know which api it's running on.

	CharString bindingNames[3] = {
		oxc::gfx::name("testBuffers"), oxc::gfx::name("testRWBuffers"), oxc::gfx::name("testBuffer")
	};

	DescriptorBinding bindings[3] = {
		Test_makeBinding(EGfxRegisterType_ByteAddressBuffer, 4, 0, 0),
		Test_makeBinding((EGfxRegisterType)(EGfxRegisterType_ByteAddressBuffer | EGfxRegisterType_IsWrite), 4, 0, 4),
		Test_makeBinding(EGfxRegisterType_ByteAddressBuffer, 1, 0, 8)
	};

	const CharString layoutName = oxc::gfx::name("Test descriptor layout");

	//Parameter validation.
	//Every info here refs stack memory, so a rejected create has nothing to leak.

	DescriptorLayoutInfo info{};
	info.flags = hasBindless ? EDescriptorLayoutFlags_AllowBindlessOnArrays : EDescriptorLayoutFlags_None;

	Test_assert(t, "bindingsRef", ListDescriptorBinding_createRefConst(bindings, 3, &info.bindings, e_rr));
	Test_assert(t, "namesRef", ListCharString_createRefConst(bindingNames, 3, &info.bindingNames, e_rr));

	//A null device, a null info or a null out parameter has no wrapper spelling by design, so these three stay
	// on the C entry point; everything below that only has a bad info goes through the wrapper.

	DescriptorLayoutRef *badLayout = nullptr;

	Test_assert(t, "layoutNullDevice", !GraphicsDeviceRef_createDescriptorLayout(
		nullptr, &info, &layoutName, &badLayout, nullptr
	));

	Test_assert(t, "layoutNullInfo", !GraphicsDeviceRef_createDescriptorLayout(
		deviceRef, nullptr, &layoutName, &badLayout, nullptr
	));

	Test_assert(t, "layoutNullOut", !GraphicsDeviceRef_createDescriptorLayout(
		deviceRef, &info, &layoutName, nullptr, nullptr
	));

	//A constant buffer has to declare its size and push constants belong in a pipeline layout, not a descriptor layout.

	DescriptorBinding sizelessCBuffer = Test_makeBinding(EGfxRegisterType_ConstantBuffer, 1, 0, 0);

	DescriptorBinding pushConstant = Test_makeBinding(EGfxRegisterType_PushConstants, 1, 0, 0);
	pushConstant.constantBufferSize = 16;

	DescriptorLayoutInfo cbufferInfo{};
	DescriptorLayoutInfo pushInfo{};

	Test_assert(t, "cbufferRef", ListDescriptorBinding_createRefConst(&sizelessCBuffer, 1, &cbufferInfo.bindings, e_rr));

	Test_assert(t, "pushRef", ListDescriptorBinding_createRefConst(&pushConstant, 1, &pushInfo.bindings, e_rr));

	oxc::gfx::DescriptorLayout rejected;

	Test_assert(t, "layoutSizelessCBuffer", !dev.createDescriptorLayout(cbufferInfo, "Test descriptor layout", rejected));
	Test_assert(t, "layoutPushConstants", !dev.createDescriptorLayout(pushInfo, "Test descriptor layout", rejected));

	//Bindless and push descriptors exclude each other.
	//On a device without bindless the flag on its own is already illegal, so this is rejected either way.

	DescriptorLayoutInfo mixedInfo{};

	mixedInfo.flags = (EDescriptorLayoutFlags)(
		EDescriptorLayoutFlags_AllowBindlessOnArrays | EDescriptorLayoutFlags_HasPushDescriptors
	);

	Test_assert(t, "mixedRef", ListDescriptorBinding_createRefConst(bindings, 3, &mixedInfo.bindings, e_rr));

	Test_assert(t, "layoutBindlessPushDescriptors", !dev.createDescriptorLayout(mixedInfo, "Test descriptor layout", rejected));

	Test_assert(t, "layoutRejectedNothing", !badLayout && !rejected);

	//A SubpassInput visible to any stage but the pixel stage is refused; only Vulkan has SubpassInput to accept it

	DescriptorBinding subpass = Test_makeBinding(EGfxRegisterType_SubpassInput, 1, 0, 0);
	subpass.visibility = 1 << EGfxPipelineStage_Compute;

	DescriptorLayoutInfo subpassInfo{};
	Test_assert(t, "subpassRef", ListDescriptorBinding_createRefConst(&subpass, 1, &subpassInfo.bindings, e_rr));

	oxc::gfx::DescriptorLayout subpassRefused, subpassAccepted;
	Error subpassErr = Error_none();

	Test_assert(t, "subpassComputeRefused",
		!dev.createDescriptorLayout(subpassInfo, "Test descriptor layout", subpassRefused, &subpassErr) &&
		subpassErr.genericError == EGenericError_InvalidState && !subpassErr.paramId && subpassErr.errorSubId == 9
	);

	subpass.visibility = 1 << EGfxPipelineStage_Pixel;

	if(dev.api() == EGraphicsApi_Vulkan)
		Test_assert(t, "subpassPixelAccepted",
			dev.createDescriptorLayout(subpassInfo, "Test descriptor layout", subpassAccepted, e_rr)
		);

	//Overlapping bindings and bindless arrays that are too large

	{
		using namespace oxc::c;

		const EGfxRegisterType type = EGfxRegisterType_ByteAddressBuffer;
		const Bool isVulkan = dev.api() == EGraphicsApi_Vulkan;

		const struct {
			const C8 *name;
			DescriptorBinding bindings[2];
			Bool allowed;
		} rows[] = {
			{ "sameBinding", { Test_makeBinding(type, 1, 0, 5), Test_makeBinding(type, 1, 0, 5) }, false },
			{ "otherSpace", { Test_makeBinding(type, 1, 0, 5), Test_makeBinding(type, 1, 1, 5) }, true },
			{ "insideArray", { Test_makeBinding(type, 4, 0, 0), Test_makeBinding(type, 1, 0, 3) }, isVulkan }
		};

		for(const auto &row : rows) {

			DescriptorLayoutInfo layoutInfo{};
			Test_assert(t, row.name, ListDescriptorBinding_createRefConst(row.bindings, 2, &layoutInfo.bindings, e_rr));

			oxc::gfx::DescriptorLayout result;
			Error err = Error_none();
			const Bool created = dev.createDescriptorLayout(layoutInfo, "Test overlapping bindings", result, &err);
			Test_assert(t, row.name, created == row.allowed);
			Test_assert(t, row.name, created || (err.genericError == EGenericError_InvalidOperation && err.errorSubId == 3));
		}

		for(U32 i = 0; i < 2 && hasBindless; ++i) {

			const DescriptorBinding array = Test_makeBinding(type, BindlessDescriptor_MaxArrayCount + i, 0, 2);
			DescriptorLayoutInfo layoutInfo{};
			layoutInfo.flags = EDescriptorLayoutFlags_AllowBindlessAny;
			Test_assert(t, "bindlessArray", ListDescriptorBinding_createRefConst(&array, 1, &layoutInfo.bindings, e_rr));

			oxc::gfx::DescriptorLayout result;
			Error err = Error_none();
			const Bool created = dev.createDescriptorLayout(layoutInfo, "Test bindless array", result, &err);
			Test_assert(t, "bindlessArraySize", created == !i);
			Test_assert(t, "bindlessArrayError", created || err.errorSubId == 4);
		}
	}

	//A heap of its own, sized for exactly the 9 buffer descriptors the layout declares.

	DescriptorHeapInfo heapInfo{};
	heapInfo.flags = hasBindless ? EDescriptorHeapFlags_AllowBindless : EDescriptorHeapFlags_None;
	heapInfo.maxBuffersRW = 9;
	heapInfo.maxDescriptorTables = 1;

	DescriptorHeapInfo emptyHeapInfo{};
	emptyHeapInfo.maxDescriptorTables = 1;

	const CharString heapName = oxc::gfx::name("Test descriptor heap");
	DescriptorHeapRef *badHeap = nullptr;

	Test_assert(
		t, "heapNullDevice", !GraphicsDeviceRef_createDescriptorHeap(nullptr, &heapInfo, &heapName, &badHeap, nullptr)
	);

	Test_assert(
		t, "heapNullInfo", !GraphicsDeviceRef_createDescriptorHeap(deviceRef, nullptr, &heapName, &badHeap, nullptr)
	);

	Test_assert(t, "heapNoDescriptors", !dev.createDescriptorHeap(emptyHeapInfo, "Test descriptor heap", heap));

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Test descriptor heap", heap, e_rr)))
		return;

	//Real layout create; the info is moved into the layout, which is what the emptied lists below check.

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(info, "Test descriptor layout", layout, e_rr)))
		return;

	Test_assert(t, "layoutTypeId", layout.handle()->refPtrType->typeId == (TypeId) EGraphicsTypeId_DescriptorLayout);
	Test_assert(t, "layoutInfoMoved", !info.bindings.ptr && !info.bindingNames.ptr);

	const DescriptorLayout *layoutPtr = layout.data();

	Test_assert(t, "layoutDevice", layoutPtr->device == deviceRef);
	Test_assert(t, "layoutBindingCount", layoutPtr->info.bindings.length == 3);
	Test_assert(t, "layoutNameCount", layoutPtr->info.bindingNames.length == 3);
	Test_assert(t, "layoutOwnsBindings", !ListDescriptorBinding_isRef(layoutPtr->info.bindings));
	Test_assert(t, "layoutArrayCount", layoutPtr->info.bindings.ptr[0].count == 4);
	Test_assert(t, "layoutSingleCount", layoutPtr->info.bindings.ptr[2].count == 1);
	Test_assert(t, "layoutAnyResource", layoutPtr->anyResource);
	Test_assert(t, "layoutNoSampler", !layoutPtr->anySampler);

	//Only arrays become bindless types, and there can be at most 15 of them because of BindlessDescriptor's layout.
	//Without the feature the layout is bindful, so neither mapping exists at all.

	if (hasBindless) {

		if(Test_assert(t, "bindlessTypeCount", layoutPtr->bindlessTypeToBinding.length == 2)) {
			Test_assert(t, "bindlessType0", !layoutPtr->bindlessTypeToBinding.ptr[0]);
			Test_assert(t, "bindlessType1", layoutPtr->bindlessTypeToBinding.ptr[1] == 1);
		}

		if(Test_assert(t, "bindlessMapCount", layoutPtr->bindingToBindlessType.length == 3)) {
			Test_assert(t, "bindlessMap0", !layoutPtr->bindingToBindlessType.ptr[0]);
			Test_assert(t, "bindlessMap1", layoutPtr->bindingToBindlessType.ptr[1] == 1);
			Test_assert(t, "bindlessMapNonArray", layoutPtr->bindingToBindlessType.ptr[2] == U8_MAX);
		}
	}

	else {
		Test_assert(t, "noBindlessTypes", !layoutPtr->bindlessTypeToBinding.length);
		Test_assert(t, "noBindlessMap", !layoutPtr->bindingToBindlessType.length);
	}

	//Table create + validation.

	Test_setModule(t, "DescriptorTable");

	const CharString tableName = oxc::gfx::name("Test descriptor table");
	DescriptorTableRef *badTable = nullptr;

	Test_assert(t, "tableNullParent", !DescriptorHeapRef_createDescriptorTable(
		nullptr, layout.handle(), EDescriptorTableFlags_None, &tableName, &badTable, nullptr
	));

	Test_assert(t, "tableNullLayout", !DescriptorHeapRef_createDescriptorTable(
		heap.handle(), nullptr, EDescriptorTableFlags_None, &tableName, &badTable, nullptr
	));

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Test descriptor table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	Test_assert(t, "tableTypeId", table.handle()->refPtrType->typeId == (TypeId) EGraphicsTypeId_DescriptorTable);

	const DescriptorTable *tablePtr = table.data();

	Test_assert(t, "tableParent", tablePtr->parent == heap.handle());
	Test_assert(t, "tableLayout", tablePtr->layout == layout.handle());
	Test_assert(t, "tableBindingCount", tablePtr->bindings.length == 3);
	Test_assert(t, "tableNoResources", !tablePtr->resources.list.length);

	//The heap was created with room for a single table, which is what maxDescriptorTables means.

	oxc::gfx::DescriptorTable secondTable;

	Test_assert(t, "tableOutOfSlots", !heap.createTable(layout, "Test descriptor table", secondTable));
	Test_assert(t, "tableRejectedNothing", !badTable && !secondTable);

	//Register names resolve to their binding index, anything else doesn't resolve at all.

	Test_assert(t, "resolveFirst", !table.resolveRegisterName("testBuffers"));
	Test_assert(t, "resolveLast", table.resolveRegisterName("testBuffer") == 2);
	Test_assert(t, "resolveMissing", table.resolveRegisterName("notARegister") == U64_MAX);

	//A buffer to point descriptors at; the read only bindings above require ShaderRead on the resource.

	if(!Test_assert(t, "bufferCreate", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, "Test descriptor table buffer", 256, buffer, nullptr,
		e_rr
	)))
		return;

	const Descriptor desc = Descriptor_buffer(buffer.handle(), 0, 0, nullptr, 0);
	U64 arrayId = U64_MAX;

	//Allocating picks a free slot in an array, so a binding with a count of 1 has nothing to pick from.

	Test_assert(t, "allocOnNonArray", !table.alloc(2, arrayId, desc));
	Test_assert(t, "allocOutOfBounds", !table.alloc(3, arrayId, desc));

	//The wrapper hands the slot back through a reference, so a null out parameter is another one that only the
	// C entry point can spell.

	Test_assert(
		t, "allocNullArrayId", !DescriptorTableRef_allocDescriptor(table.handle(), 0, nullptr, false, &desc, nullptr)
	);

	//That single descriptor is set through its binding index instead.
	//maintainRef stays false, so the table doesn't take ownership of the resource.

	Test_assert(t, "setSingle", table.set(2, 0, desc, false, e_rr));
	Test_assert(t, "setSingleNoRef", !tablePtr->resources.list.length);
	Test_assert(t, "setSingleOOB", !table.set(2, 1, desc));
	Test_assert(t, "unsetSingle", table.unset(2, 0, 1, e_rr));

	//The plural setter, which nothing else in the suite reaches directly: setDescriptor and the by name forms
	// all funnel through it with a length fixed at 1, so its range handling was never exercised.
	//Binding 0 is the count 4 array, so arrayId 1 with 2 descriptors fits and arrayId 3 with 2 runs off the end.

	Test_assert(t, "setMany", table.setRange(0, 1, { desc, desc }, false, e_rr));
	Test_assert(t, "setManyNoRef", !tablePtr->resources.list.length);
	Test_assert(t, "setManyOOB", !table.setRange(0, 3, { desc, desc }));
	Test_assert(t, "unsetMany", table.unset(0, 1, 2, e_rr));

	//An empty list has nothing to bind and has to be refused on both binding shapes.
	//The array case is the one that mattered: it used to report success while binding nothing, because the
	// comparison loop simply ran zero times.
	//The single case indexed element 0 of a list that has none.
	//Spelled out rather than written as {}, so it is the plural overload that is picked here and not the
	// single descriptor one.

	Test_assert(t, "setNoneSingle", !table.setRange(2, 0, {}));
	Test_assert(t, "setNoneArray", !table.setRange(0, 0, {}));

	//The by name variants resolve the register name first, so they're the same operations routed differently
	// and an unknown name has to be refused everywhere rather than defaulting to binding 0.

	Test_assert(t, "setByName", table.setByName("testBuffer", desc, 0, false, e_rr));
	Test_assert(t, "unsetByName", table.unsetByName("testBuffer", 0, 1, e_rr));
	Test_assert(t, "setByNameMissing", !table.setByName("notARegister", desc));

	//Named for the same reason the empty list above is: a one element brace would pick the single descriptor
	// overload rather than the plural one.

	Test_assert(t, "setManyByName", table.setRangeByName("testBuffers", { desc }, 0, false, e_rr));
	Test_assert(t, "unsetManyByName", table.unsetByName("testBuffers", 0, 1, e_rr));
	Test_assert(t, "unsetByNameMissing", !table.unsetByName("notARegister", 0, 1));

	Test_assert(t, "allocByName", table.allocByName("testBuffers", arrayId, desc, false, e_rr));
	Test_assert(t, "allocByNameId", arrayId < 4);
	Test_assert(t, "unsetAllocByName", table.unsetByName("testBuffers", arrayId, 1, e_rr));
	Test_assert(t, "allocByNameNonArray", !table.allocByName("testBuffer", arrayId, desc));
	Test_assert(t, "allocByNameMissing", !table.allocByName("notARegister", arrayId, desc));

	//Buffer descriptor start and length against the device limits.

	{
		using namespace oxc::c;

		const GraphicsDeviceCapabilities &caps = dev.info().capabilities;
		const U64 limit = caps.maxBufferDescriptorRange;
		const U64 alignment = caps.minBufferViewOffsetAlignment;
		const U64 bigLen = (limit &~ (U64) 3) + 2 * alignment;
		EGraphicsResourceFlag bigFlags = EGraphicsResourceFlag_None;

		if(limit && oxc::gfxtest::bigBufferFits(dev, bigLen, bigFlags)) {

			Error err = Error_none();
			oxc::gfx::DeviceBuffer bigBuffer;

			if(!Test_assert(t, "bigBufferCreate", dev.createBuffer(
				EDeviceBufferUsage_None, (EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | bigFlags),
				"Test descriptor table big buffer", bigLen, bigBuffer, nullptr, &err
			)))
				return;

			const Descriptor offsetDesc = Descriptor_buffer(bigBuffer.handle(), 2 * alignment, 0, NULL, 0);
			const Descriptor tooLong = Descriptor_buffer(bigBuffer.handle(), alignment, 0, NULL, 0);

			Test_assert(t, "offsetDescriptorAccepted", table.set(2, 0, offsetDesc, false, &err));
			err = Error_none();

			const Bool lengthRefused = !table.set(2, 0, tooLong, false, &err);

			Test_assert(
				t, "lengthRefused", lengthRefused && err.genericError == EGenericError_OutOfBounds &&
				err.paramId == 3 && !err.errorSubId && err.paramValue0 == bigLen - alignment && err.paramValue1 == limit
			);

			if(alignment > 4) {

				err = Error_none();

				const Descriptor misaligned = Descriptor_buffer(
					bigBuffer.handle(), alignment + 4, alignment + 8, NULL, 0
				);

				const Bool alignRefused = !table.set(2, 0, misaligned, false, &err);

				Test_assert(
					t, "offsetAlignmentRefused", alignRefused && err.genericError == EGenericError_OutOfBounds &&
					err.paramId == 3 && !err.errorSubId && err.paramValue0 == alignment + 4 && err.paramValue1 == alignment
				);
			}

			Test_assert(t, "unsetBigBuffer", table.unset(2, 0, 1, e_rr));
		}

		else Test_print(t, "Buffer descriptor range rows: the big buffer doesn't fit on this device, skipping");
	}

	if (hasBindless) {

		//A bindless allocation finds the array whose register type matches, which is the first binding here.

		U16 bindId = U16_MAX;
		U8 bindlessTypeId = U8_MAX;

		Test_assert(t, "allocBindless", table.allocBindless(
			EGfxRegisterType_ByteAddressBuffer, 0, bindId, bindlessTypeId, arrayId, desc, false, e_rr
		));

		Test_assert(t, "allocBindlessBinding", !bindId);
		Test_assert(t, "allocBindlessType", !bindlessTypeId);
		Test_assert(t, "allocBindlessArrayId", !arrayId);
		Test_assert(t, "unsetBindless", table.unset(bindId, arrayId, 1, e_rr));

		//findBindlessRegister answers "where would a resource like this go", so the type has to match a binding

		U16 foundBind = U16_MAX;
		U8 foundType = U8_MAX;

		Test_assert(t, "findRegister", table.findBindlessRegister(
			EGfxRegisterType_ByteAddressBuffer, 0, foundBind, foundType, buffer.handle(), 0, e_rr
		));

		Test_assert(t, "findRegisterBinding", !foundBind && !foundType);

		Test_assert(t, "findRegisterMissing", !table.findBindlessRegister(
			EGfxRegisterType_Sampler, 0, foundBind, foundType, buffer.handle()
		));

		//Resources can be routed into a table of the caller's own, which is what every creator's trailing
		// bindlessTable parameter is for; leaving it null routes into the device's own table instead.

		oxc::gfx::DeviceBuffer routed;

		Test_assert(t, "routedCreate", dev.createBuffer(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderReadBindless, "Test routed buffer", 256,
			routed, &table, e_rr
		));

		if (routed) {

			Test_assert(t, "routedTable", routed.data()->bindlessDescriptorTable == table.handle());
			Test_assert(t, "routedHandle", routed.readHandle() != BindlessDescriptor_None);
			Test_assert(t, "routedValid", BindlessDescriptor_isValid(deviceRef, table.handle(), routed.readHandle()));
			Test_assert(t, "routedNoWriteHandle", routed.writeHandle() == BindlessDescriptor_None);
		}
	}

	//A layout without bindings

	{
		using namespace oxc::c;

		DescriptorLayoutInfo emptyInfo{};
		oxc::gfx::DescriptorLayout emptyLayout;
		oxc::gfx::DescriptorHeap otherHeap;
		oxc::gfx::DescriptorTable emptyTable;

		const Bool created =
			dev.createDescriptorLayout(emptyInfo, "Test empty layout", emptyLayout, e_rr) &&
			dev.createDescriptorHeap(heapInfo, "Test empty layout heap", otherHeap, e_rr) &&
			otherHeap.createTable(emptyLayout, "Test empty layout table", emptyTable, EDescriptorTableFlags_None, e_rr);

		Test_assert(t, "emptyLayoutTable", created);

		PipelineLayoutInfo pipelineInfo{};
		pipelineInfo.bindings = emptyLayout.handle();

		oxc::gfx::PipelineLayout pipelineLayout;
		const Bool createdPipeline = dev.createPipelineLayout(pipelineInfo, "Test empty layout", pipelineLayout, e_rr);
		Test_assert(t, "emptyLayoutPipeline", createdPipeline);
	}

	//The table still works after the caller released the layout

	{
		using namespace oxc::c;

		DescriptorLayoutInfo refInfo{};
		DescriptorHeapInfo refHeapInfo{};
		refHeapInfo.maxBuffersRW = 9;
		refHeapInfo.maxDescriptorTables = 1;

		oxc::gfx::DescriptorHeap refHeap;
		oxc::gfx::DescriptorLayout refLayout;
		oxc::gfx::DescriptorTable refTable;

		const Bool created =
			ListDescriptorBinding_createRefConst(bindings, 3, &refInfo.bindings, e_rr) &&
			dev.createDescriptorHeap(refHeapInfo, "Test ref heap", refHeap, e_rr) &&
			dev.createDescriptorLayout(refInfo, "Test ref layout", refLayout, e_rr) &&
			refHeap.createTable(refLayout, "Test ref table", refTable, EDescriptorTableFlags_None, e_rr);

		if(!Test_assert(t, "refCreate", created))
			return;

		Test_assert(t, "refTableKeepsLayout", AtomicI64_load(&refLayout.handle()->refCount) == 2);
		refLayout.release();

		const Descriptor refDesc = Descriptor_buffer(buffer.handle(), 0, 0, nullptr, 0);
		Test_assert(t, "refSetThroughTable", refTable.set(2, 0, refDesc, false, e_rr));
		Test_assert(t, "refUnsetThroughTable", refTable.unset(2, 0, 1, e_rr));
	}
}

// -- Counter placement: an append/consume counter offset must be 4096 byte aligned ---

extern "C" void Test_graphicsDescriptorCounter(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::c;

	Error *e_rr = &t->err;

	Test_setModule(t, "DescriptorTable/counter");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	//An append/consume binding carries the write flag, and a structured buffer's stride can't be 0.

	DescriptorBinding atomicBinding = Test_makeBinding(
		(EGfxRegisterType)(EGfxRegisterType_StructuredBufferAtomic | EGfxRegisterType_IsWrite), 1, 0, 0
	);

	atomicBinding.structedBufferStride = 4;

	CharString bindingNames[1] = { oxc::gfx::name("counterBuffers") };

	oxc::gfx::DescriptorLayout layout;
	oxc::gfx::DescriptorHeap heap;
	oxc::gfx::DescriptorTable table;
	oxc::gfx::DeviceBuffer resource, counter;

	DescriptorLayoutInfo info{};

	Test_assert(t, "bindingsRef", ListDescriptorBinding_createRefConst(&atomicBinding, 1, &info.bindings, e_rr));
	Test_assert(t, "namesRef", ListCharString_createRefConst(bindingNames, 1, &info.bindingNames, e_rr));

	DescriptorHeapInfo heapInfo{};
	heapInfo.maxBuffersRW = 1;
	heapInfo.maxDescriptorTables = 1;

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Test counter heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(info, "Test counter layout", layout, e_rr)))
		return;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Test counter table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "resourceCreate", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderWrite, "Test counter resource", 256, resource,
		nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "counterCreate", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Test counter buffer", 8192, counter, nullptr, e_rr
	)))
		return;

	Error unalignedErr = Error_none();

	const Descriptor unalignedDesc = Descriptor_buffer(resource.handle(), 0, 0, counter.handle(), 16);
	const Bool unalignedRefused = !table.set(0, 0, unalignedDesc, false, &unalignedErr);

	Test_assert(t, "counterOffsetUnaligned", unalignedRefused &&
		unalignedErr.genericError == EGenericError_InvalidParameter && unalignedErr.paramId == 3 &&
		unalignedErr.errorSubId == 1
	);

	//An aligned offset reaches the next check, the shader write flag that this counter buffer doesn't have

	Error alignedErr = Error_none();

	const Descriptor alignedDesc = Descriptor_buffer(resource.handle(), 0, 0, counter.handle(), 4096);
	const Bool alignedRefused = !table.set(0, 0, alignedDesc, false, &alignedErr);

	Test_assert(t, "counterOffsetAligned", alignedRefused &&
		alignedErr.genericError == EGenericError_InvalidParameter && alignedErr.paramId == 3 &&
		alignedErr.errorSubId == 0
	);
}

// -- 40. Descriptor allocation: filling a binding, recycling, resources in flight -

//Every descriptor test above allocates a single slot and hands it straight back, so the allocator was only ever
// asked for slot 0 of an array.
//This fills a binding to its declared count instead, which is what real code does the moment a scene holds more
// than a couple of exposed buffers or acceleration structures.
//It runs in two halves, because "the slot came back" and "the slot came back while the gpu still held the
// resource" are separate paths: the first frees descriptors nothing ever touched, the second frees descriptors
// the table owns a reference through and whose buffer is in flight in a submitted command list.

extern "C" void Test_graphicsDescriptorAlloc(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "DescriptorTable/alloc");

	//The harness owns this ref, so it is borrowed rather than adopted.

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);

	//Declared in the order the destructors have to unwind in reverse, the buffer before the table that keeps a
	// reference to it.

	oxc::gfx::DescriptorHeap heap;
	oxc::gfx::DescriptorLayout layout;
	oxc::gfx::DescriptorTable table;
	oxc::gfx::DeviceBuffer buffer;
	oxc::gfx::RenderTexture target;
	oxc::gfx::CommandList commandList;

	//One array of 8, small enough to fill exhaustively and big enough that the bitset behind it spans more than
	// the handful of slots the rest of the suite ever touches.
	//Bindless is deliberately left out of both the layout and the heap, so this runs the same on every adapter.

	const U64 count = 8;

	CharString bindingName = oxc::gfx::name("allocBuffers");
	DescriptorBinding binding = Test_makeBinding(EGfxRegisterType_ByteAddressBuffer, 8, 0, 0);

	DescriptorLayoutInfo info{};

	Test_assert(t, "allocBindingRef", ListDescriptorBinding_createRefConst(&binding, 1, &info.bindings, e_rr));
	Test_assert(t, "allocNameRef", ListCharString_createRefConst(&bindingName, 1, &info.bindingNames, e_rr));

	DescriptorHeapInfo heapInfo{};
	heapInfo.maxBuffersRW = 8;
	heapInfo.maxDescriptorTables = 1;

	if(!Test_assert(t, "allocHeapCreate", dev.createDescriptorHeap(heapInfo, "Descriptor alloc heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "allocLayoutCreate", dev.createDescriptorLayout(info, "Descriptor alloc layout", layout, e_rr)))
		return;

	if(!Test_assert(t, "allocTableCreate", heap.createTable(
		layout, "Descriptor alloc table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "allocBufferCreate", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, "Descriptor alloc buffer", 256, buffer, nullptr, e_rr
	)))
		return;

	const DescriptorTable *tablePtr = table.data();
	const Descriptor desc = Descriptor_buffer(buffer.handle(), 0, 0, nullptr, 0);

	//Nothing in flight first: the allocator on its own, with no owner of the buffer other than this function.
	//The binding declares 8 slots, so 8 allocations have to succeed and each has to land on a slot of its own.

	Test_assert(t, "fillToCount", Test_fillDescriptorBinding(t, table, desc, false, count) == 0xFF);

	//Only a full binding may refuse, and refusing has to leave the caller's id alone rather than report a slot
	// off the end of the array.

	U64 overflowId = U64_MAX;

	Test_assert(t, "allocPastCount", !table.alloc(0, overflowId, desc));
	Test_assert(t, "allocPastCountNothing", overflowId == U64_MAX);

	//Freeing a slot in the middle proves the search finds a hole rather than tracking a high water mark.

	U64 recycled = U64_MAX;

	Test_assert(t, "freeMiddle", table.unset(0, 3, 1, e_rr));
	Test_assert(t, "reallocMiddle", table.alloc(0, recycled, desc, false, e_rr));
	Test_assert(t, "reallocMiddleId", recycled == 3);
	Test_assert(t, "allocFullAgain", !table.alloc(0, overflowId, desc));

	//Releasing the whole binding has to give all 8 slots back, not only the ones below some internal bound.

	Test_assert(t, "freeAll", table.unset(0, 0, count, e_rr));
	Test_assert(t, "refillToCount", Test_fillDescriptorBinding(t, table, desc, false, count) == 0xFF);
	Test_assert(t, "refillFreeAll", table.unset(0, 0, count, e_rr));

	//maintainRef was false throughout, so the table never took a reference of its own to give back.

	Test_assert(t, "refillNoRefs", !tablePtr->resources.list.length);

	//Now the same binding with the buffer genuinely in flight.
	//maintainRef makes the table hold a reference for as long as the descriptor lives and a submitted command
	// list makes the device hold one until that frame retires, so the descriptors below are freed with two other
	// owners still on the resource, which is what a resource released mid frame actually looks like.
	//The clear on a throwaway render target is the modify op the scope needs: an empty scope is dropped along
	// with its transitions, so the buffer would never reach the device's in flight list.

	if(!Test_assert(t, "allocTargetCreate", dev.createRenderTexture(
		4, 4, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Descriptor alloc target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "allocListCreate", dev.createCommandList(2 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	Transition transition{};
	transition.resource = buffer.handle();
	transition.stage = EPipelineStage_Compute;

	ImageRange all{};
	all.levelId = U32_MAX;
	all.layerId = U32_MAX;

	Bool recorded = Test_assert(t, "inFlightBegin", commandList.begin(true, e_rr));

	if (recorded) {

		oxc::gfx::CommandScope scope = commandList.scope({ transition }, 1, {}, e_rr);

		recorded =
			Test_assert(t, "inFlightScope", (Bool) scope) &&
			Test_assert(t, "inFlightClear", scope.clearImagef(F32x4_create4(0, 0, 0, 1), all, target.handle(), e_rr)) &&
			Test_assert(t, "inFlightScopeEnd", scope.end(e_rr));
	}

	recorded = recorded && Test_assert(t, "inFlightEnd", commandList.end(e_rr));

	if(!recorded)
		return;

	//The list only keeps what its transitions named, so this is what makes the submit below put the buffer in
	// flight instead of only the render target.

	Test_assert(t, "inFlightTracked", ListRefPtr_contains(commandList.data()->resources.list, buffer.handle(), 0, nullptr));

	Test_assert(t, "inFlightSubmit", dev.submit({ &commandList }, {}, 0, 0, e_rr));

	//Every descriptor points at the same buffer, so the table's resource list holds one entry with a count of 8.

	Test_assert(t, "inFlightFill", Test_fillDescriptorBinding(t, table, desc, true, count) == 0xFF);
	Test_assert(t, "inFlightRef", tablePtr->resources.list.length == 1);

	//Freed while the submit is still outstanding; the slots have to come back right away and the table has to
	// let go of every reference it took, even though the device is still holding one of its own.

	Test_assert(t, "inFlightFree", table.unset(0, 0, count, e_rr));
	Test_assert(t, "inFlightNoRefs", !tablePtr->resources.list.length);

	U64 duringId = U64_MAX;

	Test_assert(t, "inFlightRealloc", table.alloc(0, duringId, desc, true, e_rr));
	Test_assert(t, "inFlightReallocId", !duringId);
	Test_assert(t, "inFlightFreeAgain", table.unset(0, duringId, 1, e_rr));

	//And once the frame has actually retired the binding still hands out all 8, so the device releasing its own
	// reference afterwards stranded nothing.

	Test_assert(t, "inFlightWait", dev.wait(e_rr));
	Test_assert(t, "afterWaitFill", Test_fillDescriptorBinding(t, table, desc, true, count) == 0xFF);
	Test_assert(t, "afterWaitRef", tablePtr->resources.list.length == 1);

	//Freed explicitly rather than left for the table's own free to release.
	//Releasing on free is what the debug leak detector exists to report, so a test that relied on it warned on
	// every run (8 descriptors, every device); the in flight half above already frees the same way.

	Test_assert(t, "afterWaitFree", table.unset(0, 0, count, e_rr));
	Test_assert(t, "afterWaitNoRefs", !tablePtr->resources.list.length);
}
