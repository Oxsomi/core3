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

//GraphicsDevice/coopMatM8 and GraphicsDevice/coopMatI8M8: the 8 row shapes, their features check and execution.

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

	constexpr U32 side = 32, outSide = 20, outRow = 2, outCol = 4, tileWords = outSide * outSide;
	constexpr U32 guardWords = 32, sentinelWords = 16, splatF32 = 2049, splatI8 = 1000000;
	constexpr U32 sentinelBits = 0xDEADBEEF, minusOneBits = 0xBF800000;
	constexpr U32 componentWords = 8 * 128, maxOutputWords = tileWords + guardWords + 2 + componentWords + sentinelWords;

	//A[i][k] and B[j][k] of the F32 shape as the shader reads them, integers in [-16, 16]

	I32 inputA(U32 i, U32 k) noexcept { return (I32) ((i * 3 + k * 5) % 33) - 16; }
	I32 inputB(U32 j, U32 k) noexcept { return (I32) ((j * 7 + k * 11) % 33) - 16; }

	//A[m][k] and B[k][n] of the int8 shape: every byte from -128 to 127 appears

	I32 byteA(U32 m, U32 k) noexcept { return (I32) ((m * 37 + k * 11) & 255) - 128; }
	I32 byteB(U32 k, U32 n) noexcept { return (I32) ((n * 53 + k * 29 + 7) & 255) - 128; }

	U32 packBytes(I32 b0, I32 b1, I32 b2, I32 b3) noexcept {
		return ((U32) b0 & 255) | (((U32) b1 & 255) << 8) | (((U32) b2 & 255) << 16) | ((U32) b3 << 24);
	}

	//The features check refuses a missing feature with EGenericError_InvalidState and subId 1

	Bool featuresRefused(const Error &err) noexcept {
		return err.genericError == EGenericError_InvalidState && err.errorSubId == 1;
	}

	void coopMat8Pulled(void *resource, void *context) {
		(void) resource;

		++*(U32*) context;
	}

	//Where a shape is executed: whether the device reports it, else (without CoopMat) the refusal rows, and the skips

	Bool shapeAvailable(
		Test *t, Device &dev, const SHFile &file, const C8 *tag, EGraphicsFeatures2 bit, const C8 *what
	) {

		const GraphicsDeviceCapabilities caps = dev.info().capabilities;
		Error *e_rr = &t->err;

		if(!(caps.flags.features2 & bit)) {

			//A device with CoopMat but not this shape takes the entry, which only the shape's own bit says it cannot run

			if(!(caps.flags.features & EGraphicsFeatures_CoopMat)) {

				gfx::Pipeline refused;
				Error refusal = Error_none();
				CharString label = CharString_createNull();

				const Bool entryRefused = dev.resolveEntry(
					file, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat }
				) == U32_MAX;

				const Bool pipelineRefused = !dev.createComputePipeline(
					file, "main", "coopMat8 refused", refused, ShaderVariant{}, nullptr, &refusal
				);

				if(CharString_format(dev.alloc(), &label, e_rr, "%sRefusedEntry", tag))
					Test_assert(t, label.ptr, entryRefused);

				CharString_free(&label, dev.alloc());

				if(CharString_format(dev.alloc(), &label, e_rr, "%sRefusedPipeline", tag))
					Test_assert(t, label.ptr, pipelineRefused && refusal.genericError != EGenericError_None);

				CharString_free(&label, dev.alloc());

				//A copy that declares CoopMat alone is refused by the features check, as a device without CoopMat must:
				// no other reason for refusal is asked here

				Bool refusedAlone = true;

				for(U64 i = 0; i < file.entries.ptr[0].binaryIds.length; ++i) {

					Error aloneErr = Error_none();
					SHBinaryInfo alone = file.binaries.ptr[file.entries.ptr[0].binaryIds.ptr[i]];

					alone.identifier.extensions = ESHExtension_CoopMat;
					alone.identifier.extensions2 = ESHExtension2_None;
					alone.dormantExtensions = ESHExtension_None;
					alone.dormantExtensions2 = ESHExtension2_None;

					refusedAlone &= !GraphicsDeviceRef_checkShaderFeatures(
						dev.handle(), &alone, &file.entries.ptr[0], &aloneErr
					);

					refusedAlone &= featuresRefused(aloneErr);
				}

				if(CharString_format(dev.alloc(), &label, e_rr, "%sRefusedForCoopMat", tag))
					Test_assert(t, label.ptr, refusedAlone);

				CharString_free(&label, dev.alloc());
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

	Bool run(
		Test *t, Device &dev, const SHFile &file, const C8 *tag,
		const void *inputs, U64 inputBytes, const U32 *outputInit, U32 outputWordCount, U32 *result
	) {

		Error *e_rr = &t->err;
		c::Buffer inputData = Buffer_createRefConst(inputs, inputBytes);
		c::Buffer outputData = Buffer_createRefConst(outputInit, outputWordCount * sizeof(U32));

		gfx::DeviceBuffer input, output;
		gfx::PipelineLayout layout;
		gfx::Pipeline pipeline;
		gfx::CommandList commandList;
		CharString label = CharString_createNull();

		const EGraphicsResourceFlag outputFlags = (EGraphicsResourceFlag) (
			EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked
		);

		const U32 entryId = dev.resolveEntry(file, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat });

		if(!CharString_format(dev.alloc(), &label, e_rr, "%sEntry", tag))
			return false;

		const Bool entryOk = Test_assert(t, label.ptr, entryId != U32_MAX);
		CharString_free(&label, dev.alloc());

		if(!entryOk)
			return false;

		if (
			!Test_assert(t, "coopMat8Input", dev.createBufferData(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderReadBindless, "CoopMat8 input", &inputData,
				input, nullptr, e_rr
			)) ||
			!Test_assert(t, "coopMat8Output", dev.createBufferData(
				EDeviceBufferUsage_None, outputFlags, "CoopMat8 output", &outputData, output, nullptr, e_rr
			)) ||
			!gfxtest::pushConstantLayout(t, dev, file, entryId, layout) ||
			!Test_assert(t, "coopMat8Pipeline", dev.createComputePipeline(
				file, "main", "CoopMat8 pipeline", pipeline, ShaderVariant{}, &layout, e_rr
			)) ||
			!Test_assert(t, "coopMat8List", dev.createCommandList(2 * KIBI, 64, 16, commandList, true, e_rr)) ||
			!Test_assert(t, "coopMat8Begin", commandList.begin(true, e_rr))
		)
			return false;

		const Transition transitions[2] = {
			{ .resource = input.handle(), .stage = EPipelineStage_Compute, .isWrite = false },
			{ .resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true }
		};

		const U32 push[4] = { input.readHandle(), output.writeHandle(), 0, 0 };

		{
			gfx::CommandScope scope = commandList.scope({ transitions[0], transitions[1] }, 1, {}, e_rr);

			if (
				!Test_assert(t, "coopMat8Scope", (Bool) scope) ||
				!Test_assert(t, "coopMat8Bind", scope.setComputePipeline(pipeline, e_rr)) ||
				!Test_assert(t, "coopMat8Push", scope.setPushConstants(push, e_rr)) ||
				!Test_assert(t, "coopMat8Dispatch", scope.dispatch1D(1, e_rr)) ||
				!Test_assert(t, "coopMat8ScopeEnd", scope.end(e_rr))
			)
				return false;
		}

		if (
			!Test_assert(t, "coopMat8End", commandList.end(e_rr)) ||
			!gfxtest::submitAndWait(t, dev, commandList)
		)
			return false;

		//Scribbling the CPU copy first makes sure only a real GPU to CPU pull can produce the expected values.

		for(U64 i = 0; i < Buffer_length(output.data()->cpuData); ++i)
			output.data()->cpuData.ptrNonConst[i] = 0xCC;

		U32 pulled = 0;
		Test_assert(t, "coopMat8Pull", output.pullRegion(0, 0, coopMat8Pulled, &pulled, e_rr));

		//The pull's submit carries no command list: the device still holds the pull as pending data,
		// which is all an empty submit moves

		if (
			!Test_assert(t, "coopMat8PullSubmit", dev.submit({}, {}, 0, 0, e_rr)) ||
			!Test_assert(t, "coopMat8PullWait", dev.wait(e_rr)) ||
			!Test_assert(t, "coopMat8PullCompleted", pulled == 1)
		)
			return false;

		const U32 *words = (const U32*) output.data()->cpuData.ptr;

		for(U32 i = 0; i < outputWordCount; ++i)
			result[i] = words[i];

		return true;
	}

	//The reported lanes against the counted ones, logged either way, and the device's own size range

	void checkSubgroup(
		Test *t, Device &dev, const C8 *tag, const C8 *assertName, U32 reported, U32 counted
	) {
		const GraphicsDeviceCapabilities caps = dev.info().capabilities;

		Log::debugLn(
			*dev.alloc(),
			"-- %s: %s: the shader reports %" PRIu32 " lanes, counts %" PRIu32 " in the first subgroup (device range %"
			PRIu32 " to %" PRIu32 ")",
			tag, dev.info().name, reported, counted, (U32) caps.waveSizeMin, (U32) caps.waveSizeMax
		);

		Test_assert(t, assertName, reported == counted && reported >= caps.waveSizeMin && reported <= caps.waveSizeMax);
	}
}

extern "C" void Test_graphicsCoopMatM8(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/coopMatM8");

	Device dev = Device::share(deviceRef);

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_f32_m8.oiSH", file.list))
		return;

	if(!shapeAvailable(
		t, dev, file.list, "coopMatM8", EGraphicsFeatures2_CoopMatF32AccM8, "8 row F32 accumulator cooperative matrix shape"
	))
		return;

	//A then B as F32 values the shader stages as F16, the reference tile and the output's initial words (sentinels)

	F32 inputs[2 * side * side];
	F32 expected[tileWords];
	U32 outputInit[maxOutputWords], result[maxOutputWords];

	const U32 outWords = tileWords + guardWords + 2 + sentinelWords;

	for(U32 i = 0; i < side; ++i)
		for(U32 k = 0; k < side; ++k) {
			inputs[i * side + k] = (F32) inputA(i, k);
			inputs[side * side + i * side + k] = (F32) inputB(i, k);
		}

	for(U32 e = 0; e < tileWords; ++e)
		expected[e] = -1;

	for(U32 e = 0; e < outWords; ++e)
		outputInit[e] = sentinelBits;

	for(U32 m = 0; m < 8; ++m)
		for(U32 n = 0; n < 16; ++n) {

			I32 sum = 0;

			for(U32 k = 0; k < 16; ++k)
				sum += inputA(8 + m, 8 + k) * inputB(8 + n, 8 + k);

			expected[(outRow + m) * outSide + outCol + n] = (F32) ((I32) splatF32 + sum);
		}

	if(!run(t, dev, file.list, "coopMatM8", inputs, sizeof(inputs), outputInit, outWords, result))
		return;

	const U32 *expectedWords = (const U32*) expected;
	U64 differing = 0, firstBad = U64_MAX;

	for(U32 e = 0; e < tileWords; ++e)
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
			(F64) ((const F32*) result)[firstBad], expectedWords[firstBad], (F64) expected[firstBad]
		);

	else Log::debugLn(
		*dev.alloc(), "-- coopMatM8: %s: the 8 x 16 F32 accumulator fragment equals the CPU's in all %" PRIu32 " words",
		dev.info().name, tileWords
	);

	checkSubgroup(
		t, dev, "coopMatM8", "coopMatM8Subgroup", result[tileWords + guardWords], result[tileWords + guardWords + 1]
	);

	Bool guard = true, tail = true;

	for(U32 e = tileWords; e < tileWords + guardWords; ++e)
		guard &= result[e] == minusOneBits;

	for(U32 e = tileWords + guardWords + 2; e < outWords; ++e)
		tail &= result[e] == sentinelBits;

	Test_assert(t, "coopMatM8F32Acc", !differing);
	Test_assert(t, "coopMatM8StoreGuard", guard);
	Test_assert(t, "coopMatM8CopyBound", tail);
}

extern "C" void Test_graphicsCoopMatI8M8(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/coopMatI8M8");

	Device dev = Device::share(deviceRef);

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_i8_m8.oiSH", file.list))
		return;

	if(!shapeAvailable(
		t, dev, file.list, "coopMatI8M8", EGraphicsFeatures2_CoopMatI8M8, "8 row int8 cooperative matrix shape"
	))
		return;

	//A's 8 rows of 32 bytes, then B's 16 columns of 32 bytes (row n of the second part holds column n), 8 words each

	U32 inputs[(8 + 16) * 8];
	I32 expected[tileWords];
	U32 outputInit[maxOutputWords], result[maxOutputWords];

	const U32 outWords = tileWords + 2 + componentWords + sentinelWords;

	for(U32 r = 0; r < 8; ++r)
		for(U32 w = 0; w < 8; ++w) {
			const U32 k = w * 4;
			inputs[r * 8 + w] = packBytes(byteA(r, k), byteA(r, k + 1), byteA(r, k + 2), byteA(r, k + 3));
		}

	for(U32 r = 0; r < 16; ++r)
		for(U32 w = 0; w < 8; ++w) {
			const U32 k = w * 4;
			inputs[8 * 8 + r * 8 + w] = packBytes(byteB(k, r), byteB(k + 1, r), byteB(k + 2, r), byteB(k + 3, r));
		}

	for(U32 e = 0; e < tileWords; ++e)
		expected[e] = -1;

	for(U32 e = 0; e < outWords; ++e)
		outputInit[e] = sentinelBits;

	for(U32 m = 0; m < 8; ++m)
		for(U32 n = 0; n < 16; ++n) {

			I32 sum = (I32) splatI8;

			for(U32 k = 0; k < 32; ++k)
				sum += byteA(m, k) * byteB(k, n);

			expected[(outRow + m) * outSide + outCol + n] = sum;
		}

	if(!run(t, dev, file.list, "coopMatI8M8", inputs, sizeof(inputs), outputInit, outWords, result))
		return;

	const U32 *expectedWords = (const U32*) expected;
	U64 differing = 0, firstBad = U64_MAX;

	for(U32 e = 0; e < tileWords; ++e)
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
			(I32) result[firstBad], expected[firstBad]
		);

	Test_assert(t, "coopMatI8M8", !differing);

	const U32 lanes = result[tileWords], counted = result[tileWords + 1];

	checkSubgroup(t, dev, "coopMatI8M8", "coopMatI8M8Subgroup", lanes, counted);

	//The components: with at most 8 a lane (16 lanes or more), every element of the 8 x 16 matrix exactly once over all lanes

	if(lanes >= 16 && lanes <= 128 && !(128 % lanes)) {

		U32 seen[128]{};
		const U32 components = 128 / lanes;
		Bool covered = true;

		for(U32 l = 0; l < lanes; ++l)
			for(U32 e = 0; e < components; ++e) {
				const U32 v = result[tileWords + 2 + 8 * l + e];
				covered &= v < 128;
				seen[v & 127] += 1;
			}

		for(U32 v = 0; v < 128; ++v)
			covered &= seen[v] == 1;

		Log::debugLn(
			*dev.alloc(),
			"-- coopMatI8M8: %s: %" PRIu32 " lanes of %" PRIu32 " components, lane 0 holds %" PRIu32 " %" PRIu32 " %" PRIu32
			" %" PRIu32,
			dev.info().name, lanes, components, result[tileWords + 2], result[tileWords + 3], result[tileWords + 4],
			result[tileWords + 5]
		);

		Test_assert(t, "coopMatI8M8Components", covered);
	}

	else Test_print(t, "SKIP: the coopMatI8M8Components coverage is checked from 16 to 128 lanes of a subgroup");

	Bool tail = true;

	for(U32 e = tileWords + 2 + componentWords; e < outWords; ++e)
		tail &= result[e] == sentinelBits;

	Test_assert(t, "coopMatI8M8CopyBound", tail);
}
