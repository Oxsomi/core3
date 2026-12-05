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

//graphics/test/interface/test_graphics_coop_mat_m8.cpp
//
//GraphicsDevice/coopMatM8 and GraphicsDevice/coopMatI8M8: the 8 row cooperative matrix shapes
// (EGraphicsFeatures2_CoopMatF32AccM8, EGraphicsFeatures2_CoopMatI8M8), the ones Intel Xe2 reports instead of the 16 row
// ones, executed from groupshared memory on a device that reports the bit; a device without it, or one that reports it
// on a preview stack, prints why it skipped.
//A device without CoopMat refuses the shader's entry and every pipeline made of it, which runs everywhere.
//test_caps_coop_mat_f32_m8.hlsl multiplies an 8 x 16 fragment of A by a 16 x 16 one of B into an accumulator splat to
// 2049 and stores the 8 x 16 sums to a 20 wide tile at row 2 and column 4; test_caps_coop_mat_i8_m8.hlsl multiplies A (8
// x 32) by B (32 x 16), signed bytes over their whole range, into an accumulator splat to 1000000. Every product and sum
// is an integer far below 2^24, so each tile equals the CPU's bit for bit, the elements outside the fragment keep the -1
// the group filled, and the words past the copy keep their sentinel.
//Both shaders also write the subgroup size WaveGetLaneCount answers and the lanes WaveActiveCountBits counts in the
// first subgroup, which are the same on a device that runs the size it reports (coopMatM8Subgroup, coopMatI8M8Subgroup);
// a device that reports one size and runs another fails that assert by name and the lanes are logged, rather than the
// tile alone being wrong. The int8 shader also writes which element of an index matrix each component of each lane
// holds, which has to cover every element once.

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

	constexpr c::U32 side = 32, outSide = 20, outRow = 2, outCol = 4, tileWords = outSide * outSide;
	constexpr c::U32 guardWords = 32, sentinelWords = 16, splatF32 = 2049, splatI8 = 1000000;
	constexpr c::U32 sentinelBits = 0xDEADBEEF, minusOneBits = 0xBF800000;
	constexpr c::U32 componentWords = 8 * 128, maxOutputWords = tileWords + guardWords + 2 + componentWords + sentinelWords;

	//A[i][k] and B[j][k] of the F32 shape as the shader reads them, integers in [-16, 16]

	c::I32 inputA(c::U32 i, c::U32 k) noexcept { return (c::I32) ((i * 3 + k * 5) % 33) - 16; }
	c::I32 inputB(c::U32 j, c::U32 k) noexcept { return (c::I32) ((j * 7 + k * 11) % 33) - 16; }

	//A[m][k] and B[k][n] of the int8 shape: every byte from -128 to 127 appears

	c::I32 byteA(c::U32 m, c::U32 k) noexcept { return (c::I32) ((m * 37 + k * 11) & 255) - 128; }
	c::I32 byteB(c::U32 k, c::U32 n) noexcept { return (c::I32) ((n * 53 + k * 29 + 7) & 255) - 128; }

	c::U32 packBytes(c::I32 b0, c::I32 b1, c::I32 b2, c::I32 b3) noexcept {
		return ((c::U32) b0 & 255) | (((c::U32) b1 & 255) << 8) | (((c::U32) b2 & 255) << 16) | ((c::U32) b3 << 24);
	}

	//Where a shape is executed: whether the device reports it, else (without CoopMat) the refusal rows, and the skips

	c::Bool shapeAvailable(
		c::Test *t, gfx::Device &dev, const c::SHFile &file, const c::C8 *tag, c::EGraphicsFeatures2 bit, const c::C8 *what
	) {

		const c::GraphicsDeviceCapabilities caps = dev.info().capabilities;
		c::Error *e_rr = &t->err;

		if(!(caps.flags.features2 & bit)) {

			//A device with CoopMat but not this shape takes the entry, which only the shape's own bit says it cannot run

			if(!(caps.flags.features & c::EGraphicsFeatures_CoopMat)) {

				gfx::Pipeline refused;
				c::Error refusal = c::Error_none();
				c::CharString label = c::CharString_createNull();

				const c::Bool entryRefused = dev.resolveEntry(
					file, "main", gfx::ShaderVariant{ .prefer = c::ESHExtension_CoopMat }
				) == c::U32_MAX;

				const c::Bool pipelineRefused = !dev.createComputePipeline(
					file, "main", "coopMat8 refused", refused, gfx::ShaderVariant{}, nullptr, &refusal
				);

				if(c::CharString_format(dev.alloc(), &label, e_rr, "%sRefusedEntry", tag))
					c::Test_assert(t, label.ptr, entryRefused);

				c::CharString_free(&label, dev.alloc());

				if(c::CharString_format(dev.alloc(), &label, e_rr, "%sRefusedPipeline", tag))
					c::Test_assert(t, label.ptr, pipelineRefused && refusal.genericError != c::EGenericError_None);

				c::CharString_free(&label, dev.alloc());

				//A copy that declares CoopMat alone is refused by the features check, as a device without CoopMat must:
				// the other reasons a device can refuse the entry (16 bit types, subgroup operations, data types)
				// are not what is asked here

				c::Bool refusedAlone = true;

				for(c::U64 i = 0; i < file.entries.ptr[0].binaryIds.length; ++i) {

					c::Error aloneErr = c::Error_none();
					c::SHBinaryInfo alone = file.binaries.ptr[file.entries.ptr[0].binaryIds.ptr[i]];

					alone.identifier.extensions = c::ESHExtension_CoopMat;
					alone.identifier.extensions2 = c::ESHExtension2_None;
					alone.dormantExtensions = c::ESHExtension_None;
					alone.dormantExtensions2 = c::ESHExtension2_None;

					refusedAlone &= !c::GraphicsDeviceRef_checkShaderFeatures(
						dev.handle(), &alone, &file.entries.ptr[0], &aloneErr
					);

					const c::CharString why = c::CharString_createRefCStrConst(aloneErr.errorStr ? aloneErr.errorStr : "");
					const c::CharString missing = c::CharString_createRefCStrConst("one of the features is missing");
					refusedAlone &= c::CharString_containsStringSensitive(&why, &missing, 0, c::CharString_length(why));
				}

				if(c::CharString_format(dev.alloc(), &label, e_rr, "%sRefusedForCoopMat", tag))
					c::Test_assert(t, label.ptr, refusedAlone);

				c::CharString_free(&label, dev.alloc());
			}

			Log::debugLn(*dev.alloc(), "-- %s: %s reports no %s, executes nothing", tag, dev.info().name, what);
			return false;
		}

		if(caps.experimentalFeatures2 & bit) {
			Log::debugLn(*dev.alloc(), "-- %s: %s reports the shape as experimental, skipped", tag, dev.info().name);
			return false;
		}

		if(!dev.hasBindlessTable()) {
			Log::debugLn(*dev.alloc(), "-- %s: %s has no bindless descriptor table, skipped", tag, dev.info().name);
			return false;
		}

		return true;
	}

	//Dispatches one group of the shader with the input and the initial output words, and copies the output words back

	c::Bool run(
		c::Test *t, gfx::Device &dev, const c::SHFile &file, const c::C8 *tag,
		const void *inputs, c::U64 inputBytes, const c::U32 *outputInit, c::U32 outputWordCount, c::U32 *result
	) {

		c::Error *e_rr = &t->err;
		c::Buffer inputData = c::Buffer_createRefConst(inputs, inputBytes);
		c::Buffer outputData = c::Buffer_createRefConst(outputInit, outputWordCount * sizeof(c::U32));

		gfx::DeviceBuffer input, output;
		gfx::PipelineLayout layout;
		gfx::Pipeline pipeline;
		gfx::CommandList commandList, emptyList;
		c::CharString label = c::CharString_createNull();

		const c::EGraphicsResourceFlag outputFlags = (c::EGraphicsResourceFlag) (
			c::EGraphicsResourceFlag_ShaderWriteBindless | c::EGraphicsResourceFlag_CPUBacked
		);

		const c::U32 entryId = dev.resolveEntry(file, "main", gfx::ShaderVariant{ .prefer = c::ESHExtension_CoopMat });

		if(!c::CharString_format(dev.alloc(), &label, e_rr, "%sEntry", tag))
			return false;

		const c::Bool entryOk = c::Test_assert(t, label.ptr, entryId != c::U32_MAX);
		c::CharString_free(&label, dev.alloc());

		if(!entryOk)
			return false;

		if (
			!c::Test_assert(t, "coopMat8Input", dev.createBufferData(
				c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderReadBindless, "CoopMat8 input", &inputData,
				input, nullptr, e_rr
			)) ||
			!c::Test_assert(t, "coopMat8Output", dev.createBufferData(
				c::EDeviceBufferUsage_None, outputFlags, "CoopMat8 output", &outputData, output, nullptr, e_rr
			)) ||
			!gfxtest::pushConstantLayout(t, dev, file, entryId, layout) ||
			!c::Test_assert(t, "coopMat8Pipeline", dev.createComputePipeline(
				file, "main", "CoopMat8 pipeline", pipeline, gfx::ShaderVariant{}, &layout, e_rr
			)) ||
			!c::Test_assert(t, "coopMat8List", dev.createCommandList(2 * c::KIBI, 64, 16, commandList, true, e_rr)) ||
			!c::Test_assert(t, "coopMat8EmptyList", dev.createCommandList(2 * c::KIBI, 64, 16, emptyList, true, e_rr)) ||
			!c::Test_assert(t, "coopMat8EmptyBegin", emptyList.begin(true, e_rr)) ||
			!c::Test_assert(t, "coopMat8EmptyEnd", emptyList.end(e_rr)) ||
			!c::Test_assert(t, "coopMat8Begin", commandList.begin(true, e_rr))
		)
			return false;

		const c::Transition transitions[2] = {
			{ .resource = input.handle(), .stage = c::EPipelineStage_Compute, .isWrite = false },
			{ .resource = output.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true }
		};

		const c::U32 push[4] = { input.readHandle(), output.writeHandle(), 0, 0 };

		{
			gfx::CommandScope scope = commandList.scope({ transitions[0], transitions[1] }, 1, {}, e_rr);

			if (
				!c::Test_assert(t, "coopMat8Scope", (c::Bool) scope) ||
				!c::Test_assert(t, "coopMat8Bind", scope.setComputePipeline(pipeline, e_rr)) ||
				!c::Test_assert(t, "coopMat8Push", scope.setPushConstants(push, e_rr)) ||
				!c::Test_assert(t, "coopMat8Dispatch", scope.dispatch1D(1, e_rr)) ||
				!c::Test_assert(t, "coopMat8ScopeEnd", scope.end(e_rr))
			)
				return false;
		}

		if (
			!c::Test_assert(t, "coopMat8End", commandList.end(e_rr)) ||
			!gfxtest::submitAndWait(t, dev, commandList) ||
			!gfxtest::pullBuffer(t, dev, emptyList, output)
		)
			return false;

		const c::U32 *words = (const c::U32*) output.data()->cpuData.ptr;

		for(c::U32 i = 0; i < outputWordCount; ++i)
			result[i] = words[i];

		return true;
	}

	//The reported lanes against the counted ones, logged either way, and the device's own size range

	void checkSubgroup(
		c::Test *t, gfx::Device &dev, const c::C8 *tag, const c::C8 *assertName, c::U32 reported, c::U32 counted
	) {
		const c::GraphicsDeviceCapabilities caps = dev.info().capabilities;

		Log::debugLn(
			*dev.alloc(),
			"-- %s: %s: the shader reports %" PRIu32 " lanes, counts %" PRIu32 " in the first subgroup (device range %"
			PRIu32 " to %" PRIu32 ")",
			tag, dev.info().name, reported, counted, (c::U32) caps.waveSizeMin, (c::U32) caps.waveSizeMax
		);

		c::Test_assert(t, assertName, reported == counted && reported >= caps.waveSizeMin && reported <= caps.waveSizeMax);
	}
}

extern "C" void Test_graphicsCoopMatM8(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/coopMatM8");

	gfx::Device dev = gfx::Device::share(deviceRef);

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_f32_m8.oiSH", file.list))
		return;

	if(!shapeAvailable(
		t, dev, file.list, "coopMatM8", c::EGraphicsFeatures2_CoopMatF32AccM8, "8 row F32 accumulator cooperative matrix shape"
	))
		return;

	//A then B as F32 values the shader stages as F16, the reference tile and the output's initial words (sentinels)

	c::F32 inputs[2 * side * side];
	c::F32 expected[tileWords];
	c::U32 outputInit[maxOutputWords], result[maxOutputWords];

	const c::U32 outWords = tileWords + guardWords + 2 + sentinelWords;

	for(c::U32 i = 0; i < side; ++i)
		for(c::U32 k = 0; k < side; ++k) {
			inputs[i * side + k] = (c::F32) inputA(i, k);
			inputs[side * side + i * side + k] = (c::F32) inputB(i, k);
		}

	for(c::U32 e = 0; e < tileWords; ++e)
		expected[e] = -1;

	for(c::U32 e = 0; e < outWords; ++e)
		outputInit[e] = sentinelBits;

	for(c::U32 m = 0; m < 8; ++m)
		for(c::U32 n = 0; n < 16; ++n) {

			c::I32 sum = 0;

			for(c::U32 k = 0; k < 16; ++k)
				sum += inputA(8 + m, 8 + k) * inputB(8 + n, 8 + k);

			expected[(outRow + m) * outSide + outCol + n] = (c::F32) ((c::I32) splatF32 + sum);
		}

	if(!run(t, dev, file.list, "coopMatM8", inputs, sizeof(inputs), outputInit, outWords, result))
		return;

	const c::U32 *expectedWords = (const c::U32*) expected;
	c::U64 differing = 0, firstBad = c::U64_MAX;

	for(c::U32 e = 0; e < tileWords; ++e)
		if(result[e] != expectedWords[e]) {
			firstBad = differing ? firstBad : e;
			++differing;
		}

	if(differing)
		Log::debugLn(
			*dev.alloc(),
			"-- coopMatM8: %s: %" PRIu64 " of %" PRIu32 " words differ, first at row %" PRIu64 " column %" PRIu64
			": gpu %08X (%.9g), cpu %08X (%.9g)",
			dev.info().name, differing, tileWords, firstBad / outSide, firstBad % outSide, result[firstBad],
			(c::F64) ((const c::F32*) result)[firstBad], expectedWords[firstBad], (c::F64) expected[firstBad]
		);

	else Log::debugLn(
		*dev.alloc(), "-- coopMatM8: %s: the 8 x 16 F32 accumulator fragment equals the CPU's in all %" PRIu32 " words",
		dev.info().name, tileWords
	);

	checkSubgroup(
		t, dev, "coopMatM8", "coopMatM8Subgroup", result[tileWords + guardWords], result[tileWords + guardWords + 1]
	);

	c::Bool guard = true, tail = true;

	for(c::U32 e = tileWords; e < tileWords + guardWords; ++e)
		guard &= result[e] == minusOneBits;

	for(c::U32 e = tileWords + guardWords + 2; e < outWords; ++e)
		tail &= result[e] == sentinelBits;

	c::Test_assert(t, "coopMatM8F32Acc", !differing);
	c::Test_assert(t, "coopMatM8StoreGuard", guard);
	c::Test_assert(t, "coopMatM8CopyBound", tail);
}

extern "C" void Test_graphicsCoopMatI8M8(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/coopMatI8M8");

	gfx::Device dev = gfx::Device::share(deviceRef);

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_i8_m8.oiSH", file.list))
		return;

	if(!shapeAvailable(
		t, dev, file.list, "coopMatI8M8", c::EGraphicsFeatures2_CoopMatI8M8, "8 row int8 cooperative matrix shape"
	))
		return;

	//A's 8 rows of 32 bytes, then B's 16 columns of 32 bytes (row n of the second part holds column n), 8 words each

	c::U32 inputs[(8 + 16) * 8];
	c::I32 expected[tileWords];
	c::U32 outputInit[maxOutputWords], result[maxOutputWords];

	const c::U32 outWords = tileWords + 2 + componentWords + sentinelWords;

	for(c::U32 r = 0; r < 8; ++r)
		for(c::U32 w = 0; w < 8; ++w) {
			const c::U32 k = w * 4;
			inputs[r * 8 + w] = packBytes(byteA(r, k), byteA(r, k + 1), byteA(r, k + 2), byteA(r, k + 3));
		}

	for(c::U32 r = 0; r < 16; ++r)
		for(c::U32 w = 0; w < 8; ++w) {
			const c::U32 k = w * 4;
			inputs[8 * 8 + r * 8 + w] = packBytes(byteB(k, r), byteB(k + 1, r), byteB(k + 2, r), byteB(k + 3, r));
		}

	for(c::U32 e = 0; e < tileWords; ++e)
		expected[e] = -1;

	for(c::U32 e = 0; e < outWords; ++e)
		outputInit[e] = sentinelBits;

	for(c::U32 m = 0; m < 8; ++m)
		for(c::U32 n = 0; n < 16; ++n) {

			c::I32 sum = (c::I32) splatI8;

			for(c::U32 k = 0; k < 32; ++k)
				sum += byteA(m, k) * byteB(k, n);

			expected[(outRow + m) * outSide + outCol + n] = sum;
		}

	if(!run(t, dev, file.list, "coopMatI8M8", inputs, sizeof(inputs), outputInit, outWords, result))
		return;

	const c::U32 *expectedWords = (const c::U32*) expected;
	c::U64 differing = 0, firstBad = c::U64_MAX;

	for(c::U32 e = 0; e < tileWords; ++e)
		if(result[e] != expectedWords[e]) {
			firstBad = differing ? firstBad : e;
			++differing;
		}

	if(differing)
		Log::debugLn(
			*dev.alloc(),
			"-- coopMatI8M8: %s: %" PRIu64 " of %" PRIu32 " words differ, first at row %" PRIu64 " column %" PRIu64
			": gpu %" PRIi32 ", cpu %" PRIi32,
			dev.info().name, differing, tileWords, firstBad / outSide, firstBad % outSide,
			(c::I32) result[firstBad], expected[firstBad]
		);

	c::Test_assert(t, "coopMatI8M8", !differing);

	const c::U32 lanes = result[tileWords], counted = result[tileWords + 1];

	checkSubgroup(t, dev, "coopMatI8M8", "coopMatI8M8Subgroup", lanes, counted);

	//The components: with at most 8 a lane (16 lanes or more), every element of the 8 x 16 matrix exactly once over all lanes

	if(lanes >= 16 && lanes <= 128 && !(128 % lanes)) {

		c::U32 seen[128]{};
		const c::U32 components = 128 / lanes;
		c::Bool covered = true;

		for(c::U32 l = 0; l < lanes; ++l)
			for(c::U32 e = 0; e < components; ++e) {
				const c::U32 v = result[tileWords + 2 + 8 * l + e];
				covered &= v < 128;
				seen[v & 127] += 1;
			}

		for(c::U32 v = 0; v < 128; ++v)
			covered &= seen[v] == 1;

		Log::debugLn(
			*dev.alloc(),
			"-- coopMatI8M8: %s: %" PRIu32 " lanes of %" PRIu32 " components, lane 0 holds %" PRIu32 " %" PRIu32 " %" PRIu32
			" %" PRIu32,
			dev.info().name, lanes, components, result[tileWords + 2], result[tileWords + 3], result[tileWords + 4],
			result[tileWords + 5]
		);

		c::Test_assert(t, "coopMatI8M8Components", covered);
	}

	else c::Test_print(t, "SKIP: the coopMatI8M8Components coverage is checked from 16 to 128 lanes of a subgroup");

	c::Bool tail = true;

	for(c::U32 e = tileWords + 2 + componentWords; e < outWords; ++e)
		tail &= result[e] == sentinelBits;

	c::Test_assert(t, "coopMatI8M8CopyBound", tail);
}
