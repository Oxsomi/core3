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

//graphics/test/interface/test_graphics_video_frame.cpp
//Video/frame: 4:2:0 frames (R8 luma, RG8 chroma) drawn through the video shaders, checked against the published coefficients.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/math/color.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_file.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/descriptor_heap.h"
	#include "graphics/generic/descriptor_layout.h"
	#include "graphics/generic/descriptor_table.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/sampler.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc::gfx;
using namespace oxc::c;
using namespace oxc::gfxtest;

namespace {

	constexpr U32 targetWidth = 8, targetHeight = 8, chromaWidth = targetWidth / 2, chromaHeight = targetHeight / 2;
	constexpr U32 oddWidth = 7, oddHeight = 5, oddChromaWidth = (oddWidth + 1) / 2, oddChromaHeight = (oddHeight + 1) / 2;
	constexpr U32 comboCount = (U32) EColorMatrix_Count * (U32) EColorRange_Count;

	const U8 frameUv[chromaHeight * chromaWidth * 2] = {
		128, 240, 96, 240, 240, 240, 160, 240, 128, 208, 96, 208, 240, 208, 160, 208,
		128, 128, 144, 112, 240, 96, 160, 96, 112, 144, 128, 136, 240, 32, 160, 32
	};

	const U8 oddUv[oddChromaHeight * oddChromaWidth * 2] = {
		128, 240, 96, 240, 240, 240, 160, 240, 128, 128, 144, 112, 112, 144, 128, 136,
		128, 32, 96, 32, 240, 32, 160, 32
	};

	struct VideoCombo { U32 matrix; U32 range; const C8 *name; };

	const VideoCombo combos[comboCount] = {
		{ (U32) EColorMatrix_BT601, (U32) EColorRange_Limited, "bt601Limited" },
		{ (U32) EColorMatrix_BT601, (U32) EColorRange_Full, "bt601Full" },
		{ (U32) EColorMatrix_BT709, (U32) EColorRange_Limited, "bt709Limited" },
		{ (U32) EColorMatrix_BT709, (U32) EColorRange_Full, "bt709Full" }
	};

	struct VideoFrameData {
		U32 width, height, chromaWidth, chromaHeight;
		Bool gradient;
		const U8 *uv;
		U32 firstCombo, comboCount, firstRow;
	};

	const VideoFrameData frames[2] = {
		{ targetWidth, targetHeight, chromaWidth, chromaHeight, false, frameUv, 0, 4, 0 },
		{ oddWidth, oddHeight, oddChromaWidth, oddChromaHeight, true, oddUv, 2, 1, comboCount }
	};

	U8 refLuma(const VideoFrameData &frame, U32 x, U32 y) {
		return frame.gradient ? (U8) (64 + 8 * (x + y)) : (U8) (y < frame.height / 2 ? 64 : 192);
	}

	U8 refCode(F64 value) {
		return value < 0.0 ? 0 : value > 255.0 ? 255 : (U8) (value + 0.5);
	}

	U32 channelDiff(U32 a, U32 b) {
		return a > b ? a - b : b - a;
	}

	constexpr U32 channelTolerance = 1;

	struct VideoFramePush { U32 matrix; U32 range; U32 pad0; U32 pad1; };

	Bool makeFrameTextures(
		Device &dev,
		const VideoFrameData &f,
		oxc::gfx::DeviceTexture &yTex,
		oxc::gfx::DeviceTexture &uvTex,
		Error *e_rr
	) {
		U8 lumaBytes[targetWidth * targetHeight];

		for(U32 i = 0; i < f.width * f.height; ++i)
			lumaBytes[i] = refLuma(f, i % f.width, i / f.width);

		Buffer yRef = Buffer_createRefConst(lumaBytes, f.width * f.height);
		Buffer uvRef = Buffer_createRefConst(f.uv, f.chromaWidth * f.chromaHeight * 2);

		const Bool yOk = dev.createTexture(ETextureType_2D, ETextureFormatId_R8, EGraphicsResourceFlag_ShaderRead,
			(U16) f.width, (U16) f.height, 1, "Video frame luma", &yRef, yTex, nullptr, e_rr
		);

		const Bool uvOk = dev.createTexture(ETextureType_2D, ETextureFormatId_RG8, EGraphicsResourceFlag_ShaderRead,
			(U16) f.chromaWidth, (U16) f.chromaHeight, 1, "Video frame chroma", &uvRef, uvTex, nullptr, e_rr
		);

		return yOk && uvOk;
	}

	Bool renderFrame(
		oxc::gfx::CommandList &cl,
		const oxc::gfx::DeviceTexture &yTex,
		const oxc::gfx::DeviceTexture &uvTex,
		const oxc::gfx::DescriptorHeap &heap,
		const oxc::gfx::DescriptorTable &table,
		const oxc::gfx::Pipeline &pipeline,
		const oxc::gfx::RenderTexture &target,
		U32 tag,
		const VideoCombo &combo,
		Error *e_rr
	) {
		oxc::gfx::CommandScope scope = cl.scope(
			{ { .resource = yTex.handle(), .stage = EPipelineStage_Pixel },
				{ .resource = uvTex.handle(), .stage = EPipelineStage_Pixel } },
			tag, {}, e_rr
		);

		if(!(Bool) scope)
			return false;

		Bool ok = true;
		ok &= scope.bindDescriptorHeap(heap, e_rr);
		ok &= scope.bindDescriptorTable(table, e_rr);
		CommandRender render = scope.render(I32x2_zero, I32x2_create2((I32) targetWidth, (I32) targetHeight),
			{ { .image = target.handle(), .load = ELoadAttachmentType_Clear } }, nullptr, e_rr);

		if(!(Bool) render)
			return false;

		const VideoFramePush push = { combo.matrix, combo.range, 0, 0 };
		ok &= render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr);
		ok &= render.setGraphicsPipeline(pipeline, e_rr);
		ok &= render.setPushConstants(push, e_rr);
		ok &= render.drawUnindexed(3, 1, e_rr);
		ok &= render.end(e_rr);
		ok &= scope.end(e_rr);
		return ok;
	}

	Bool setPlanes(
		oxc::gfx::DescriptorTable &table,
		const oxc::gfx::DeviceTexture &y,
		const oxc::gfx::DeviceTexture &uv,
		Error *e_rr
	) {
		return table.setByName("yPlane", Descriptor_texture(y.handle(), 0, 0, 0, 0, 0, 0), 0, false, e_rr) &&
			table.setByName("uvPlane", Descriptor_texture(uv.handle(), 0, 0, 0, 0, 0, 0), 0, false, e_rr);
	}

	Bool compareFrame(const TestShaderPixels &pixels, const VideoFrameData &frame, const VideoCombo &combo) {
		//The reference: the published Kr/Kb and the 255/219, 255/224 limited-range scales in full F64.
		const Bool bt601 = combo.matrix == (U32) EColorMatrix_BT601;
		const Bool limited = combo.range == (U32) EColorRange_Limited;
		const F64 kr = bt601 ? 0.299 : 0.2126, kb = bt601 ? 0.114 : 0.0722, kg = 1.0 - kr - kb;
		const F64 ys = limited ? 255.0 / 219.0 : 1.0, cs = limited ? 255.0 / 224.0 : 1.0, pedestal = limited ? 16.0 : 0.0;
		const F64 crRed = 2.0 * (1.0 - kr) * cs, crGreen = 2.0 * kr * (1.0 - kr) / kg * cs;
		const F64 cbGreen = 2.0 * kb * (1.0 - kb) / kg * cs, cbBlue = 2.0 * (1.0 - kb) * cs;
		const U32 chromaStride = frame.chromaWidth * 2;
		Bool ok = true;

		for(U32 y = 0; y < targetHeight; ++y)
			for(U32 x = 0; x < targetWidth; ++x) {
				const U32 packed = pixels.pixels[y * targetWidth + x];
				const U32 tx = (U32) (((F64) x + 0.5) * frame.width / targetWidth);
				const U32 ty = (U32) (((F64) y + 0.5) * frame.height / targetHeight);
				const U32 ucx = (U32) (((F64) x + 0.5) * frame.chromaWidth / targetWidth);
				const U32 ucy = (U32) (((F64) y + 0.5) * frame.chromaHeight / targetHeight);
				const F64 luma = (F64) refLuma(frame, tx, ty);
				const F64 cb = (F64) frame.uv[ucy * chromaStride + ucx * 2] - 128.0;
				const F64 cr = (F64) frame.uv[ucy * chromaStride + ucx * 2 + 1] - 128.0;
				const F64 base = ys * (luma - pedestal);
				const U8 expectR = refCode(base + crRed * cr);
				const U8 expectG = refCode(base - crGreen * cr - cbGreen * cb);
				const U8 expectB = refCode(base + cbBlue * cb);
				ok &= channelDiff(packed & 0xFF, expectR) <= channelTolerance &&
					channelDiff((packed >> 8) & 0xFF, expectG) <= channelTolerance &&
					channelDiff((packed >> 16) & 0xFF, expectB) <= channelTolerance && (packed >> 24) == 0xFF;
			}
		return ok;
	}
}

extern "C" void Test_graphicsVideoFrame(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Video/frame");
	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping video frame tests");
		return;
	}

	OwnedSHFile vertexFile(dev.alloc()), pixelFile(dev.alloc());
	if (
		!loadFile(t, "//OxC3_gtest/test_shaders/test_video_yuv_vs.oiSH", vertexFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_video_yuv_ps.oiSH", pixelFile.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping video frame tests");
		return;
	}

	const SHFile files[2] = { vertexFile.list, pixelFile.list };
	const U32 vertexId = entry(t, dev, files[0], "main"), pixelId = entry(t, dev, files[1], "main");

	if(vertexId == U32_MAX || pixelId == U32_MAX)
		return;

	OwnedLayoutInfo layoutInfo(dev.alloc());
	DescriptorBinding pushConstants{};

	if(!Test_assert(t, "detectLayout", dev.detectLayout(files[1], pixelId, layoutInfo.list, nullptr, &pushConstants, {},
		nullptr, EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants, e_rr)
	))
		return;

	pushConstants.visibility = (U32) 1 << EGfxPipelineStage_Pixel;

	oxc::gfx::DescriptorLayout layout{};
	oxc::gfx::DescriptorHeap heap{};
	oxc::gfx::DescriptorTable table{};
	oxc::gfx::PipelineLayout pipelineLayout{};
	oxc::gfx::Pipeline pipeline{};
	oxc::gfx::DeviceTexture yTextures[2]{}, uvTextures[2]{};
	oxc::gfx::Sampler sampler{};
	oxc::gfx::RenderTexture targets[comboCount]{};
	oxc::gfx::CommandList commandList{};

	//The table holds no reference of its own, so its descriptors go back before the textures they name do.
	TableGuard tableGuard{ { &table } };

	//A failed create sets t->err, so the draw assert below fails with that error; no separate "created" rows.
	Bool setupOk = dev.createDescriptorLayout(layoutInfo.list, "Video frame layout", layout, e_rr);
	setupOk &= dev.createDescriptorHeap({ .maxSamplers = 1, .maxTextures = 2, .maxDescriptorTables = 1 },
		"Video frame heap", heap, e_rr);
	setupOk &= heap.createTable(layout, "Video frame table", table, EDescriptorTableFlags_None, e_rr);
	for(U32 frame = 0; frame < 2; ++frame)
		setupOk &= makeFrameTextures(dev, frames[frame], yTextures[frame], uvTextures[frame], e_rr);
	setupOk &= dev.createSampler({ .filter = ESamplerFilterMode_Nearest }, "Video frame sampler", sampler, nullptr, true, e_rr);
	setupOk &= setPlanes(table, yTextures[0], uvTextures[0], e_rr) &&
		table.setByName("samp", Descriptor_sampler(sampler.handle()), 0, false, e_rr);
	PipelineLayoutInfo pipelineLayoutInfo = { .bindings = layout.handle() };
	pipelineLayoutInfo.pushConstants = pushConstants;
	setupOk &= dev.createPipelineLayout(pipelineLayoutInfo, "Video frame pipeline layout", pipelineLayout, e_rr);
	setupOk &= dev.createGraphicsPipeline({ .attachmentFormatsExt = { ETextureFormatId_RGBA8 }, .attachmentCountExt = 1 },
		files, 2, { { "main", 0 }, { "main", 1 } }, "Video frame pipeline", pipeline, {}, &pipelineLayout, e_rr);
	setupOk &= dev.createCommandList(4 * KIBI, 32, 16, commandList, true, e_rr);
	for(U32 combo = 0; combo < comboCount; ++combo)
		setupOk &= dev.createRenderTexture(targetWidth, targetHeight, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
			"Video frame target", targets[combo], EMSAASamples_Off, nullptr, e_rr
		);

	if(!Test_assert(t, "setup", setupOk))
		return;

	Bool rowOk[comboCount + 1] = {};
	Bool drawOk = true;

	for(U32 frame = 0; frame < 2 && drawOk; ++frame) {
		const VideoFrameData &f = frames[frame];
		drawOk &= commandList.begin(true, e_rr);
		for(U32 combo = f.firstCombo; combo < f.firstCombo + f.comboCount && drawOk; ++combo)
			drawOk &= renderFrame(commandList, yTextures[frame], uvTextures[frame], heap, table, pipeline, targets[combo],
				combo + 1, combos[combo], e_rr
			);

		if(!drawOk)
			break;

		drawOk &= commandList.end(e_rr);

		if(!submitAndWait(t, dev, commandList))
			return;

		for(U32 combo = f.firstCombo; combo < f.firstCombo + f.comboCount; ++combo) {
			TestShaderPixels pixels{};
			const Bool pulled = pullPixels(t, dev, targets[combo].handle(), pixels);
			drawOk &= pulled;
			if(pulled)
				rowOk[f.firstRow + combo - f.firstCombo] = compareFrame(pixels, f, combos[combo]);
		}
		if(frame == 0 && !Test_assert(t, "rebindTable", setPlanes(table, yTextures[1], uvTextures[1], e_rr)))
			return;
	}

	Test_assert(t, combos[0].name, rowOk[0]);
	Test_assert(t, combos[1].name, rowOk[1]);
	Test_assert(t, combos[2].name, rowOk[2]);
	Test_assert(t, combos[3].name, rowOk[3]);
	Test_assert(t, "bt709Limited7x5", rowOk[comboCount]);
	Test_assert(t, "draw", drawOk);
}
