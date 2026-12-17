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

//graphics/test/interface/test_graphics_readonly_draw.cpp
//
//The record-time refusal of a draw that writes an aspect the render pass marked read-only. depthReadOnly
// refuses a pipeline that writes depth, stencilReadOnly one that writes stencil, and a pipeline that only
// tests depth still draws. The backends differ in who enforces this (D3D12 through the DSV read-only flags,
// Vulkan not at all), so the generic layer refuses.

//The shared helpers in terms of the handle types. Both C++ headers come BEFORE the block below: a
// standard header included after the C headers landed in oxc::c finds its guard already tripped.

#include "test_graphics_shared.hpp"

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/string_base.h"
	#include "types/container/buffer.h"
	#include "types/container/memory_stream.h"
	#include "types/container/texture_format.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_file.h"
	#include "platforms/file.h"
	#include "platforms/logx.h"
	#include "platforms/platform.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/depth_stencil.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/texture.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;

namespace {

	//The refusal the read-only flags raise; each carries its own subId so a test can tell them apart.

	Bool readOnlyErrorIs(const Error &err, U32 subId) noexcept {
		return err.genericError == EGenericError_InvalidState && err.paramId == 0 && err.errorSubId == subId;
	}

}

extern "C" void Test_graphicsReadOnlyDraw(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "CommandList/readOnlyDraw");

	gfx::Device dev = gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	if(!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping read-only draw tests");
		return;
	}

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping read-only draw tests");
		return;
	}

	const Allocator *alloc = dev.alloc();

	//One shared file list all pipelines pick their stages from by slot; the pixel shader reads its color from
	// a push constant, so the layout has to declare it.

	static const C8 *shaderPaths[] = {
		"//OxC3_gtest/test_shaders/test_draw_vs.oiSH",
		"//OxC3_gtest/test_shaders/test_draw_ps.oiSH"
	};

	//An SHFile has no handle of its own, so the whole set gets one guard that frees on every exit path.

	struct OwnedFiles {
		SHFile files[2] = {};
		const Allocator *alloc;

		explicit OwnedFiles(const Allocator *a) : alloc(a) {}

		~OwnedFiles() {
			for(U64 i = 0; i < 2; ++i)
				SHFile_free(&files[i], alloc);
		}
	} owned(alloc);

	SHFile *files = owned.files;

	for(U64 i = 0; i < 2; ++i)
		if(!gfxtest::loadFile(t, shaderPaths[i], files[i])) {
			Test_print(t, "Test shaders unavailable (built without shader compiler), skipping read-only draw tests");
			return;
		}

	gfx::RenderTexture target;
	gfx::DepthStencil depth, stencilDepth;
	gfx::PipelineLayout pushLayout;
	gfx::Pipeline depthWritePipeline, stencilWritePipeline, depthTestPipeline;
	gfx::CommandList commandList;

	Test_assert(t, "createTarget", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "ReadOnly target", target,
		EMSAASamples_Off, nullptr, e_rr
	));

	Test_assert(t, "createDepth", dev.createDepthStencil(
		8, 8, EDepthStencilFormat_D32, false, "ReadOnly depth", depth, EMSAASamples_Off, e_rr
	));

	//The stencil refusal needs a depth that actually carries stencil. S8X24Ext (stencil only) is used rather
	// than a combined D32S8: the Vulkan backend fills the dynamic rendering info's depth and stencil attachment
	// formats inconsistently for combined formats, which trips a pre-existing VUID the refusal never reaches.
	//A stencil-only adapter is not required, so its absence skips the stencil case rather than failing it.

	const Bool hasStencil = GraphicsDeviceInfo_supportsDepthStencilFormat(
		&dev.info(), EDepthStencilFormat_S8X24Ext
	);

	if(hasStencil)
		Test_assert(t, "createStencilDepth", dev.createDepthStencil(
			8, 8, EDepthStencilFormat_S8X24Ext, false, "ReadOnly stencil depth", stencilDepth,
			EMSAASamples_Off, e_rr
		));

	const U32 psEntry = gfxtest::entry(t, dev, files[1], "main");

	if(!gfxtest::pushConstantLayout(t, dev, files[1], psEntry, pushLayout))
		return;

	//Designators must appear in declaration order in C++, which is not the order these were written in.

	const PipelineGraphicsInfo flatInfo = { .attachmentFormatsExt = { ETextureFormatId_RGBA8 }, .attachmentCountExt = 1 };

	PipelineGraphicsInfo depthWriteInfo = flatInfo;
	depthWriteInfo.depthFormatExt = EDepthStencilFormat_D32;
	depthWriteInfo.depthStencil = { .flags = EDepthStencilFlags_DepthWrite, .depthCompare = ECompareOp_Gt };

	PipelineGraphicsInfo stencilWriteInfo = flatInfo;
	stencilWriteInfo.depthFormatExt = EDepthStencilFormat_S8X24Ext;
	stencilWriteInfo.depthStencil = { .flags = EDepthStencilFlags_StencilTest, .stencilCompare = ECompareOp_Always,
		.stencilFail = EStencilOp_Replace, .stencilPass = EStencilOp_Keep, .stencilDepthFail = EStencilOp_Keep,
		.stencilWriteMask = 0xFF, .stencilReadMask = 0xFF };

	PipelineGraphicsInfo depthTestInfo = flatInfo;
	depthTestInfo.depthFormatExt = EDepthStencilFormat_D32;
	depthTestInfo.depthStencil = { .flags = EDepthStencilFlags_DepthTest, .depthCompare = ECompareOp_Gt };

	const Bool madeDepthWrite = dev.createGraphicsPipeline(depthWriteInfo, files, 2, { { "main", 0 }, { "main", 1 } },
		"ReadOnly depth write", depthWritePipeline, {}, &pushLayout, e_rr);
	const Bool madeStencilWrite = dev.createGraphicsPipeline(stencilWriteInfo, files, 2, { { "main", 0 }, { "main", 1 } },
		"ReadOnly stencil write", stencilWritePipeline, {}, &pushLayout, e_rr);
	const Bool madeDepthTest = dev.createGraphicsPipeline(depthTestInfo, files, 2, { { "main", 0 }, { "main", 1 } },
		"ReadOnly depth test", depthTestPipeline, {}, &pushLayout, e_rr);

	Test_assert(t, "createDepthWritePipeline", madeDepthWrite);
	Test_assert(t, "createStencilWritePipeline", madeStencilWrite);
	Test_assert(t, "createDepthTestPipeline", madeDepthTest);

	if(!target || !depth || !madeDepthWrite || !madeStencilWrite || !madeDepthTest)
		return;

	Test_assert(t, "createList", dev.createCommandList(8 * KIBI, 128, 32, commandList, true, e_rr));

	//One shared render records a draw through the given pipeline into a read-only depth attachment and
	// returns whether the draw was recorded. The refusals below are one table entry each; the depth-test row
	// expects the draw to be recorded, not refused.

	const AttachmentInfo color = { .image = target.textureRef(), .load = ELoadAttachmentType_Clear };

	const DepthStencilAttachmentInfo depthReadOnlyAttach = {
		.image = depth.textureRef(), .depthLoad = ELoadAttachmentType_Preserve, .depthReadOnly = true
	};

	//Only built when the adapter has a stencil-only depth, so textureRef is never read off an empty handle.

	DepthStencilAttachmentInfo stencilReadOnlyAttach{};

	if(hasStencil)
		stencilReadOnlyAttach = {
			.image = stencilDepth.textureRef(), .depthLoad = ELoadAttachmentType_Preserve,
			.stencilLoad = ELoadAttachmentType_Preserve, .stencilReadOnly = true
		};

	auto drawInto = [&](gfx::Pipeline pipeline, const DepthStencilAttachmentInfo &attach, Error *err) {

		gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, &attach, e_rr);

		Test_assert(t, "drawViewport", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));
		Test_assert(t, "drawBind", render.setGraphicsPipeline(pipeline, e_rr));
		Test_assert(t, "drawPush", render.setPushConstants(TestShaderPushData{ .color = { 1, 0, 0, 1 } }, e_rr));

		const Bool drawn = render.drawUnindexed(3, 1, err);

		render.end(e_rr);
		scope.end(e_rr);
		return drawn;
	};

	//One table entry per refusal; the stencil row is skipped when the adapter has no stencil-only depth.

	const struct { const C8 *name; gfx::Pipeline pipeline; U32 subId; } refused[] = {
		{ "refuseDepthWrite", depthWritePipeline, 10 },
		{ "refuseStencilWrite", stencilWritePipeline, 11 }
	};

	for(const auto &r : refused) {
		const Bool stencil = r.subId == 11;

		if(stencil && !(hasStencil && stencilDepth))
			continue;

		Test_assert(t, "beginRefuse", commandList.begin(true, e_rr));

		Error err = Error_none();
		const Bool drawn = drawInto(r.pipeline, stencil ? stencilReadOnlyAttach : depthReadOnlyAttach, &err);

		Test_assert(t, r.name, !drawn && readOnlyErrorIs(err, r.subId));
		Test_assert(t, "endRefuse", commandList.end(e_rr));
	}

	//A depth-test-only pipeline is not refused: it cannot write depth, so depthReadOnly leaves it drawable.

	Test_assert(t, "beginAccept", commandList.begin(true, e_rr));
	Test_assert(t, "acceptDraw", drawInto(depthTestPipeline, depthReadOnlyAttach, e_rr));
	Test_assert(t, "endAccept", commandList.end(e_rr));
}
