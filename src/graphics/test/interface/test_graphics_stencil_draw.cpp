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
static constexpr U8 stencilDraw_zeroClear = 0xA5;

//The (0.2, 0.4, 0.6, 1) clear color the blend row draws against, as a little-endian RGBA8 word.
static constexpr U32 blendDraw_clear = 0xFF996633;

struct StencilDrawPull {
	U64 *matching;
	U8 expected;
};

static void Test_stencilDrawPull(void *resource, void *dataPtr, void *context) {

	(void) resource;

	const c::Buffer data = *(const c::Buffer*) dataPtr;
	const StencilDrawPull *pull = (const StencilDrawPull*) context;

	for(U64 i = 0; i < Buffer_length(data); ++i)
		*pull->matching += data.ptr[i] == pull->expected;
}

struct BlendDrawPull {
	U64 *matching;
	U32 expected;
};

static void Test_blendDrawPull(void *resource, void *dataPtr, void *context) {

	(void) resource;
	const c::Buffer data = *(const c::Buffer*) dataPtr;
	const BlendDrawPull *pull = (const BlendDrawPull*) context;
	const U32 *pixels = (const U32*) data.ptr;

	for(U64 i = 0; i < Buffer_length(data) / sizeof(U32); ++i)
		*pull->matching += pixels[i] == pull->expected;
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
		gfx::CommandList commandList;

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
			dev.createCommandList(
				KIBI, 32, 8, commandList, ECommandListFlags_AllowResize, e_rr
			) && commandList.begin(true, e_rr);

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
		StencilDrawPull pull = { &matching, stencilDraw_reference };

		const Bool pulled =
			stencil.pullRegion(0, 0, 0, 0, 0, 0, rows[i].plane, Test_stencilDrawPull, &pull, e_rr) &&
			dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);

		if(!Test_assert(t, "pull", pulled))
			continue;

		Test_assert(t, rows[i].name, matching == 8 * 8);

		//Zero rows on a fresh list: the backend has to emit the zero commands itself.

		gfx::CommandList zeroList;

		const Bool zeroCreated =
			dev.createCommandList(KIBI, 32, 8, zeroList, ECommandListFlags_AllowResize, e_rr) && zeroList.begin(true, e_rr);

		if(!Test_assert(t, "zeroList", zeroCreated))
			continue;

		const PipelineGraphicsInfo blendInfo = {
			.depthStencil = info.depthStencil,
			.blendState = {
				.enable = true,
				.renderTargetMask = 1,
				.writeMask = { EWriteMask_All },
				.attachments = { {
					.srcBlend = EBlend_BlendFactor, .dstBlend = EBlend_One,
					.srcBlendAlpha = EBlend_BlendFactor, .dstBlendAlpha = EBlend_One,
					.blendOp = EBlendOp_Add, .blendOpAlpha = EBlendOp_Add
				} }
			},
			.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
			.attachmentCountExt = 1,
			.depthFormatExt = rows[i].format
		};

		gfx::Pipeline blendPipeline;

		const Bool blendCreated = dev.createGraphicsPipeline(
			blendInfo, files, 2, { { "main", 0 }, { "main", 1 } }, "Stencil blend pipeline", blendPipeline, {},
			&layout, e_rr
		);

		if(!Test_assert(t, "blendPipeline", blendCreated))
			continue;

		const AttachmentInfo blendColor = {
			.image = target.textureRef(),
			.load = ELoadAttachmentType_Clear,
			.color = { .colorf = { 0.2f, 0.4f, 0.6f, 1.f } }
		};

		const DepthStencilAttachmentInfo zeroAttachment = {
			.image = stencil.textureRef(),
			.depthLoad = ELoadAttachmentType_Clear, .stencilLoad = ELoadAttachmentType_Clear,
			.clearStencil = stencilDraw_zeroClear
		};

		gfx::CommandScope zeroScope = zeroList.scope({}, 1, {}, e_rr);
		gfx::CommandRender zeroRender =
			zeroScope.render(I32x2_zero, I32x2_create2(8, 8), { blendColor }, &zeroAttachment, e_rr);

		const Bool zeroRecorded =
			zeroRender.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr) &&
			zeroRender.setGraphicsPipeline(blendPipeline, e_rr) &&
			zeroRender.setPushConstants(TestShaderPushData { .color = { 1.f, 0.5f, 0.25f, 1.f } }, e_rr) &&
			zeroRender.setStencil(0, e_rr) && zeroRender.setBlendConstants(F32x4_zero(), e_rr) &&
			zeroRender.drawUnindexed(3, 1, e_rr) && zeroRender.end(e_rr) &&
			zeroScope.end(e_rr) && zeroList.end(e_rr);

		if(!Test_assert(t, "zeroRecord", zeroRecorded) || !gfxtest::submitAndWait(t, dev, zeroList))
			continue;

		U64 zeroMatching = 0;
		StencilDrawPull zeroPull = { &zeroMatching, 0 };

		const Bool zeroPulled =
			stencil.pullRegion(0, 0, 0, 0, 0, 0, rows[i].plane, Test_stencilDrawPull, &zeroPull, e_rr) &&
			dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);

		if(!Test_assert(t, "zeroPull", zeroPulled))
			continue;

		Test_assert(t, "zeroStencil", zeroMatching == 8 * 8);

		U64 pixelMatching = 0;
		BlendDrawPull pixelPull = { &pixelMatching, blendDraw_clear };

		const Bool pixelsPulled =
			target.pullRegion(0, 0, 0, 0, 0, 0, Test_blendDrawPull, &pixelPull, e_rr) &&
			dev.submit({}, {}, 0, 0, e_rr) && dev.wait(e_rr);

		if(!Test_assert(t, "pixelPull", pixelsPulled))
			continue;

		Test_assert(t, "blendZero", pixelMatching == 8 * 8);
	}
}
