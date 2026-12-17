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

//graphics/test/interface/test_graphics_image_view_type.cpp

//ImageViewType: one texture bound as both Texture2D and Texture2DArray; the view cache keys on the view type.

#include "test_graphics_shared.hpp"

extern "C" void Test_graphicsImageViewType(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Test_setModule(t, "ImageViewType");

	gfx::Device dev = gfx::Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	gfxtest::OwnedSHFile file(dev.alloc());

	if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_sampler.oiSH", file.list)) {
		c::Test_print(t, "Test shaders unavailable (built without shader compiler), skipping image view type tests");
		return;
	}

	const c::U32 entryId = gfxtest::entry(t, dev, file.list, "main");

	if(entryId == c::U32_MAX)
		return;

	gfx::DescriptorHeap heap;
	gfx::DescriptorLayout layout, arrayLayout;
	gfx::DescriptorTable table, arrayTable;
	gfx::PipelineLayout pipelineLayout;
	gfx::Pipeline pipeline;
	gfx::DeviceTexture texture;
	gfx::Sampler sampler;
	gfx::DeviceBuffer output;
	gfx::CommandList commandList;

	gfxtest::TableGuard tableGuard{ { &table, &arrayTable } };

	gfxtest::OwnedLayoutInfo layoutInfo(dev.alloc());

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		file.list, entryId, layoutInfo.list, nullptr, nullptr, {}, nullptr,
		c::EDescriptorLayoutFlags_None, (c::EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(layoutInfo.list, "Image view type layout", layout, e_rr)))
		return;

	//A Texture2DArray binding of its own: the shader only knows Texture2D, so this layout exists to put the
	// same texture range under the array view type before the sampling binding is set.

	c::DescriptorBinding arrayBinding = {
		.registerType = (c::EGfxRegisterType)(c::EGfxRegisterType_Texture2D | c::EGfxRegisterType_IsArray),
		.count = 1,
		.binding = { .space = 0, .binding = 0 },
		.visibility = 1 << c::EGfxPipelineStage_Compute
	};

	c::CharString arrayNames[1] = { name("texArray") };

	c::DescriptorLayoutInfo arrayInfo{};

	Test_assert(t, "arrayBindingRef", c::ListDescriptorBinding_createRefConst(&arrayBinding, 1, &arrayInfo.bindings, e_rr));
	Test_assert(t, "arrayNamesRef", c::ListCharString_createRefConst(arrayNames, 1, &arrayInfo.bindingNames, e_rr));

	if(!Test_assert(t, "arrayLayoutCreate", dev.createDescriptorLayout(
		arrayInfo, "Image view type array layout", arrayLayout, e_rr
	)))
		return;

	c::DescriptorHeapInfo heapInfo = { .maxSamplers = 1, .maxTextures = 2, .maxBuffersRW = 1, .maxDescriptorTables = 2 };

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Image view type heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Image view type table", table, c::EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "arrayTableCreate", heap.createTable(
		arrayLayout, "Image view type array table", arrayTable, c::EDescriptorTableFlags_None, e_rr
	)))
		return;

	//An 8x8 RGBA8 texture of one mip and one layer, so the Texture2D and the Texture2DArray binding name
	// the very same view range.

	gfx::OwnedList<c::Buffer> texData(dev.alloc());

	if(!Test_assert(t, "texAlloc", c::Buffer_createUninitializedBytes(8 * 8 * 4, dev.alloc(), &texData.list, e_rr)))
		return;

	if(!Test_assert(t, "textureCreate", dev.createTexture(
		c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_ShaderRead, 8, 8, 1,
		"Image view type texture", &texData.list, texture, nullptr, e_rr
	)))
		return;

	//createTexture took ownership of the data; clearing the guard's buffer keeps it from freeing it twice

	texData.list = c::Buffer_createNull();

	const c::SamplerInfo samplerInfo = { .filter = c::ESamplerFilterMode_Nearest };

	if(!Test_assert(t, "samplerCreate", dev.createSampler(
		samplerInfo, "Image view type sampler", sampler, nullptr, true, e_rr
	)))
		return;

	if(!Test_assert(t, "outputCreate", dev.createBuffer(
		c::EDeviceBufferUsage_None,
		(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderWrite | c::EGraphicsResourceFlag_CPUBacked),
		"Image view type output", 64 * sizeof(c::U32), output, nullptr, e_rr
	)))
		return;

	const c::Descriptor texDesc = c::Descriptor_texture(texture.handle(), 0, 0, 0, 0, 0, 0);
	const c::Descriptor sampDesc = c::Descriptor_sampler(sampler.handle());
	const c::Descriptor outputDesc = c::Descriptor_buffer(output.handle(), 0, 0, NULL, 0);

	//The array binding goes first: its view is the one the Texture2D binding must not reuse.

	Test_assert(t, "setArray", arrayTable.set(0, 0, texDesc, false, e_rr));
	Test_assert(t, "setTex", table.setByName("tex", texDesc, 0, false, e_rr));
	Test_assert(t, "setSamp", table.setByName("samp", sampDesc, 0, false, e_rr));
	Test_assert(t, "setOutput", table.setByName("output", outputDesc, 0, false, e_rr));

	//Replacing and unsetting both texture descriptors must run on the shared range without a validation error.

	Test_assert(t, "replaceTex", table.setByName("tex", texDesc, 0, false, e_rr));
	Test_assert(t, "unsetTex", table.unsetByName("tex", 0, 1, e_rr));
	Test_assert(t, "unsetArray", arrayTable.unset(0, 0, 1, e_rr));
	Test_assert(t, "resetTex", table.setByName("tex", texDesc, 0, false, e_rr));
	Test_assert(t, "resetArray", arrayTable.set(0, 0, texDesc, false, e_rr));

	c::PipelineLayoutInfo pipelineLayoutInfo = { .bindings = layout.handle() };

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Image view type pipeline layout", pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		file.list, "main", "Image view type pipeline", pipeline, {}, &pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "listCreate", dev.createCommandList(2 * c::KIBI, 32, 16, commandList, true, e_rr)))
		return;

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		gfx::CommandScope scope = commandList.scope(
			{
				{ .resource = texture.handle(), .stage = c::EPipelineStage_Compute },
				{ .resource = output.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true }
			},
			1, {}, e_rr
		);

		Test_assert(t, "scope", (c::Bool) scope);
		Test_assert(t, "bindHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTable", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipeline, e_rr));
		Test_assert(t, "dispatch", scope.dispatch2D(1, 1, e_rr));
		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if(!gfxtest::submitAndWait(t, dev, commandList))
		Test_assert(t, "submit", false);
}
