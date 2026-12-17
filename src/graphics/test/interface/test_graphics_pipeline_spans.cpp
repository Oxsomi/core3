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

//graphics/test/interface/test_graphics_pipeline_spans.cpp
//The graphics pipeline factories' argument guards: overlong and null arguments refused, working calls kept.

#include "test_graphics_shared.hpp"

extern "C" void Test_graphicsPipelineSpans(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	c::Error *e_rr = &t->err;

	c::Test_setModule(t, "GraphicsPipeline/spans");

	Device dev = Device::share(deviceRef);

	OwnedSHFile vertexFile(dev.alloc()), pixelFile(dev.alloc());

	if (
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", vertexFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH", pixelFile.list)
	) {
		c::Test_print(t, "Test shaders unavailable (built without shader compiler), skipping pipeline span tests");
		return;
	}

	const c::PipelineGraphicsInfo info = {
		.attachmentFormatsExt = { c::ETextureFormatId_RGBA8 },
		.attachmentCountExt = 1
	};

	//One valid entry, then enough failing ones to pass maxPipelineStages: the bound refuses the whole list
	// before any entry resolves.

	const std::initializer_list<const c::C8*> overlongEntries = {
		"main", "missing", "missing", "missing", "missing", "missing", "missing", "missing",
		"missing", "missing", "missing", "missing", "missing", "missing", "missing", "missing"
	};

	Pipeline overlongPipeline;
	c::Error overlongError = c::Error_none();

	Test_assert(
		t, "overlongSingleFile", overlongEntries.size() == maxPipelineStages + 1 &&
		!dev.createGraphicsPipeline(
			info, vertexFile.list, overlongEntries, "Pipeline spans overlong", overlongPipeline, {}, nullptr,
			&overlongError
		) && overlongError.genericError == c::EGenericError_OutOfBounds && overlongError.paramId == 2 &&
		overlongError.paramValue0 == maxPipelineStages + 1 && overlongError.paramValue1 == maxPipelineStages
	);

	//The span shape is where the public overloads land, so its null refusals are reached through it: a null
	// pointer that travels with a non zero count is refused before anything is allocated or resolved.

	const StageEntry oneStage[] = { { "main", 0 } };

	c::Error nullFilesError = c::Error_none();
	Pipeline nullFilesPipeline;

	Test_assert(
		t, "nullFiles", !dev.createGraphicsPipelineSpan(
			info, nullptr, 1, oneStage, 1, "Pipeline spans null files", nullFilesPipeline, {}, nullptr,
			&nullFilesError
		) && nullFilesError.genericError == c::EGenericError_NullPointer && nullFilesError.paramId == 1
	);

	c::Error nullStagesError = c::Error_none();
	Pipeline nullStagesPipeline;

	Test_assert(
		t, "nullStages", !dev.createGraphicsPipelineSpan(
			info, &vertexFile.list, 1, nullptr, 1, "Pipeline spans null stages", nullStagesPipeline, {}, nullptr,
			&nullStagesError
		) && nullStagesError.genericError == c::EGenericError_NullPointer && nullStagesError.paramId == 3
	);

	//Controls: the calls that work keep working, one file and the span over two files.

	const c::SHFile files[2] = { vertexFile.list, pixelFile.list };

	Pipeline singleFilePipeline, multiFilePipeline;

	Test_assert(
		t, "singleFile", dev.createGraphicsPipeline(
			info, vertexFile.list, { "main" }, "Pipeline spans single file", singleFilePipeline, {}, nullptr, e_rr
		) && singleFilePipeline.data()
	);

	Test_assert(
		t, "multiFile", dev.createGraphicsPipeline(
			info, files, 2, { { "main", 0 }, { "main", 1 } }, "Pipeline spans multi file", multiFilePipeline, {},
			nullptr, e_rr
		) && multiFilePipeline.data()
	);
}
