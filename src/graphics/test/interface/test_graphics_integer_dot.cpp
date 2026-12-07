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

//graphics/test/interface/test_graphics_integer_dot.cpp
//
//GraphicsDevice/integerDot: the packed 4 x 8 bit integer dot product (EGraphicsFeatures2_IntegerDot4x8).
//A device that claims it runs a shader declaring ESHExtension2_IntegerDot4x8 and gets the sums the host computes, signs
// and all; a device that does not refuses the binary by its missing feature and never takes it through first fit.
//D3D12 claims it on every device (shader model 6.4); Vulkan with VK_KHR_shader_integer_dot_product.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
}}

using namespace oxc::c;

extern "C" void Test_graphicsIntegerDot(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "GraphicsDevice/integerDot");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;
	const Allocator *alloc = Platform_instance->alloc;

	const Bool supported = !!(dev.info().capabilities.flags.features2 & EGraphicsFeatures2_IntegerDot4x8);

	if(dev.api() == EGraphicsApi_Direct3D12)
		Test_assert(t, "claimedOnD3D12", supported);

	gfxtest::OwnedSHFile shader(alloc);

	if (!TestShaders_loadFile(t, "//OxC3_gtest/test_shaders/test_integer_dot.oiSH", &shader.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	const SHFile &file = shader.list;

	if(!Test_assert(t, "oneBinary", file.entries.length == 1 && file.entries.ptr[0].binaryIds.length >= 1))
		return;

	//Every binary declares the extension, in the second mask alone, and it is not dormant

	for(U64 i = 0; i < file.entries.ptr[0].binaryIds.length; ++i) {

		const SHBinaryInfo &bin = file.binaries.ptr[file.entries.ptr[0].binaryIds.ptr[i]];

		Test_assert(t, "declaresIntegerDot",
			bin.identifier.extensions2 == ESHExtension2_IntegerDot4x8 && !bin.dormantExtensions2
		);
	}

	//Without the feature: refused, and never a first fit.
	//On a device that also lacks bindless, which the first mask asks for, the binary is refused for that before features2.
	//So a copy that declares the second mask alone has to be refused by the features2 check.

	if (!supported) {

		Bool refused = true, refusedAlone = true;

		for(U64 i = 0; i < file.entries.ptr[0].binaryIds.length; ++i) {

			Error refusal = Error_none();
			const SHBinaryInfo &bin = file.binaries.ptr[file.entries.ptr[0].binaryIds.ptr[i]];

			SHBinaryInfo alone = bin;
			alone.identifier.extensions = ESHExtension_None;

			refused &= !GraphicsDeviceRef_checkShaderFeatures(dev.handle(), &bin, &file.entries.ptr[0], nullptr);
			refusedAlone &= !GraphicsDeviceRef_checkShaderFeatures(dev.handle(), &alone, &file.entries.ptr[0], &refusal);

			const CharString why = CharString_createRefCStrConst(refusal.errorStr ? refusal.errorStr : "");
			const CharString missing = CharString_createRefCStrConst("features2");

			refusedAlone &= CharString_containsStringSensitive(&why, &missing, 0, CharString_length(why));
		}

		Test_assert(t, "refusedWithoutFeature", refused);
		Test_assert(t, "refusedForIntegerDot", refusedAlone);
		Test_assert(t, "noFirstFit", dev.getFirstShaderEntry(file, "main") == U32_MAX);
		return;
	}

	if (!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping the run");
		return;
	}

	gfx::DeviceBuffer output;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag)(EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
		"Integer dot output", 64 * sizeof(U32), output, nullptr, e_rr
	)))
		return;

	gfx::Pipeline pipeline;
	gfx::PipelineLayout layout;

	if(!gfxtest::computePipelinePush(t, dev, file, pipeline, layout))
		return;

	gfx::CommandList commandList, emptyList;

	if (
		!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)) ||
		!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr))
	)
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	const U32 pushData[4] = { output.writeHandle(), 0, 0, 0 };
	const Transition transition = { .resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true };

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		gfx::CommandScope scope = commandList.scope({ transition }, 1, {}, e_rr);

		Test_assert(t, "scope", (Bool) scope);
		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "push", scope.setPushConstants(pushData, e_rr));
		Test_assert(t, "dispatch", scope.dispatch1D(1, e_rr));
		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (gfxtest::submitAndWait(t, dev, commandList))
		if (gfxtest::pullBuffer(t, dev, emptyList, output)) {

			const U32 *values = (const U32*) output.data()->cpuData.ptr;
			Bool match = true;

			for(U32 i = 0; i < 64; ++i) {

				const U32 a = i * 0x9E3779B1u + 0x01234567u;
				const U32 b = i * 0x85EBCA6Bu + 0x76543210u;

				I32 sum = (I32) i;

				for(U32 lane = 0; lane < 4; ++lane)
					sum += (I32) (I8) (a >> (lane * 8)) * (I32) (I8) (b >> (lane * 8));

				match &= values[i] == (U32) sum;
			}

			Test_assert(t, "results", match);
		}
}
