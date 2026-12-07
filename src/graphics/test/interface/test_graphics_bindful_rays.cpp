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

//graphics/test/interface/test_graphics_bindful_rays.cpp
//
//Bindful ray tracing: a TLAS reached through a table instead of a handle, opacity micromaps, and inline
//ray tracing issued from a graphics stage.
//Split out of test_graphics_bindful.c, which had grown to 24 modules in one file.

//The shared helpers in terms of the handle types. Both C++ headers come BEFORE the block below: a
//standard header included after the C headers landed in oxc::c finds its guard already tripped and
//leaves its symbols in that namespace.

#include "test_graphics_shared.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and
//so cannot be reached through the c namespace.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/string_base.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_file.h"
	#include "formats/oiSH/sh_registers.h"
	#include "platforms/platform.h"
	#include "graphics/generic/blas.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/depth_stencil.h"
	#include "graphics/generic/descriptor_heap.h"
	#include "graphics/generic/descriptor_layout.h"
	#include "graphics/generic/descriptor_table.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/instance.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/sampler.h"
	#include "graphics/generic/tlas.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::gfx;
using namespace oxc::c;

//Same namespace the C headers landed in, so the definitions here match the declarations in
//test_graphics_shared.h and the macros in those headers still expand to names that resolve.

// -- 46. Bindful ray tracing: the TLAS through a table instead of a handle -------

//Ray tracing itself never needed bindless; this proves it by tracing the same 4 ray scene as the bindless
// rays module with the TLAS and output buffer coming from classic registers.
//The TLAS is created with disallowBindlessDescriptor, so this works on a device without bindless at all.

extern "C" void Test_graphicsBindfulRays(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/rays");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_RayPipeline)) {
		Test_print(t, "Device lacks raytracing pipelines, skipping bindful ray trace tests");
		return;
	}

	gfxtest::OwnedSHFile file(dev.alloc());

	if (!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_rays.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping bindful ray trace tests");
		return;
	}

	gfxtest::RtDedicatedDevice dedicated(t, dev);

	if(!dedicated)
		return;

	gfx::DescriptorHeap heap;
	gfx::DescriptorLayout layout;
	gfx::DescriptorTable table;
	gfx::PipelineLayout pipelineLayout;
	gfx::Pipeline pipeline;
	gfx::DeviceBuffer positions, output;
	Blas blas;
	Tlas tlas;
	gfx::CommandList commandList, emptyList;

	//The table holds no reference of its own, so its descriptors go back before the resources they name do.

	gfxtest::TableGuard tableGuard{ { &table } };

	//The same one triangle scene the bindless rays module uses

	const F32 triangle[12] = {
		0, 0, 0, 1,
		1, 0, 0, 1,
		0, 1, 0, 1
	};

	c::Buffer triData = Buffer_createRefConst(triangle, sizeof(triangle));

	//CPUBacked because the BLAS refit at the end rewrites these positions in place and marks them dirty

	if(!Test_assert(t, "createPositions", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_CPUBacked,
		"Bindful rays positions", &triData, positions, nullptr, e_rr
	)))
		return;

	const BLASGeometry blasInfoGeometry = BLASGeometry_unindexed(ETextureFormatId_RGBA32f, 0, 16, positions.region());

	const BLASCreateInfo blasInfo = BLASCreateInfo_single(ERTASBuildFlags_AllowUpdate, &blasInfoGeometry
	);

	if(!Test_assert(t, "createBlas", dev.createBlas(blasInfo, "Bindful rays BLAS", blas, e_rr)))
		return;

	const TLASInstance instance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_Default << 24,
			.blasCpu = blas.handle()
		}
	};

	if(!Test_assert(t, "createTlas", dev.createTlas(
		(ERTASBuildFlags) (ERTASBuildFlags_DefaultTLAS | ERTASBuildFlags_AllowUpdate),
		&instance, 1, "Bindful rays TLAS", tlas, true, e_rr
	)))
		return;

	const U32 raygenId = gfxtest::entry(t, dev, file.list, "mainRaygen");
	const U32 missId = gfxtest::entry(t, dev, file.list, "mainMiss");
	const U32 hitId = gfxtest::entry(t, dev, file.list, "mainClosestHit");

	if(raygenId == U32_MAX || missId == U32_MAX || hitId == U32_MAX)
		return;

	//The layout comes from all three stages' reflection at once

	const U32 entryIds[3] = { raygenId, missId, hitId };

	gfxtest::OwnedLayoutInfo layoutInfo(dev.alloc());

	if(!Test_assert(t, "detectLayout", dev.detectLayoutFromEntries(
		file.list, entryIds, 3, layoutInfo.list, EDescriptorLayoutFlags_None,
		(EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(
		layoutInfo.list, "Bindful rays layout", layout, e_rr
	)))
		return;

	DescriptorHeapInfo heapInfo = { .maxAccelerationStructures = 1,
		.maxBuffersRW = 1, .maxDescriptorTables = 1
	};

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Bindful rays heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Bindful rays table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Bindful rays output", 4 * sizeof(U32), output, nullptr, e_rr
	)))
		return;

	const Descriptor tlasDesc = Descriptor_tlas(tlas.handle());
	const Descriptor outputDesc = Descriptor_buffer(output.handle(), 0, 0, NULL, 0);

	Test_assert(t, "setTlas", table.setByName("scene", tlasDesc, 0, false, e_rr));
	Test_assert(t, "setOutput", table.setByName("output", outputDesc, 0, false, e_rr));

	PipelineLayoutInfo pipelineLayoutInfo = { .bindings = layout.handle() };

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Bindful rays pipeline layout", pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "pipelineCreate", dev.createRaytracingPipeline(
		file.list, { "mainRaygen" }, "mainMiss", { "mainClosestHit" }, "Bindful rays pipeline", pipeline, {}, 1,
		EPipelineRaytracingFlags_Default, &pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	const Transition traceTransitions[2] = {
		{ .resource = output.handle(), .stage = EPipelineStage_RaygenExt, .isWrite = true },
		{ .resource = tlas.handle(), .stage = EPipelineStage_RaygenExt }
	};

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scopeBlas", (Bool) scope);
		Test_assert(t, "updateBlas", scope.updateBlas(blas, e_rr));
		Test_assert(t, "scopeBlasEnd", scope.end(e_rr));
	}

	{
		gfx::CommandScope scope = commandList.scope({}, 2, {}, e_rr);
		Test_assert(t, "scopeTlas", (Bool) scope);
		Test_assert(t, "updateTlas", scope.updateTlas(tlas, e_rr));
		Test_assert(t, "scopeTlasEnd", scope.end(e_rr));
	}

	{
		gfx::CommandScope scope = commandList.scopeSpan(traceTransitions, 2, 3, nullptr, 0, e_rr);
		Test_assert(t, "scopeTrace", (Bool) scope);
		Test_assert(t, "bindHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTable", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "bindPipeline", scope.setRaytracingPipeline(pipeline, e_rr));
		Test_assert(t, "trace", scope.dispatch1DRays(0, 4, e_rr));
		Test_assert(t, "scopeTraceEnd", scope.end(e_rr));
	}

	//One ray past the 64Mi every device guarantees is refused while recording, whatever this device reports.
	//In a scope of its own: a refused command invalidates its scope, which is then dropped whole, trace included.

	{
		gfx::CommandScope scope = commandList.scopeSpan(traceTransitions, 2, 4, nullptr, 0, e_rr);
		Test_assert(t, "scopeOverLimit", (Bool) scope);
		Test_assert(t, "bindHeapOverLimit", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTableOverLimit", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "bindPipelineOverLimit", scope.setRaytracingPipeline(pipeline, e_rr));

		//Everything else about the dispatch is valid, so the only thing it can be refused for is the count.

		Error overLimit = Error_none();
		const U32 overLimitRays = (U32) (64 * MIBI + 1);

		Test_assert(
			t, "traceOverLimit",
			!scope.dispatch1DRays(0, overLimitRays, &overLimit) && overLimit.errorStr &&
			StringView(overLimit.errorStr) == "CommandListRef_dispatchRaysExt() is limited to 64Mi rays"
		);

		Error dropped = Error_none();
		(void) scope.end(&dropped);
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (gfxtest::submitAndWait(t, dev, commandList))
		if (gfxtest::pullBuffer(t, dev, emptyList, output)) {

			const U32 *values = (const U32*) output.data()->cpuData.ptr;

			Test_assert(t, "bindfulRayResults", values[0] == 1 && values[1] == 1 && !values[2] && !values[3]);
		}

	//dispatchRaysIndirect: the same four rays, but sized by a buffer instead of the record, into a fresh output so
	// the result can only come from the indirect trace. Vulkan reads the buffer directly; D3D12 copies its three
	// counts into an ExecuteIndirect argument buffer beside the pipeline's shader binding table.

	{
		const U32 dims[3] = { 4, 1, 1 };
		c::Buffer dimsData = Buffer_createRefConst(dims, sizeof(dims));

		gfx::DeviceBuffer indirectDims, indirectOutput;

		const Bool indirectReady =
			Test_assert(t, "indirectDimsCreate", dev.createBufferData(
				EDeviceBufferUsage_Indirect, EGraphicsResourceFlag_CPUBacked,
				"Indirect ray dims", &dimsData, indirectDims, nullptr, e_rr
			)) &&
			Test_assert(t, "indirectOutputCreate", dev.createBuffer(
				EDeviceBufferUsage_None,
				(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
				"Indirect rays output", 4 * sizeof(U32), indirectOutput, nullptr, e_rr
			));

		if(indirectReady) {

			const Descriptor indirectOutputDesc = Descriptor_buffer(indirectOutput.handle(), 0, 0, NULL, 0);
			Test_assert(t, "setIndirectOutput", table.setByName("output", indirectOutputDesc, 0, false, e_rr));

			const Transition indirectTransitions[2] = {
				{ .resource = indirectOutput.handle(), .stage = EPipelineStage_RaygenExt, .isWrite = true },
				{ .resource = tlas.handle(), .stage = EPipelineStage_RaygenExt }
			};

			Test_assert(t, "beginIndirect", commandList.begin(true, e_rr));

			{
				gfx::CommandScope scope = commandList.scopeSpan(indirectTransitions, 2, 4, nullptr, 0, e_rr);
				Test_assert(t, "scopeIndirect", (Bool) scope);
				Test_assert(t, "bindHeapIndirect", scope.bindDescriptorHeap(heap, e_rr));
				Test_assert(t, "bindTableIndirect", scope.bindDescriptorTable(table, e_rr));
				Test_assert(t, "bindPipelineIndirect", scope.setRaytracingPipeline(pipeline, e_rr));
				Test_assert(t, "traceIndirect", scope.dispatchRaysIndirect(indirectDims, 0, 0, e_rr));
				Test_assert(t, "scopeIndirectEnd", scope.end(e_rr));
			}

			Test_assert(t, "endIndirect", commandList.end(e_rr));

			if(gfxtest::submitAndWait(t, dev, commandList))
				if(gfxtest::pullBuffer(t, dev, emptyList, indirectOutput)) {
					const U32 *v = (const U32*) indirectOutput.data()->cpuData.ptr;
					Test_assert(t, "indirectRayResults", v[0] == 1 && v[1] == 1 && !v[2] && !v[3]);
				}

			//Restore the shared output binding for the refit phases that follow.

			const Descriptor restoreDesc = Descriptor_buffer(output.handle(), 0, 0, NULL, 0);
			Test_assert(t, "restoreOutput", table.setByName("output", restoreDesc, 0, false, e_rr));
		}
	}

	//Refit in place: the same TLAS object gets new instance data and is rebuilt rather than recreated, so
	// the descriptor written into the table earlier has to keep addressing it. Moving the instance far along
	// Z takes it out of every ray's path, so all four rays must miss without the table being touched again.

	const TLASInstance movedInstance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 1000 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_Default << 24,
			.blasCpu = blas.handle()
		}
	};

	if (Test_assert(t, "setInstancesMoved", tlas.setInstances(&movedInstance, 1, e_rr))) {

		Test_assert(t, "beginRefit", commandList.begin(true, e_rr));

		{
			gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
			Test_assert(t, "scopeRefit", (Bool) scope);
			Test_assert(t, "updateTlasRefit", scope.updateTlas(tlas, e_rr));
			Test_assert(t, "scopeRefitEnd", scope.end(e_rr));
		}

		{
			gfx::CommandScope scope = commandList.scopeSpan(traceTransitions, 2, 2, nullptr, 0, e_rr);
			Test_assert(t, "scopeTraceRefit", (Bool) scope);
			Test_assert(t, "bindHeapRefit", scope.bindDescriptorHeap(heap, e_rr));
			Test_assert(t, "bindTableRefit", scope.bindDescriptorTable(table, e_rr));
			Test_assert(t, "bindPipelineRefit", scope.setRaytracingPipeline(pipeline, e_rr));
			Test_assert(t, "traceRefit", scope.dispatch1DRays(0, 4, e_rr));
			Test_assert(t, "scopeTraceRefitEnd", scope.end(e_rr));
		}

		Test_assert(t, "endRefit", commandList.end(e_rr));

		if (gfxtest::submitAndWait(t, dev, commandList))
			if (gfxtest::pullBuffer(t, dev, emptyList, output)) {

				const U32 *values = (const U32*) output.data()->cpuData.ptr;

				Test_assert(t, "refitMissesAll", !values[0] && !values[1] && !values[2] && !values[3]);
			}

		//Refit back to where it started: the second refit reads the state the first one left behind, so a
		// refit that quietly rebuilt from the original instances instead would land on the wrong result here

		if (Test_assert(t, "setInstancesBack", tlas.setInstances(&instance, 1, e_rr))) {

			Test_assert(t, "beginRefitBack", commandList.begin(true, e_rr));

			{
				gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
				Test_assert(t, "scopeRefitBack", (Bool) scope);
				Test_assert(t, "updateTlasRefitBack", scope.updateTlas(tlas, e_rr));
				Test_assert(t, "scopeRefitBackEnd", scope.end(e_rr));
			}

			{
				gfx::CommandScope scope = commandList.scopeSpan(traceTransitions, 2, 2, nullptr, 0, e_rr);
				Test_assert(t, "scopeTraceBack", (Bool) scope);
				Test_assert(t, "bindHeapBack", scope.bindDescriptorHeap(heap, e_rr));
				Test_assert(t, "bindTableBack", scope.bindDescriptorTable(table, e_rr));
				Test_assert(t, "bindPipelineBack", scope.setRaytracingPipeline(pipeline, e_rr));
				Test_assert(t, "traceBack", scope.dispatch1DRays(0, 4, e_rr));
				Test_assert(t, "scopeTraceBackEnd", scope.end(e_rr));
			}

			Test_assert(t, "endRefitBack", commandList.end(e_rr));

			if (gfxtest::submitAndWait(t, dev, commandList))
				if (gfxtest::pullBuffer(t, dev, emptyList, output)) {

					const U32 *values = (const U32*) output.data()->cpuData.ptr;

					Test_assert(t, "refitBackHitsAgain", values[0] == 1 && values[1] == 1 && !values[2] && !values[3]);
				}
		}

		//Refitting the geometry itself rather than the instance: the triangle's own vertices move out of
		// reach, so the BLAS has to rebuild from the rewritten positions and the TLAS after it. Both rays
		// missing proves the new vertex data really reached the bottom level structure.

		F32 *movedPositions = (F32*) positions.data()->cpuData.ptrNonConst;

		for(U64 i = 0; i < 3; ++i)
			movedPositions[i * 4 + 2] = 1000;                //Z of every vertex, the stride is 4 floats

		if (Test_assert(t, "markPositionsDirty", positions.markDirty(0, sizeof(triangle), e_rr))) {

			Test_assert(t, "beginBlasRefit", commandList.begin(true, e_rr));

			{
				gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
				Test_assert(t, "scopeBlasRefit", (Bool) scope);
				Test_assert(t, "updateBlasRefit", scope.updateBlas(blas, e_rr));
				Test_assert(t, "scopeBlasRefitEnd", scope.end(e_rr));
			}

			{
				gfx::CommandScope scope = commandList.scope({}, 2, {}, e_rr);
				Test_assert(t, "scopeTlasAfterBlas", (Bool) scope);
				Test_assert(t, "updateTlasAfterBlas", scope.updateTlas(tlas, e_rr));
				Test_assert(t, "scopeTlasAfterBlasEnd", scope.end(e_rr));
			}

			{
				gfx::CommandScope scope = commandList.scopeSpan(traceTransitions, 2, 3, nullptr, 0, e_rr);
				Test_assert(t, "scopeTraceBlasRefit", (Bool) scope);
				Test_assert(t, "bindHeapBlasRefit", scope.bindDescriptorHeap(heap, e_rr));
				Test_assert(t, "bindTableBlasRefit", scope.bindDescriptorTable(table, e_rr));
				Test_assert(t, "bindPipelineBlasRefit", scope.setRaytracingPipeline(pipeline, e_rr));
				Test_assert(t, "traceBlasRefit", scope.dispatch1DRays(0, 4, e_rr));
				Test_assert(t, "scopeTraceBlasRefitEnd", scope.end(e_rr));
			}

			Test_assert(t, "endBlasRefit", commandList.end(e_rr));

			if (gfxtest::submitAndWait(t, dev, commandList))
				if (gfxtest::pullBuffer(t, dev, emptyList, output)) {

					const U32 *values = (const U32*) output.data()->cpuData.ptr;

					Test_assert(t, "blasRefitMissesAll", !values[0] && !values[1] && !values[2] && !values[3]);
				}
		}
	}
}

// -- 60. Opacity micromaps through a bindful table ------------------------------

//Opacity micromaps sit below the binding model entirely, but their only execution coverage runs through
// bindless handles, so a device without bindless never traces one. The special index form is enough to
// prove the path end to end: one triangle marked fully opaque must be hit, the same triangle marked fully
// transparent must be missed, and the difference can only come from the micromap indices being consumed.
//The pipeline has to opt in, since both APIs ignore micromaps otherwise and would report hits either way.

static void TestBindful_ommWithFormat(
	Test *t,
	Device &dev,
	const SHFile &file,
	const gfx::DeviceBuffer &positions,
	const gfx::DescriptorHeap &heap,
	gfx::DescriptorTable &table,
	const gfx::PipelineLayout &pipelineLayout,
	const gfx::DeviceBuffer &output,
	const gfx::CommandList &emptyList,
	ETextureFormatId ommIndexFormat
) {

	Error *e_rr = &t->err;

	gfx::DeviceBuffer indices, ommOpaque, ommTransparent;
	Blas blasOpaque, blasTransparent;
	Tlas tlasOpaque, tlasTransparent;
	gfx::Pipeline pipeline;
	gfx::CommandList commandList;

	const U16 triangleIndices[3] = { 0, 1, 2 };
	c::Buffer indexData = Buffer_createRefConst(triangleIndices, sizeof(triangleIndices));

	if(!Test_assert(t, "ommCreateIndices", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Bindful OMM indices", &indexData, indices, nullptr, e_rr
	)))
		return;

	//One triangle, so each micromap index buffer is exactly one element wide

	const U8 ommStride =
		ommIndexFormat == ETextureFormatId_R32u ? 4 : (ommIndexFormat == ETextureFormatId_R16u ? 2 : 1);

	const U32 opaqueIndex = EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyOpaque, ommIndexFormat);
	const U32 transparentIndex = EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyTransparent, ommIndexFormat);

	c::Buffer opaqueData = Buffer_createRefConst(&opaqueIndex, ommStride);
	c::Buffer transparentData = Buffer_createRefConst(&transparentIndex, ommStride);

	if(!Test_assert(t, "ommCreateOpaque", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Bindful OMM indices, fully opaque", &opaqueData, ommOpaque, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "ommCreateTransparent", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Bindful OMM indices, fully transparent", &transparentData, ommTransparent, nullptr, e_rr
	)))
		return;

	const DeviceData positionData = positions.region();
	const DeviceData indexBufferData = indices.region();

	const BLASGeometry opaqueInfoGeometry = BLASGeometry_indexedWithOmmIndicesExt(
		ETextureFormatId_RGBA32f, 0, 16, positionData,
		ETextureFormatId_R16u, indexBufferData,
		ommIndexFormat, ommOpaque.region()
	);

	const BLASCreateInfo opaqueInfo = BLASCreateInfo_single(ERTASBuildFlags_None, &opaqueInfoGeometry
	);

	const BLASGeometry transparentInfoGeometry = BLASGeometry_indexedWithOmmIndicesExt(
		ETextureFormatId_RGBA32f, 0, 16, positionData,
		ETextureFormatId_R16u, indexBufferData,
		ommIndexFormat, ommTransparent.region()
	);

	const BLASCreateInfo transparentInfo = BLASCreateInfo_single(ERTASBuildFlags_None, &transparentInfoGeometry
	);

	if(!Test_assert(t, "ommCreateBlasOpaque", dev.createBlas(
		opaqueInfo, "Bindful OMM BLAS, fully opaque", blasOpaque, e_rr
	)))
		return;

	if(!Test_assert(t, "ommCreateBlasTransparent", dev.createBlas(
		transparentInfo, "Bindful OMM BLAS, fully transparent", blasTransparent, e_rr
	)))
		return;

	//DisableCulling so a back facing hit still counts, exactly as the bindless micromap test does

	TLASInstance ommInstance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_DisableCulling << 24,
			.blasCpu = blasOpaque.handle()
		}
	};

	if(!Test_assert(t, "ommCreateTlasOpaque", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &ommInstance, 1, "Bindful OMM TLAS, fully opaque", tlasOpaque, true, e_rr
	)))
		return;

	ommInstance.data.blasCpu = blasTransparent.handle();

	if(!Test_assert(t, "ommCreateTlasTransparent", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &ommInstance, 1, "Bindful OMM TLAS, fully transparent",
		tlasTransparent, true, e_rr
	)))
		return;

	const U32 raygenId = gfxtest::entry(t, dev, file, "mainRaygen");
	const U32 missId = gfxtest::entry(t, dev, file, "mainMiss");
	const U32 hitId = gfxtest::entry(t, dev, file, "mainClosestHit");

	if(raygenId == U32_MAX || missId == U32_MAX || hitId == U32_MAX)
		return;

	//Without the opt in both APIs ignore the micromap and the transparent triangle would report hits

	if(!Test_assert(t, "ommCreatePipeline", dev.createRaytracingPipeline(
		file, { "mainRaygen" }, "mainMiss", { "mainClosestHit" }, "Bindful OMM pipeline", pipeline, {}, 1,
		(EPipelineRaytracingFlags) (
			EPipelineRaytracingFlags_Default | EPipelineRaytracingFlags_AllowOpacityMicromapExt
		),
		&pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "ommCreateList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	//Fully opaque first: the same four rays the plain trace uses, so two of them have to hit

	for (U8 pass = 0; pass < 2; ++pass) {

		const Tlas &tlas = pass ? tlasTransparent : tlasOpaque;
		const Descriptor tlasDesc = Descriptor_tlas(tlas.handle());

		Test_assert(t, "ommSetTlas", table.setByName("scene", tlasDesc, 0, true, e_rr));

		const Transition traceTransitions[2] = {
			{ .resource = output.handle(), .stage = EPipelineStage_RaygenExt, .isWrite = true },
			{ .resource = tlas.handle(), .stage = EPipelineStage_RaygenExt }
		};

		Test_assert(t, "ommBegin", commandList.begin(true, e_rr));

		{
			gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
			Test_assert(t, "ommScopeBlas", (Bool) scope);
			Test_assert(t, "ommUpdateBlas", scope.updateBlas(pass ? blasTransparent : blasOpaque, e_rr));
			Test_assert(t, "ommScopeBlasEnd", scope.end(e_rr));
		}

		{
			gfx::CommandScope scope = commandList.scope({}, 2, {}, e_rr);
			Test_assert(t, "ommScopeTlas", (Bool) scope);
			Test_assert(t, "ommUpdateTlas", scope.updateTlas(tlas, e_rr));
			Test_assert(t, "ommScopeTlasEnd", scope.end(e_rr));
		}

		{
			gfx::CommandScope scope = commandList.scopeSpan(traceTransitions, 2, 3, nullptr, 0, e_rr);
			Test_assert(t, "ommScopeTrace", (Bool) scope);
			Test_assert(t, "ommBindHeap", scope.bindDescriptorHeap(heap, e_rr));
			Test_assert(t, "ommBindTable", scope.bindDescriptorTable(table, e_rr));
			Test_assert(t, "ommBindPipeline", scope.setRaytracingPipeline(pipeline, e_rr));
			Test_assert(t, "ommTrace", scope.dispatch1DRays(0, 4, e_rr));
			Test_assert(t, "ommScopeTraceEnd", scope.end(e_rr));
		}

		Test_assert(t, "ommEnd", commandList.end(e_rr));

		if (gfxtest::submitAndWait(t, dev, commandList))
			if (gfxtest::pullBuffer(t, dev, emptyList, output)) {

				const U32 *values = (const U32*) output.data()->cpuData.ptr;

				if(pass)
					Test_assert(t, "ommResultsTransparent", !values[0] && !values[1] && !values[2] && !values[3]);

				else Test_assert(t, "ommResultsOpaque", values[0] == 1 && values[1] == 1 && !values[2] && !values[3]);
			}
	}
}

extern "C" void Test_graphicsBindfulOmm(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/omm");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	const GraphicsDeviceCapabilities caps = dev.info().capabilities;

	if (!(caps.flags.features & EGraphicsFeatures_RayPipeline)) {
		Test_print(t, "Device lacks raytracing pipelines, skipping bindful micromap tests");
		return;
	}

	if (!(caps.flags.features & EGraphicsFeatures_RayMicromapOpacity)) {
		Test_print(
			t, "Device lacks opacity micromaps (Vulkan needs VK_KHR_opacity_micromap), skipping bindful micromap tests"
		);

		return;
	}

	if (caps.experimentalFeatures & EGraphicsFeatures_RayMicromapOpacity) {
		Test_print(t, "Opacity micromaps claimed but experimental on this backend, skipping bindful micromap tests");
		return;
	}

	gfxtest::OwnedSHFile file(dev.alloc());

	if (!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_rays.oiSH", file.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping bindful micromap tests");
		return;
	}

	gfxtest::RtDedicatedDevice dedicated(t, dev);

	if(!dedicated)
		return;

	gfx::DescriptorHeap heap;
	gfx::DescriptorLayout layout;
	gfx::DescriptorTable table;
	gfx::PipelineLayout pipelineLayout;
	gfx::DeviceBuffer positions, output;
	gfx::CommandList emptyList;

	gfxtest::TableGuard tableGuard{ { &table } };

	const F32 triangle[12] = {
		0, 0, 0, 1,
		1, 0, 0, 1,
		0, 1, 0, 1
	};

	c::Buffer triData = Buffer_createRefConst(triangle, sizeof(triangle));

	if(!Test_assert(t, "createPositions", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Bindful OMM positions", &triData, positions, nullptr, e_rr
	)))
		return;

	const U32 raygenId = gfxtest::entry(t, dev, file.list, "mainRaygen");
	const U32 missId = gfxtest::entry(t, dev, file.list, "mainMiss");
	const U32 hitId = gfxtest::entry(t, dev, file.list, "mainClosestHit");

	if(raygenId == U32_MAX || missId == U32_MAX || hitId == U32_MAX)
		return;

	const U32 entryIds[3] = { raygenId, missId, hitId };

	gfxtest::OwnedLayoutInfo layoutInfo(dev.alloc());

	if(!Test_assert(t, "detectLayout", dev.detectLayoutFromEntries(
		file.list, entryIds, 3, layoutInfo.list, EDescriptorLayoutFlags_None,
		(EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(layoutInfo.list, "Bindful OMM layout", layout, e_rr)))
		return;

	DescriptorHeapInfo heapInfo = { .maxAccelerationStructures = 1,
		.maxBuffersRW = 1, .maxDescriptorTables = 1
	};

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Bindful OMM heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Bindful OMM table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Bindful OMM output", 4 * sizeof(U32), output, nullptr, e_rr
	)))
		return;

	const Descriptor outputDesc = Descriptor_buffer(output.handle(), 0, 0, NULL, 0);

	Test_assert(t, "setOutput", table.setByName("output", outputDesc, 0, false, e_rr));

	PipelineLayoutInfo pipelineLayoutInfo = { .bindings = layout.handle() };

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Bindful OMM pipeline layout", pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	//Every index width is legal wherever micromaps are, and the narrow ones are where the special index packing
	// truncates

	const ETextureFormatId formats[3] = { ETextureFormatId_R8u, ETextureFormatId_R16u, ETextureFormatId_R32u };

	for (U8 i = 0; i < 3; ++i)
		TestBindful_ommWithFormat(
			t, dev, file.list, positions, heap, table, pipelineLayout, output, emptyList, formats[i]
		);
}

// -- 61. Inline raytracing from a graphics stage --------------------------------

//Every other RayQuery test traces from compute, which hid a real backend bug: D3D12 accepts only a short
// list of sync scopes alongside the acceleration structure access bits, and the per stage graphics scopes
// are not on it, so a TLAS transitioned for a pixel shader produced a barrier the debug layer rejects.
// Compute maps to a legal scope, so no compute test could ever reach it.
//Tracing the same scene from a pixel shader is what puts a graphics stage on a TLAS transition.

extern "C" void Test_graphicsBindfulRayQueryGraphics(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/rayQueryGraphics");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_RayQuery)) {
		Test_print(t, "Device lacks ray query, skipping graphics stage ray query tests");
		return;
	}

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping graphics stage ray query tests");
		return;
	}

	gfxtest::OwnedSHFile vertexFile(dev.alloc()), pixelFile(dev.alloc());

	if (
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", vertexFile.list) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_rayquery_ps.oiSH", pixelFile.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping graphics ray query tests");
		return;
	}

	const SHFile files[2] = { vertexFile.list, pixelFile.list };

	const U32 vertexId = gfxtest::entry(t, dev, files[0], "main");
	const U32 pixelId = gfxtest::entry(t, dev, files[1], "main");

	if(vertexId == U32_MAX || pixelId == U32_MAX) {
		Test_print(t, "No ray query entrypoint for this backend, skipping graphics ray query tests");
		return;
	}

	gfx::DescriptorHeap heap;
	gfx::DescriptorLayout layout;
	gfx::DescriptorTable table;
	gfx::PipelineLayout pipelineLayout;
	gfx::Pipeline pipeline;
	gfx::DeviceBuffer positions;
	Blas blas;
	Tlas tlas;
	gfx::RenderTexture target;
	gfx::CommandList commandList, emptyList;

	gfxtest::TableGuard tableGuard{ { &table } };

	//The same one triangle scene the other raytracing modules use

	const F32 triangle[12] = {
		0, 0, 0, 1,
		1, 0, 0, 1,
		0, 1, 0, 1
	};

	c::Buffer triData = Buffer_createRefConst(triangle, sizeof(triangle));

	if(!Test_assert(t, "createPositions", dev.createBufferData(
		EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None,
		"Ray query graphics positions", &triData, positions, nullptr, e_rr
	)))
		return;

	const BLASGeometry blasInfoGeometry = BLASGeometry_unindexed(ETextureFormatId_RGBA32f, 0, 16, positions.region());

	const BLASCreateInfo blasInfo = BLASCreateInfo_single(ERTASBuildFlags_None, &blasInfoGeometry);

	if(!Test_assert(t, "createBlas", dev.createBlas(blasInfo, "Ray query graphics BLAS", blas, e_rr)))
		return;

	const TLASInstance instance = {
		.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
		.data = {
			.instanceId24_mask8 = 0xFFu << 24,
			.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_Default << 24,
			.blasCpu = blas.handle()
		}
	};

	if(!Test_assert(t, "createTlas", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &instance, 1, "Ray query graphics TLAS", tlas, true, e_rr
	)))
		return;

	//Only the pixel shader owns a register, so the layout comes from that entry

	const U32 entryIds[1] = { pixelId };

	gfxtest::OwnedLayoutInfo layoutInfo(dev.alloc());

	if(!Test_assert(t, "detectLayout", dev.detectLayoutFromEntries(
		files[1], entryIds, 1, layoutInfo.list, EDescriptorLayoutFlags_None,
		(EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(
		layoutInfo.list, "Ray query graphics layout", layout, e_rr
	)))
		return;

	DescriptorHeapInfo heapInfo = { .maxAccelerationStructures = 1, .maxDescriptorTables = 1 };

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Ray query graphics heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Ray query graphics table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	const Descriptor tlasDesc = Descriptor_tlas(tlas.handle());

	Test_assert(t, "setTlas", table.setByName("scene", tlasDesc, 0, false, e_rr));

	if(!Test_assert(t, "targetCreate", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Ray query graphics target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	PipelineLayoutInfo pipelineLayoutInfo = { .bindings = layout.handle() };

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Ray query graphics pipeline layout", pipelineLayout, e_rr
	)))
		return;

	const PipelineGraphicsInfo pipelineInfo = {
		.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
		.attachmentCountExt = 1
	};

	if(!Test_assert(t, "pipelineCreate", dev.createGraphicsPipeline(
		pipelineInfo, files, 2, { { "main", 0 }, { "main", 1 } }, "Ray query graphics pipeline", pipeline,
		{}, &pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	//The TLAS is declared at the PIXEL stage, which is the whole point of the module: that is what puts a
	// graphics sync scope on an acceleration structure barrier

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scopeBlas", (Bool) scope);
		Test_assert(t, "updateBlas", scope.updateBlas(blas, e_rr));
		Test_assert(t, "scopeBlasEnd", scope.end(e_rr));
	}

	{
		gfx::CommandScope scope = commandList.scope({}, 2, {}, e_rr);
		Test_assert(t, "scopeTlas", (Bool) scope);
		Test_assert(t, "updateTlas", scope.updateTlas(tlas, e_rr));
		Test_assert(t, "scopeTlasEnd", scope.end(e_rr));
	}

	{
		gfx::CommandScope scope = commandList.scope(
			{ { .resource = tlas.handle(), .stage = EPipelineStage_Pixel } }, 3, {}, e_rr
		);

		Test_assert(t, "scope", (Bool) scope);
		Test_assert(t, "bindHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTable", scope.bindDescriptorTable(table, e_rr));

		{
			CommandRender render = scope.render(
				I32x2_zero, I32x2_create2(8, 8),
				{ { .image = target.handle(), .load = ELoadAttachmentType_Clear } }, nullptr, e_rr
			);

			Test_assert(t, "renderStart", (Bool) render);
			Test_assert(t, "viewportScissor", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));
			Test_assert(t, "bindPipeline", render.setGraphicsPipeline(pipeline, e_rr));
			Test_assert(t, "draw", render.drawUnindexed(3, 1, e_rr));
			Test_assert(t, "renderEnd", render.end(e_rr));
		}

		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (gfxtest::submitAndWait(t, dev, commandList))
		(void) gfxtest::checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
}
