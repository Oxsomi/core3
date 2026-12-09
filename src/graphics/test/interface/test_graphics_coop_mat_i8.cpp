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

//graphics/test/interface/test_graphics_coop_mat_i8.cpp

//GraphicsDevice/coopMatI8: the int8 cooperative matrix shape, its features check and its execution.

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

	constexpr U32 outSide = 20, outRow = 2, outCol = 4, splat = 1000000;
	constexpr U32 componentWords = 1 + 8 * 128, sentinelWords = 16;
	constexpr U32 sentinelBits = 0xDEADBEEF;

	//A[m][k] and B[k][n] as the shader reads them: every byte from -128 to 127 appears

	I32 inputA(U32 m, U32 k) noexcept { return (I32) ((m * 37 + k * 11) & 255) - 128; }
	I32 inputB(U32 k, U32 n) noexcept { return (I32) ((n * 53 + k * 29 + 7) & 255) - 128; }

	U32 packBytes(I32 b0, I32 b1, I32 b2, I32 b3) noexcept {
		return ((U32) b0 & 255) | (((U32) b1 & 255) << 8) | (((U32) b2 & 255) << 16) | ((U32) b3 << 24);
	}

	//The features check refuses a missing feature with EGenericError_InvalidState and subId 1

	Bool featuresRefused(const Error &err) noexcept {
		return err.genericError == EGenericError_InvalidState && err.errorSubId == 1;
	}

	void coopMatI8Pulled(void *resource, void *context) {
		(void) resource;

		++*(U32*) context;
	}
}

extern "C" void Test_graphicsCoopMatI8(Test *t, GraphicsDeviceRef *deviceRef) {

	Error *e_rr = &t->err;

	Test_setModule(t, "GraphicsDevice/coopMatI8");

	Device dev = Device::share(deviceRef);
	const GraphicsDeviceCapabilities caps = dev.info().capabilities;

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_i8.oiSH", file.list))
		return;

	//A device without CoopMat refuses the entry and makes no pipeline of it; a device with CoopMat but not this shape
	// takes the entry and executes nothing here.

	if(!(caps.flags.features2 & EGraphicsFeatures2_CoopMatI8)) {

		if(!(caps.flags.features & EGraphicsFeatures_CoopMat)) {

			gfx::Pipeline refused;
			Error refusal = Error_none();

			Test_assert(t, "coopMatI8RefusedEntry", dev.resolveEntry(
				file.list, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat }
			) == U32_MAX);

			Test_assert(t, "coopMatI8RefusedPipeline", !dev.createComputePipeline(
				file.list, "main", "coopMatI8 refused", refused, ShaderVariant{}, nullptr, &refusal
			));

			Test_assert(t, "coopMatI8RefusedWhy", refusal.genericError != EGenericError_None);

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

			Test_assert(t, "coopMatI8RefusedForCoopMat", refusedAlone);
		}

		Log::debugLn(
			*dev.alloc(), "-- coopMatI8: %s reports no int8 cooperative matrix shape, executes nothing", dev.info().name
		);

		return;
	}

	if(caps.experimentalFeatures2 & EGraphicsFeatures2_CoopMatI8) {
		Log::debugLn(*dev.alloc(), "-- coopMatI8: %s reports the shape as experimental, skipped", dev.info().name);
		return;
	}

	if(!dev.hasBindlessTable()) {
		Log::debugLn(*dev.alloc(), "-- coopMatI8: %s has no bindless descriptor table, skipped", dev.info().name);
		return;
	}

	const U32 entryId = dev.resolveEntry(
		file.list, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat }
	);

	if(!Test_assert(t, "coopMatI8Entry", entryId != U32_MAX))
		return;

	//A's 16 rows of 32 bytes, then B's 16 columns of 32 bytes (row n of the second half holds column n), 8 words each

	U32 inputs[2 * 16 * 8];
	I32 expected[outSide * outSide];
	U32 outputInit[outSide * outSide + componentWords + sentinelWords];

	for(U32 r = 0; r < 16; ++r)
		for(U32 w = 0; w < 8; ++w) {
			const U32 k = w * 4;
			inputs[r * 8 + w] = packBytes(inputA(r, k), inputA(r, k + 1), inputA(r, k + 2), inputA(r, k + 3));
			inputs[16 * 8 + r * 8 + w] = packBytes(inputB(k, r), inputB(k + 1, r), inputB(k + 2, r), inputB(k + 3, r));
		}

	for(U32 e = 0; e < outSide * outSide; ++e)
		expected[e] = -1;

	for(U32 e = 0; e < outSide * outSide + componentWords + sentinelWords; ++e)
		outputInit[e] = sentinelBits;

	for(U32 m = 0; m < 16; ++m)
		for(U32 n = 0; n < 16; ++n) {

			I32 sum = (I32) splat;

			for(U32 k = 0; k < 32; ++k)
				sum += inputA(m, k) * inputB(k, n);

			expected[(outRow + m) * outSide + outCol + n] = sum;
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
		!Test_assert(t, "coopMatI8Input", dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderReadBindless, "CoopMatI8 input", &inputData, input,
			nullptr, e_rr
		)) ||
		!Test_assert(t, "coopMatI8Output", dev.createBufferData(
			EDeviceBufferUsage_None, outputFlags, "CoopMatI8 output", &outputData, output, nullptr, e_rr
		)) ||
		!gfxtest::pushConstantLayout(t, dev, file.list, entryId, layout) ||
		!Test_assert(t, "coopMatI8Pipeline", dev.createComputePipeline(
			file.list, "main", "CoopMatI8 pipeline", pipeline, ShaderVariant{},
			&layout, e_rr
		)) ||
		!Test_assert(t, "coopMatI8List", dev.createCommandList(2 * KIBI, 64, 16, commandList, true, e_rr)) ||
		!Test_assert(t, "coopMatI8Begin", commandList.begin(true, e_rr))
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
			!Test_assert(t, "coopMatI8Scope", (Bool) scope) ||
			!Test_assert(t, "coopMatI8Bind", scope.setComputePipeline(pipeline, e_rr)) ||
			!Test_assert(t, "coopMatI8Push", scope.setPushConstants(push, e_rr)) ||
			!Test_assert(t, "coopMatI8Dispatch", scope.dispatch1D(1, e_rr)) ||
			!Test_assert(t, "coopMatI8ScopeEnd", scope.end(e_rr))
		)
			return;
	}

	if (
		!Test_assert(t, "coopMatI8End", commandList.end(e_rr)) ||
		!gfxtest::submitAndWait(t, dev, commandList)
	)
		return;

	//Scribbling the CPU copy first makes sure only a real GPU to CPU pull can produce the expected values.

	for(U64 i = 0; i < Buffer_length(output.data()->cpuData); ++i)
		output.data()->cpuData.ptrNonConst[i] = 0xCC;

	U32 pulled = 0;
	Test_assert(t, "coopMatI8Pull", output.pullRegion(0, 0, coopMatI8Pulled, &pulled, e_rr));

	//The pull's submit carries no command list: the device still holds the pull as pending data,
	// which is all an empty submit moves

	if (
		!Test_assert(t, "coopMatI8PullSubmit", dev.submit({}, {}, 0, 0, e_rr)) ||
		!Test_assert(t, "coopMatI8PullWait", dev.wait(e_rr)) ||
		!Test_assert(t, "coopMatI8PullCompleted", pulled == 1)
	)
		return;

	//The tile word for word

	const U32 *words = (const U32*) output.data()->cpuData.ptr;
	const U32 *expectedWords = (const U32*) expected;
	U64 differing = 0, firstBad = U64_MAX;

	for(U32 e = 0; e < outSide * outSide; ++e)
		if(words[e] != expectedWords[e]) {
			firstBad = differing ? firstBad : e;
			++differing;
		}

	if(differing)
		Log::debugLn(
			*dev.alloc(),
			"-- coopMatI8: %s: %" PRIu64 " of %" PRIu32 " words differ, first at row %" PRIu64 " column %" PRIu64
			": gpu %" PRIi32 ", cpu %" PRIi32,
			dev.info().name, differing, outSide * outSide, firstBad / outSide, firstBad % outSide,
			(I32) words[firstBad], expected[firstBad]
		);

	Test_assert(t, "coopMatI8", !differing);

	//The components: with at most 8 a lane, every element once over all lanes

	const U32 lanes = words[outSide * outSide];
	const Bool checked = lanes >= 32 && lanes <= 128 && !(256 % lanes);
	Bool covered = true;

	if (checked) {

		U32 seen[256]{};
		const U32 components = 256 / lanes;

		for(U32 l = 0; l < lanes; ++l)
			for(U32 e = 0; e < components; ++e) {
				const U32 v = words[outSide * outSide + 1 + 8 * l + e];
				covered &= v < 256;
				seen[v & 255] += 1;
			}

		for(U32 v = 0; v < 256; ++v)
			covered &= seen[v] == 1;

		Log::debugLn(
			*dev.alloc(), "-- coopMatI8: %s: %" PRIu32 " lanes of %" PRIu32 " components, lane 0 holds %" PRIu32 " %" PRIu32
			" %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32, dev.info().name, lanes, components,
			words[401], words[402], words[403], words[404], words[405], words[406], words[407], words[408]
		);
	}

	//Outside that range the kernel reads too few components of a lane for the coverage to be checked, so the case says so
	// rather than passing without looking

	else Test_print(t, "SKIP: the coopMatI8Components coverage is checked from 32 to 128 lanes of a subgroup");

	if(checked)
		Test_assert(t, "coopMatI8Components", covered);

	Bool tail = true;

	for(U32 e = outSide * outSide + componentWords; e < outSide * outSide + componentWords + sentinelWords; ++e)
		tail &= words[e] == sentinelBits;

	Test_assert(t, "coopMatI8CopyBound", tail);
}
