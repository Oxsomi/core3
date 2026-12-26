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

//graphics/test/interface/test_graphics_blas_geometry.cpp

#include "test_graphics_shared.hpp"

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/string_base.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
	#include "platforms/platform.h"
	#include "graphics/generic/blas.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/instance.h"
	#include "graphics/generic/tlas.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc::c;
using namespace oxc::gfxtest;

// -- 66. Several geometries in one BLAS, told apart by GeometryIndex() -----

//One structure per mesh rather than per material run is what makes a multi material mesh a single instance,
//and the only thing that keeps the runs apart in a shader is the geometry index.
//
//The three geometries here are SLICES of one position buffer, which is the shape a reader produces: the
//material runs sit back to back in the stream and each geometry points at its own range rather than at a
//buffer of its own.

namespace {

	//Three triangles, one per geometry, spread along x so a ray can only reach one of them.
	//Geometry g covers x in [g * 2, g * 2 + 1], which is what the shader aims at.

	const F32 GEOMETRY_TRIANGLES[36] = {

		0, 0, 0, 1,
		1, 0, 0, 1,
		0, 1, 0, 1,

		2, 0, 0, 1,
		3, 0, 0, 1,
		2, 1, 0, 1,

		4, 0, 0, 1,
		5, 0, 0, 1,
		4, 1, 0, 1
	};

	constexpr U32 GEOMETRY_COUNT = 3;
	constexpr U64 GEOMETRY_BYTES = 3 * 4 * sizeof(F32);        //Three vertices of RGBA32f
}

extern "C" void Test_graphicsBlasGeometry(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "BLAS/geometries");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	//Inline raytracing rather than a ray pipeline, since the index is readable through RayQuery and a device
	// may have one without the other.

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_RayQuery)) {
		Test_print(t, "Device lacks ray queries, skipping multi geometry BLAS tests");
		return;
	}

	//Rebinds dev on the backend that needs a private device for GPU based validation. Every handle below is
	// declared after it so all of them are released before its teardown runs.

	RtDedicatedDevice dedicated(t, dev);

	if (!dedicated)
		return;

	OwnedSHFile file(dev.alloc());

	if (!loadFile(t, "//OxC3_gtest/test_shaders/test_blas_geometry.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	oxc::gfx::DeviceBuffer positions, output;
	oxc::gfx::Blas blas;
	oxc::gfx::Tlas tlas;
	oxc::gfx::Pipeline pipeline;
	oxc::gfx::PipelineLayout pipelineLayout;
	oxc::gfx::CommandList commandList, buildList, emptyList;

	Buffer triData = Buffer_createRefConst(GEOMETRY_TRIANGLES, sizeof(GEOMETRY_TRIANGLES));

	if (!Test_assert(t, "geometryPositions", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Multi geometry positions", &triData, positions, nullptr, e_rr
	)))
		return;

	//Every geometry is a RANGE of the one buffer, in the order a shader reads back as GeometryIndex().

	BLASGeometry geometries[GEOMETRY_COUNT];

	for (U32 i = 0; i < GEOMETRY_COUNT; ++i)
		geometries[i] = BLASGeometry_unindexed(
			ETextureFormatId_RGBA32f, 0, 16, positions.region(i * GEOMETRY_BYTES, GEOMETRY_BYTES)
		);

	//Only the middle one is opaque, which is what the second half of the dispatch culls. The flag is per
	// geometry on both APIs, so a BLAS that still carried one set for all of them fails this.

	geometries[1].flags = EBLASGeometryFlag_DisableAnyHit;

	ListBLASGeometry geometryList = {};

	if (!Test_assert(t, "geometryList", ListBLASGeometry_createRefConst(
		geometries, GEOMETRY_COUNT, &geometryList, e_rr
	)))
		return;

	const BLASCreateInfo blasInfo = BLASCreateInfo_geometries(ERTASBuildFlags_DefaultBLAS, geometryList
	);

	if (!Test_assert(t, "geometryBlas", dev.createBlas(blasInfo, "Multi geometry BLAS", blas, e_rr)))
		return;

	//The size query reports what the create above allocated, without allocating anything itself.

	{
		U64 asSize = 0, scratchSize = 0;

		if (Test_assert(t, "blasSizes", dev.getBlasSizes(blasInfo, asSize, scratchSize, e_rr))) {

			const DeviceBuffer *asBuffer = bufferOf(blas.data()->base.asBuffer);

			Test_assert(t, "blasSizesNonZero", asSize && scratchSize);
			Test_assert(t, "blasSizesMatch", asBuffer && asBuffer->resource.size == asSize);
		}
	}

	//The BLAS_MAX_PRIMITIVES limit counts the whole BLAS, not a geometry: two geometries sharing one index range
	// of half the limit, rounded up, sum to one past it and are refused before anything is allocated. The indices
	// are never read, since nothing past validation runs. A length of 0 is the same whole buffer.

	{
		const U64 half = (BLAS_MAX_PRIMITIVES + 1) / 2;

		oxc::gfx::DeviceBuffer indices;

		if (Test_assert(t, "limitIndices", dev.createBuffer(
			EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
			"BLAS limit indices", half * 3 * sizeof(U16), indices, nullptr, e_rr
		))) {

			BLASGeometry overLimit[2];

			for (U32 i = 0; i < 2; ++i)
				overLimit[i] = BLASGeometry_indexed(
					ETextureFormatId_RGBA32f, 0, 16, positions.region(0, GEOMETRY_BYTES),
					ETextureFormatId_R16u, indices.region(0, i ? 0 : half * 3 * sizeof(U16))
				);

			ListBLASGeometry overLimitList = {};
			oxc::gfx::Blas overLimitBlas;
			Error refused = Error_none();

			Test_assert(t, "limitList", ListBLASGeometry_createRefConst(overLimit, 2, &overLimitList, e_rr));

			Test_assert(
				t, "limitRefused",
				!dev.createBlas(
					BLASCreateInfo_geometries(ERTASBuildFlags_DefaultBLAS, overLimitList),
					"Over limit BLAS", overLimitBlas, &refused
				) && refused.errorStr &&
				oxc::StringView(refused.errorStr) == "GraphicsDeviceRef_createBLAS() is limited to 16Mi - 1 triangles"
			);
		}
	}

	const TLASInstance instance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_DisableCulling << 24,
			.blasCpu = blas.handle()
		}
	};

	{
		using namespace oxc::c;

		const struct {
			const C8 *name;
			U32 flags, errorSubId;
		} rows[] = {
			{ "unknownFlag", 1 << ERTASBuildFlags_Count, 2 },
			{ "reservedFlag", ERTASBuildFlags_Reserved5, 2 },
			{ "fastTraceAndBuild", ERTASBuildFlags_FastTrace | ERTASBuildFlags_FastBuild, 3 }
		};

		for(const auto &row : rows) {

			const ERTASBuildFlags flags = (ERTASBuildFlags) row.flags;
			oxc::gfx::Blas refusedBlas;
			oxc::gfx::Tlas refusedTlas;

			Error err = Error_none();
			const Bool createdBlas = dev.createBlas(
				BLASCreateInfo_geometries(flags, geometryList), "Invalid flags BLAS", refusedBlas, &err
			);

			Test_assert(t, row.name, !createdBlas);
			Test_assert(t, row.name, err.genericError == EGenericError_InvalidParameter && err.errorSubId == row.errorSubId);

			err = Error_none();
			const Bool createdTlas = dev.createTlas(flags, &instance, 1, "Invalid flags TLAS", refusedTlas, false, &err);
			Test_assert(t, row.name, !createdTlas);
			Test_assert(t, row.name, err.genericError == EGenericError_InvalidParameter && err.errorSubId == row.errorSubId);
		}
	}

	//The bindless descriptor is allowed rather than disallowed: the shader reaches the structure through
	// tlasExtUniform, which is the bindless handle, not through a descriptor table.

	if (!Test_assert(t, "geometryTlas", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &instance, 1, "Multi geometry TLAS", tlas, false, e_rr
	)))
		return;

	//ShaderWriteBindless rather than ShaderWrite: the shader indexes the buffer through its bindless write
	// handle, and only the bindless flag allocates one.

	if (!Test_assert(t, "geometryOutput", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
		"Multi geometry output", 32, output, nullptr, e_rr
	)))
		return;

	const U32 entryId = dev.getFirstShaderEntry(file.list, "main", ESHExtension_None, ESHExtension_RayQuery);

	if (entryId == U32_MAX) {
		Test_print(t, "No ray query entrypoint for this backend, skipping multi geometry BLAS tests");
		return;
	}

	if (
		!(
		Test_assert(t, "geometryEmptyList", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)) &&

		//The readback submits this one, so it has to be a CLOSED list rather than only an allocated one

		Test_assert(t, "geometryEmptyBegin", emptyList.begin(true, e_rr)) &&
		Test_assert(t, "geometryEmptyEnd", emptyList.end(e_rr)) &&
		Test_assert(t, "geometryBuildList", dev.createCommandList(4 * KIBI, 64, 16, buildList, true, e_rr)) &&
		Test_assert(t, "geometryBuildBegin", buildList.begin(true, e_rr))
	))
		return;

	{
		oxc::gfx::CommandScope scope = buildList.scope({}, 1, {}, e_rr);
		Test_assert(t, "geometryBlasScope", (Bool) scope);
		Test_assert(t, "geometryBlasBuild", scope.updateBlas(blas, e_rr));
		Test_assert(t, "geometryBlasScopeEnd", scope.end(e_rr));
	}

	{
		oxc::gfx::CommandScope scope = buildList.scope({}, 2, {}, e_rr);
		Test_assert(t, "geometryTlasScope", (Bool) scope);
		Test_assert(t, "geometryTlasBuild", scope.updateTlas(tlas, e_rr));
		Test_assert(t, "geometryTlasScopeEnd", scope.end(e_rr));
	}

	//The structures are submitted before the dispatch is even recorded: a TLAS only takes its bindless slot
	// once its build has run, and a push constant filled in before that points the shader at nothing.

	if (
		!(
		Test_assert(t, "geometryBuildEnd", buildList.end(e_rr)) &&
		submitAndWait(t, dev, buildList) &&
		Test_assert(t, "geometryTlasHandle", tlas.bindlessHandle() != BindlessDescriptor_None)
	))
		return;

	if (!(
		pushConstantLayout(t, dev, file.list, entryId, pipelineLayout) &&
		Test_assert(t, "geometryPipeline", dev.createComputePipeline(
			file.list, "main", "Multi geometry pipeline", pipeline, {}, &pipelineLayout, e_rr
		)) &&
		Test_assert(t, "geometryTraceList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)) &&
		Test_assert(t, "geometryBegin", commandList.begin(true, e_rr))
	))
		return;

	//The dispatch writes the output and reads the structure, and the scope has to say so or the backend has
	// no barrier to put either into the state the trace needs.

	const Transition outputWrite = {
		.resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	const Transition tlasRead = { .resource = tlas.handle(), .stage = EPipelineStage_Compute };

	const U32 pushData[4] = { output.writeHandle(), tlas.bindlessHandle(), 0, 0 };

	{
		oxc::gfx::CommandScope scope = commandList.scope({ outputWrite, tlasRead }, 1, {}, e_rr);
		Test_assert(t, "geometryTraceScope", (Bool) scope);
		Test_assert(t, "geometryBind", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "geometryPush", scope.setPushConstants(pushData, e_rr));
		Test_assert(t, "geometryDispatch", scope.dispatch1D(1, e_rr));
		Test_assert(t, "geometryTraceScopeEnd", scope.end(e_rr));
	}

	if (
		!(
		Test_assert(t, "geometryEnd", commandList.end(e_rr)) &&
		submitAndWait(t, dev, commandList) &&
		pullBuffer(t, dev, emptyList, output)
	))
		return;

	//Rays 0..3 take the flags as built: each hit reports the geometry it landed in, and the ray past the last
	// one reports nothing at all.
	//Rays 4..7 repeat them culling opaque geometry, so only the middle one drops out.

	const U32 expected[8] = {
		0, 1, 2, 0xFFFFFFFFu,
		0, 0xFFFFFFFFu, 2, 0xFFFFFFFFu
	};

	const DeviceBuffer *outputPtr = output.data();

	if (!Test_assert(t, "geometryReadback", Buffer_length(outputPtr->cpuData) >= sizeof(expected)))
		return;

	for (U32 i = 0; i < 8; ++i) {

		const U32 got = *(const U32*) (outputPtr->cpuData.ptr + i * 4);

		Test_assert(t, "geometryIndex", got == expected[i]);

		if(got != expected[i])
			oxc::Log::debugLn(
				*dev.alloc(), "-- blasGeometry: ray %" PRIu32 " expected 0x%08X, got 0x%08X", i, expected[i], got
			);
	}
}

// -- 67. BLASes sharing one caller provided scratch buffer ------------------

//Two structures built back to back in ONE scope out of the same scratch buffer, which is only correct when the
// second build waits for the first one's writes to it.
//The second structure is the same mesh with its geometries in reverse order, so the indices a ray reads back
// tell the two apart, and it allows updates: it keeps the scratch for its refit after the caller let go of it.

namespace {

	//One dispatch of the multi geometry shader into its own output, submitted and read back.

	Bool traceGeometries(
		Test *t, oxc::gfx::Device &dev, const oxc::gfx::Pipeline &pipeline, const oxc::gfx::CommandList &emptyList,
		const oxc::gfx::Tlas &tlas, const oxc::gfx::DeviceBuffer &output
	) noexcept {

		Error *e_rr = &t->err;
		oxc::gfx::CommandList commandList;

		if (
			!(
			Test_assert(t, "scratchTraceList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)) &&
			Test_assert(t, "scratchTraceBegin", commandList.begin(true, e_rr))
		))
			return false;

		const Transition outputWrite = {
			.resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true
		};

		const Transition tlasRead = { .resource = tlas.handle(), .stage = EPipelineStage_Compute };

		const U32 pushData[4] = { output.writeHandle(), tlas.bindlessHandle(), 0, 0 };

		{
			oxc::gfx::CommandScope scope = commandList.scope({ outputWrite, tlasRead }, 1, {}, e_rr);
			Test_assert(t, "scratchTraceScope", (Bool) scope);
			Test_assert(t, "scratchBind", scope.setComputePipeline(pipeline, e_rr));
			Test_assert(t, "scratchPush", scope.setPushConstants(pushData, e_rr));
			Test_assert(t, "scratchDispatch", scope.dispatch1D(1, e_rr));
			Test_assert(t, "scratchTraceScopeEnd", scope.end(e_rr));
		}

		return
			Test_assert(t, "scratchTraceEnd", commandList.end(e_rr)) &&
			submitAndWait(t, dev, commandList) &&
			pullBuffer(t, dev, emptyList, output);
	}

	void checkGeometries(Test *t, oxc::gfx::Device &dev, const oxc::gfx::DeviceBuffer &output, const U32 expected[8]) {

		const DeviceBuffer *outputPtr = output.data();

		if (!Test_assert(t, "scratchReadback", Buffer_length(outputPtr->cpuData) >= 8 * sizeof(U32)))
			return;

		for (U32 i = 0; i < 8; ++i) {

			const U32 got = *(const U32*) (outputPtr->cpuData.ptr + i * 4);

			Test_assert(t, "scratchGeometryIndex", got == expected[i]);

			if(got != expected[i])
				oxc::Log::debugLn(
					*dev.alloc(), "-- blasScratch: ray %" PRIu32 " expected 0x%08X, got 0x%08X", i, expected[i], got
				);
		}
	}
}

extern "C" void Test_graphicsBlasScratch(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "BLAS/scratch");

	oxc::gfx::Device dev = oxc::gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_RayQuery)) {
		Test_print(t, "Device lacks ray queries, skipping shared scratch BLAS tests");
		return;
	}

	RtDedicatedDevice dedicated(t, dev);

	if (!dedicated)
		return;

	OwnedSHFile file(dev.alloc());

	if (!loadFile(t, "//OxC3_gtest/test_shaders/test_blas_geometry.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	const U32 entryId = dev.getFirstShaderEntry(file.list, "main", ESHExtension_None, ESHExtension_RayQuery);

	if (entryId == U32_MAX) {
		Test_print(t, "No ray query entrypoint for this backend, skipping shared scratch BLAS tests");
		return;
	}

	oxc::gfx::DeviceBuffer positions, scratch, tooSmall, outputForward, outputReversed;
	oxc::gfx::Blas forward, reversed, refused;
	oxc::gfx::Tlas tlasForward, tlasReversed;
	oxc::gfx::Pipeline pipeline;
	oxc::gfx::PipelineLayout pipelineLayout;
	oxc::gfx::CommandList buildList, refitList, emptyList;

	Buffer triData = Buffer_createRefConst(GEOMETRY_TRIANGLES, sizeof(GEOMETRY_TRIANGLES));

	if (!Test_assert(t, "scratchPositions", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Shared scratch positions", &triData, positions, nullptr, e_rr
	)))
		return;

	//The middle triangle is opaque in both, so it stays the one culled by the second half of the dispatch.

	BLASGeometry forwardGeometries[GEOMETRY_COUNT], reversedGeometries[GEOMETRY_COUNT];

	for (U32 i = 0; i < GEOMETRY_COUNT; ++i) {

		forwardGeometries[i] = BLASGeometry_unindexed(
			ETextureFormatId_RGBA32f, 0, 16, positions.region(i * GEOMETRY_BYTES, GEOMETRY_BYTES)
		);

		reversedGeometries[GEOMETRY_COUNT - 1 - i] = forwardGeometries[i];
	}

	forwardGeometries[1].flags = reversedGeometries[1].flags = EBLASGeometryFlag_DisableAnyHit;

	ListBLASGeometry forwardList = {}, reversedList = {};

	if (
		!(
		Test_assert(t, "scratchForwardList", ListBLASGeometry_createRefConst(
			forwardGeometries, GEOMETRY_COUNT, &forwardList, e_rr
		)) &&
		Test_assert(t, "scratchReversedList", ListBLASGeometry_createRefConst(
			reversedGeometries, GEOMETRY_COUNT, &reversedList, e_rr
		))
	))
		return;

	const BLASCreateInfo forwardInfo = BLASCreateInfo_geometries(ERTASBuildFlags_DefaultBLAS, forwardList);

	const BLASCreateInfo reversedInfo = BLASCreateInfo_geometries(
		(ERTASBuildFlags) (ERTASBuildFlags_FastTrace | ERTASBuildFlags_AllowUpdate), reversedList
	);

	//Sized like a caller would: the larger of what either build asks for

	U64 asSize = 0, forwardScratch = 0, reversedScratch = 0;

	if (
		!(
		Test_assert(t, "scratchSizeForward", dev.getBlasSizes(forwardInfo, asSize, forwardScratch, e_rr)) &&
		Test_assert(t, "scratchSizeReversed", dev.getBlasSizes(reversedInfo, asSize, reversedScratch, e_rr))
	))
		return;

	const U64 scratchSize = U64_max(forwardScratch, reversedScratch);

	if (!Test_assert(t, "scratchCreate", dev.createBuffer(
		EDeviceBufferUsage_ScratchExt, EGraphicsResourceFlag_None,
		"Shared BLAS scratch", scratchSize, scratch, nullptr, e_rr
	)))
		return;

	//Refused at create: a buffer that isn't scratch, and a scratch buffer smaller than the build needs.

	{
		Error refusedError = Error_none();

		Test_assert(
			t, "scratchWrongUsage",
			!dev.createBlas(forwardInfo, positions, "Wrong usage scratch BLAS", refused, &refusedError) &&
			refusedError.errorStr &&
			oxc::StringView(refusedError.errorStr) ==
				"GraphicsDeviceRef_createBLAS()::scratchBuffer needs EDeviceBufferUsage_ScratchExt"
		);

		refusedError = Error_none();

		Test_assert(t, "scratchTooSmallCreate", dev.createBuffer(
			EDeviceBufferUsage_ScratchExt, EGraphicsResourceFlag_None,
			"Too small BLAS scratch", forwardScratch - 1, tooSmall, nullptr, e_rr
		));

		Test_assert(
			t, "scratchTooSmall",
			!dev.createBlas(forwardInfo, tooSmall, "Too small scratch BLAS", refused, &refusedError) &&
			refusedError.genericError == EGenericError_OutOfBounds
		);

		tooSmall.release();
	}

	if (
		!(
		Test_assert(t, "scratchForward", dev.createBlas(forwardInfo, scratch, "Forward BLAS", forward, e_rr)) &&
		Test_assert(t, "scratchReversed", dev.createBlas(reversedInfo, scratch, "Reversed BLAS", reversed, e_rr))
	))
		return;

	//Both build into the caller's buffer rather than allocating their own

	Test_assert(
		t, "scratchReferenced",
		forward.data()->base.tempScratchBuffer == scratch.handle() &&
		reversed.data()->base.tempScratchBuffer == scratch.handle()
	);

	TLASInstance instance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_DisableCulling << 24,
			.blasCpu = forward.handle()
		}
	};

	if (!Test_assert(t, "scratchTlasForward", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &instance, 1, "Forward TLAS", tlasForward, false, e_rr
	)))
		return;

	instance.data.blasCpu = reversed.handle();

	if (!Test_assert(t, "scratchTlasReversed", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &instance, 1, "Reversed TLAS", tlasReversed, false, e_rr
	)))
		return;

	if (
		!(
		Test_assert(t, "scratchEmptyList", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)) &&
		Test_assert(t, "scratchEmptyBegin", emptyList.begin(true, e_rr)) &&
		Test_assert(t, "scratchEmptyEnd", emptyList.end(e_rr)) &&
		Test_assert(t, "scratchBuildList", dev.createCommandList(4 * KIBI, 64, 16, buildList, true, e_rr)) &&
		Test_assert(t, "scratchBuildBegin", buildList.begin(true, e_rr))
	))
		return;

	{
		oxc::gfx::CommandScope scope = buildList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scratchBlasScope", (Bool) scope);
		Test_assert(t, "scratchBuildForward", scope.updateBlas(forward, e_rr));
		Test_assert(t, "scratchBuildReversed", scope.updateBlas(reversed, e_rr));
		Test_assert(t, "scratchBlasScopeEnd", scope.end(e_rr));
	}

	{
		oxc::gfx::CommandScope scope = buildList.scope({}, 2, {}, e_rr);
		Test_assert(t, "scratchTlasScope", (Bool) scope);
		Test_assert(t, "scratchBuildTlasForward", scope.updateTlas(tlasForward, e_rr));
		Test_assert(t, "scratchBuildTlasReversed", scope.updateTlas(tlasReversed, e_rr));
		Test_assert(t, "scratchTlasScopeEnd", scope.end(e_rr));
	}

	if (
		!(
		Test_assert(t, "scratchBuildEnd", buildList.end(e_rr)) &&
		submitAndWait(t, dev, buildList)
	))
		return;

	//Built, the structure that can't be updated has let go of the scratch; the one that can still holds it.

	Test_assert(t, "scratchReleasedAfterBuild", !forward.data()->base.tempScratchBuffer);
	Test_assert(t, "scratchKeptForRefit", reversed.data()->base.tempScratchBuffer == scratch.handle());

	//The refit runs on the reference the structure kept, after the caller dropped its own and the build list that
	// recorded the first build is gone.

	buildList.release();
	scratch.release();

	if (
		!(
		Test_assert(t, "scratchRefitList", dev.createCommandList(4 * KIBI, 64, 16, refitList, true, e_rr)) &&
		Test_assert(t, "scratchRefitBegin", refitList.begin(true, e_rr))
	))
		return;

	{
		oxc::gfx::CommandScope scope = refitList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scratchRefitScope", (Bool) scope);
		Test_assert(t, "scratchRefit", scope.updateBlas(reversed, e_rr));
		Test_assert(t, "scratchRefitScopeEnd", scope.end(e_rr));
	}

	if (
		!(
		Test_assert(t, "scratchRefitEnd", refitList.end(e_rr)) &&
		submitAndWait(t, dev, refitList) &&
		Test_assert(
			t, "scratchTlasHandles",
			tlasForward.bindlessHandle() != BindlessDescriptor_None &&
			tlasReversed.bindlessHandle() != BindlessDescriptor_None
		)
	))
		return;

	const EGraphicsResourceFlag outputFlags =
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked);

	if (!(
		Test_assert(t, "scratchOutputForward", dev.createBuffer(
			EDeviceBufferUsage_None, outputFlags, "Forward output", 32, outputForward, nullptr, e_rr
		)) &&
		Test_assert(t, "scratchOutputReversed", dev.createBuffer(
			EDeviceBufferUsage_None, outputFlags, "Reversed output", 32, outputReversed, nullptr, e_rr
		)) &&
		pushConstantLayout(t, dev, file.list, entryId, pipelineLayout) &&
		Test_assert(t, "scratchPipeline", dev.createComputePipeline(
			file.list, "main", "Shared scratch pipeline", pipeline, {}, &pipelineLayout, e_rr
		))
	))
		return;

	//Rays 0..3 report the geometry each one lands in, rays 4..7 the same with the opaque middle one culled.
	//The reversed structure numbers its geometries from the other end.

	const U32 expectedForward[8] = {
		0, 1, 2, 0xFFFFFFFFu,
		0, 0xFFFFFFFFu, 2, 0xFFFFFFFFu
	};

	const U32 expectedReversed[8] = {
		2, 1, 0, 0xFFFFFFFFu,
		2, 0xFFFFFFFFu, 0, 0xFFFFFFFFu
	};

	if (traceGeometries(t, dev, pipeline, emptyList, tlasForward, outputForward))
		checkGeometries(t, dev, outputForward, expectedForward);

	if (traceGeometries(t, dev, pipeline, emptyList, tlasReversed, outputReversed))
		checkGeometries(t, dev, outputReversed, expectedReversed);
}

extern "C" void Test_graphicsBlasAlignment(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc::c;
	using namespace oxc::gfx;

	Test_setModule(t, "BLAS/alignment");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_Raytracing)) {
		Test_print(t, "Device lacks raytracing, skipping RTAS alignment tests");
		return;
	}

	oxc::gfx::DeviceBuffer buffer;
	const Bool bufferMade = dev.createBuffer(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, "Alignment buffer", 128, buffer, nullptr, e_rr
	);

	if (!Test_assert(t, "alignmentBuffer", bufferMade))
		return;

	enum class ERowKind { Position, Index, Box, Instance };

	struct Row {
		const C8 *name;
		ERowKind kind;
		ETextureFormatId format;
		U16 stride, offset, inner, subId;
	};

	const Row rows[] = {
		{ "position32Refused", ERowKind::Position, ETextureFormatId_RGBA32f, 32, 2, 0, 4 },
		{ "position32InnerRefused", ERowKind::Position, ETextureFormatId_RGBA32f, 32, 0, 2, 4 },
		{ "position32PairAccepted", ERowKind::Position, ETextureFormatId_RGBA32f, 32, 2, 2, 0 },
		{ "position16Refused", ERowKind::Position, ETextureFormatId_RGBA16f, 8, 1, 0, 4 },
		{ "position16Accepted", ERowKind::Position, ETextureFormatId_RGBA16f, 8, 2, 0, 0 },
		{ "index16Refused", ERowKind::Index, ETextureFormatId_R16u, 0, 1, 0, 5 },
		{ "index16Accepted", ERowKind::Index, ETextureFormatId_R16u, 0, 2, 0, 0 },
		{ "index32Refused", ERowKind::Index, ETextureFormatId_R32u, 0, 2, 0, 5 },
		{ "index32Accepted", ERowKind::Index, ETextureFormatId_R32u, 0, 4, 0, 0 },
		{ "aabbRefused", ERowKind::Box, ETextureFormatId_Undefined, 24, 4, 0, 6 },
		{ "aabbInnerRefused", ERowKind::Box, ETextureFormatId_Undefined, 32, 0, 4, 6 },
		{ "aabbPairAccepted", ERowKind::Box, ETextureFormatId_Undefined, 32, 4, 4, 0 },
		{ "instanceRefused", ERowKind::Instance, ETextureFormatId_Undefined, 0, 8, 0, 4 },
		{ "instanceAccepted", ERowKind::Instance, ETextureFormatId_Undefined, 0, 16, 0, 0 }
	};

	for (const Row &row : rows) {

		Error e = Error_none();
		Bool made = false;
		Blas blas;

		switch (row.kind) {

			case ERowKind::Position:
			case ERowKind::Index: {

				const DeviceData indexBuf = buffer.region(row.offset, 48);
				const BLASGeometry geometry = row.kind == ERowKind::Position
					? BLASGeometry_unindexed(row.format, row.inner, row.stride, buffer.region(row.offset, row.stride * 3))
					: BLASGeometry_indexed(ETextureFormatId_RGBA32f, 0, 16, buffer.region(4, 48), row.format, indexBuf);

				made = dev.createBlas(BLASCreateInfo_single(ERTASBuildFlags_DefaultBLAS, &geometry), row.name, blas, &e);
				break;
			}

			case ERowKind::Box: {

				made = dev.createBlasProcedural(
					ERTASBuildFlags_DefaultBLAS, EBLASGeometryFlag_None, row.stride, row.inner,
					buffer.region(row.offset, row.stride * 3), row.name, blas, &e
				);

				break;
			}

			case ERowKind::Instance: {
				Tlas tlas;
				made = dev.createTlasDevice(ERTASBuildFlags_DefaultTLAS, buffer.region(row.offset, 64), row.name, tlas, &e);
				break;
			}
		}

		if (row.subId) {

			Test_assert(t, row.name, !made);

			const Bool errorOk = e.genericError == EGenericError_InvalidParameter && e.paramId == 1 &&
				e.errorSubId == row.subId;
			Test_assert(t, row.name, errorOk);
		}

		else Test_assert(t, row.name, made);
	}
}
