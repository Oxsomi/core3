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

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_file.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/render_texture.h"
	#include "test_graphics_shared.h"
}}

using namespace oxc;
using namespace oxc::c;

static const U32 MeshShader_color = 0xFF3366FF;        //The constant color the flat pixel shader writes, packed

typedef Bool (*MeshShaderRecord)(gfx::CommandRender &render, Error *e_rr);

//Records one render to the cleared target. The command's result is returned separately, since a refused one
// also makes the rest of the recording fail.

static Bool MeshShader_record(
	gfx::CommandList &list, const gfx::RenderTexture &target, const gfx::Pipeline &pipeline,
	const gfx::DeviceBuffer *params, MeshShaderRecord record, Bool &recorded, Error *e_rr
) {

	recorded = false;

	if(!list.begin(true, e_rr))
		return false;

	gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);

	if(params && !scope.setPushDescriptors({ Descriptor_buffer(params->handle(), 0, 0, nullptr, 0) }, e_rr))
		return false;

	const AttachmentInfo color = { .image = target.handle(), .load = ELoadAttachmentType_Clear };
	gfx::CommandRender render = scope.render(I32x2_zero, I32x2_zero, { color }, nullptr, e_rr);

	if(!render || !render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr) || !render.setGraphicsPipeline(pipeline, e_rr))
		return false;

	recorded = record(render, e_rr);

	//Ended after a refusal as well, or the list can't be recorded again

	Error *endErr = recorded ? e_rr : nullptr;
	const Bool renderEnded = render.end(endErr);
	const Bool scopeEnded = scope.end(endErr);
	const Bool listEnded = list.end(endErr);
	return renderEnded && scopeEnded && listEnded;
}

static Bool MeshShader_dispatchOne(gfx::CommandRender &render, Error *e_rr) { return render.dispatchMesh(1, 1, 1, e_rr); }

extern "C" void Test_graphicsMeshShader(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Graphics/meshShader");

	gfx::Device dev = gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	const U32 features = EGraphicsFeatures_MeshShader | EGraphicsFeatures_DirectRendering;

	if((dev.info().capabilities.flags.features & features) != features) {
		Test_print(t, "Device lacks mesh shaders or direct rendering, skipping mesh shader tests");
		return;
	}

	gfxtest::OwnedSHFile mesh(t->alloc), task(t->alloc), payloadMesh(t->alloc), pixel(t->alloc), vertex(t->alloc);

	if (
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_mesh_ms.oiSH", mesh.list) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_mesh_as.oiSH", task.list) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_mesh_payload_ms.oiSH", payloadMesh.list) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH", pixel.list) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", vertex.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping mesh shader tests");
		return;
	}

	//The task shader gets its constant buffer as a push descriptor

	gfxtest::OwnedLayoutInfo layoutInfo(t->alloc), pushInfo(t->alloc);
	const U32 taskEntry = gfxtest::entry(t, dev, task.list, "main");

	const Bool detected = taskEntry != U32_MAX && dev.detectLayout(
		task.list, taskEntry, layoutInfo.list, nullptr, nullptr, { "params" }, &pushInfo.list,
		EDescriptorLayoutFlags_None, (EDetectDescriptorLayoutFlags) 0, e_rr
	);

	if(!Test_assert(t, "detectLayout", detected))
		return;

	gfx::DescriptorLayout pushLayout;
	const Bool pushLayoutCreated = dev.createDescriptorLayout(pushInfo.list, "Mesh push layout", pushLayout, e_rr);

	if(!Test_assert(t, "pushLayoutCreate", pushLayoutCreated))
		return;

	PipelineLayoutInfo taskLayoutInfo{};
	taskLayoutInfo.pushDescriptors = pushLayout.handle();

	gfx::PipelineLayout emptyLayout, taskLayout;
	const Bool emptyLayoutCreated = dev.createPipelineLayout({}, "Mesh layout", emptyLayout, e_rr);
	const Bool taskLayoutCreated = dev.createPipelineLayout(taskLayoutInfo, "Task layout", taskLayout, e_rr);

	if(!Test_assert(t, "emptyLayoutCreate", emptyLayoutCreated) || !Test_assert(t, "taskLayoutCreate", taskLayoutCreated))
		return;

	U32 paramsData[64] = { 1 };
	c::Buffer paramsRef = Buffer_createRefConst(paramsData, sizeof(paramsData));
	gfx::DeviceBuffer params;

	const Bool paramsCreated = dev.createBufferData(
		EDeviceBufferUsage_Uniform, EGraphicsResourceFlag_None, "Mesh params", &paramsRef, params, nullptr, e_rr
	);

	gfx::RenderTexture target;

	const Bool targetCreated = dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Mesh target", target, EMSAASamples_Off, nullptr, e_rr
	);

	gfx::CommandList list, emptyList;
	const Bool listCreated = dev.createCommandList(8 * KIBI, 128, 32, list, true, e_rr);
	const Bool emptyListCreated = dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr);

	if (
		!Test_assert(t, "paramsCreate", paramsCreated) || !Test_assert(t, "targetCreate", targetCreated) ||
		!Test_assert(t, "listCreate", listCreated) || !Test_assert(t, "emptyListCreate", emptyListCreated)
	)
		return;

	const Bool emptyRecorded = emptyList.begin(true, e_rr) && emptyList.end(e_rr);
	Test_assert(t, "emptyListRecord", emptyRecorded);

	//Pipelines, the OwnedSHFiles keep what these point to

	const SHFile files[] = { mesh.list, task.list, payloadMesh.list, pixel.list, vertex.list };
	const gfx::StageEntry meshStages[] = { { "main", 0 }, { "main", 3 } };
	const gfx::StageEntry taskStages[] = { { "main", 1 }, { "main", 2 }, { "main", 3 } };
	const gfx::StageEntry vertexStages[] = { { "main", 4 }, { "main", 3 } };
	const gfx::StageEntry mixedStages[] = { { "main", 4 }, { "main", 0 }, { "main", 3 } };
	const gfx::StageEntry taskOnlyStages[] = { { "main", 1 }, { "main", 3 } };

	const PipelineGraphicsInfo info = { .attachmentFormatsExt = { ETextureFormatId_RGBA8 }, .attachmentCountExt = 1 };

	const auto create = [&](
		const gfx::StageEntry *stages, U64 count, const gfx::PipelineLayout &layout, gfx::Pipeline &pipeline, Error *err
	) {
		return dev.createGraphicsPipelineSpan(info, files, 5, stages, count, "Mesh test pipeline", pipeline, {}, &layout, err);
	};

	gfx::Pipeline meshPipeline, taskPipeline, vertexPipeline, refused;
	const Bool meshCreated = create(meshStages, 2, emptyLayout, meshPipeline, e_rr);
	const Bool taskCreated = create(taskStages, 3, taskLayout, taskPipeline, e_rr);
	const Bool vertexCreated = create(vertexStages, 2, emptyLayout, vertexPipeline, e_rr);

	if (
		!Test_assert(t, "meshPipeline", meshCreated) || !Test_assert(t, "taskPipeline", taskCreated) ||
		!Test_assert(t, "vertexPipeline", vertexCreated)
	)
		return;

	Error err = Error_none();
	const Bool mixedCreated = create(mixedStages, 3, emptyLayout, refused, &err);

	Test_assert(t, "meshWithVertex",
		!mixedCreated && err.genericError == EGenericError_InvalidOperation && err.errorSubId == 25
	);

	err = Error_none();
	const Bool taskOnlyCreated = create(taskOnlyStages, 2, taskLayout, refused, &err);

	Test_assert(t, "taskOnly",
		!taskOnlyCreated && err.genericError == EGenericError_InvalidOperation && err.errorSubId == 26
	);

	//Only D3D12 refuses EPipelineFlags_CaptureISA on a mesh pipeline, and only the C call takes pipeline flags

	if(dev.api() == EGraphicsApi_Direct3D12) {

		gfx::OwnedList<ListPipelineStage> captureStages(t->alloc);
		ListSHFile captureFiles{};
		PipelineRef *capturePipeline = nullptr;
		Error captureErr = Error_none();

		const Bool captureListed =
			ListSHFile_createRefConst(files, 5, &captureFiles, e_rr) &&
			ListPipelineStage_resize(&captureStages.list, 2, t->alloc, e_rr);

		if(Test_assert(t, "captureIsaMeshSetup", captureListed)) {

			for(U64 i = 0; i < 2; ++i) {
				captureStages.list.ptrNonConst[i].shFileId = meshStages[i].fileId;
				captureStages.list.ptrNonConst[i].binaryId = dev.getFirstShaderEntry(files[meshStages[i].fileId], "main");
			}

			const c::CharString captureName = c::CharString_createRefCStrConst("Mesh capture pipeline");

			const Bool captureCreated = GraphicsDeviceRef_createPipelineGraphics(
				dev.handle(), &captureFiles, &captureStages.list, &info, &captureName, EPipelineFlags_CaptureISA,
				emptyLayout.handle(), &capturePipeline, &captureErr
			);

			Test_assert(t, "captureIsaMeshRefused",
				!captureCreated && captureErr.genericError == EGenericError_UnsupportedOperation && !captureErr.errorSubId
			);
		}

		RefPtr_dec(&capturePipeline);
	}

	//Drawing

	Bool recorded = false;
	const Bool meshRecorded = MeshShader_record(list, target, meshPipeline, nullptr, MeshShader_dispatchOne, recorded, e_rr);
	Test_assert(t, "meshRecord", meshRecorded);

	if(meshRecorded && gfxtest::submitAndWait(t, dev, list)) {
		const Bool meshDrawn = gfxtest::checkPixels(t, dev, emptyList, target.handle(), MeshShader_color);
		Test_assert(t, "meshDraw", meshDrawn);
	}

	const Bool taskRecorded = MeshShader_record(list, target, taskPipeline, &params, MeshShader_dispatchOne, recorded, e_rr);
	Test_assert(t, "taskRecord", taskRecorded);

	Bool taskTransition = false;

	for(U64 i = 0; i < list.data()->transitions.length; ++i) {
		const TransitionInternal transition = list.data()->transitions.ptr[i];
		taskTransition |= transition.resource == params.handle() && ((transition.stageMask >> EPipelineStage_TaskExt) & 1);
	}

	Test_assert(t, "taskTransition", taskTransition);

	TestShaderPixels pixels{};

	if (
		taskRecorded && gfxtest::submitAndWait(t, dev, list) &&
		gfxtest::pullPixels(t, dev, emptyList, target.handle(), pixels)
	) {

		U64 matching = 0;

		for(U64 i = 0; i < 64; ++i)
			matching += pixels.pixels[i] == (i % 8 < 4 ? MeshShader_color : 0);

		Test_assert(t, "taskDrawsLeftHalf", matching == 64);
	}

	//Recording

	const struct {
		const C8 *name;
		const gfx::Pipeline *pipeline;
		MeshShaderRecord record;
		EGenericError error;
		U32 errorSubId;
		U64 limit;
	} rows[] = {
		{
			"dispatchMeshNeedsMeshStage", &vertexPipeline, MeshShader_dispatchOne, EGenericError_InvalidOperation, 4, 0
		}, {
			"drawWithMeshStage", &meshPipeline,
			[](gfx::CommandRender &render, Error *e) -> Bool { return render.drawUnindexed(3, 1, e); },
			EGenericError_InvalidOperation, 3, 0
		}, {
			"tooManyGroups", &meshPipeline,
			[](gfx::CommandRender &render, Error *e) -> Bool { return render.dispatchMesh(1, 65536, 1, e); },
			EGenericError_OutOfBounds, 0, U16_MAX
		}, {
			"tooManyTotalGroups", &meshPipeline,
			[](gfx::CommandRender &render, Error *e) -> Bool { return render.dispatchMesh(2048, 2048, 2, e); },
			EGenericError_OutOfBounds, 0, 4 * MIBI
		}, {
			"mostTotalGroups", &meshPipeline,
			[](gfx::CommandRender &render, Error *e) -> Bool { return render.dispatchMesh(2048, 2048, 1, e); },
			EGenericError_None, 0, 0
		}, {
			"noGroups", &meshPipeline,
			[](gfx::CommandRender &render, Error *e) -> Bool { return render.dispatchMesh(0, 1, 1, e); },
			EGenericError_None, 0, 0
		}
	};

	for(const auto &row : rows) {

		err = Error_none();
		const Bool closed = MeshShader_record(list, target, *row.pipeline, nullptr, row.record, recorded, &err);
		const Bool accepted = row.error == EGenericError_None;

		Test_assert(t, row.name, recorded == accepted && (closed || !accepted) &&
			err.genericError == row.error && err.errorSubId == row.errorSubId && (!row.limit || err.paramValue1 == row.limit)
		);
	}
}
