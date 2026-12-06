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
//
//GraphicsDevice/coopMat: the F32 accumulator cooperative matrix shape (EGraphicsFeatures2_CoopMatF32Acc) executed
// from groupshared memory on a device that reports the bit; a device without it, or one that reports it on a preview
// stack, prints why it skipped.
//A device without CoopMat refuses the shader's entry and every pipeline made of it (D3D12 WARP does). Lavapipe reports
// the CoopMat feature bit but none of the accumulator shape bits, so the refusal block below is for devices without the
// bit and lavapipe prints why it executes nothing instead. The features check itself is held to the CoopMat bit on
// every device, by taking the bit off the capabilities around the check.
//test_caps_coop_mat_f32.hlsl stages A and B (32 x 32 small integers each) as F16, loads a 16 x 16 fragment of each at
// row 8 and column 8 with a row stride of 32, multiplies them into an accumulator splat to 2049 (an integer F32 holds
// and F16 does not), stores it to a 20 wide F32 tile at row 2 and column 4 with the tile's stride, and writes the tile
// and the 32 guard words past it out.
//The store's element (44, at 176 bytes) and its stride (80 bytes) are multiples of 16 bytes: cooperative loads and
// stores need a 16 byte aligned offset and stride, a misaligned one gives wrong data without an error on at least one
// NVIDIA driver (reported by another project, not reproduced here), and no validation layer checks it.
//Every product and sum is an integer far below 2^24, so the tile equals the CPU's bit for bit (coopMatF32Acc), the
// elements outside the fragment keep the -1 the group filled, which is what shows the store's offset and stride, the
// guard words keep theirs, which is what shows a store that overruns the tile (coopMatStoreGuard), and the words past
// the copy keep their sentinel (coopMatCopyBound).

#include "test_graphics_shared.hpp"

//Log::debugLn is the C++ front for Log_debugLnx, whose x macros name ELogOptions_NewLine unqualified and so cannot be
// reached through the c namespace

#include "types/container/log.hpp"
#include <inttypes.h>

namespace oxc { namespace c {
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc;

namespace {

	constexpr c::U32 side = 32, outSide = 20, fragmentRow = 8, fragmentCol = 8, outRow = 2, outCol = 4;
	constexpr c::U32 splat = 2049;
	constexpr c::U32 guardWords = 32, sentinelWords = 16;
	constexpr c::U32 sentinelBits = 0xDEADBEEF;

	//A[i][k] and B[j][k] as the shader reads them, integers in [-16, 16]

	c::I32 inputA(c::U32 i, c::U32 k) noexcept { return (c::I32) ((i * 3 + k * 5) % 33) - 16; }
	c::I32 inputB(c::U32 j, c::U32 k) noexcept { return (c::I32) ((j * 7 + k * 11) % 33) - 16; }
}

extern "C" void Test_graphicsCoopMat(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsDevice/coopMat");

	gfx::Device dev = gfx::Device::share(deviceRef);
	const c::GraphicsDeviceCapabilities caps = dev.info().capabilities;

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_f32.oiSH", file.list))
		return;

	//The features check holds a binary that declares CoopMat to the device's CoopMat bit, on any device: the bit is taken
	// off the capabilities (and put on) around the check of a copy that declares CoopMat alone, so that no other
	// reason (16 bit types, subgroup operations, a data type) can be what refuses it.
	//Both the SPIR-V and the DXIL binary of the entry go through it.

	{
		c::GraphicsDevice *device = (c::GraphicsDevice*) RefPtr_data(dev.handle(), c::GraphicsDevice);
		const c::EGraphicsFeatures saved = device->info.capabilities.flags.features;
		c::Bool withoutRefused = true, withAccepted = true, dormantAccepted = true;

		for(c::U8 has = 0; has < 2; ++has) {

			device->info.capabilities.flags.features =
				(c::EGraphicsFeatures) (has ? saved | c::EGraphicsFeatures_CoopMat : saved &~ c::EGraphicsFeatures_CoopMat);

			for(c::U64 i = 0; i < file.list.entries.ptr[0].binaryIds.length; ++i) {

				c::Error checkErr = c::Error_none();
				c::SHBinaryInfo alone = file.list.binaries.ptr[file.list.entries.ptr[0].binaryIds.ptr[i]];

				alone.identifier.extensions = c::ESHExtension_CoopMat;
				alone.identifier.extensions2 = c::ESHExtension2_None;
				alone.dormantExtensions = c::ESHExtension_None;
				alone.dormantExtensions2 = c::ESHExtension2_None;

				const c::Bool passed = c::GraphicsDeviceRef_checkShaderFeatures(
					dev.handle(), &alone, &file.list.entries.ptr[0], &checkErr
				);

				const c::CharString why = c::CharString_createRefCStrConst(checkErr.errorStr ? checkErr.errorStr : "");
				const c::CharString missing = c::CharString_createRefCStrConst("one of the features is missing");
				const c::Bool featuresMissing =
					c::CharString_containsStringSensitive(&why, &missing, 0, c::CharString_length(why));

				if(has)
					withAccepted &= !featuresMissing;

				else {

					withoutRefused &= !passed && featuresMissing;

					//Declared but dormant (the ops are not in the binary) is no use of CoopMat, so it is not held to the bit

					alone.dormantExtensions = c::ESHExtension_CoopMat;
					c::Error dormantErr = c::Error_none();

					c::GraphicsDeviceRef_checkShaderFeatures(dev.handle(), &alone, &file.list.entries.ptr[0], &dormantErr);

					const c::CharString dormantWhy =
						c::CharString_createRefCStrConst(dormantErr.errorStr ? dormantErr.errorStr : "");

					dormantAccepted &= !c::CharString_containsStringSensitive(
						&dormantWhy, &missing, 0, c::CharString_length(dormantWhy)
					);
				}
			}
		}

		device->info.capabilities.flags.features = saved;

		c::Test_assert(t, "coopMatFeatureRefusedWithoutCoopMat", withoutRefused);
		c::Test_assert(t, "coopMatFeatureNotRefusedWithCoopMat", withAccepted);
		c::Test_assert(t, "coopMatFeatureDormantNotRefused", dormantAccepted);
	}

	//A device without CoopMat refuses the entry (its first mask asks for it) and makes no pipeline of it.
	//A device with CoopMat but not this shape takes the entry, which only the shape's own bit says it cannot run, so it
	// executes nothing here.

	if(!(caps.flags.features2 & c::EGraphicsFeatures2_CoopMatF32Acc)) {

		if(!(caps.flags.features & c::EGraphicsFeatures_CoopMat)) {

			gfx::Pipeline refused;
			c::Error refusal = c::Error_none();

			c::Test_assert(t, "coopMatRefusedEntry", dev.resolveEntry(
				file.list, "main", gfx::ShaderVariant{ .prefer = c::ESHExtension_CoopMat }
			) == c::U32_MAX);

			c::Test_assert(t, "coopMatRefusedPipeline", !dev.createComputePipeline(
				file.list, "main", "coopMat refused", refused, gfx::ShaderVariant{}, nullptr, &refusal
			));

			c::Test_assert(t, "coopMatRefusedWhy", refusal.genericError != c::EGenericError_None);

			//A copy that declares CoopMat alone is refused by the features check, as a device without CoopMat must:
			// the other reasons a device can refuse the entry (16 bit types, subgroup operations, data types)
			// are not what is asked here

			c::Bool refusedAlone = true;

			for(c::U64 i = 0; i < file.list.entries.ptr[0].binaryIds.length; ++i) {

				c::Error aloneErr = c::Error_none();
				c::SHBinaryInfo alone = file.list.binaries.ptr[file.list.entries.ptr[0].binaryIds.ptr[i]];

				alone.identifier.extensions = c::ESHExtension_CoopMat;
				alone.identifier.extensions2 = c::ESHExtension2_None;
				alone.dormantExtensions = c::ESHExtension_None;
				alone.dormantExtensions2 = c::ESHExtension2_None;

				refusedAlone &= !c::GraphicsDeviceRef_checkShaderFeatures(
					dev.handle(), &alone, &file.list.entries.ptr[0], &aloneErr
				);

				const c::CharString why = c::CharString_createRefCStrConst(aloneErr.errorStr ? aloneErr.errorStr : "");
				const c::CharString missing = c::CharString_createRefCStrConst("one of the features is missing");
				refusedAlone &= c::CharString_containsStringSensitive(&why, &missing, 0, c::CharString_length(why));
			}

			c::Test_assert(t, "coopMatRefusedForCoopMat", refusedAlone);
		}

		Log::debugLn(
			*dev.alloc(), "-- coopMat: %s reports no F32 accumulator cooperative matrix shape, executes nothing",
			dev.info().name
		);

		return;
	}

	if(caps.experimentalFeatures2 & c::EGraphicsFeatures2_CoopMatF32Acc) {
		Log::debugLn(*dev.alloc(), "-- coopMat: %s reports the shape as experimental, skipped", dev.info().name);
		return;
	}

	if(!dev.hasBindlessTable()) {
		Log::debugLn(*dev.alloc(), "-- coopMat: %s has no bindless descriptor table, skipped", dev.info().name);
		return;
	}

	const c::U32 entryId = dev.resolveEntry(
		file.list, "main", gfx::ShaderVariant{ .prefer = c::ESHExtension_CoopMat }
	);

	if(!c::Test_assert(t, "coopMatEntry", entryId != c::U32_MAX))
		return;

	//The inputs, A then B, the reference tile and the output's initial words, sentinels throughout (the group
	// overwrites the tile's and the guard's with -1 before the store)

	c::F32 inputs[2 * side * side];
	c::F32 expected[outSide * outSide];
	c::U32 outputInit[outSide * outSide + guardWords + sentinelWords];

	for(c::U32 i = 0; i < side; ++i)
		for(c::U32 k = 0; k < side; ++k) {
			inputs[i * side + k] = (c::F32) inputA(i, k);
			inputs[side * side + i * side + k] = (c::F32) inputB(i, k);
		}

	for(c::U32 e = 0; e < outSide * outSide; ++e)
		expected[e] = -1;

	for(c::U32 e = 0; e < outSide * outSide + guardWords + sentinelWords; ++e)
		outputInit[e] = sentinelBits;

	for(c::U32 m = 0; m < 16; ++m)
		for(c::U32 n = 0; n < 16; ++n) {

			c::I32 sum = 0;

			for(c::U32 k = 0; k < 16; ++k)
				sum += inputA(fragmentRow + m, fragmentCol + k) * inputB(fragmentRow + n, fragmentCol + k);

			expected[(outRow + m) * outSide + outCol + n] = (c::F32) ((c::I32) splat + sum);
		}

	c::Buffer inputData = c::Buffer_createRefConst(inputs, sizeof(inputs));
	c::Buffer outputData = c::Buffer_createRefConst(outputInit, sizeof(outputInit));

	gfx::DeviceBuffer input, output;
	gfx::PipelineLayout layout;
	gfx::Pipeline pipeline;
	gfx::CommandList commandList, emptyList;

	const c::EGraphicsResourceFlag outputFlags = (c::EGraphicsResourceFlag) (
		c::EGraphicsResourceFlag_ShaderWriteBindless | c::EGraphicsResourceFlag_CPUBacked
	);

	if (
		!c::Test_assert(t, "coopMatInput", dev.createBufferData(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderReadBindless, "CoopMat input", &inputData, input,
			nullptr, e_rr
		)) ||
		!c::Test_assert(t, "coopMatOutput", dev.createBufferData(
			c::EDeviceBufferUsage_None, outputFlags, "CoopMat output", &outputData, output, nullptr, e_rr
		)) ||
		!gfxtest::pushConstantLayout(t, dev, file.list, entryId, layout) ||
		!c::Test_assert(t, "coopMatPipeline", dev.createComputePipeline(
			file.list, "main", "CoopMat pipeline", pipeline, gfx::ShaderVariant{},
			&layout, e_rr
		)) ||
		!c::Test_assert(t, "coopMatList", dev.createCommandList(2 * c::KIBI, 64, 16, commandList, true, e_rr)) ||
		!c::Test_assert(t, "coopMatEmptyList", dev.createCommandList(2 * c::KIBI, 64, 16, emptyList, true, e_rr)) ||
		!c::Test_assert(t, "coopMatEmptyBegin", emptyList.begin(true, e_rr)) ||
		!c::Test_assert(t, "coopMatEmptyEnd", emptyList.end(e_rr)) ||
		!c::Test_assert(t, "coopMatBegin", commandList.begin(true, e_rr))
	)
		return;

	const c::Transition transitions[2] = {
		{ .resource = input.handle(), .stage = c::EPipelineStage_Compute, .isWrite = false },
		{ .resource = output.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true }
	};

	const c::U32 push[4] = { input.readHandle(), output.writeHandle(), 0, 0 };

	{
		gfx::CommandScope scope = commandList.scope({ transitions[0], transitions[1] }, 1, {}, e_rr);

		if (
			!c::Test_assert(t, "coopMatScope", (c::Bool) scope) ||
			!c::Test_assert(t, "coopMatBind", scope.setComputePipeline(pipeline, e_rr)) ||
			!c::Test_assert(t, "coopMatPush", scope.setPushConstants(push, e_rr)) ||
			!c::Test_assert(t, "coopMatDispatch", scope.dispatch1D(1, e_rr)) ||
			!c::Test_assert(t, "coopMatScopeEnd", scope.end(e_rr))
		)
			return;
	}

	if (
		!c::Test_assert(t, "coopMatEnd", commandList.end(e_rr)) ||
		!gfxtest::submitAndWait(t, dev, commandList) ||
		!gfxtest::pullBuffer(t, dev, emptyList, output)
	)
		return;

	//Bit for bit: the tile against the reference, the words past it against the sentinel

	const c::U32 *words = (const c::U32*) output.data()->cpuData.ptr;
	const c::U32 *expectedWords = (const c::U32*) expected;
	c::U64 differing = 0, firstBad = c::U64_MAX;

	for(c::U32 e = 0; e < outSide * outSide; ++e)
		if(words[e] != expectedWords[e]) {
			firstBad = differing ? firstBad : e;
			++differing;
		}

	//The guard words hold the -1 the group filled (0xBF800000) unless the store overran the tile, the words past the copy
	// the sentinel

	c::Bool guard = true, tail = true;
	const c::U32 minusOne = 0xBF800000;

	for(c::U32 e = outSide * outSide; e < outSide * outSide + guardWords; ++e)
		guard &= words[e] == minusOne;

	for(c::U32 e = outSide * outSide + guardWords; e < outSide * outSide + guardWords + sentinelWords; ++e)
		tail &= words[e] == sentinelBits;

	if(differing)
		Log::debugLn(
			*dev.alloc(),
			"-- coopMat: %s: %" PRIu64 " of %" PRIu32 " words differ, first at row %" PRIu64 " column %" PRIu64
			": gpu %08X (%.9g), cpu %08X (%.9g)",
			dev.info().name, differing, outSide * outSide, firstBad / outSide, firstBad % outSide, words[firstBad],
			(c::F64) ((const c::F32*) words)[firstBad], expectedWords[firstBad], (c::F64) expected[firstBad]
		);

	else Log::debugLn(
		*dev.alloc(), "-- coopMat: %s: the 16 x 16 F32 accumulator fragment equals the CPU's in all %" PRIu32 " words",
		dev.info().name, outSide * outSide
	);

	c::Test_assert(t, "coopMatF32Acc", !differing);
	c::Test_assert(t, "coopMatStoreGuard", guard);
	c::Test_assert(t, "coopMatCopyBound", tail);
}
