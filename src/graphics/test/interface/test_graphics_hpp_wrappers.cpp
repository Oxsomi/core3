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

//The C++ wrappers this unit adds, called only through graphics.hpp: the format-support queries answered from a
//device info, the samplers baked into a descriptor layout, the default bindless layout, the stream pullRegion
//forms and the device-address lookup. Every row forwards to a C call, so what is proven is the forwarding and
//the contract behind it, not a backend.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/memory_stream.h"
	#include "graphics/generic/graphics_types.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;

namespace {

	//A stream pull reports whether the write landed: the copy runs once the GPU is done and can fail where a
	//copy into a buffer cannot, so both the count and the ok are checked.

	struct StreamPullResult {
		U32 count;
		Bool ok;
	};

	void onStreamPulled(void *, Bool ok, void *context) {
		StreamPullResult *result = (StreamPullResult*) context;
		++result->count;
		result->ok = ok;
	}

	//Creates a writable stream sink of size bytes; streamType must outlive every sink.

	Bool makeStream(Test *t, const C8 *row, U64 size, MemoryStreamRef **sink,
		const RefPtrType *streamType, Error *e_rr) {

		return Test_assert(t, row, MemoryStream_create(size, EMemoryStreamFlags_IsWritable, streamType, sink, e_rr));
	}

	//Carries every queued pull with one submit, then per sink checks the callback fired once and ok, reads the
	//bytes back and compares them with expected; len is the byte count pulled into that sink.

	void finishPull(gfx::Device &dev, Test *t, Error *e_rr, StreamPullResult *pulls,
		MemoryStreamRef **sinks, const void **expected, const U64 *lengths, U32 count) {

		Test_assert(t, "pullSubmit", dev.submit({}, {}, 0, 0, e_rr)) && Test_assert(t, "pullWait", dev.wait(e_rr));

		for(U32 i = 0; i < count; ++i) {

			Test_assert(t, "pullFired", pulls[i].count == 1 && pulls[i].ok);

			U32 got[16] = {};
			const U64 len = lengths[i];
			OxStream *str = RefPtr_data((StreamRef*) sinks[i], OxStream);

			if(Test_assert(t, "streamRead", Stream_read(str, 0, len, Buffer_createRef(got, len), dev.alloc(), e_rr)))
				Test_assert(t, "streamBytes", Buffer_eq(
					Buffer_createRefConst(expected[i], len), Buffer_createRef(got, len)
				));
		}

		for(U32 i = 0; i < count; ++i)
			c::RefPtr_dec((c::RefPtr**)&sinks[i]);
	}
}

//The format-support queries answer from a device info alone, so a device can be chosen by them before it exists.
//A synthesised info exercises both answers without needing the adapter to happen to have or lack the type.

extern "C" void Test_graphicsHppQueries(oxc::c::Test *t) {

	Test_setModule(t, "GraphicsHpp/queries");

	const c::Allocator *alloc = c::Platform_instance->alloc;
	c::Error *e_rr = &t->err;

	c::GraphicsDeviceInfo none{};
	c::GraphicsDeviceInfo all{};

	//Cast because C++ types an OR of enumerators as int, unlike C.

	all.capabilities.flags.dataTypes = (c::EGraphicsDataTypes) (c::EGraphicsDataTypes_BCn |
		c::EGraphicsDataTypes_D24S8 | c::EGraphicsDataTypes_LinearFilter32f);

	Test_assert(t, "formatSupport",
		!gfx::supportsFormat(none, c::ETextureFormat_BC7) && gfx::supportsFormat(all, c::ETextureFormat_BC7)
	);

	Test_assert(t, "renderTargetSupport",
		gfx::supportsRenderTextureFormat(none, c::ETextureFormat_RGBA8) &&
		!gfx::supportsRenderTextureFormat(all, c::ETextureFormat_BC7)
	);

	Test_assert(t, "linearFilterSupport",
		!gfx::supportsFormatLinearFilter(none, c::ETextureFormat_R32f) &&
		gfx::supportsFormatLinearFilter(all, c::ETextureFormat_R32f)
	);

	Test_assert(t, "depthSupport",
		gfx::supportsDepthStencilFormat(all, c::EDepthStencilFormat_D24S8Ext) &&
		!gfx::supportsDepthStencilFormat(none, c::EDepthStencilFormat_D24S8Ext)
	);

	Test_assert(t, "vertexAttribute",
		gfx::supportsFormatVertexAttribute(c::ETextureFormat_RGBA8) &&
		!gfx::supportsFormatVertexAttribute(c::ETextureFormat_BC7)
	);

	//The default bindless layout is answered from the info too; the OwnedLayoutInfo frees the result.

	gfxtest::OwnedLayoutInfo dynamic(alloc);

	Test_assert(t, "defaultLayoutDynamic", gfx::defaultBindlessLayout(
		all, c::EGfxBinaryType_SPIRV, c::EGraphicsDeviceFlags_EnableDynamicSamplers, dynamic.list, alloc, e_rr
	) && dynamic.list.bindings.length == 12 && dynamic.list.flags == c::EDescriptorLayoutFlags_AllowBindlessOnArrays);

	gfxtest::OwnedLayoutInfo plain(alloc);

	Test_assert(t, "defaultLayoutPlain", gfx::defaultBindlessLayout(
		all, c::EGfxBinaryType_SPIRV, c::EGraphicsDeviceFlags_None, plain.list, alloc, e_rr
	) && plain.list.bindings.length == 11);

	//A binary type without binding numbers is refused rather than silently handed one form's registers.

	c::DescriptorLayoutInfo refused{};
	c::Error err = c::Error_none();

	Test_assert(t, "defaultLayoutRefused", !gfx::defaultBindlessLayout(
		all, c::EGfxBinaryType_Count, c::EGraphicsDeviceFlags_None, refused, alloc, &err
	) && err.genericError == c::EGenericError_UnsupportedOperation && err.errorSubId == 0 && !refused.bindings.ptr);

	//A static sampler bakes by value; the id carries the static bit over a 1 based index.

	gfxtest::OwnedLayoutInfo staticInfo(alloc);
	c::U32 staticId = 0;
	const c::SamplerInfo nearest = { .filter = c::ESamplerFilterMode_Nearest };

	Test_assert(t, "staticSampler", gfx::addStaticSampler(staticInfo.list, nearest, staticId, alloc, e_rr));
	Test_assert(t, "staticSamplerId", staticId == (c::DescriptorLayoutInfo_staticSamplerBit | 1));
}

//The resources wrappers need a live device: the samplers bake into a layout the device then reads, the stream
//pulls move real bytes, and the address lookup resolves a buffer's device address.

extern "C" void Test_graphicsHppResources(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsHpp/resources");

	gfx::Device dev = gfx::Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	//An immutable sampler bakes by ref; the id is the 1 based index into the layout's immutable list.

	{
		gfxtest::OwnedLayoutInfo info(dev.alloc());
		gfx::Sampler sampler;
		const c::SamplerInfo nearest = { .filter = c::ESamplerFilterMode_Nearest };
		c::U32 id = 0;

		if(Test_assert(t, "samplerCreate", dev.createSampler(nearest, "Hpp sampler", sampler, nullptr, false, e_rr)))
			Test_assert(t, "addImmutableSampler", gfx::addImmutableSampler(info.list, sampler, id, dev.alloc(), e_rr));

		Test_assert(t, "immutableSampler", id == 1 && info.list.immutableSamplers.length == 1);
	}

	//The address lookup resolves a buffer's device address; a Vulkan buffer only has one with buffer device
	//address, so without one the lookup skips rather than fails.

	{
		gfx::DeviceBuffer buffer;

		if(Test_assert(t, "addressBufferCreate", dev.createBuffer(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_ShaderRWBindful, "Hpp address buffer",
			4096, buffer, nullptr, e_rr
		))) {

			const c::U64 address = buffer.data()->resource.deviceAddress;

			if(address) {

				c::WeakRefPtr *found = nullptr;
				c::U64 offset = 0;

				Test_assert(t, "findResourceByAddress", dev.findResourceByAddress(address + 64, found, offset));
				Test_assert(t, "findResourceIsBuffer", found == buffer.handle() && offset == 64);

			} else c::Test_print(t, "Device reports no buffer device address, the lookup is skipped");
		}
	}

	//The stream pulls move real bytes: a buffer and a texture are created with data and no CPUBacked, an empty
	//submit flushes the staging, then the pulls are queued into writable streams and a second submit carries them.

	{
		c::U32 words[16] = {};
		for(c::U32 i = 0; i < 16; ++i)
			words[i] = i * 3 + 1;

		c::Buffer wordRef = c::Buffer_createRefConst(words, sizeof(words));

		gfx::DeviceBuffer buffer;

		if(!Test_assert(t, "streamBufferCreate", dev.createBufferData(
			c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_None, "Hpp stream buffer",
			&wordRef, buffer, nullptr, e_rr
		)))
			return;

		c::U32 texels[16] = {};
		for(c::U32 i = 0; i < 16; ++i)
			texels[i] = 0x10000000 + i;

		c::Buffer texelRef = c::Buffer_createRefConst(texels, sizeof(texels));

		gfx::DeviceTexture texture;

		if(!Test_assert(t, "streamTextureCreate", dev.createTexture(
			c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, 4, 4, 1,
			"Hpp stream texture", &texelRef, texture, nullptr, e_rr
		)))
			return;

		Test_assert(t, "streamUpload", dev.submit({}, {}, 0, 0, e_rr));

		//The RefPtrType outlives every stream, since MemoryStream_create only keeps a pointer to it.

		const c::RefPtrType streamType = c::MemoryStream_makeType(dev.alloc());

		c::MemoryStreamRef *sinks[3] = {};

		StreamPullResult pulls[3] = {};

		const c::Bool streamsMade = makeStream(t, "bufStreamCreate", 64, &sinks[0], &streamType, e_rr) &&
			makeStream(t, "texStreamCreate", 64, &sinks[1], &streamType, e_rr) &&
			makeStream(t, "regionStreamCreate", 8, &sinks[2], &streamType, e_rr);

		if(streamsMade) {

			Test_assert(t, "bufPullQueued", buffer.pullRegionStream(
				0, 64, (c::StreamRef*) sinks[0], 0, onStreamPulled, &pulls[0], e_rr
			));

			Test_assert(t, "texPullQueued", texture.pullRegionStream(
				0, 0, 0, 0, 0, 0, (c::StreamRef*) sinks[1], 0, onStreamPulled, &pulls[1], e_rr
			));

			//A region pull, which is what catches a swapped x and y: row 2 starting at x 1, two texels wide.

			Test_assert(t, "regionPullQueued", texture.pullRegionStream(
				1, 2, 0, 2, 1, 1, (c::StreamRef*) sinks[2], 0, onStreamPulled, &pulls[2], e_rr
			));

			const c::U32 regionExpected[2] = { 0x10000009, 0x1000000A };

			const void *expected[3] = { words, texels, regionExpected };
			const c::U64 lengths[3] = { 64, 64, 8 };

			finishPull(dev, t, e_rr, pulls, sinks, expected, lengths, 3);
		}
	}

	//The render target and depth stream pulls: a render pass initialises the depth and a clear sets the target
	//red, then both are pulled into streams. A draw less render pass is what a D3D12 depth demands before a read.
	//CommandRender and CommandScope end themselves in their destructors, so the pulls below prove the result.

	{
		gfx::RenderTexture target;
		gfx::DepthStencil depth;

		if(!Test_assert(t, "renderTargetCreate", dev.createRenderTexture(
			4, 4, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Hpp render target",
			target, c::EMSAASamples_Off, nullptr, e_rr
		)))
			return;

		if(!Test_assert(t, "depthCreate", dev.createDepthStencil(
			4, 4, c::EDepthStencilFormat_D32, false, "Hpp depth", depth, c::EMSAASamples_Off, e_rr
		)))
			return;

		const c::ImageRange all = { .levelId = c::U32_MAX, .layerId = c::U32_MAX };

		if(target && depth && (dev.info().capabilities.flags.features & c::EGraphicsFeatures_DirectRendering)) {

			gfx::CommandList list;

			if(Test_assert(t, "renderListCreate", dev.createCommandList(4 * c::KIBI, 64, 16, list, true, e_rr))) {

				Test_assert(t, "renderListBegin", list.begin(true, e_rr));

				const c::DepthStencilAttachmentInfo depthAttach = { .image = depth.handle(),
					.depthLoad = c::ELoadAttachmentType_Clear, .clearDepth = 0.5f };

				{
					gfx::CommandScope scope = list.scope({}, 1, {}, e_rr);

					gfx::CommandRender render = scope.render(
						c::I32x2_zero, c::I32x2_create2(4, 4),
						{ { .image = target.handle(), .load = c::ELoadAttachmentType_Clear } }, &depthAttach, e_rr
					);

					Test_assert(t, "renderPass", (c::Bool) scope && (c::Bool) render);
				}

				{
					gfx::CommandScope scope = list.scope({}, 2, {}, e_rr);

					Test_assert(t, "clearTarget", (c::Bool) scope && scope.clearImagef(
						c::F32x4_create4(1, 0, 0, 1), all, target.handle(), e_rr
					));
				}

				Test_assert(t, "renderListEnd", list.end(e_rr));
				Test_assert(t, "renderSubmit", dev.submit({ &list }, {}, 0, 0, e_rr));
				Test_assert(t, "renderWait", dev.wait(e_rr));
			}
		} else c::Test_print(t, "Device lacks direct rendering, the render target and depth pulls are skipped");

		//The RefPtrType outlives both sinks, since MemoryStream_create only keeps a pointer to it.

		const c::RefPtrType streamType = c::MemoryStream_makeType(dev.alloc());

		c::MemoryStreamRef *sinks[2] = {};

		StreamPullResult pulls[2] = {};

		const c::Bool streamsMade = makeStream(t, "targetStreamCreate", 64, &sinks[0], &streamType, e_rr) &&
			makeStream(t, "depthStreamCreate", 64, &sinks[1], &streamType, e_rr);

		if(streamsMade) {

			Test_assert(t, "targetPullQueued", target.pullRegionStream(
				0, 0, 0, 0, 0, 0, (c::StreamRef*) sinks[0], 0, onStreamPulled, &pulls[0], e_rr
			));

			Test_assert(t, "depthPullQueued", depth.pullRegionStream(
				0, 0, 0, 0, 0, 0, 0, (c::StreamRef*) sinks[1], 0, onStreamPulled, &pulls[1], e_rr
			));

			c::U32 expectedPixels[2][16] = {};

			for(c::U32 i = 0; i < 16; ++i) {
				expectedPixels[0][i] = 0xFF0000FF;
				expectedPixels[1][i] = 0x3F000000;
			}

			const void *expected[2] = { expectedPixels[0], expectedPixels[1] };
			const c::U64 lengths[2] = { 64, 64 };

			finishPull(dev, t, e_rr, pulls, sinks, expected, lengths, 2);
		}
	}
}
