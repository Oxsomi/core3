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

#include "test_graphics_shared.hpp"

extern "C" void Test_graphicsPipelineSpans(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::c;
	using namespace oxc::gfx;

	Test_setModule(t, "GraphicsPipeline/spans");

	Device dev = Device::share(deviceRef);
	gfx::Pipeline pipeline;

	const PipelineGraphicsInfo info{};
	const SHFile file{};
	const StageEntry stage = { "main", 0 };

	//None of these get to the shader file

	static_assert(maxPipelineStages == 15);

	Error err = Error_none();
	const Bool tooMany = dev.createGraphicsPipeline(
		info, file, { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15" },
		"Too many stages", pipeline, {}, nullptr, &err
	);

	Test_assert(t, "tooManyStages", !tooMany && err.genericError == EGenericError_OutOfBounds && err.paramId == 2);

	err = Error_none();
	const Bool noFiles = dev.createGraphicsPipelineSpan(
		info, nullptr, 1, &stage, 1, "No files", pipeline, {}, nullptr, &err
	);

	Test_assert(t, "nullFiles", !noFiles && err.genericError == EGenericError_NullPointer && err.paramId == 1);

	err = Error_none();
	const Bool noStages = dev.createGraphicsPipelineSpan(
		info, &file, 1, nullptr, 1, "No stages", pipeline, {}, nullptr, &err
	);

	Test_assert(t, "nullStages", !noStages && err.genericError == EGenericError_NullPointer && err.paramId == 3);
}
