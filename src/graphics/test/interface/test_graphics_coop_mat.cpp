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

//graphics/test/interface/test_graphics_coop_mat.cpp

//GraphicsDevice/coopMat: the F32 accumulator cooperative matrix shape, its features check and its execution.

#include "test_graphics_shared.hpp"

#include "types/container/log.hpp"
#include <inttypes.h>

namespace oxc { namespace c {
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	constexpr U32 side = 32, outSide = 20, fragmentRow = 8, fragmentCol = 8, outRow = 2, outCol = 4;
	constexpr U32 splat = 2049;
	constexpr U32 guardWords = 32, sentinelWords = 16;
	constexpr U32 sentinelBits = 0xDEADBEEF;

	//A[i][k] and B[j][k] as the shader reads them, integers in [-16, 16]

	I32 inputA(U32 i, U32 k) noexcept { return (I32) ((i * 3 + k * 5) % 33) - 16; }
	I32 inputB(U32 j, U32 k) noexcept { return (I32) ((j * 7 + k * 11) % 33) - 16; }

	//The features check refuses a missing feature with EGenericError_InvalidState and subId 1

	Bool featuresRefused(const Error &err) noexcept {
		return err.genericError == EGenericError_InvalidState && err.errorSubId == 1;
	}

	void coopMatPulled(void *resource, void *context) {
		(void) resource;

		++*(U32*) context;
	}
}

extern "C" void Test_graphicsCoopMat(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "GraphicsDevice/coopMat");

	Device dev = Device::share(deviceRef);
	const GraphicsDeviceCapabilities caps = dev.info().capabilities;

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_f32.oiSH", file.list))
		return;

	//The features check holds a binary declaring CoopMat alone to the device's CoopMat bit, the bit taken off and put on
	// around the check, so no other reason can refuse it; both binaries of the entry go through it.

	{
		GraphicsDevice *device = (GraphicsDevice*) RefPtr_data(dev.handle(), GraphicsDevice);
		const EGraphicsFeatures saved = device->info.capabilities.flags.features;
		Bool withoutRefused = true, withAccepted = true, dormantAccepted = true;

		for(U8 has = 0; has < 2; ++has) {

			device->info.capabilities.flags.features =
				(EGraphicsFeatures) (has ? saved | EGraphicsFeatures_CoopMat : saved &~ EGraphicsFeatures_CoopMat);

			for(U64 i = 0; i < file.list.entries.ptr[0].binaryIds.length; ++i) {

				Error checkErr = Error_none();
				SHBinaryInfo alone = file.list.binaries.ptr[file.list.entries.ptr[0].binaryIds.ptr[i]];

				alone.identifier.extensions = ESHExtension_CoopMat;
				alone.identifier.extensions2 = ESHExtension2_None;
				alone.dormantExtensions = ESHExtension_None;
				alone.dormantExtensions2 = ESHExtension2_None;

				const Bool passed = GraphicsDeviceRef_checkShaderFeatures(
					dev.handle(), &alone, &file.list.entries.ptr[0], &checkErr
				);

				const Bool featuresMissing = featuresRefused(checkErr);

				if(has)
					withAccepted &= !featuresMissing;

				else {

					withoutRefused &= !passed && featuresMissing;

					//Declared but dormant (the ops are not in the binary) is no use of CoopMat, so it is not held to the bit

					alone.dormantExtensions = ESHExtension_CoopMat;
					Error dormantErr = Error_none();

					GraphicsDeviceRef_checkShaderFeatures(dev.handle(), &alone, &file.list.entries.ptr[0], &dormantErr);

					dormantAccepted &= !featuresRefused(dormantErr);
				}
			}
		}

		device->info.capabilities.flags.features = saved;

		Test_assert(t, "coopMatFeatureRefusedWithoutCoopMat", withoutRefused);
		Test_assert(t, "coopMatFeatureNotRefusedWithCoopMat", withAccepted);
		Test_assert(t, "coopMatFeatureDormantNotRefused", dormantAccepted);
	}

	//A device without CoopMat refuses the entry and makes no pipeline of it; a device with CoopMat but not this shape
	// takes the entry and executes nothing here.

	if(!(caps.flags.features2 & EGraphicsFeatures2_CoopMatF32Acc)) {

		if(!(caps.flags.features & EGraphicsFeatures_CoopMat)) {

			gfx::Pipeline refused;
			Error refusal = Error_none();

			Test_assert(t, "coopMatRefusedEntry", dev.resolveEntry(
				file.list, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat }
			) == U32_MAX);

			Test_assert(t, "coopMatRefusedPipeline", !dev.createComputePipeline(
				file.list, "main", "coopMat refused", refused, ShaderVariant{}, nullptr, &refusal
			));

			Test_assert(t, "coopMatRefusedWhy", refusal.genericError != EGenericError_None);

			//A copy that declares CoopMat alone is refused by the features check, as a device without CoopMat must:
			// no other reason for refusal is asked here

			Bool refusedAlone = true;

			for(U64 i = 0; i < file.list.entries.ptr[0].binaryIds.length; ++i) {

				Error aloneErr = Error_none();
				SHBinaryInfo alone = file.list.binaries.ptr[file.list.entries.ptr[0].binaryIds.ptr[i]];

				alone.identifier.extensions = ESHExtension_CoopMat;
				alone.identifier.extensions2 = ESHExtension2_None;
				alone.dormantExtensions = ESHExtension_None;
				alone.dormantExtensions2 = ESHExtension2_None;

				refusedAlone &= !GraphicsDeviceRef_checkShaderFeatures(
					dev.handle(), &alone, &file.list.entries.ptr[0], &aloneErr
				);

				refusedAlone &= featuresRefused(aloneErr);
			}

			Test_assert(t, "coopMatRefusedForCoopMat", refusedAlone);
		}

		Log::debugLn(
			*dev.alloc(), "-- coopMat: %s reports no F32 accumulator cooperative matrix shape, executes nothing",
			dev.info().name
		);

		return;
	}

	if(caps.experimentalFeatures2 & EGraphicsFeatures2_CoopMatF32Acc) {
		Log::debugLn(*dev.alloc(), "-- coopMat: %s reports the shape as experimental, skipped", dev.info().name);
		return;
	}

	if(!dev.hasBindlessTable()) {
		Log::debugLn(*dev.alloc(), "-- coopMat: %s has no bindless descriptor table, skipped", dev.info().name);
		return;
	}

	const U32 entryId = dev.resolveEntry(
		file.list, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat }
	);

	if(!Test_assert(t, "coopMatEntry", entryId != U32_MAX))
		return;

	//The inputs, A then B, the reference tile and the output's initial words, sentinels throughout (the group
	// overwrites the tile's and the guard's with -1 before the store)

	F32 inputs[2 * side * side];
	F32 expected[outSide * outSide];
	U32 outputInit[outSide * outSide + guardWords + sentinelWords];

	for(U32 i = 0; i < side; ++i)
		for(U32 k = 0; k < side; ++k) {
			inputs[i * side + k] = (F32) inputA(i, k);
			inputs[side * side + i * side + k] = (F32) inputB(i, k);
		}

	for(U32 e = 0; e < outSide * outSide; ++e)
		expected[e] = -1;

	for(U32 e = 0; e < outSide * outSide + guardWords + sentinelWords; ++e)
		outputInit[e] = sentinelBits;

	for(U32 m = 0; m < 16; ++m)
		for(U32 n = 0; n < 16; ++n) {

			I32 sum = 0;

			for(U32 k = 0; k < 16; ++k)
				sum += inputA(fragmentRow + m, fragmentCol + k) * inputB(fragmentRow + n, fragmentCol + k);

			expected[(outRow + m) * outSide + outCol + n] = (F32) ((I32) splat + sum);
		}

	c::Buffer inputData = Buffer_createRefConst(inputs, sizeof(inputs));
	c::Buffer outputData = Buffer_createRefConst(outputInit, sizeof(outputInit));

	gfx::DeviceBuffer input, output;
	gfx::PipelineLayout layout;
	gfx::Pipeline pipeline;
	gfx::CommandList commandList;

	const EGraphicsResourceFlag outputFlags = (EGraphicsResourceFlag) (
		EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked
	);

	if (
		!Test_assert(t, "coopMatInput", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderReadBindless, "CoopMat input", &inputData, input,
			nullptr, e_rr
		)) ||
		!Test_assert(t, "coopMatOutput", dev.createBufferData(
			EDeviceBufferUsage_None, outputFlags, "CoopMat output", &outputData, output, nullptr, e_rr
		)) ||
		!gfxtest::pushConstantLayout(t, dev, file.list, entryId, layout) ||
		!Test_assert(t, "coopMatPipeline", dev.createComputePipeline(
			file.list, "main", "CoopMat pipeline", pipeline, ShaderVariant{},
			&layout, e_rr
		)) ||
		!Test_assert(t, "coopMatList", dev.createCommandList(2 * KIBI, 64, 16, commandList, true, e_rr)) ||
		!Test_assert(t, "coopMatBegin", commandList.begin(true, e_rr))
	)
		return;

	const Transition transitions[2] = {
		{ .resource = input.handle(), .stage = EPipelineStage_Compute, .isWrite = false },
		{ .resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true }
	};

	const U32 push[4] = { input.readHandle(), output.writeHandle(), 0, 0 };

	{
		gfx::CommandScope scope = commandList.scope({ transitions[0], transitions[1] }, 1, {}, e_rr);

		if (
			!Test_assert(t, "coopMatScope", (Bool) scope) ||
			!Test_assert(t, "coopMatBind", scope.setComputePipeline(pipeline, e_rr)) ||
			!Test_assert(t, "coopMatPush", scope.setPushConstants(push, e_rr)) ||
			!Test_assert(t, "coopMatDispatch", scope.dispatch1D(1, e_rr)) ||
			!Test_assert(t, "coopMatScopeEnd", scope.end(e_rr))
		)
			return;
	}

	if (
		!Test_assert(t, "coopMatEnd", commandList.end(e_rr)) ||
		!gfxtest::submitAndWait(t, dev, commandList)
	)
		return;

	//Scribbling the CPU copy first makes sure only a real GPU to CPU pull can produce the expected values.

	for(U64 i = 0; i < Buffer_length(output.data()->cpuData); ++i)
		output.data()->cpuData.ptrNonConst[i] = 0xCC;

	U32 pulled = 0;
	Test_assert(t, "coopMatPull", output.pullRegion(0, 0, coopMatPulled, &pulled, e_rr));

	//The pull's submit carries no command list: the device still holds the pull as pending data,
	// which is all an empty submit moves

	if (
		!Test_assert(t, "coopMatPullSubmit", dev.submit({}, {}, 0, 0, e_rr)) ||
		!Test_assert(t, "coopMatPullWait", dev.wait(e_rr)) ||
		!Test_assert(t, "coopMatPullCompleted", pulled == 1)
	)
		return;

	//Bit for bit: the tile against the reference, the words past it against the sentinel

	const U32 *words = (const U32*) output.data()->cpuData.ptr;
	const U32 *expectedWords = (const U32*) expected;
	U64 differing = 0, firstBad = U64_MAX;

	for(U32 e = 0; e < outSide * outSide; ++e)
		if(words[e] != expectedWords[e]) {
			firstBad = differing ? firstBad : e;
			++differing;
		}

	//The guard words hold the -1 the group filled (0xBF800000) unless the store overran the tile, the words past the copy
	// the sentinel

	Bool guard = true, tail = true;
	const U32 minusOne = 0xBF800000;

	for(U32 e = outSide * outSide; e < outSide * outSide + guardWords; ++e)
		guard &= words[e] == minusOne;

	for(U32 e = outSide * outSide + guardWords; e < outSide * outSide + guardWords + sentinelWords; ++e)
		tail &= words[e] == sentinelBits;

	if(differing)
		Log::debugLn(
			*dev.alloc(),
			"-- coopMat: %s: %" PRIu64 " of %" PRIu32 " words differ, first at row %" PRIu64 " column %" PRIu64
			": gpu %08X (%.9g), cpu %08X (%.9g)",
			dev.info().name, differing, outSide * outSide, firstBad / outSide, firstBad % outSide, words[firstBad],
			(F64) ((const F32*) words)[firstBad], expectedWords[firstBad], (F64) expected[firstBad]
		);

	else Log::debugLn(
		*dev.alloc(), "-- coopMat: %s: the 16 x 16 F32 accumulator fragment equals the CPU's in all %" PRIu32 " words",
		dev.info().name, outSide * outSide
	);

	Test_assert(t, "coopMatF32Acc", !differing);
	Test_assert(t, "coopMatStoreGuard", guard);
	Test_assert(t, "coopMatCopyBound", tail);
}
