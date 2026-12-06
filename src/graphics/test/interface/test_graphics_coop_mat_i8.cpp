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
//
//GraphicsDevice/coopMatI8: the int8 cooperative matrix shape (EGraphicsFeatures2_CoopMatI8) executed from groupshared
// memory on a device that reports the bit; a device without it, or one that reports it on a preview stack, prints why it
// skipped.
//A device without CoopMat refuses the shader's entry and every pipeline made of it, which runs everywhere.
//test_caps_coop_mat_i8.hlsl multiplies A (16 x 32) by B (32 x 16), signed bytes over their whole range -128 to 127, into
// an accumulator splat to 1000000, and stores the sums to a 20 wide tile at row 2 and column 4: every product and sum is
// an integer, so the tile equals the CPU's word for word, the elements outside the fragment keep the -1 the group filled
// (coopMatI8), and the words past the copy keep their sentinel (coopMatI8CopyBound).
//A negative byte read as unsigned (an operand without its signed bit) gives other sums, which is what the signed
// operands are held to.
//The shader then writes which element of a loaded index matrix each component of each lane holds: with up to 8
// components a lane (a subgroup of 32 lanes or more), the components of all lanes hold every element exactly once
// (coopMatI8Components), the property a kernel that reads its sums from the components builds on.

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

	constexpr c::U32 outSide = 20, outRow = 2, outCol = 4, splat = 1000000;
	constexpr c::U32 componentWords = 1 + 8 * 128, sentinelWords = 16;
	constexpr c::U32 sentinelBits = 0xDEADBEEF;

	//A[m][k] and B[k][n] as the shader reads them: every byte from -128 to 127 appears

	c::I32 inputA(c::U32 m, c::U32 k) noexcept { return (c::I32) ((m * 37 + k * 11) & 255) - 128; }
	c::I32 inputB(c::U32 k, c::U32 n) noexcept { return (c::I32) ((n * 53 + k * 29 + 7) & 255) - 128; }

	c::U32 packBytes(c::I32 b0, c::I32 b1, c::I32 b2, c::I32 b3) noexcept {
		return ((c::U32) b0 & 255) | (((c::U32) b1 & 255) << 8) | (((c::U32) b2 & 255) << 16) | ((c::U32) b3 << 24);
	}
}

extern "C" void Test_graphicsCoopMatI8(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsDevice/coopMatI8");

	gfx::Device dev = gfx::Device::share(deviceRef);
	const c::GraphicsDeviceCapabilities caps = dev.info().capabilities;

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_caps_coop_mat_i8.oiSH", file.list))
		return;

	//A device without CoopMat refuses the entry (its first mask asks for it) and makes no pipeline of it.
	//A device with CoopMat but not this shape takes the entry, which only the shape's own bit says it cannot run, so it
	// executes nothing here.

	if(!(caps.flags.features2 & c::EGraphicsFeatures2_CoopMatI8)) {

		if(!(caps.flags.features & c::EGraphicsFeatures_CoopMat)) {

			gfx::Pipeline refused;
			c::Error refusal = c::Error_none();

			c::Test_assert(t, "coopMatI8RefusedEntry", dev.resolveEntry(
				file.list, "main", gfx::ShaderVariant{ .prefer = c::ESHExtension_CoopMat }
			) == c::U32_MAX);

			c::Test_assert(t, "coopMatI8RefusedPipeline", !dev.createComputePipeline(
				file.list, "main", "coopMatI8 refused", refused, gfx::ShaderVariant{}, nullptr, &refusal
			));

			c::Test_assert(t, "coopMatI8RefusedWhy", refusal.genericError != c::EGenericError_None);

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

			c::Test_assert(t, "coopMatI8RefusedForCoopMat", refusedAlone);
		}

		Log::debugLn(
			*dev.alloc(), "-- coopMatI8: %s reports no int8 cooperative matrix shape, executes nothing", dev.info().name
		);

		return;
	}

	if(caps.experimentalFeatures2 & c::EGraphicsFeatures2_CoopMatI8) {
		Log::debugLn(*dev.alloc(), "-- coopMatI8: %s reports the shape as experimental, skipped", dev.info().name);
		return;
	}

	if(!dev.hasBindlessTable()) {
		Log::debugLn(*dev.alloc(), "-- coopMatI8: %s has no bindless descriptor table, skipped", dev.info().name);
		return;
	}

	const c::U32 entryId = dev.resolveEntry(
		file.list, "main", gfx::ShaderVariant{ .prefer = c::ESHExtension_CoopMat }
	);

	if(!c::Test_assert(t, "coopMatI8Entry", entryId != c::U32_MAX))
		return;

	//A's 16 rows of 32 bytes, then B's 16 columns of 32 bytes (row n of the second half holds column n), 8 words each

	c::U32 inputs[2 * 16 * 8];
	c::I32 expected[outSide * outSide];
	c::U32 outputInit[outSide * outSide + componentWords + sentinelWords];

	for(c::U32 r = 0; r < 16; ++r)
		for(c::U32 w = 0; w < 8; ++w) {
			const c::U32 k = w * 4;
			inputs[r * 8 + w] = packBytes(inputA(r, k), inputA(r, k + 1), inputA(r, k + 2), inputA(r, k + 3));
			inputs[16 * 8 + r * 8 + w] = packBytes(inputB(k, r), inputB(k + 1, r), inputB(k + 2, r), inputB(k + 3, r));
		}

	for(c::U32 e = 0; e < outSide * outSide; ++e)
		expected[e] = -1;

	for(c::U32 e = 0; e < outSide * outSide + componentWords + sentinelWords; ++e)
		outputInit[e] = sentinelBits;

	for(c::U32 m = 0; m < 16; ++m)
		for(c::U32 n = 0; n < 16; ++n) {

			c::I32 sum = (c::I32) splat;

			for(c::U32 k = 0; k < 32; ++k)
				sum += inputA(m, k) * inputB(k, n);

			expected[(outRow + m) * outSide + outCol + n] = sum;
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
		!c::Test_assert(t, "coopMatI8Input", dev.createBufferData(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderReadBindless, "CoopMatI8 input", &inputData, input,
			nullptr, e_rr
		)) ||
		!c::Test_assert(t, "coopMatI8Output", dev.createBufferData(
			c::EDeviceBufferUsage_None, outputFlags, "CoopMatI8 output", &outputData, output, nullptr, e_rr
		)) ||
		!gfxtest::pushConstantLayout(t, dev, file.list, entryId, layout) ||
		!c::Test_assert(t, "coopMatI8Pipeline", dev.createComputePipeline(
			file.list, "main", "CoopMatI8 pipeline", pipeline, gfx::ShaderVariant{},
			&layout, e_rr
		)) ||
		!c::Test_assert(t, "coopMatI8List", dev.createCommandList(2 * c::KIBI, 64, 16, commandList, true, e_rr)) ||
		!c::Test_assert(t, "coopMatI8EmptyList", dev.createCommandList(2 * c::KIBI, 64, 16, emptyList, true, e_rr)) ||
		!c::Test_assert(t, "coopMatI8EmptyBegin", emptyList.begin(true, e_rr)) ||
		!c::Test_assert(t, "coopMatI8EmptyEnd", emptyList.end(e_rr)) ||
		!c::Test_assert(t, "coopMatI8Begin", commandList.begin(true, e_rr))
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
			!c::Test_assert(t, "coopMatI8Scope", (c::Bool) scope) ||
			!c::Test_assert(t, "coopMatI8Bind", scope.setComputePipeline(pipeline, e_rr)) ||
			!c::Test_assert(t, "coopMatI8Push", scope.setPushConstants(push, e_rr)) ||
			!c::Test_assert(t, "coopMatI8Dispatch", scope.dispatch1D(1, e_rr)) ||
			!c::Test_assert(t, "coopMatI8ScopeEnd", scope.end(e_rr))
		)
			return;
	}

	if (
		!c::Test_assert(t, "coopMatI8End", commandList.end(e_rr)) ||
		!gfxtest::submitAndWait(t, dev, commandList) ||
		!gfxtest::pullBuffer(t, dev, emptyList, output)
	)
		return;

	//The tile word for word

	const c::U32 *words = (const c::U32*) output.data()->cpuData.ptr;
	const c::U32 *expectedWords = (const c::U32*) expected;
	c::U64 differing = 0, firstBad = c::U64_MAX;

	for(c::U32 e = 0; e < outSide * outSide; ++e)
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
			(c::I32) words[firstBad], expected[firstBad]
		);

	c::Test_assert(t, "coopMatI8", !differing);

	//The components: with at most 8 a lane, every element once over all lanes

	const c::U32 lanes = words[outSide * outSide];
	const c::Bool checked = lanes >= 32 && lanes <= 128 && !(256 % lanes);
	c::Bool covered = true;

	if (checked) {

		c::U32 seen[256]{};
		const c::U32 components = 256 / lanes;

		for(c::U32 l = 0; l < lanes; ++l)
			for(c::U32 e = 0; e < components; ++e) {
				const c::U32 v = words[outSide * outSide + 1 + 8 * l + e];
				covered &= v < 256;
				seen[v & 255] += 1;
			}

		for(c::U32 v = 0; v < 256; ++v)
			covered &= seen[v] == 1;

		Log::debugLn(
			*dev.alloc(), "-- coopMatI8: %s: %" PRIu32 " lanes of %" PRIu32 " components, lane 0 holds %" PRIu32 " %" PRIu32
			" %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32, dev.info().name, lanes, components,
			words[401], words[402], words[403], words[404], words[405], words[406], words[407], words[408]
		);
	}

	//Outside that range the kernel reads too few components of a lane for the coverage to be checked, so the case says so
	// rather than passing without looking

	else c::Test_print(t, "SKIP: the coopMatI8Components coverage is checked from 32 to 128 lanes of a subgroup");

	if(checked)
		c::Test_assert(t, "coopMatI8Components", covered);

	c::Bool tail = true;

	for(c::U32 e = outSide * outSide + componentWords; e < outSide * outSide + componentWords + sentinelWords; ++e)
		tail &= words[e] == sentinelBits;

	c::Test_assert(t, "coopMatI8CopyBound", tail);
}
