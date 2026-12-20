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

//graphics/test/interface/test_graphics_bindful_layout.cpp
//
//Pipeline layout state that is not a descriptor: push constants, and the register space OxC3 reserves
//for its own per frame globals.
//Split out of test_graphics_bindful.c, which had grown to 24 modules in one file.
//
//Written against the C++ layer (graphics/graphics.hpp): every handle releases itself, so there is no clean
//label, no goto chain and no ordered list of RefPtr_dec calls to keep in step with the locals.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc::gfx;
using namespace oxc::c;
using namespace oxc::gfxtest;

// -- 63. Push constants ---------------------------------------------------------

//Push constants are root constants rather than descriptors: the values ride in the command stream instead
// of the heap, so nothing about them goes through a table. That also means a root signature switch drops
// them on D3D12, which is why the backends re-emit at the work op rather than at the write.
//Two dispatches with different constants and no rebinding between them prove the re-emit really happens.

namespace {

	struct TestBindfulPushData {
		U32 scale, bias, xorMask, offset;
	};
}

extern "C" void Test_graphicsBindfulPushConstants(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "Bindful/pushConstants");

	Device dev = Device::share(deviceRef);

	OwnedSHFile file(dev.alloc());

	if (!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushconst.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping push constant tests");
		return;
	}

	const U32 entryId = entry(t, dev, file.list, "main");

	if(entryId == U32_MAX)
		return;

	//Matched by shape rather than by name, which is what the engine's own copy shaders do: a global struct
	// becomes the implicit $Globals cbuffer on DXIL, so its register never carries the variable's name.
	//Vulkan reflects it as a real push constant register, so both backends land on the same binding here.

	OwnedLayoutInfo layoutInfo(dev.alloc());
	DescriptorBinding pushConstants{};

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		file.list, entryId, layoutInfo.list, nullptr, &pushConstants, {}, nullptr,
		EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants, e_rr
	)))
		return;

	if (!Test_assert(t, "detectedPushConstants", pushConstants.count != 0))
		return;

	Test_assert(t, "pushConstantSize", pushConstants.constantBufferSize == sizeof(TestBindfulPushData));

	oxc::gfx::DescriptorLayout layout;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(
		layoutInfo.list, "Push constant layout", layout, e_rr
	)))
		return;

	DescriptorHeapInfo heapInfo{};
	heapInfo.maxBuffersRW = 1;
	heapInfo.maxDescriptorTables = 1;

	oxc::gfx::DescriptorHeap heap;

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Push constant heap", heap, e_rr)))
		return;

	oxc::gfx::DescriptorTable table;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Push constant table", table, (EDescriptorTableFlags) 0, e_rr
	)))
		return;

	oxc::gfx::DeviceBuffer output;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Push constant output", 128 * sizeof(U32), output, nullptr, e_rr
	)))
		return;

	//The table holds no reference of its own, so the descriptor goes back before the buffer does.

	TableGuard tableGuard{ { &table } };

	const Descriptor outputDesc = Descriptor_buffer(output.handle(), 0, 0, nullptr, 0);

	Test_assert(t, "setOutput", table.setByName("output", outputDesc, 0, false, e_rr));

	PipelineLayoutInfo pipelineLayoutInfo{};
	pipelineLayoutInfo.bindings = layout.handle();
	pipelineLayoutInfo.pushConstants = pushConstants;

	oxc::gfx::PipelineLayout pipelineLayout;

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Push constant pipeline layout", pipelineLayout, e_rr
	)))
		return;

	oxc::gfx::Pipeline pipeline;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		file.list, "main", "Push constant pipeline", pipeline, {}, &pipelineLayout, e_rr
	)))
		return;

	oxc::gfx::CommandList commandList, emptyList;

	if(!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	const Transition transition = {
		.resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	//A dispatch without the constants written has to be refused: the range would hold whatever the last
	// pipeline left in it, which is exactly the garbage read this validation exists to prevent.
	//A partial write is refused for the same reason, and both live in their own scope because a refused
	// work op hides the whole scope.

	{
		oxc::gfx::CommandScope scope = commandList.scope({ transition }, 1, {}, e_rr);
		Test_assert(t, "scopeNeg", (Bool) scope);
		Test_assert(t, "bindHeapNeg", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTableNeg", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "bindPipelineNeg", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "dispatchWithoutConstants", !scope.dispatch1D(1, nullptr));

		const U32 tooSmall = 4;

		Test_assert(t, "setTooSmall", scope.setPushConstants(tooSmall, e_rr));
		Test_assert(t, "dispatchWrongSize", !scope.dispatch1D(1, nullptr));
		Test_assert(t, "scopeNegEnd", scope.end(e_rr));
	}

	//Two dispatches, different constants, nothing rebound in between: the second set only lands if the
	// backend re-emits at the work op rather than once at the bind

	//Disjoint output ranges, so both results survive and neither dispatch races the other for a slot

	const TestBindfulPushData first = { .scale = 3, .bias = 7, .xorMask = 0, .offset = 0 };
	const TestBindfulPushData second = { .scale = 5, .bias = 1, .xorMask = 0xFFu, .offset = 64 };

	{
		oxc::gfx::CommandScope scope = commandList.scope({ transition }, 2, {}, e_rr);
		Test_assert(t, "scope", (Bool) scope);
		Test_assert(t, "bindHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTable", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "setFirst", scope.setPushConstants(first, e_rr));
		Test_assert(t, "dispatchFirst", scope.dispatch1D(1, e_rr));
		Test_assert(t, "setSecond", scope.setPushConstants(second, e_rr));
		Test_assert(t, "dispatchSecond", scope.dispatch1D(1, e_rr));
		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (submitAndWait(t, dev, commandList))
		if (pullBuffer(t, dev, emptyList, output)) {

			//Each dispatch wrote its own half, so BOTH sets have to be visible: that is what proves the
			// second write reached the GPU instead of the first one being reused. Sharing one range instead
			// would just race the two dispatches, which says nothing about the push constants.

			const U32 *values = (const U32*) output.data()->cpuData.ptr;

			Bool allMatch = true;

			for(U32 i = 0; i < 64; ++i) {
				allMatch &= values[i] == ((i * first.scale + first.bias) ^ first.xorMask);
				allMatch &= values[i + 64] == ((i * second.scale + second.bias) ^ second.xorMask);
			}

			Test_assert(t, "pushConstantResults", allMatch);
		}
}

// -- 64. The reserved register space --------------------------------------------

//OxC3 binds its own per frame globals (frame id, time, swapchain descriptors) to a register space
// it keeps for itself, so a caller's layout may not put anything there.
//It matters now that anyone can build a layout: the globals used to sit at b0 space0, which is the first
// thing someone writing a constant buffer reaches for, and nothing would have told them they collided.

extern "C" void Test_graphicsBindfulReservedSpace(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/reservedSpace");

	Device dev = Device::share(deviceRef);

	//A layout that is legal in every respect except the space it asks for

	DescriptorBinding reserved = {
		.registerType = (EGfxRegisterType) (EGfxRegisterType_ByteAddressBuffer | EGfxRegisterType_IsWrite),
		.count = 1,
		.binding = { .space = OXC3_RESERVED_SPACE, .binding = 0 },
		.visibility = U32_MAX
	};

	const CharString reservedName = CharString_createRefCStrConst("collides");

	DescriptorLayoutInfo info{};
	ListDescriptorBinding_createRefConst(&reserved, 1, &info.bindings, nullptr);
	ListCharString_createRefConst(&reservedName, 1, &info.bindingNames, nullptr);

	oxc::gfx::DescriptorLayout layout;

	Test_assert(t, "reservedSpaceRefused", !dev.createDescriptorLayout(
		info, "Reserved space layout", layout, nullptr
	));

	Test_assert(t, "reservedSpaceNoLayout", !layout.valid());

	//The very same binding in another space is fine, which is what proves the space is the only objection.
	//On Vulkan a space is a descriptor set index bounded by the device's maxBoundDescriptorSets, so "one
	// space over" from 0xC3 would be refused there for a reason that has nothing to do with the reservation.
	//Set 3 is the highest every device is required to be able to bind, so it proves the same thing there.

	reserved.binding.space = dev.api() == EGraphicsApi_Vulkan ? 3 : OXC3_RESERVED_SPACE + 1;

	DescriptorLayoutInfo okInfo{};
	ListDescriptorBinding_createRefConst(&reserved, 1, &okInfo.bindings, nullptr);
	ListCharString_createRefConst(&reservedName, 1, &okInfo.bindingNames, nullptr);

	Test_assert(t, "neighbourSpaceAccepted", dev.createDescriptorLayout(
		okInfo, "Reserved space layout", layout, &t->err
	));
}

// -- 63. What a push descriptor and a copy are allowed to be --------------------

//Two rules that were each enforced in only half the stack, so a caller could build something the recorder
//would always refuse, or ask for something both backends quietly ignored.

extern "C" void Test_graphicsBindfulPushClass(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/pushClass");

	Device dev = Device::share(deviceRef);

	//A sampler has no root descriptor form on D3D12 and is refused where the layout is built.
	//A TEXTURE is
	// deliberately NOT refused there: the device builds a texture push itself for its rotated copy shaders,
	// so the layout has to keep accepting one, and the work op is where a texture push actually stops.
	//Pinning both halves keeps that split honest, since it is easy to read as an oversight and "fix" by
	// tightening the layout, which breaks device creation.

	const CharString pushName = CharString_createRefCStrConst("pushed");

	DescriptorBinding push = {
		.registerType = EGfxRegisterType_Sampler,
		.count = 1,
		.binding = { .space = 0, .binding = 0 },
		.visibility = U32_MAX
	};

	DescriptorLayoutInfo sampInfo{};
	sampInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	ListDescriptorBinding_createRefConst(&push, 1, &sampInfo.bindings, nullptr);
	ListCharString_createRefConst(&pushName, 1, &sampInfo.bindingNames, nullptr);

	oxc::gfx::DescriptorLayout layout;

	Test_assert(t, "samplerPushRefused", !dev.createDescriptorLayout(sampInfo, "Push class layout", layout, nullptr));
	Test_assert(t, "samplerPushNoLayout", !layout.valid());

	//A BAKED sampler is refused there too, which is the half a push descriptor layout used to accept.
	//D3D12 emits every immutable sampler as a root signature static sampler whichever layout declared it, so the
	// push descriptor set it sits in would mean something on Vulkan and nothing on D3D12; the regular layout is
	// the only place a sampler belongs.

	oxc::gfx::Sampler immutableSampler;

	const SamplerInfo immutableInfo = { .filter = ESamplerFilterMode_Nearest };

	if (Test_assert(t, "pushClassSamplerCreate", dev.createSampler(
		immutableInfo, "Push class sampler", immutableSampler, nullptr, true, &t->err
	))) {

		OwnedLayoutInfo bakedInfo(dev.alloc());
		bakedInfo.list.flags = EDescriptorLayoutFlags_HasPushDescriptors;

		U32 immutableId = 0;

		if (Test_assert(t, "pushClassAddImmutable", DescriptorLayoutInfo_addImmutableSampler(
			&bakedInfo.list, immutableSampler.handle(), &immutableId, dev.alloc(), &t->err
		))) {

			DescriptorBinding baked = push;
			baked.immutableSamplerId = immutableId;

			ListDescriptorBinding_createRefConst(&baked, 1, &bakedInfo.list.bindings, nullptr);
			ListCharString_createRefConst(&pushName, 1, &bakedInfo.list.bindingNames, nullptr);

			Test_assert(t, "immutableSamplerPushRefused", !dev.createDescriptorLayout(
				bakedInfo.list, "Push class layout", layout, nullptr
			));

			//The same baked sampler outside a push descriptor layout builds, which is what proves the push
			// descriptor set is the only objection rather than the sampler or the baking.

			bakedInfo.list.flags = EDescriptorLayoutFlags_None;

			Test_assert(t, "immutableSamplerRegularAccepted", dev.createDescriptorLayout(
				bakedInfo.list, "Push class layout", layout, &t->err
			));
		}
	}

	//Push descriptors in two spaces

	{
		using namespace oxc::c;

		DescriptorBinding spaces[2] = { push, push };
		spaces[0].registerType = spaces[1].registerType = EGfxRegisterType_ByteAddressBuffer;
		spaces[1].binding.space = 1;

		DescriptorLayoutInfo spacesInfo{};
		spacesInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
		ListDescriptorBinding_createRefConst(spaces, 2, &spacesInfo.bindings, nullptr);

		oxc::gfx::DescriptorLayout spacesLayout;
		Error err = Error_none();
		const Bool created = dev.createDescriptorLayout(spacesInfo, "Push two spaces", spacesLayout, &err);

		const Bool refused =
			!created && err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && !err.errorSubId;

		Test_assert(t, "pushTwoSpaces", refused);

		spaces[1].binding = { .space = 0, .binding = 1 };

		const Bool oneSpaceCreated = dev.createDescriptorLayout(spacesInfo, "Push one space", spacesLayout, &t->err);

		Test_assert(t, "pushOneSpace", oneSpaceCreated);
	}

	//The integer border colors are reserved: no sampler carries one, so neither backend has to describe a border
	// the other spells differently.

	SamplerInfo borderInfo = {
		.filter = ESamplerFilterMode_Nearest,
		.addressU = ESamplerAddressMode_ClampToBorder,
		.addressV = ESamplerAddressMode_ClampToBorder,
		.addressW = ESamplerAddressMode_ClampToBorder,
		.borderColor = ESamplerBorderColor_ReservedOpaqueWhiteInt
	};

	oxc::gfx::Sampler borderSampler;

	Test_assert(t, "reservedBorderRefused", !dev.createSampler(
		borderInfo, "Int border sampler", borderSampler, nullptr, true, nullptr
	));

	Test_assert(t, "reservedBorderNoSampler", !borderSampler.valid());

	//A layout baking one by value is refused too, since the layout is what creates that sampler.

	{
		OwnedLayoutInfo intValueInfo(dev.alloc());
		U32 intValueId = 0;

		if (Test_assert(t, "reservedBorderAddStatic", DescriptorLayoutInfo_addStaticSampler(
			&intValueInfo.list, borderInfo, &intValueId, dev.alloc(), &t->err
		))) {

			DescriptorBinding bakedInt = push;
			bakedInt.immutableSamplerId = intValueId;

			ListDescriptorBinding_createRefConst(&bakedInt, 1, &intValueInfo.list.bindings, nullptr);
			ListCharString_createRefConst(&pushName, 1, &intValueInfo.list.bindingNames, nullptr);

			Test_assert(t, "reservedBorderValueRefused", !dev.createDescriptorLayout(
				intValueInfo.list, "Int border layout", layout, nullptr
			));
		}
	}

	//The same sampler with the float border it stands in for builds, which is what proves the reserved value is
	// the objection rather than a bordered sampler.

	borderInfo.borderColor = ESamplerBorderColor_OpaqueWhiteFloat;

	Test_assert(t, "floatBorderSamplerCreate", dev.createSampler(
		borderInfo, "Float border sampler", borderSampler, nullptr, true, &t->err
	));

	//One layout bakes samplers by ref or by value, never both: the two share storage, so the first form added
	// decides which the layout holds and the other is refused.

	if (borderSampler.valid()) {

		{
			OwnedLayoutInfo mixedInfo(dev.alloc());
			U32 mixedId = 0;

			if (Test_assert(t, "mixAddValue", DescriptorLayoutInfo_addStaticSampler(
				&mixedInfo.list, borderInfo, &mixedId, dev.alloc(), &t->err
			)))
				Test_assert(t, "mixRefAfterValueRefused", !DescriptorLayoutInfo_addImmutableSampler(
					&mixedInfo.list, borderSampler.handle(), &mixedId, dev.alloc(), nullptr
				));
		}

		{
			OwnedLayoutInfo mixedInfo(dev.alloc());
			U32 mixedId = 0;

			if (Test_assert(t, "mixAddRef", DescriptorLayoutInfo_addImmutableSampler(
				&mixedInfo.list, borderSampler.handle(), &mixedId, dev.alloc(), &t->err
			)))
				Test_assert(t, "mixValueAfterRefRefused", !DescriptorLayoutInfo_addStaticSampler(
					&mixedInfo.list, borderInfo, &mixedId, dev.alloc(), nullptr
				));
		}
	}

	//A binding's id says which form it names through the static bit, and the layout holds only one form, so an
	// id whose bit disagrees indexes the wrong list at the wrong element size. Both directions are refused, and
	// so is an id whose index is 0, since the index is 1 based.

	if (borderSampler.valid()) {

		{
			OwnedLayoutInfo valueInfo(dev.alloc());
			U32 valueId = 0;

			if (Test_assert(t, "formAddValue", DescriptorLayoutInfo_addStaticSampler(
				&valueInfo.list, borderInfo, &valueId, dev.alloc(), &t->err
			))) {

				DescriptorBinding bare = push;
				bare.immutableSamplerId = valueId & ~DescriptorLayoutInfo_staticSamplerBit;

				ListDescriptorBinding_createRefConst(&bare, 1, &valueInfo.list.bindings, nullptr);
				ListCharString_createRefConst(&pushName, 1, &valueInfo.list.bindingNames, nullptr);

				Test_assert(t, "formBareIdOnValueRefused", !dev.createDescriptorLayout(
					valueInfo.list, "Form layout", layout, nullptr
				));
			}
		}

		//Index 0 with the bit set names nothing at all. Its own info, since a layout that builds consumes the
		// one it was given and the next call would then be asserting against an empty one.

		{
			OwnedLayoutInfo zeroInfo(dev.alloc());
			U32 zeroId = 0;

			if (Test_assert(t, "formAddZero", DescriptorLayoutInfo_addStaticSampler(
				&zeroInfo.list, borderInfo, &zeroId, dev.alloc(), &t->err
			))) {

				DescriptorBinding zero = push;
				zero.immutableSamplerId = DescriptorLayoutInfo_staticSamplerBit;

				ListDescriptorBinding_createRefConst(&zero, 1, &zeroInfo.list.bindings, nullptr);
				ListCharString_createRefConst(&pushName, 1, &zeroInfo.list.bindingNames, nullptr);

				Test_assert(t, "formZeroIndexRefused", !dev.createDescriptorLayout(
					zeroInfo.list, "Form layout", layout, nullptr
				));
			}
		}

		{
			OwnedLayoutInfo refInfo(dev.alloc());
			U32 refId = 0;

			if (Test_assert(t, "formAddRef", DescriptorLayoutInfo_addImmutableSampler(
				&refInfo.list, borderSampler.handle(), &refId, dev.alloc(), &t->err
			))) {

				DescriptorBinding marked = push;
				marked.immutableSamplerId = refId | DescriptorLayoutInfo_staticSamplerBit;

				ListDescriptorBinding_createRefConst(&marked, 1, &refInfo.list.bindings, nullptr);
				ListCharString_createRefConst(&pushName, 1, &refInfo.list.bindingNames, nullptr);

				Test_assert(t, "formStaticBitOnRefRefused", !dev.createDescriptorLayout(
					refInfo.list, "Form layout", layout, nullptr
				));
			}
		}
	}

	//A texture push builds, which is what the device's own copy layout depends on

	push.registerType = EGfxRegisterType_Texture2D;

	DescriptorLayoutInfo texInfo{};
	texInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	ListDescriptorBinding_createRefConst(&push, 1, &texInfo.bindings, nullptr);
	ListCharString_createRefConst(&pushName, 1, &texInfo.bindingNames, nullptr);

	Test_assert(t, "texturePushAccepted", dev.createDescriptorLayout(texInfo, "Push class layout", layout, &t->err));

	//As does the buffer class the recorder can actually emit

	push.registerType = (EGfxRegisterType) (EGfxRegisterType_ByteAddressBuffer | EGfxRegisterType_IsWrite);

	DescriptorLayoutInfo bufInfo{};
	bufInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	ListDescriptorBinding_createRefConst(&push, 1, &bufInfo.bindings, nullptr);
	ListCharString_createRefConst(&pushName, 1, &bufInfo.bindingNames, nullptr);

	Test_assert(t, "bufferPushAccepted", dev.createDescriptorLayout(bufInfo, "Push class layout", layout, &t->err));

	//A push binding is one descriptor, so a push layout is bounded by OXC3_MAX_PUSH_DESCRIPTORS bindings and an
	// array binding is refused: the work op writes exactly one descriptor per binding and D3D12 has no root
	// descriptor form for an array, so neither could ever be filled.
	//Both rules are pinned from both sides, since a refusal is easy to read as too strict and lift.

	DescriptorBinding many[OXC3_MAX_PUSH_DESCRIPTORS + 1];
	CharString manyNames[OXC3_MAX_PUSH_DESCRIPTORS + 1];

	for(U32 i = 0; i < OXC3_MAX_PUSH_DESCRIPTORS + 1; ++i) {
		many[i] = push;
		many[i].binding.binding = i;
		manyNames[i] = pushName;
	}

	DescriptorLayoutInfo capInfo{};
	capInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	ListDescriptorBinding_createRefConst(many, OXC3_MAX_PUSH_DESCRIPTORS, &capInfo.bindings, nullptr);
	ListCharString_createRefConst(manyNames, OXC3_MAX_PUSH_DESCRIPTORS, &capInfo.bindingNames, nullptr);

	oxc::gfx::DescriptorLayout capLayout;

	Test_assert(t, "pushCapAccepted", dev.createDescriptorLayout(capInfo, "Push class layout", capLayout, &t->err));

	DescriptorLayoutInfo overInfo{};
	overInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	ListDescriptorBinding_createRefConst(many, OXC3_MAX_PUSH_DESCRIPTORS + 1, &overInfo.bindings, nullptr);
	ListCharString_createRefConst(manyNames, OXC3_MAX_PUSH_DESCRIPTORS + 1, &overInfo.bindingNames, nullptr);

	oxc::gfx::DescriptorLayout overLayout;

	Test_assert(t, "pushOverCapRefused", !dev.createDescriptorLayout(
		overInfo, "Push class layout", overLayout, nullptr
	));

	Test_assert(t, "pushOverCapNoLayout", !overLayout.valid());

	//The same bindings outside a push descriptor layout build, so the count is the only objection

	overInfo.flags = EDescriptorLayoutFlags_None;

	Test_assert(t, "overCapRegularAccepted", dev.createDescriptorLayout(
		overInfo, "Push class layout", overLayout, &t->err
	));

	DescriptorBinding pushArray = push;
	pushArray.count = 2;

	DescriptorLayoutInfo arrayInfo{};
	arrayInfo.flags = EDescriptorLayoutFlags_HasPushDescriptors;
	ListDescriptorBinding_createRefConst(&pushArray, 1, &arrayInfo.bindings, nullptr);
	ListCharString_createRefConst(&pushName, 1, &arrayInfo.bindingNames, nullptr);

	oxc::gfx::DescriptorLayout arrayLayout;

	Test_assert(t, "pushArrayRefused", !dev.createDescriptorLayout(
		arrayInfo, "Push class layout", arrayLayout, nullptr
	));

	Test_assert(t, "pushArrayNoLayout", !arrayLayout.valid());

	//And the same array outside a push descriptor layout builds, so the push set is the only objection

	arrayInfo.flags = EDescriptorLayoutFlags_None;

	Test_assert(t, "arrayRegularAccepted", dev.createDescriptorLayout(
		arrayInfo, "Push class layout", arrayLayout, &t->err
	));

	//A rotation is out of range rather than merely unsupported past 3

	oxc::gfx::CommandList commandList;
	oxc::gfx::RenderTexture src, dst, readWrite;
	oxc::gfx::DescriptorHeap pushHeap;
	Error *e_rr = &t->err;

	if (
		!Test_assert(t, "srcCreate", dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_ShaderRead, "Push class src", src,
			EMSAASamples_Off, nullptr, e_rr
		)) ||
		!Test_assert(t, "dstCreate", dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_ShaderWrite, "Push class dst", dst,
			EMSAASamples_Off, nullptr, e_rr
		)) ||
		!Test_assert(t, "readWriteCreate", dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_ShaderWrite),
			"Push class read write", readWrite, EMSAASamples_Off, nullptr, e_rr
		)) ||
		!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 32, 16, commandList, true, e_rr))
	)
		return;

	//A rotated copy takes its two transient descriptors from the push ring of the heap the CALLER bound;
	// nothing binds one behind the caller's back, since a hidden SetDescriptorHeaps is exactly the cost the
	// explicit bind exists to keep visible.

	DescriptorHeapInfo pushHeapInfo = { .maxDescriptorTables = 1, .maxPushDescriptors = 4 };

	if(!Test_assert(t, "pushHeapCreate", dev.createDescriptorHeap(pushHeapInfo, "Push class heap", pushHeap, e_rr)))
		return;

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scope", (Bool) scope);

		//Out of range and merely unimplemented are different refusals, and both have to be refusals: a
		// rotation that fell through would hand back a silently unrotated image.

		Test_assert(t, "rotationOutOfRange", !scope.copyImage(
			src.handle(), dst.handle(), { .outputRotation = 4 }, nullptr
		));

		//A rotation with no heap bound yet is refused rather than binding one silently

		Test_assert(t, "rotationNeedsHeap", !scope.copyImage(
			src.handle(), dst.handle(), { .outputRotation = 2 }, nullptr
		));

		Test_assert(t, "bindPushHeap", scope.bindDescriptorHeap(pushHeap, e_rr));

		//A rotation reads src through a sampled descriptor and writes dst through a storage one, which a
		// texture only has if it was created asking for it.
		//Both backends gate that on the flag, so a texture without it has to be refused HERE.
		//Left to the backend, D3D12 builds a UAV over a resource that never allowed one and only the debug
		// layer notices, while Vulkan cannot create the view at all and the copy silently does not happen.
		//dst carries ShaderWrite alone and src ShaderRead alone, so each is exactly the wrong way round for
		// one of the two checks.

		Test_assert(t, "rotationSrcNeedsShaderRead", !scope.copyImage(
			dst.handle(), readWrite.handle(), { .outputRotation = 2 }, nullptr
		));

		Test_assert(t, "rotationDstNeedsShaderWrite", !scope.copyImage(
			readWrite.handle(), src.handle(), { .outputRotation = 2 }, nullptr
		));

		Test_assert(t, "copyUnrotated", scope.copyImage(src.handle(), dst.handle(), { 0 }, e_rr));

		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	{
		//The same pair unrotated is a plain transfer on both backends and stays allowed, neither shader flag
		// being needed for one.
		//It copies the other way round, which is why it cannot share the scope above: a scope puts an image
		// in ONE state, so src being a copy destination here and a copy source there is the transition
		// conflict the recorder refuses.

		oxc::gfx::CommandScope unrotated = commandList.scope({}, 2, {}, e_rr);
		Test_assert(t, "unrotatedScope", (Bool) unrotated);

		Test_assert(t, "copyUnrotatedNoShaderFlags", unrotated.copyImage(
			dst.handle(), src.handle(), { 0 }, e_rr
		));

		Test_assert(t, "unrotatedScopeEnd", unrotated.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	//And a rotation that actually runs.
	//An image copy cannot express one on either API, so the recorder puts
	// the command on the device's own copy shader instead; this is the only thing that exercises that path,
	// and the only thing that proves the shader's rotation math rather than that a dispatch happened.
	//180 degrees is the case needing no reasoning about which axis swapped: every texel lands diagonally
	// opposite, so dst(x, y) has to be src(7 - x, 7 - y).

	oxc::gfx::DeviceTexture pattern;
	oxc::gfx::CommandList emptyList;

	U32 texels[64];

	for(U32 y = 0; y < 8; ++y)
		for(U32 x = 0; x < 8; ++x)
			texels[y * 8 + x] = 0xFF000000u | (y << 8) | x;        //R = x, G = y, so a flip shows up per axis

	Buffer texelRef = Buffer_createRefConst(texels, sizeof(texels));

	if (
		!Test_assert(t, "patternCreate", dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_ShaderRead, 8, 8, 1,
			"Push class pattern", &texelRef, pattern, nullptr, e_rr
		)) ||
		!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr))
	)
		return;

	Test_assert(t, "beginEmptyList", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmptyList", emptyList.end(e_rr));

	Test_assert(t, "beginRotate", commandList.begin(true, e_rr));

	{
		//No transitions declared here: copyImage records its own for both images, and naming them again is a
		// write hazard in the same scope.
		//It picks shader read/write rather than transfer ones precisely
		// because a rotation is replayed as a dispatch.

		oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "rotateScope", (Bool) scope);

		Test_assert(t, "rotateBindHeap", scope.bindDescriptorHeap(pushHeap, e_rr));

		Test_assert(t, "copyRotated180", scope.copyImage(
			pattern.handle(), dst.handle(), { .outputRotation = 2 }, e_rr
		));

		Test_assert(t, "rotateScopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "endRotate", commandList.end(e_rr));

	if (submitAndWait(t, dev, commandList)) {

		TestShaderPixels pixels{};

		if (pullPixels(t, dev, emptyList, dst.handle(), pixels)) {

			U32 matching = 0;

			for(U32 y = 0; y < 8; ++y)
				for(U32 x = 0; x < 8; ++x)
					matching += pixels.pixels[y * 8 + x] == texels[(7 - y) * 8 + (7 - x)];

			Test_assert(t, "rotated180Pixels", matching == 64);
		}
	}
}
