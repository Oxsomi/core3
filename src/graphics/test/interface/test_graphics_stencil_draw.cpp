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

//graphics/test/interface/test_graphics_stencil_draw.cpp

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;

static constexpr U8 stencilDraw_reference = 0x5A;

static void Test_stencilDrawPull(void *resource, void *dataPtr, void *context) {

	(void) resource;

	const c::Buffer data = *(const c::Buffer*) dataPtr;
	U64 *matching = (U64*) context;

	for(U64 i = 0; i < Buffer_length(data); ++i)
		*matching += data.ptr[i] == stencilDraw_reference;
}

extern "C" void Test_graphicsStencilDraw(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "CommandList/stencilDraw");

	gfx::Device dev = gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping stencil draw tests");
		return;
	}

	gfxtest::OwnedSHFile vs(dev.alloc()), ps(dev.alloc());

	if (
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_draw_vs.oiSH", vs.list) ||
		!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_draw_ps.oiSH", ps.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping stencil draw tests");
		return;
	}

	const SHFile files[2] = { vs.list, ps.list };
	gfx::PipelineLayout layout;

	if(!gfxtest::pushConstantLayout(t, dev, files[1], gfxtest::entry(t, dev, files[1], "main"), layout))
		return;

	const struct { const C8 *name; EDepthStencilFormat format; U8 plane; } rows[] = {
		{ "D24S8", EDepthStencilFormat_D24S8Ext, 1 },
		{ "D32S8X24", EDepthStencilFormat_D32S8X24Ext, 1 },
		{ "S8X24", EDepthStencilFormat_S8X24Ext, 0 }
	};

	gfx::RenderTexture target;

	if(!Test_assert(t, "createTarget", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
		"Stencil draw target", target, EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	const AttachmentInfo color = { .image = target.textureRef(), .load = ELoadAttachmentType_Clear };

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		if(!GraphicsDeviceInfo_supportsDepthStencilFormat(&dev.info(), rows[i].format))
			continue;

		gfx::DepthStencil stencil;
		gfx::Pipeline pipeline;
		gfx::CommandList commandList, emptyList;

		const PipelineGraphicsInfo info = {
			.depthStencil = {
				.flags = EDepthStencilFlags_StencilTest,
				.stencilCompare = ECompareOp_Always,
				.stencilPass = EStencilOp_Replace,
				.stencilWriteMask = 0xFF
			},
			.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
			.attachmentCountExt = 1,
			.depthFormatExt = rows[i].format
		};

		const Bool created =
			dev.createDepthStencil(8, 8, rows[i].format, false, "Stencil draw", stencil, EMSAASamples_Off, e_rr) &&
			dev.createGraphicsPipeline(
				info, files, 2, { { "main", 0 }, { "main", 1 } }, "Stencil draw pipeline", pipeline, {}, &layout, e_rr
			) &&
			dev.createCommandList(KIBI, 32, 8, commandList, true, e_rr) &&
			dev.createCommandList(KIBI, 32, 8, emptyList, true, e_rr) &&
			emptyList.begin(true, e_rr) && emptyList.end(e_rr) && commandList.begin(true, e_rr);

		if(!Test_assert(t, "setup", created))
			continue;

		const DepthStencilAttachmentInfo attachment = {
			.image = stencil.textureRef(),
			.depthLoad = ELoadAttachmentType_Clear, .stencilLoad = ELoadAttachmentType_Clear
		};

		gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, &attachment, e_rr);

		const Bool recorded =
			render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr) && render.setGraphicsPipeline(pipeline, e_rr) &&
			render.setPushConstants(TestShaderPushData{}, e_rr) && render.setStencil(stencilDraw_reference, e_rr) &&
			render.drawUnindexed(3, 1, e_rr) && render.end(e_rr) && scope.end(e_rr) && commandList.end(e_rr);

		if(!Test_assert(t, "record", recorded) || !gfxtest::submitAndWait(t, dev, commandList))
			continue;

		U64 matching = 0;

		const Bool pulled = stencil.pullRegion(0, 0, 0, 0, 0, 0, rows[i].plane, Test_stencilDrawPull, &matching, e_rr);

		if(Test_assert(t, "pull", pulled) && gfxtest::submitAndWait(t, dev, emptyList))
			Test_assert(t, rows[i].name, matching == 8 * 8);
	}
}
