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

//graphics/test/interface/test_graphics_bindful_push.cpp
//
//Push descriptors, written against the C++ layer (graphics/graphics.hpp) rather than the C API.
//Same coverage as the C module it replaces, minus the teardown: every handle here releases itself, so there
//is no clean label, no goto chain and no ordered list of RefPtr_dec calls to keep in step with the locals.
//What is left is the test.

#include "graphics/graphics.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
}}

//SHFile is a plain C struct with no wrapper, so it gets a local guard rather than a manual free on
//every exit path.

namespace {

	//graphics.hpp already has the guard these were: OwnedList frees its list on every exit path, error
	//returns included.

	using OwnedSHFile = oxc::gfx::OwnedList<oxc::c::SHFile>;
	using OwnedLayoutInfo = oxc::gfx::OwnedList<oxc::c::DescriptorLayoutInfo>;
}

//Root descriptors rather than table entries: both resources ride in the command stream, so this module
//binds no descriptor heap and no descriptor table at all and the pipeline layout carries only the push
//descriptor layout. That also exercises the backends' "push descriptors only" root signature branch.
//Two dispatches against two different constant buffers with nothing rebound between them prove the backends
//re-emit at the work op rather than once at the write.

extern "C" void Test_graphicsBindfulPushDescriptors(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;
	const c::Allocator *alloc = c::Platform_instance->alloc;

	Test_setModule(t, "Bindful/pushDescriptors");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	OwnedSHFile shader(alloc);

	if (!TestShaders_loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushdesc.oiSH", &shader.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping push descriptor tests");
		return;
	}

	const c::U32 entryId = TestShaders_entry(t, deviceRef, &shader.list, "main");

	if(entryId == c::U32_MAX)
		return;

	//Naming both registers is what splits them out of the ordinary bindings.

	OwnedLayoutInfo layoutInfo(alloc);
	OwnedLayoutInfo pushInfo(alloc);

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		shader.list, entryId, layoutInfo.list, nullptr, nullptr, { "params", "output" }, &pushInfo.list,
		c::EDescriptorLayoutFlags_None, (c::EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	//Everything the shader declares is a push descriptor, so nothing is left for an ordinary layout.

	Test_assert(t, "noOrdinaryBindings", !layoutInfo.list.bindings.length);

	if(!Test_assert(t, "detectedPushDescriptors", pushInfo.list.bindings.length == 2))
		return;

	DescriptorLayout pushLayout;

	if(!Test_assert(t, "pushLayoutCreate", dev.createDescriptorLayout(
		pushInfo.list, "Push descriptor layout", pushLayout, e_rr
	)))
		return;

	//A CBV's length has to be 256-byte aligned and match what reflection reported, exactly like module 47.

	c::U32 firstData[64] = { 0 };
	firstData[0] = 3; firstData[1] = 7; firstData[2] = 0; firstData[3] = 0;

	c::U32 secondData[64] = { 0 };
	secondData[0] = 5; secondData[1] = 1; secondData[2] = 0xFFu; secondData[3] = 64;

	c::Buffer firstRef = c::Buffer_createRefConst(firstData, sizeof(firstData));
	c::Buffer secondRef = c::Buffer_createRefConst(secondData, sizeof(secondData));

	DeviceBuffer first, second, output;

	if(!Test_assert(t, "firstCreate", dev.createBufferData(
		c::EDeviceBufferUsage_Uniform, c::EGraphicsResourceFlag_None, "Push descriptor params A", &firstRef, first, nullptr,
		e_rr
	)))
		return;

	if(!Test_assert(t, "secondCreate", dev.createBufferData(
		c::EDeviceBufferUsage_Uniform, c::EGraphicsResourceFlag_None, "Push descriptor params B", &secondRef, second, nullptr,
		e_rr
	)))
		return;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		c::EDeviceBufferUsage_None,
		(c::EGraphicsResourceFlag)(c::EGraphicsResourceFlag_ShaderWrite | c::EGraphicsResourceFlag_CPUBacked),
		"Push descriptor output", 128 * sizeof(c::U32), output, nullptr, e_rr
	)))
		return;

	c::PipelineLayoutInfo pipelineLayoutInfo{};
	pipelineLayoutInfo.pushDescriptors = pushLayout.handle();

	PipelineLayout pipelineLayout;

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Push descriptor pipeline layout", pipelineLayout, e_rr
	)))
		return;

	Pipeline pipeline;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		shader.list, "main", "Push descriptor pipeline", pipeline, {}, &pipelineLayout, e_rr
	)))
		return;

	CommandList commandList, emptyList;

	if(!Test_assert(t, "listCreate", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	const c::Descriptor outputDesc = c::Descriptor_buffer(output.handle(), 0, 0, nullptr, 0);
	const c::Descriptor firstDesc = c::Descriptor_buffer(first.handle(), 0, 0, nullptr, 0);
	const c::Descriptor secondDesc = c::Descriptor_buffer(second.handle(), 0, 0, nullptr, 0);

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	//Nothing is declared at scope start on purpose: a push descriptor's own transition is what has to put
	// these three in the right state, so an empty list is what proves the work op records them.

	//A dispatch with nothing written is refused: the root descriptors would point at whatever the last
	// pipeline left in them, which is the read this validation exists to prevent.
	//A partial write is refused for the same reason, so the negatives live in their own scope (a refused
	// work op hides the whole scope).

	{
		CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scopeNeg", (c::Bool) scope);
		Test_assert(t, "bindPipelineNeg", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "dispatchWithoutDescriptors", !scope.dispatch1D(1, nullptr));
		Test_assert(t, "setPartial", scope.setPushDescriptors({ firstDesc }, e_rr));
		Test_assert(t, "dispatchWrongCount", !scope.dispatch1D(1, nullptr));
		Test_assert(t, "scopeNegEnd", scope.end(e_rr));
	}

	//Two dispatches, two different constant buffers, nothing rebound between them: the second set only
	// lands if the backend re-emits at the work op.

	{
		CommandScope scope = commandList.scope({}, 2, {}, e_rr);
		Test_assert(t, "scope", (c::Bool) scope);
		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "setFirst", scope.setPushDescriptors({ firstDesc, outputDesc }, e_rr));
		Test_assert(t, "dispatchFirst", scope.dispatch1D(1, e_rr));
		Test_assert(t, "setSecond", scope.setPushDescriptors({ secondDesc, outputDesc }, e_rr));
		Test_assert(t, "dispatchSecond", scope.dispatch1D(1, e_rr));
		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (TestShaders_submitAndWait(t, deviceRef, commandList.handle()))
		if (TestShaders_pullBuffer(t, deviceRef, emptyList.handle(), output.handle())) {

			//Disjoint halves, so BOTH pushes have to have landed rather than only the last one.

			const c::U32 *values = (const c::U32*) output.data()->cpuData.ptr;

			c::Bool firstMatch = true, secondMatch = true;

			for(c::U32 i = 0; i < 64; ++i) {
				firstMatch &= values[i] == ((i * firstData[0] + firstData[1]) ^ firstData[2]);
				secondMatch &= values[i + 64] == ((i * secondData[0] + secondData[1]) ^ secondData[2]);
			}

			Test_assert(t, "pushDescriptorFirstResults", firstMatch);
			Test_assert(t, "pushDescriptorSecondResults", secondMatch);
		}
}

//A default layout work op binds the device's own sets over what the command buffer had bound, so the push
// trackers have to go stale with it: the next work op on the earlier custom layout has to push again.

extern "C" void Test_graphicsBindfulPushRebind(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::c;

	using oxc::gfx::CommandList;
	using oxc::gfx::DescriptorLayout;
	using oxc::gfx::DeviceBuffer;
	using oxc::gfx::Pipeline;
	using oxc::gfx::PipelineLayout;

	Error *e_rr = &t->err;
	const Allocator *alloc = Platform_instance->alloc;

	Test_setModule(t, "Bindful/pushDescriptors");

	Device dev = Device::share(deviceRef);

	//The default pipeline layout is what rebinds the frame's sets, and it only exists with a bindless table.

	if(!Test_assert(t, "hasDefaultLayout", dev.hasBindlessTable()))
		return;

	OwnedSHFile shader(alloc), defaultShader(alloc);

	if (
		!TestShaders_loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushdesc.oiSH", &shader.list) ||
		!TestShaders_loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_default.oiSH", &defaultShader.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping the push rebind test");
		return;
	}

	const U32 entryId = TestShaders_entry(t, deviceRef, &shader.list, "main");

	if(entryId == U32_MAX)
		return;

	OwnedLayoutInfo layoutInfo(alloc);
	OwnedLayoutInfo pushInfo(alloc);

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		shader.list, entryId, layoutInfo.list, nullptr, nullptr, { "params", "output" }, &pushInfo.list,
		EDescriptorLayoutFlags_None, (EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	DescriptorLayout pushLayout;
	PipelineLayout pipelineLayout;
	Pipeline pipeline, defaultPipeline;

	if(!Test_assert(t, "pushLayoutCreate", dev.createDescriptorLayout(
		pushInfo.list, "Push rebind descriptor layout", pushLayout, e_rr
	)))
		return;

	PipelineLayoutInfo pipelineLayoutInfo{};
	pipelineLayoutInfo.pushDescriptors = pushLayout.handle();

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Push rebind pipeline layout", pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		shader.list, "main", "Push rebind pipeline", pipeline, {}, &pipelineLayout, e_rr
	)))
		return;

	//No layout of its own, so this one runs on the device's default pipeline layout.

	if(!Test_assert(t, "defaultPipelineCreate", dev.createComputePipeline(
		defaultShader.list, "main", "Default layout pipeline", defaultPipeline, {}, nullptr, e_rr
	)))
		return;

	U32 firstData[64] = { 0 };
	firstData[0] = 3; firstData[1] = 7; firstData[2] = 0; firstData[3] = 0;

	U32 secondData[64] = { 0 };
	secondData[0] = 5; secondData[1] = 1; secondData[2] = 0xFFu; secondData[3] = 0;

	auto firstRef = Buffer_createRefConst(firstData, sizeof(firstData));
	auto secondRef = Buffer_createRefConst(secondData, sizeof(secondData));

	DeviceBuffer first, second, outputA, outputB;

	if(!Test_assert(t, "firstCreate", dev.createBufferData(
		EDeviceBufferUsage_Uniform, EGraphicsResourceFlag_None, "Push rebind params A", &firstRef, first,
		nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "secondCreate", dev.createBufferData(
		EDeviceBufferUsage_Uniform, EGraphicsResourceFlag_None, "Push rebind params B", &secondRef, second,
		nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "outputACreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag)(EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Push rebind output A", 64 * sizeof(U32), outputA, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "outputBCreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag)(EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Push rebind output B", 64 * sizeof(U32), outputB, nullptr, e_rr
	)))
		return;

	CommandList commandList, emptyList;

	if(!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	const Descriptor firstDesc = Descriptor_buffer(first.handle(), 0, 0, nullptr, 0);
	const Descriptor secondDesc = Descriptor_buffer(second.handle(), 0, 0, nullptr, 0);
	const Descriptor outputDescA = Descriptor_buffer(outputA.handle(), 0, 0, nullptr, 0);
	const Descriptor outputDescB = Descriptor_buffer(outputB.handle(), 0, 0, nullptr, 0);

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		auto scope = commandList.scope({}, 1, {}, e_rr);

		Test_assert(t, "scope", (Bool) scope);

		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "setFirst", scope.setPushDescriptors({ firstDesc, outputDescA }, e_rr));
		Test_assert(t, "dispatchFirst", scope.dispatch1D(1, e_rr));

		Test_assert(t, "bindDefaultPipeline", scope.setComputePipeline(defaultPipeline, e_rr));
		Test_assert(t, "dispatchDefault", scope.dispatch1D(1, e_rr));

		//The same custom layout straight after the rebind and with no new push in between, so only the
		// trackers can say that its descriptors have to go out again.

		Test_assert(t, "bindPipelineNoPush", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "dispatchNoNewPush", scope.dispatch1D(1, e_rr));

		Test_assert(t, "bindPipelineAgain", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "setSecond", scope.setPushDescriptors({ secondDesc, outputDescB }, e_rr));
		Test_assert(t, "dispatchAgain", scope.dispatch1D(1, e_rr));

		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if(TestShaders_submitAndWait(t, deviceRef, commandList.handle())) {

		const Bool pulledA = TestShaders_pullBuffer(t, deviceRef, emptyList.handle(), outputA.handle());
		const Bool pulledB = TestShaders_pullBuffer(t, deviceRef, emptyList.handle(), outputB.handle());

		if(pulledA && pulledB) {

			const U32 *valuesA = (const U32*) outputA.data()->cpuData.ptr;
			const U32 *valuesB = (const U32*) outputB.data()->cpuData.ptr;

			Bool firstMatch = true, againMatch = true;

			for(U32 i = 0; i < 64; ++i) {
				firstMatch &= valuesA[i] == ((i * firstData[0] + firstData[1]) ^ firstData[2]);
				againMatch &= valuesB[i] == ((i * secondData[0] + secondData[1]) ^ secondData[2]);
			}

			Test_assert(t, "pushBeforeRebindResults", firstMatch);
			Test_assert(t, "pushAfterRebindResults", againMatch);
		}
	}
}

//More pushes than fit in one emulation pool, followed by enough asynchronous submits to reuse every
// frame's pools. Each push writes a different range, so retaining only the latest descriptor values
// cannot accidentally produce the expected output.

extern "C" void Test_graphicsBindfulPushRollover(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "Bindful/pushRollover");

	c::Error *e_rr = &t->err;
	const c::Allocator *alloc = c::Platform_instance->alloc;
	Device dev = Device::share(deviceRef);
	OwnedSHFile shader(alloc);

	if(!TestShaders_loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushdesc.oiSH", &shader.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping push rollover tests");
		return;
	}

	const c::U32 entryId = TestShaders_entry(t, deviceRef, &shader.list, "main");

	if(entryId == c::U32_MAX)
		return;

	OwnedLayoutInfo layoutInfo(alloc), pushInfo(alloc);

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		shader.list, entryId, layoutInfo.list, nullptr, nullptr, { "params", "output" }, &pushInfo.list,
		c::EDescriptorLayoutFlags_None, (c::EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	DescriptorLayout pushLayout;

	if(!Test_assert(t, "pushLayoutCreate", dev.createDescriptorLayout(
		pushInfo.list, "Push rollover descriptor layout", pushLayout, e_rr
	)))
		return;

	c::PipelineLayoutInfo pipelineLayoutInfo{};
	pipelineLayoutInfo.pushDescriptors = pushLayout.handle();
	PipelineLayout pipelineLayout;

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Push rollover pipeline layout", pipelineLayout, e_rr
	)))
		return;

	Pipeline pipeline;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		shader.list, "main", "Push rollover pipeline", pipeline, {}, &pipelineLayout, e_rr
	)))
		return;

	//Vulkan's emulation pool holds 64 sets. Each CBV is an aligned slice of the same buffer, and each
	// dispatch reads different constants; sharing the resource cannot justify sharing its descriptor set.

	constexpr c::U32 dispatchCount = 65;
	c::U32 params[dispatchCount][64]{};

	for(c::U32 i = 0; i < dispatchCount; ++i) {
		params[i][0] = i + 1;
		params[i][1] = i * 3 + 5;
		params[i][2] = i ^ 0x55u;
		params[i][3] = i * 64;
	}

	c::Buffer paramRef = c::Buffer_createRefConst(params, sizeof(params));
	DeviceBuffer constants, output;

	if(!Test_assert(t, "constantsCreate", dev.createBufferData(
		c::EDeviceBufferUsage_Uniform, c::EGraphicsResourceFlag_None,
		"Push rollover constants", &paramRef, constants, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		c::EDeviceBufferUsage_None,
		(c::EGraphicsResourceFlag)(c::EGraphicsResourceFlag_ShaderWrite | c::EGraphicsResourceFlag_CPUBacked),
		"Push rollover output", dispatchCount * 64 * sizeof(c::U32), output, nullptr, e_rr
	)))
		return;

	CommandList commandList, emptyList;

	if (
		!Test_assert(t, "listCreate", dev.createCommandList(64 * c::KIBI, 256, 16, commandList, true, e_rr)) ||
		!Test_assert(t, "emptyListCreate", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr))
	)
		return;

	if (
		!Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr)) ||
		!Test_assert(t, "endEmpty", emptyList.end(e_rr)) ||
		!Test_assert(t, "begin", commandList.begin(true, e_rr))
	)
		return;

	const c::Descriptor outputDesc = c::Descriptor_buffer(output.handle(), 0, 0, nullptr, 0);

	{
		CommandScope scope = commandList.scope({}, 1, {}, e_rr);

		if (
			!Test_assert(t, "scope", (c::Bool) scope) ||
			!Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr))
		)
			return;

		for(c::U32 i = 0; i < dispatchCount; ++i) {
			const c::Descriptor paramDesc = c::Descriptor_buffer(constants.handle(), i * 256, (i + 1) * 256, nullptr, 0);

			if(
				!Test_assert(t, "setPush", scope.setPushDescriptors({ paramDesc, outputDesc }, e_rr)) ||
				!Test_assert(t, "dispatch", scope.dispatch1D(1, e_rr))
			)
				return;
		}

		if(!Test_assert(t, "scopeEnd", scope.end(e_rr)))
			return;
	}

	if(!Test_assert(t, "end", commandList.end(e_rr)))
		return;

	for(c::U32 frame = 0; frame < dev.framesInFlight() * 2u + 1; ++frame)
		if(!Test_assert(t, "submitRollover", dev.submit({ &commandList }, {}, -1, 0, e_rr)))
			return;

	if(!Test_assert(t, "wait", dev.wait(e_rr)) || !TestShaders_pullBuffer(t, deviceRef, emptyList.handle(), output.handle()))
		return;

	const c::U32 *values = (const c::U32*) output.data()->cpuData.ptr;
	c::Bool match = true;

	for(c::U32 i = 0; i < dispatchCount; ++i)
		for(c::U32 j = 0; j < 64; ++j)
			match &= values[i * 64 + j] == ((j * params[i][0] + params[i][1]) ^ params[i][2]);

	Test_assert(t, "pushRolloverResults", match);
}

//A texture push descriptor, which is the half a root descriptor cannot hold.
//D3D12 gives it a single entry descriptor table filled from the bound heap's push ring and Vulkan pushes an
// image descriptor; the buffer beside it stays a root descriptor on both, so one dispatch covers both forms.

extern "C" void Test_graphicsBindfulPushTexture(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;
	const c::Allocator *alloc = c::Platform_instance->alloc;

	Test_setModule(t, "Bindful/pushTexture");

	Device dev = Device::share(deviceRef);

	OwnedSHFile shader(alloc);

	if (!TestShaders_loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushtex.oiSH", &shader.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping texture push tests");
		return;
	}

	const c::U32 entryId = TestShaders_entry(t, deviceRef, &shader.list, "main");

	if(entryId == c::U32_MAX)
		return;

	OwnedLayoutInfo layoutInfo(alloc);
	OwnedLayoutInfo pushInfo(alloc);

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		shader.list, entryId, layoutInfo.list, nullptr, nullptr, { "_input", "output" }, &pushInfo.list,
		c::EDescriptorLayoutFlags_None, (c::EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	Test_assert(t, "noOrdinaryBindings", !layoutInfo.list.bindings.length);

	if(!Test_assert(t, "detectedPushDescriptors", pushInfo.list.bindings.length == 2))
		return;

	DescriptorLayout pushLayout;

	if(!Test_assert(t, "pushLayoutCreate", dev.createDescriptorLayout(
		pushInfo.list, "Texture push layout", pushLayout, e_rr
	)))
		return;

	//R = x and G = y, so a texel that came from the wrong place shows up as the wrong coordinate rather
	// than merely as a mismatch.

	c::U32 texels[64];

	for(c::U32 y = 0; y < 8; ++y)
		for(c::U32 x = 0; x < 8; ++x)
			texels[y * 8 + x] = 0xFF000000u | (y << 8) | x;

	c::Buffer texelRef = c::Buffer_createRefConst(texels, sizeof(texels));

	DeviceTexture pattern;
	DeviceBuffer output;

	if(!Test_assert(t, "patternCreate", dev.createTexture(
		c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_ShaderRead, 8, 8, 1,
		"Texture push pattern", &texelRef, pattern, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		c::EDeviceBufferUsage_None,
		(c::EGraphicsResourceFlag)(c::EGraphicsResourceFlag_ShaderWrite | c::EGraphicsResourceFlag_CPUBacked),
		"Texture push output", 64 * sizeof(c::U32), output, nullptr, e_rr
	)))
		return;

	c::PipelineLayoutInfo pipelineLayoutInfo{};
	pipelineLayoutInfo.pushDescriptors = pushLayout.handle();

	PipelineLayout pipelineLayout;

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Texture push pipeline layout", pipelineLayout, e_rr
	)))
		return;

	Pipeline pipeline;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		shader.list, "main", "Texture push pipeline", pipeline, {}, &pipelineLayout, e_rr
	)))
		return;

	CommandList commandList, emptyList;
	DescriptorHeap pushHeap;

	if (
		!Test_assert(t, "listCreate", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr)) ||
		!Test_assert(t, "emptyListCreate", dev.createCommandList(c::KIBI, 16, 8, emptyList, true, e_rr))
	)
		return;

	//The texture push takes its shader visible slot from the push ring of the heap the CALLER bound; the
	// layout is push only (no runtime bindless set), so nothing else would ever bind one, and a heap bound
	// behind the caller's back would hide a SetDescriptorHeaps.

	c::DescriptorHeapInfo pushHeapInfo = { .maxDescriptorTables = 1, .maxPushDescriptors = 4 };

	if(!Test_assert(t, "pushHeapCreate", dev.createDescriptorHeap(pushHeapInfo, "Texture push heap", pushHeap, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	const c::Descriptor inputDesc = c::Descriptor_texture(pattern.handle(), 0, 1, 0, 0, 0, 0);
	const c::Descriptor outputDesc = c::Descriptor_buffer(output.handle(), 0, 0, nullptr, 0);

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		//Nothing declared at scope start: the push descriptor's own transition is what has to put the
		// texture into shader read, exactly as it does for the buffer beside it.

		//Without the heap the dispatch is refused, since the slot has to come from somewhere the caller
		// chose; its own scope because a refused work op hides the whole scope.

		{
			CommandScope neg = commandList.scope({}, 1, {}, e_rr);
			Test_assert(t, "scopeNeg", (c::Bool) neg);
			Test_assert(t, "bindPipelineNeg", neg.setComputePipeline(pipeline, e_rr));
			Test_assert(t, "setPushNeg", neg.setPushDescriptors({ inputDesc, outputDesc }, e_rr));
			Test_assert(t, "dispatchNeedsHeap", !neg.dispatch2D(1, 1, nullptr));
			Test_assert(t, "scopeNegEnd", neg.end(e_rr));
		}

		CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scope", (c::Bool) scope);
		Test_assert(t, "bindPushHeap", scope.bindDescriptorHeap(pushHeap, e_rr));
		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "setPush", scope.setPushDescriptors({ inputDesc, outputDesc }, e_rr));
		Test_assert(t, "dispatch", scope.dispatch2D(1, 1, e_rr));
		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (TestShaders_submitAndWait(t, deviceRef, commandList.handle()))
		if (TestShaders_pullBuffer(t, deviceRef, emptyList.handle(), output.handle())) {

			const c::U32 *values = (const c::U32*) output.data()->cpuData.ptr;

			c::Bool match = true;

			for(c::U32 i = 0; i < 64; ++i)
				match &= values[i] == texels[i];

			Test_assert(t, "pushTextureResults", match);
		}
}
