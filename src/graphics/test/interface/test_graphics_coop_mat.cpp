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

//GraphicsDevice/coopMat: the four cooperative matrix shapes, one table and one helper for buffers, dispatch and checks.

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

	//A[i][k] and B[j][k] of the F32 shapes as the shader reads them, integers in [-16, 16]

	I32 inputA(U32 i, U32 k) noexcept { return (I32) ((i * 3 + k * 5) % 33) - 16; }
	I32 inputB(U32 j, U32 k) noexcept { return (I32) ((j * 7 + k * 11) % 33) - 16; }

	//A[m][k] and B[k][n] of the int8 shapes: every byte from -128 to 127 appears

	I32 byteA(U32 m, U32 k) noexcept { return (I32) ((m * 37 + k * 11) & 255) - 128; }
	I32 byteB(U32 k, U32 n) noexcept { return (I32) ((n * 53 + k * 29 + 7) & 255) - 128; }

	U32 packBytes(I32 b0, I32 b1, I32 b2, I32 b3) noexcept {
		return ((U32) b0 & 255) | (((U32) b1 & 255) << 8) | (((U32) b2 & 255) << 16) | ((U32) b3 << 24);
	}

	//The features check refuses a missing feature with EGenericError_InvalidState and subId 1

	Bool featuresRefused(const Error &err) noexcept {
		return err.genericError == EGenericError_InvalidState && err.errorSubId == 1;
	}

	void coopMatPulled(void *resource, void *context) {
		(void) resource;

		++*(U32*) context;
	}

	//One row per shape: the tag the asserts and logs carry, the shader, the bit that says the device has the shape, and
	// what it computes (an F32 or an int8 fragment of M rows over a K deep reduction). The checks the shape runs beyond
	// the tile itself: a store guard, a subgroup report, a component coverage of componentElems elements.

	struct CoopMatShape {
		const C8 *tag, *module, *oiSH, *what;
		EGraphicsFeatures2 bit;
		Bool i8, guard, subgroup, components;
		U32 M, K, splat, componentElems;
	};

	constexpr CoopMatShape shapes[4] = {
		{ "coopMat", "GraphicsDevice/coopMat", "//OxC3_gtest/test_shaders/test_caps_coop_mat_f32.oiSH",
			"F32 accumulator cooperative matrix shape", EGraphicsFeatures2_CoopMatF32Acc, false, true, false, false,
			16, 16, splatF32, 0 },
		{ "coopMatI8", "GraphicsDevice/coopMatI8", "//OxC3_gtest/test_shaders/test_caps_coop_mat_i8.oiSH",
			"int8 cooperative matrix shape", EGraphicsFeatures2_CoopMatI8, true, false, false, true,
			16, 32, splatI8, 256 },
		{ "coopMatM8", "GraphicsDevice/coopMatM8", "//OxC3_gtest/test_shaders/test_caps_coop_mat_f32_m8.oiSH",
			"8 row F32 accumulator cooperative matrix shape", EGraphicsFeatures2_CoopMatF32AccM8, false, true, true,
			false, 8, 16, splatF32, 0 },
		{ "coopMatI8M8", "GraphicsDevice/coopMatI8M8", "//OxC3_gtest/test_shaders/test_caps_coop_mat_i8_m8.oiSH",
			"8 row int8 cooperative matrix shape", EGraphicsFeatures2_CoopMatI8M8, true, false, true, true,
			8, 32, splatI8, 128 },
	};

	//Where a shape is executed: whether the device reports it, else (without CoopMat) the refusal rows, and the skips

	Bool shapeAvailable(
		Test *t, Device &dev, const SHFile &file, const C8 *tag, EGraphicsFeatures2 bit, const C8 *what
	) {

		const GraphicsDeviceCapabilities caps = dev.info().capabilities;
		Error *e_rr = &t->err;

		if(!(caps.flags.features2 & bit)) {

			//Without CoopMat the entry and pipeline are refused, and a copy declaring CoopMat alone is refused too

			if(!(caps.flags.features & EGraphicsFeatures_CoopMat)) {

				gfx::Pipeline refused;
				Error refusal = Error_none();
				Bool entryRefused = dev.resolveEntry(file, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat })
					== U32_MAX;
				Bool pipelineRefused = !dev.createComputePipeline(
					file, "main", "coopMat refused", refused, ShaderVariant{}, nullptr, &refusal
				) && refusal.genericError != EGenericError_None;
				Bool aloneRefused = true;

				for(U64 i = 0; i < file.entries.ptr[0].binaryIds.length; ++i) {

					Error aloneErr = Error_none();
					SHBinaryInfo alone = file.binaries.ptr[file.entries.ptr[0].binaryIds.ptr[i]];

					alone.identifier.extensions = ESHExtension_CoopMat;
					alone.identifier.extensions2 = ESHExtension2_None;
					alone.dormantExtensions = ESHExtension_None;
					alone.dormantExtensions2 = ESHExtension2_None;

					aloneRefused &= !GraphicsDeviceRef_checkShaderFeatures(
						dev.handle(), &alone, &file.entries.ptr[0], &aloneErr
					) && featuresRefused(aloneErr);
				}

				CharString label = CharString_createNull();

				if(CharString_format(dev.alloc(), &label, e_rr, "%s: entry and pipeline refused", tag))
					Test_assert(t, label.ptr, entryRefused && pipelineRefused);

				CharString_free(&label, dev.alloc());
				label = CharString_createNull();

				if(CharString_format(dev.alloc(), &label, e_rr, "%s: refused for CoopMat", tag))
					Test_assert(t, label.ptr, aloneRefused);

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

	//Dispatches one group of the shader with the input and the initial output words, and copies the output words back.
	//The plumbing steps carry no row of their own: a shape's rows are its behaviours, and a failed step ends the shape.

	Bool run(
		Test *t, Device &dev, const SHFile &file,
		const void *inputs, U64 inputBytes, const U32 *outputInit, U32 outputWordCount, U32 *result
	) {

		Error *e_rr = &t->err;
		c::Buffer inputData = Buffer_createRefConst(inputs, inputBytes);
		c::Buffer outputData = Buffer_createRefConst(outputInit, outputWordCount * sizeof(U32));

		gfx::DeviceBuffer input, output;
		gfx::PipelineLayout layout;
		gfx::Pipeline pipeline;
		gfx::CommandList commandList;

		const EGraphicsResourceFlag outputFlags = (EGraphicsResourceFlag) (
			EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked
		);

		const U32 entryId = dev.resolveEntry(file, "main", ShaderVariant{ .prefer = ESHExtension_CoopMat });

		if(entryId == U32_MAX ||
			!dev.createBufferData(
				EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderReadBindless, "CoopMat input", &inputData,
				input, nullptr, e_rr
			) ||
			!dev.createBufferData(
				EDeviceBufferUsage_None, outputFlags, "CoopMat output", &outputData, output, nullptr, e_rr
			) ||
			!gfxtest::pushConstantLayout(t, dev, file, entryId, layout) ||
			!dev.createComputePipeline(
				file, "main", "CoopMat pipeline", pipeline, ShaderVariant{}, &layout, e_rr
			) ||
			!dev.createCommandList(2 * KIBI, 64, 16, commandList, true, e_rr) ||
			!commandList.begin(true, e_rr)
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
				!scope || !scope.setComputePipeline(pipeline, e_rr) || !scope.setPushConstants(push, e_rr) ||
				!scope.dispatch1D(1, e_rr) || !scope.end(e_rr)
			)
				return false;
		}

		if(!commandList.end(e_rr) || !gfxtest::submitAndWait(t, dev, commandList))
			return false;

		//Scribbling the CPU copy first makes sure only a real GPU to CPU pull can produce the expected values.

		for(U64 i = 0; i < Buffer_length(output.data()->cpuData); ++i)
			output.data()->cpuData.ptrNonConst[i] = 0xCC;

		U32 pulled = 0;

		if(!output.pullRegion(0, 0, coopMatPulled, &pulled, e_rr) ||
			!dev.submit({}, {}, 0, 0, e_rr) || !dev.wait(e_rr) || pulled != 1
		)
			return false;

		const U32 *words = (const U32*) output.data()->cpuData.ptr;

		for(U32 i = 0; i < outputWordCount; ++i)
			result[i] = words[i];

		return true;
	}

	//The reported lanes against the counted ones, logged either way, and the device's own size range

	void checkSubgroup(Test *t, Device &dev, const C8 *tag, U32 reported, U32 counted) {
		const GraphicsDeviceCapabilities caps = dev.info().capabilities;

		Log::debugLn(
			*dev.alloc(),
			"-- %s: %s: the shader reports %" PRIu32 " lanes, counts %" PRIu32 " in the first subgroup (device range %"
			PRIu32 " to %" PRIu32 ")",
			tag, dev.info().name, reported, counted, (U32) caps.waveSizeMin, (U32) caps.waveSizeMax
		);

		CharString name = CharString_createNull();

		if(CharString_format(dev.alloc(), &name, &t->err, "%s: subgroup lanes", tag))
			Test_assert(t, name.ptr, reported == counted && reported >= caps.waveSizeMin && reported <= caps.waveSizeMax);

		CharString_free(&name, dev.alloc());
	}

	//The inputs and the reference tile. The F32 shapes stage A then B as F32 values; the int8 shapes pack A's M rows and
	// B's 16 columns of 32 bytes into words, row n of the second part holding column n. The tile sits at (outRow, outCol)
	// of the outSide by outSide output and is the splat plus the reduction over K.

	void fillF32(const CoopMatShape &s, F32 *inputs, F32 *expected) {

		for(U32 i = 0; i < side; ++i)
			for(U32 k = 0; k < side; ++k) {
				inputs[i * side + k] = (F32) inputA(i, k);
				inputs[side * side + i * side + k] = (F32) inputB(i, k);
			}

		for(U32 e = 0; e < tileWords; ++e)
			expected[e] = -1;

		for(U32 m = 0; m < s.M; ++m)
			for(U32 n = 0; n < 16; ++n) {

				I32 sum = 0;

				for(U32 k = 0; k < s.K; ++k)
					sum += inputA(8 + m, 8 + k) * inputB(8 + n, 8 + k);

				expected[(outRow + m) * outSide + outCol + n] = (F32) ((I32) s.splat + sum);
			}
	}

	void fillI8(const CoopMatShape &s, U32 *inputs, I32 *expected) {

		for(U32 r = 0; r < s.M; ++r)
			for(U32 w = 0; w < 8; ++w) {
				const U32 k = w * 4;
				inputs[r * 8 + w] = packBytes(byteA(r, k), byteA(r, k + 1), byteA(r, k + 2), byteA(r, k + 3));
			}

		for(U32 r = 0; r < 16; ++r)
			for(U32 w = 0; w < 8; ++w) {
				const U32 k = w * 4;
				inputs[s.M * 8 + r * 8 + w] = packBytes(byteB(k, r), byteB(k + 1, r), byteB(k + 2, r), byteB(k + 3, r));
			}

		for(U32 e = 0; e < tileWords; ++e)
			expected[e] = -1;

		for(U32 m = 0; m < s.M; ++m)
			for(U32 n = 0; n < 16; ++n) {

				I32 sum = (I32) s.splat;

				for(U32 k = 0; k < s.K; ++k)
					sum += byteA(m, k) * byteB(k, n);

				expected[(outRow + m) * outSide + outCol + n] = sum;
			}
	}

	//The tile word for word against the reference, logged either way

	Bool checkTile(Test *t, Device &dev, const CoopMatShape &s, const U32 *result, const I32 *expected) {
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
				"-- %s: %s: %" PRIu64 " of %" PRIu32 " words differ, first at row %" PRIu64 " column %" PRIu64
				": gpu %08X, cpu %08X",
				s.tag, dev.info().name, differing, tileWords, firstBad / outSide, firstBad % outSide, result[firstBad],
				expectedWords[firstBad]
			);

		else Log::debugLn(
			*dev.alloc(), "-- %s: %s: the %s fragment equals the CPU's in all %" PRIu32 " words",
			s.tag, dev.info().name, s.M == 8 ? "8 x 16" : "16 x 16", tileWords
		);

		CharString name = CharString_createNull();

		if(CharString_format(dev.alloc(), &name, &t->err, "%s: %s fragment", s.tag,
			s.i8 ? "int8" : "F32 accumulator"
		))
			Test_assert(t, name.ptr, !differing);

		CharString_free(&name, dev.alloc());
		return !differing;
	}

	//The store guard holds the -1 the group filled unless the store overran the tile, and the words past the copy hold
	// the sentinel

	void checkGuardAndTail(Test *t, Device &dev, const CoopMatShape &s, const U32 *result, U32 outWords) {
		Bool guard = true, tail = true;

		if(s.guard)
			for(U32 e = tileWords; e < tileWords + guardWords; ++e)
				guard &= result[e] == minusOneBits;

		for(U32 e = outWords - sentinelWords; e < outWords; ++e)
			tail &= result[e] == sentinelBits;

		CharString name = CharString_createNull();

		if(s.guard && CharString_format(dev.alloc(), &name, &t->err, "%s: store guard", s.tag))
			Test_assert(t, name.ptr, guard);

		CharString_free(&name, dev.alloc());
		name = CharString_createNull();

		if(CharString_format(dev.alloc(), &name, &t->err, "%s: copy bound", s.tag))
			Test_assert(t, name.ptr, tail);

		CharString_free(&name, dev.alloc());
	}

	//The components: with at most componentElems / lanes a lane, every element of the fragment exactly once over all
	// lanes. Outside the range the kernel reads too few components of a lane for the coverage to be checked, so the case
	// says so rather than passing without looking.

	void checkComponents(Test *t, Device &dev, const CoopMatShape &s, const U32 *result, U32 lanesAt, U32 compAt) {
		const U32 lanes = result[lanesAt];

		if(lanes >= s.M * 2 && lanes <= 128 && !(s.componentElems % lanes)) {

			U32 seen[256]{};
			const U32 components = s.componentElems / lanes;
			Bool covered = true;

			for(U32 l = 0; l < lanes; ++l)
				for(U32 e = 0; e < components; ++e) {
					const U32 v = result[compAt + 8 * l + e];
					covered &= v < s.componentElems;
					seen[v & (s.componentElems - 1)] += 1;
				}

			for(U32 v = 0; v < s.componentElems; ++v)
				covered &= seen[v] == 1;

			Log::debugLn(
				*dev.alloc(), "-- %s: %s: %" PRIu32 " lanes of %" PRIu32 " components, lane 0 holds %" PRIu32,
				s.tag, dev.info().name, lanes, components, result[compAt]
			);

			CharString name = CharString_createNull();

			if(CharString_format(dev.alloc(), &name, &t->err, "%s: component coverage", s.tag))
				Test_assert(t, name.ptr, covered);

			CharString_free(&name, dev.alloc());
		}

		else {
			CharString name = CharString_createNull();

			if(CharString_format(dev.alloc(), &name, &t->err,
				"SKIP: the %s component coverage is checked from %" PRIu32 " to 128 lanes of a subgroup", s.tag, s.M * 2
			))
				Test_print(t, name.ptr);

			CharString_free(&name, dev.alloc());
		}
	}

	//The F32 accumulator shape's features check: a binary declaring CoopMat alone is held to the device's CoopMat bit,
	// the bit taken off and put on around the check so no other reason can refuse it; declared but dormant (the ops are
	// not in the binary) is no use of CoopMat, so it is not held to the bit

	Bool checkFeaturesToggle(Test *t, Device &dev, const SHFile &file) {

		GraphicsDevice *device = (GraphicsDevice*) RefPtr_data(dev.handle(), GraphicsDevice);
		const EGraphicsFeatures saved = device->info.capabilities.flags.features;
		Bool withoutRefused = true, withAccepted = true, dormantAccepted = true;

		for(U8 has = 0; has < 2; ++has) {

			device->info.capabilities.flags.features =
				(EGraphicsFeatures) (has ? saved | EGraphicsFeatures_CoopMat : saved &~ EGraphicsFeatures_CoopMat);

			for(U64 i = 0; i < file.entries.ptr[0].binaryIds.length; ++i) {

				SHBinaryInfo alone = file.binaries.ptr[file.entries.ptr[0].binaryIds.ptr[i]];

				alone.identifier.extensions = ESHExtension_CoopMat;
				alone.identifier.extensions2 = ESHExtension2_None;
				alone.dormantExtensions = ESHExtension_None;
				alone.dormantExtensions2 = ESHExtension2_None;

				Error checkErr = Error_none();
				const Bool passed = GraphicsDeviceRef_checkShaderFeatures(
					dev.handle(), &alone, &file.entries.ptr[0], &checkErr
				);

				const Bool featuresMissing = featuresRefused(checkErr);

				if(has)
					withAccepted &= !featuresMissing;

				else {

					withoutRefused &= !passed && featuresMissing;

					alone.dormantExtensions = ESHExtension_CoopMat;
					Error dormantErr = Error_none();

					GraphicsDeviceRef_checkShaderFeatures(dev.handle(), &alone, &file.entries.ptr[0], &dormantErr);
					dormantAccepted &= !featuresRefused(dormantErr);
				}
			}
		}

		device->info.capabilities.flags.features = saved;

		Test_assert(t, "coopMat: features refused without CoopMat", withoutRefused);
		Test_assert(t, "coopMat: features not refused with CoopMat", withAccepted);
		Test_assert(t, "coopMat: dormant features not refused", dormantAccepted);
		return true;
	}

	//The entry, pipeline, dispatch and pull back on a device that reports the shape: one row, the failed step's error
	// in t->err

	Bool dispatched(Test *t, Device &dev, const CoopMatShape &s, Bool ran) {
		CharString name = CharString_createNull();

		if(CharString_format(dev.alloc(), &name, &t->err, "%s: dispatch", s.tag))
			Test_assert(t, name.ptr, ran);

		CharString_free(&name, dev.alloc());
		return ran;
	}

	//One shape end to end: the shader, the availability and skips, the inputs and reference, the dispatch, the tile and
	// the shape's own checks. The output words carry the tile, then (by shape) the guard, the reported and counted lanes
	// and the component coverage, then the sentinel.

	void runShape(Test *t, GraphicsDeviceRef *deviceRef, const CoopMatShape &s) {

		Test_setModule(t, s.module);

		Device dev = Device::share(deviceRef);
		gfxtest::OwnedSHFile file(dev.alloc());

		if(!gfxtest::loadFile(t, s.oiSH, file.list))
			return;

		if(&s == &shapes[0])
			checkFeaturesToggle(t, dev, file.list);

		if(!shapeAvailable(t, dev, file.list, s.tag, s.bit, s.what))
			return;

		const U32 lanesAt = tileWords + (s.guard ? guardWords : 0);
		const U32 compAt = lanesAt + (s.subgroup || (s.i8 && s.M == 8) ? 2 : (s.i8 ? 1 : 0));
		const U32 outWords = compAt + (s.components ? componentWords : 0) + sentinelWords;

		U32 outputInit[maxOutputWords] = {};
		U32 result[maxOutputWords] = {};

		for(U32 e = 0; e < outWords; ++e)
			outputInit[e] = sentinelBits;

		if(s.i8) {

			U32 inputs[(16 + 16) * 8] = {};
			I32 expected[tileWords] = {};

			fillI8(s, inputs, expected);

			if(!dispatched(t, dev, s, run(t, dev, file.list, inputs, sizeof(inputs), outputInit, outWords, result)))
				return;

			checkTile(t, dev, s, result, expected);

			if(s.subgroup)
				checkSubgroup(t, dev, s.tag, result[lanesAt], result[lanesAt + 1]);

			if(s.components)
				checkComponents(t, dev, s, result, lanesAt, compAt);
		}

		else {

			F32 inputs[2 * side * side] = {};
			F32 expected[tileWords] = {};

			fillF32(s, inputs, expected);

			if(!dispatched(t, dev, s, run(t, dev, file.list, inputs, sizeof(inputs), outputInit, outWords, result)))
				return;

			checkTile(t, dev, s, result, (const I32*) expected);

			if(s.subgroup)
				checkSubgroup(t, dev, s.tag, result[lanesAt], result[lanesAt + 1]);
		}

		checkGuardAndTail(t, dev, s, result, outWords);
	}
}

extern "C" void Test_graphicsCoopMat(Test *t, GraphicsDeviceRef *deviceRef) {
	runShape(t, deviceRef, shapes[0]);
}

extern "C" void Test_graphicsCoopMatI8(Test *t, GraphicsDeviceRef *deviceRef) {
	runShape(t, deviceRef, shapes[1]);
}

extern "C" void Test_graphicsCoopMatM8(Test *t, GraphicsDeviceRef *deviceRef) {
	runShape(t, deviceRef, shapes[2]);
}

extern "C" void Test_graphicsCoopMatI8M8(Test *t, GraphicsDeviceRef *deviceRef) {
	runShape(t, deviceRef, shapes[3]);
}
