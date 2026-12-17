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

//graphics/test/interface/test_graphics_hpp_wrappers.cpp

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/memory_stream.h"
}}

using namespace oxc;
using namespace oxc::c;

extern "C" void Test_graphicsHppQueries(Test *t) {

	Test_setModule(t, "GraphicsHpp/queries");

	const Allocator *alloc = Platform_instance->alloc;

	GraphicsDeviceInfo none{}, all{};
	all.capabilities.flags.dataTypes = (EGraphicsDataTypes) (
		EGraphicsDataTypes_BCn | EGraphicsDataTypes_D24S8 | EGraphicsDataTypes_LinearFilter32f
	);

	Test_assert(t, "format", gfx::supportsFormat(all, ETextureFormat_BC7));
	Test_assert(t, "formatMissing", !gfx::supportsFormat(none, ETextureFormat_BC7));
	Test_assert(t, "renderTexture", gfx::supportsRenderTextureFormat(none, ETextureFormat_RGBA8));
	Test_assert(t, "renderTextureBC7", !gfx::supportsRenderTextureFormat(all, ETextureFormat_BC7));
	Test_assert(t, "linearFilter", gfx::supportsFormatLinearFilter(all, ETextureFormat_R32f));
	Test_assert(t, "linearFilterMissing", !gfx::supportsFormatLinearFilter(none, ETextureFormat_R32f));
	Test_assert(t, "depthStencil", gfx::supportsDepthStencilFormat(all, EDepthStencilFormat_D24S8Ext));
	Test_assert(t, "depthStencilMissing", !gfx::supportsDepthStencilFormat(none, EDepthStencilFormat_D24S8Ext));
	Test_assert(t, "vertexAttribute", gfx::supportsFormatVertexAttribute(ETextureFormat_RGBA8));
	Test_assert(t, "vertexAttributeBC7", !gfx::supportsFormatVertexAttribute(ETextureFormat_BC7));

	//The sampler array is only there with dynamic samplers

	gfxtest::OwnedLayoutInfo dynamic(alloc), plain(alloc);

	const Bool hasDynamic = gfx::defaultBindlessLayout(
		all, EGfxBinaryType_SPIRV, EGraphicsDeviceFlags_EnableDynamicSamplers, dynamic.list, alloc, &t->err
	);

	const Bool hasPlain = gfx::defaultBindlessLayout(
		all, EGfxBinaryType_SPIRV, EGraphicsDeviceFlags_None, plain.list, alloc, &t->err
	);

	Test_assert(t, "defaultLayout", hasDynamic && hasPlain);
	Test_assert(t, "defaultLayoutFlags", dynamic.list.bindings.length == plain.list.bindings.length + 1);

	U32 id = 0;
	const SamplerInfo nearest = { .filter = ESamplerFilterMode_Nearest };
	const Bool added = gfx::addStaticSampler(plain.list, nearest, id, alloc, &t->err);
	Test_assert(t, "staticSampler", added && id == (DescriptorLayoutInfo_staticSamplerBit | 1));
}

struct StreamPull {

	MemoryStreamRef *stream;
	U32 count;
	Bool success;

	static void onPull(void*, Bool success, void *context) {
		StreamPull *pull = (StreamPull*) context;
		++pull->count;
		pull->success = success;
	}
};

//Queues a readback into a stream of 64 bytes, runs it and compares the first bytes

template<typename Queue>
static void checkPull(Test *t, gfx::Device &dev, const C8 *name, const void *expected, U64 length, const Queue &queue) {

	const RefPtrType streamType = MemoryStream_makeType(dev.alloc());
	StreamPull pull{};

	if(!Test_assert(t, name, MemoryStream_create(64, EMemoryStreamFlags_IsWritable, &streamType, &pull.stream, &t->err)))
		return;

	const Bool pulled = queue(pull) && dev.submit({}, {}, 0, 0, &t->err) && dev.wait(&t->err);
	Test_assert(t, name, pulled);
	Test_assert(t, name, pull.count == 1 && pull.success);

	U8 data[64] = {};
	const c::Buffer result = Buffer_createRef(data, length);
	const Bool read = Stream_read(RefPtr_data(pull.stream, OxStream), 0, length, result, dev.alloc(), &t->err);
	Test_assert(t, name, read && Buffer_eq(result, Buffer_createRefConst(expected, length)));

	RefPtr_dec(&pull.stream);
}

extern "C" void Test_graphicsHppResources(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsHpp/resources");

	gfx::Device dev = gfx::Device::share(deviceRef);
	Error *e_rr = &t->err;

	gfxtest::OwnedLayoutInfo layout(dev.alloc());
	gfx::Sampler sampler;
	const SamplerInfo nearest = { .filter = ESamplerFilterMode_Nearest };
	U32 id = 0;

	const Bool immutable =
		dev.createSampler(nearest, "Hpp sampler", sampler, nullptr, false, e_rr) &&
		gfx::addImmutableSampler(layout.list, sampler, id, dev.alloc(), e_rr);

	Test_assert(t, "immutableSampler", immutable && id == 1);

	//Buffer and texture with the same contents

	U32 data[16];

	for(U32 i = 0; i < 16; ++i)
		data[i] = i + 1;

	c::Buffer bufferData = Buffer_createRefConst(data, sizeof(data)), textureData = bufferData;
	gfx::DeviceBuffer buffer;
	gfx::DeviceTexture texture;

	const Bool created =
		dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Hpp buffer", &bufferData, buffer, nullptr, e_rr
		) &&
		dev.createTexture(
			ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, 4, 4, 1, "Hpp texture",
			&textureData, texture, nullptr, e_rr
		) &&
		dev.submit({}, {}, 0, 0, e_rr);

	if(!Test_assert(t, "create", created))
		return;

	const U64 address = buffer.data()->resource.deviceAddress;

	if(address) {
		WeakRefPtr *found = nullptr;
		U64 offset = 0;
		Test_assert(t, "findByAddress", dev.findResourceByAddress(address + 16, found, offset));
		Test_assert(t, "foundBuffer", found == buffer.handle() && offset == 16);
	}

	else Test_print(t, "Device has no buffer addresses, skipping the lookup");

	checkPull(t, dev, "bufferStream", data, sizeof(data), [&](StreamPull &pull) {
		return buffer.pullRegionStream(0, 64, pull.stream, 0, StreamPull::onPull, &pull, e_rr);
	});

	//Two texels starting at x = 1 and y = 2

	checkPull(t, dev, "textureStream", data + 9, 8, [&](StreamPull &pull) {
		return texture.pullRegionStream(1, 2, 0, 2, 1, 1, pull.stream, 0, StreamPull::onPull, &pull, e_rr);
	});

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping render texture and depth streams");
		return;
	}

	gfx::RenderTexture target;
	gfx::DepthStencil depth;
	gfx::CommandList list;

	const Bool createdTargets =
		dev.createRenderTexture(
			4, 4, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Hpp render texture", target,
			EMSAASamples_Off, nullptr, e_rr
		) &&
		dev.createDepthStencil(4, 4, EDepthStencilFormat_D32, false, "Hpp depth", depth, EMSAASamples_Off, e_rr) &&
		dev.createCommandList(4 * KIBI, 64, 16, list, true, e_rr) && list.begin(true, e_rr);

	if(!Test_assert(t, "createTargets", createdTargets))
		return;

	AttachmentInfo color = { .image = target.handle(), .load = ELoadAttachmentType_Clear };
	color.color.colorf[0] = color.color.colorf[3] = 1;

	const DepthStencilAttachmentInfo depthAttachment = {
		.image = depth.handle(), .depthLoad = ELoadAttachmentType_Clear, .clearDepth = 0.5f
	};

	{
		gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);
		gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(4, 4), { color }, &depthAttachment, e_rr);
		Test_assert(t, "render", (Bool) render);
	}

	const Bool rendered = list.end(e_rr) && dev.submit({ &list }, {}, 0, 0, e_rr);

	if(!Test_assert(t, "submit", rendered))
		return;

	const U32 red = 0xFF0000FF;
	const F32 half = 0.5f;

	checkPull(t, dev, "renderTextureStream", &red, sizeof(red), [&](StreamPull &pull) {
		return target.pullRegionStream(0, 0, 0, 1, 1, 1, pull.stream, 0, StreamPull::onPull, &pull, e_rr);
	});

	checkPull(t, dev, "depthStream", &half, sizeof(half), [&](StreamPull &pull) {
		return depth.pullRegionStream(0, 0, 0, 0, 0, 0, 0, pull.stream, 0, StreamPull::onPull, &pull, e_rr);
	});
}
