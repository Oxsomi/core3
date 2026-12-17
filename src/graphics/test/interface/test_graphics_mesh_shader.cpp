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

//graphics/test/interface/test_graphics_mesh_shader.cpp

//Graphics/meshShader: a mesh pipeline drawn with dispatchMesh, a task stage feeding its mesh stage a payload,
// and the refusals that keep the mesh family and input assembly from mixing.

//The shared helpers in terms of the handle types, as every converted module includes them.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_file.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/render_texture.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;

namespace {

	//The color test_bindful_flat_ps writes, exact in 8 bit UNORM, so pixels compare byte for byte.

	constexpr U32 meshColor = 0xFF3366FFu;

	//File slots in the list the module loads, so a stage list below reads as the stages it names.

	constexpr U16 meshFileMesh = 0;        //Mesh stage: one fullscreen triangle out of nothing
	constexpr U16 meshFileTask = 1;        //Task stage: launches one meshlet and hands it a payload
	constexpr U16 meshFilePayloadMesh = 2; //Mesh stage reading that payload: left half of the target
	constexpr U16 meshFilePixel = 3;       //Constant color, no registers
	constexpr U16 meshFileVertex = 4;      //Vertex stage, here for the mix refusal and nothing else
	constexpr U64 meshFileCount = 5;

	//What one refusal row records; the table pairs every call with the error it has to leave behind.

	typedef Bool (*MeshRefusalCall)(const struct MeshRows &rows, Error &err);

	struct MeshRefusalRow {
		const C8 *name;
		MeshRefusalCall call;
		EGenericError kind;
		U32 subId;
		U32 paramId;
		U64 limit;        //For the bounds rows only: the value the error has to name as the limit
	};

	//What the helpers share so a row stays one line: the device and its shader files, the empty layout, the
	// list to record into, the target to draw into, and the pipelines the recorded rows bind.

	struct MeshRows {
		Test *t;
		gfx::Device *dev;
		const SHFile *files;
		const gfx::PipelineLayout *layout;
		PipelineGraphicsInfo info;
		gfx::CommandList *commandList;
		gfx::RenderTexture *target;
		const gfx::Pipeline *meshPipeline;
		const gfx::Pipeline *vertexPipeline;
	};

	//A refusal's error: kind and sub id, and for the bounds rows the parameter and the limit it went past.

	Bool meshErrorIs(const Error &err, EGenericError kind, U32 subId) noexcept {
		return err.genericError == kind && err.errorSubId == subId;
	}

	Bool meshBoundsIs(const Error &err, U32 paramId, U64 limit) noexcept {
		return meshErrorIs(err, EGenericError_OutOfBounds, 0) && err.paramId == paramId && err.paramValue1 == limit;
	}

	//One graphics pipeline out of the files above: stageFiles names the file each stage lives in, in pipeline
	// order, and every stage is entered at "main". The layout declares nothing, so no descriptor is ever bound.

	Bool meshCreatePipeline(
		const MeshRows &rows, const U16 *stageFiles, U64 stageCount,
		const C8 *debugName, gfx::Pipeline &pipeline, Error &err
	) {

		for(U64 i = 0; i < stageCount; ++i)
			if(gfxtest::entry(rows.t, *rows.dev, rows.files[stageFiles[i]], "main") == U32_MAX)
				return false;

		gfx::StageEntry stages[8];

		for(U64 i = 0; i < stageCount; ++i)
			stages[i] = gfx::StageEntry{ "main", stageFiles[i] };

		return rows.dev->createGraphicsPipelineSpan(
			rows.info, rows.files, meshFileCount, stages, stageCount, debugName, pipeline, {}, rows.layout, &err
		);
	}

	//A scope with a cleared 8x8 render into the module's target and pipeline bound, the way the bindful fixed
	// module opens its passes: both handles have to outlive the recording, which is what a DrawPass holds.

	gfxtest::DrawPass meshOpenDraw(
		Test *t, gfx::CommandList &commandList, U32 scopeId, c::RefPtr *target, const gfx::Pipeline &pipeline
	) {

		Error *e_rr = &t->err;

		gfx::CommandScope scope = commandList.scope({}, scopeId, {}, e_rr);
		Bool ok = (Bool) scope;

		const AttachmentInfo color = { .image = target, .load = ELoadAttachmentType_Clear };

		gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, nullptr, e_rr);

		ok &= (Bool) render;
		ok &= render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr);
		ok &= render.setGraphicsPipeline(pipeline, e_rr);

		return gfxtest::DrawPass{
			static_cast<gfx::CommandScope&&>(scope), static_cast<gfx::CommandRender&&>(render), ok
		};
	}

	Bool meshCloseDraw(Test *t, gfxtest::DrawPass &pass, gfx::CommandList &commandList) {

		Error *e_rr = &t->err;
		Bool ok = Test_assert(t, "renderEnd", pass.render.end(e_rr));
		ok &= Test_assert(t, "scopeEnd", pass.scope.end(e_rr));
		return Test_assert(t, "end", commandList.end(e_rr)) && ok;
	}

	//One frame: cleared target, pipeline bound, dispatchMesh(x, y, z), submitted and waited for. The row itself
	// is the verdict, so the steps in between only have to say where they broke, which their assert names do.

	Bool meshDispatchFrame(const MeshRows &rows, const gfx::Pipeline &pipeline, U32 x, U32 y, U32 z) {

		if(!rows.commandList->begin(true, &rows.t->err))
			return false;

		gfxtest::DrawPass pass = meshOpenDraw(rows.t, *rows.commandList, 1, rows.target->handle(), pipeline);

		if(!(Bool) pass)
			return false;

		const Bool recorded = pass.render.dispatchMesh(x, y, z, &rows.t->err);
		return meshCloseDraw(rows.t, pass, *rows.commandList) && recorded &&
			gfxtest::submitAndWait(rows.t, *rows.dev, *rows.commandList);
	}

	//Closes a recording whose command was refused. None of this is checked: the refusal invalidated the
	// recording and CommandListRef_end() refuses to close one, which is why every refusal row begins afresh.

	void meshEndRefused(const MeshRows &rows, gfxtest::DrawPass &pass, Error &err) {
		(void) pass.render.end(&err);
		(void) pass.scope.end(&err);
		(void) rows.commandList->end(&err);
	}

	// -- The refusal rows ------------------------------------------------------

	//A mesh stage beside the stages it replaces: the pipeline can have one or the other, not both.

	Bool meshRefuseVertexWithMesh(const MeshRows &rows, Error &err) {
		static const U16 stageFiles[] = { meshFileVertex, meshFileMesh, meshFilePixel };
		gfx::Pipeline refused;
		return !meshCreatePipeline(rows, stageFiles, 3, "Mesh pipeline with a vertex stage", refused, err);
	}

	//A task stage with no mesh stage: its payload has nowhere to go.

	Bool meshRefuseTaskAlone(const MeshRows &rows, Error &err) {
		static const U16 stageFiles[] = { meshFileTask, meshFilePixel };
		gfx::Pipeline refused;
		return !meshCreatePipeline(rows, stageFiles, 2, "Task stage without a mesh stage", refused, err);
	}

	//dispatchMesh is a draw, so it belongs to a render pass and not to a bare scope.

	Bool meshRefuseOutsideRender(const MeshRows &rows, Error &err) {

		if(!rows.commandList->begin(true, &err))
			return false;

		gfx::CommandScope scope = rows.commandList->scope({}, 1, {}, &err);
		const Bool refused = !CommandListRef_dispatchMesh(scope.raw(), 1, 1, 1, &err);

		(void) scope.end(&err);
		(void) rows.commandList->end(&err);
		return refused;
	}

	//The pipeline decides which call fits it, so dispatchMesh on a pipeline with a vertex stage is refused.

	Bool meshRefuseMeshOnVertexPipeline(const MeshRows &rows, Error &err) {

		if(!rows.commandList->begin(true, &err))
			return false;

		gfxtest::DrawPass pass =
			meshOpenDraw(rows.t, *rows.commandList, 1, rows.target->handle(), *rows.vertexPipeline);

		const Bool refused = !(Bool) pass || !pass.render.dispatchMesh(1, 1, 1, &err);

		meshEndRefused(rows, pass, err);
		return refused;
	}

	//And the other way round: a mesh pipeline is not drawn with a vertex count.

	Bool meshRefuseDrawOnMeshPipeline(const MeshRows &rows, Error &err) {

		if(!rows.commandList->begin(true, &err))
			return false;

		gfxtest::DrawPass pass =
			meshOpenDraw(rows.t, *rows.commandList, 1, rows.target->handle(), *rows.meshPipeline);

		const Bool refused = !(Bool) pass || !pass.render.drawUnindexed(3, 1, &err);

		meshEndRefused(rows, pass, err);
		return refused;
	}

	//One axis past what a mesh dispatch can carry.

	Bool meshRefuseGroupsTooMany(const MeshRows &rows, Error &err) {

		if(!rows.commandList->begin(true, &err))
			return false;

		gfxtest::DrawPass pass =
			meshOpenDraw(rows.t, *rows.commandList, 1, rows.target->handle(), *rows.meshPipeline);

		const Bool refused = !(Bool) pass || !pass.render.dispatchMesh(65536, 1, 1, &err);

		meshEndRefused(rows, pass, err);
		return refused;
	}

	//Every axis inside that limit but too much work in total.

	Bool meshRefuseTotalTooMany(const MeshRows &rows, Error &err) {

		if(!rows.commandList->begin(true, &err))
			return false;

		gfxtest::DrawPass pass =
			meshOpenDraw(rows.t, *rows.commandList, 1, rows.target->handle(), *rows.meshPipeline);

		const Bool refused = !(Bool) pass || !pass.render.dispatchMesh(2048, 2048, 2, &err);

		meshEndRefused(rows, pass, err);
		return refused;
	}

	//The one row of the table that has to be accepted: exactly the total limit, recorded and then dropped
	// without submitting, since 4 Mi of meshlets is not a frame worth waiting for.

	Bool meshAcceptExactTotal(const MeshRows &rows, Error &err) {

		if(!rows.commandList->begin(true, &err))
			return false;

		gfxtest::DrawPass pass =
			meshOpenDraw(rows.t, *rows.commandList, 1, rows.target->handle(), *rows.meshPipeline);

		const Bool recorded = (Bool) pass && pass.render.dispatchMesh(2048, 2048, 1, &err);

		return recorded && pass.render.end(&err) && pass.scope.end(&err) && rows.commandList->end(&err);
	}

	static const MeshRefusalRow meshRefusalRows[] = {

		{ "meshVertexMix", meshRefuseVertexWithMesh, EGenericError_InvalidOperation, 25, 0, 0 },
		{ "taskAlone", meshRefuseTaskAlone, EGenericError_InvalidOperation, 26, 0, 0 },
		{ "outsideRender", meshRefuseOutsideRender, EGenericError_InvalidOperation, 0, 0, 0 },
		{ "meshOnVertexPipeline", meshRefuseMeshOnVertexPipeline, EGenericError_InvalidOperation, 4, 0, 0 },
		{ "drawOnMeshPipeline", meshRefuseDrawOnMeshPipeline, EGenericError_InvalidOperation, 3, 0, 0 },
		{ "groupsTooMany", meshRefuseGroupsTooMany, EGenericError_OutOfBounds, 0, 1, 65535 },
		{ "totalTooMany", meshRefuseTotalTooMany, EGenericError_OutOfBounds, 0, 1, 4 * MIBI },
		{ "exactTotal", meshAcceptExactTotal, EGenericError_None, 0, 0, 0 }
	};
}

extern "C" void Test_graphicsMeshShader(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Graphics/meshShader");

	gfx::Device dev = gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_MeshShader)) {
		Test_print(t, "Device lacks mesh shaders, skipping mesh shader tests");
		return;
	}

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping mesh shader tests");
		return;
	}

	static const C8 *shaderPaths[] = {
		"//OxC3_gtest/test_shaders/test_mesh_ms.oiSH",            //0: one fullscreen triangle, no inputs
		"//OxC3_gtest/test_shaders/test_mesh_as.oiSH",            //1: one meshlet, launched with a payload
		"//OxC3_gtest/test_shaders/test_mesh_payload_ms.oiSH",    //2: the quad that payload selects
		"//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH",    //3: constant color, no registers
		"//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH"     //4: vertex stage, for the mix refusal
	};

	//One guard for the set rather than one OwnedSHFile per file, as in the fixed function module.

	SHFile files[meshFileCount] = {};

	struct FileGuard {
		SHFile (&files)[meshFileCount];
		const Allocator *alloc;

		~FileGuard() {
			for(U64 i = 0; i < meshFileCount; ++i)
				SHFile_free(&files[i], alloc);
		}
	} fileGuard{ files, dev.alloc() };

	Bool loadedAll = true;

	for(U64 i = 0; i < meshFileCount; ++i)
		loadedAll &= gfxtest::loadFile(t, shaderPaths[i], files[i]);

	if(!loadedAll) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping mesh shader tests");
		return;
	}

	gfx::PipelineLayout pipelineLayout;
	gfx::RenderTexture target;
	gfx::Pipeline meshPipeline, taskPipeline, vertexPipeline;
	gfx::CommandList commandList, emptyList;
	gfx::DeviceBuffer stageBuffer;

	//A layout that declares nothing: a mesh pipeline reads no descriptor, so nothing here binds one.

	const PipelineLayoutInfo pipelineLayoutInfo{};

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Mesh shader pipeline layout", pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "targetCreate", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Mesh shader target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	const PipelineGraphicsInfo flatInfo = {
		.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
		.attachmentCountExt = 1
	};

	const MeshRows rows { t, &dev, files, &pipelineLayout, flatInfo, &commandList, &target, &meshPipeline,
		&vertexPipeline };

	if(!Test_assert(t, "listCreate", dev.createCommandList(8 * KIBI, 128, 32, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	//The two pipelines: mesh and pixel, then task, mesh and pixel. Both are refused above if the stages do not
	// fit together, so a created pipeline here is the recorder's and the backend's say so.

	{
		static const U16 stageFiles[] = { meshFileMesh, meshFilePixel };
		Test_assert(t, "meshPipeline", meshCreatePipeline(rows, stageFiles, 2, "Mesh pipeline", meshPipeline, t->err));
	}

	{
		static const U16 stageFiles[] = { meshFileTask, meshFilePayloadMesh, meshFilePixel };
		Test_assert(
			t, "taskPipeline",
			meshCreatePipeline(rows, stageFiles, 3, "Task and mesh pipeline", taskPipeline, t->err)
		);
	}

	//A plain vertex pipeline, so the refusal below has a pipeline that is NOT a mesh one to bind.

	{
		static const U16 stageFiles[] = { meshFileVertex, meshFilePixel };
		Test_assert(
			t, "vertexPipeline",
			meshCreatePipeline(rows, stageFiles, 2, "Vertex pipeline", vertexPipeline, t->err)
		);
	}

	//One meshlet covering the target: every pixel of the 8x8 comes out of the mesh stage's triangle.

	Test_assert(
		t, "meshDraw", meshDispatchFrame(rows, meshPipeline, 1, 1, 1) &&
			gfxtest::checkPixels(t, dev, emptyList, target.handle(), meshColor)
	);

	//The task pipeline draws the LEFT half only, which is what the payload decides: half == 1 when the task
	// stage's payload arrived, and the whole target when it did not. A payload that got lost fails here.

	if(meshDispatchFrame(rows, taskPipeline, 1, 1, 1)) {

		TestShaderPixels pixels{};
		U32 matching = 0;

		if(gfxtest::pullPixels(t, dev, emptyList, target.handle(), pixels)) {
			for(U64 i = 0; i < 64; ++i)
				matching += pixels.pixels[i] == ((i & 7) < 4 ? meshColor : 0u);
		}

		Test_assert(t, "taskDraw", matching == 64);
	}

	//A buffer the scope hands to the mesh stage: the one place a mesh stage shows up outside a pipeline, in a
	// transition. An unmapped stage here is a barrier the backend would have to guess at.

	if(Test_assert(t, "bufferCreate", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, "Mesh stage buffer", 256, stageBuffer,
		nullptr, e_rr
	))) {

		const Transition meshTransition = { .resource = stageBuffer.handle(), .stage = EPipelineStage_MeshExt };

		Test_assert(t, "beginTransition", commandList.begin(true, e_rr));

		{
			gfx::CommandScope scope = commandList.scope({ meshTransition }, 1, {}, e_rr);
			Bool ok = (Bool) scope;

			const AttachmentInfo color = { .image = target.handle(), .load = ELoadAttachmentType_Clear };

			gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, nullptr, e_rr);

			ok &= (Bool) render;
			ok &= render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr);
			ok &= render.setGraphicsPipeline(taskPipeline, e_rr);
			ok &= render.dispatchMesh(1, 1, 1, e_rr);
			ok &= render.end(e_rr);
			ok &= scope.end(e_rr);
			ok &= commandList.end(e_rr);

			Test_assert(t, "meshStageTransition", ok && gfxtest::submitAndWait(t, dev, commandList));
		}
	}

	//A zero on any axis records nothing at all, and is still not an error.

	Test_assert(t, "beginZeroGroups", commandList.begin(true, e_rr));

	{
		gfxtest::DrawPass pass = meshOpenDraw(t, commandList, 1, target.handle(), meshPipeline);

		if(pass) {
			Test_assert(t, "zeroGroups", pass.render.dispatchMesh(0, 1, 1, e_rr));
			(void) meshCloseDraw(t, pass, commandList);
		}
	}

	//The refusals, one fresh recording each: a refused command invalidates the recording it landed in.

	for(const MeshRefusalRow &row : meshRefusalRows) {

		Error err = Error_none();
		const Bool refused = row.call(rows, err);

		const Bool matched = row.kind == EGenericError_None ?
			refused && err.genericError == EGenericError_None :
			refused && (row.limit ? meshBoundsIs(err, row.paramId, row.limit) : meshErrorIs(err, row.kind, row.subId));

		Test_assert(t, row.name, matched);
	}
}
