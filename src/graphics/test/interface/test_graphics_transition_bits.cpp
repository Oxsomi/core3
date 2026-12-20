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

//graphics/test/interface/test_graphics_transition_bits.cpp
//c::Buffer transitions in one scope: the reads of one buffer combine, a write with a different state is refused.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc;
using namespace oxc::gfx;
using namespace oxc::gfxtest;

namespace {

	//The quad every primitive buffer holds: three vertices of two floats, then six indices.

	constexpr c::F32 quad[][2] = {
		{ -1.0f, -1.0f }, { 1.0f, -1.0f }, { 0.0f, 1.0f }
	};

	constexpr c::U32 quadIndices[6] = { 0, 1, 2, 0, 1, 2 };

	//The buffer usage every primitive row binds with: one buffer acts as vertex, index and indirect at once.
	constexpr c::EDeviceBufferUsage primitiveBufferUsage = (c::EDeviceBufferUsage) (
		c::EDeviceBufferUsage_Vertex | c::EDeviceBufferUsage_Index | c::EDeviceBufferUsage_Indirect
	);

	struct FileGuard {
		c::SHFile (&files)[2];
		const c::Allocator *alloc;

		~FileGuard() {
			for(c::U64 i = 0; i < 2; ++i)
				c::SHFile_free(&files[i], alloc);
		}
	};

	//The quad's bytes into dst: vertices at offset 0, indices at sizeof(quad)

	void fillPrimitiveData(c::U8 *dst) {

		c::Buffer_memcpy(
			c::Buffer_createRef(dst, sizeof(quad)), c::Buffer_createRefConst(quad, sizeof(quad))
		);

		c::Buffer_memcpy(
			c::Buffer_createRef(dst + sizeof(quad), sizeof(quadIndices)),
			c::Buffer_createRefConst(quadIndices, sizeof(quadIndices))
		);
	}

	//The target, the empty layout and the vertex pipeline every row draws with, plus the two shaders.

	c::Bool setupTransitionBits(
		c::Test *t, Device &dev, c::SHFile *files, c::PipelineGraphicsInfo &vertexInfo,
		gfx::RenderTexture &target, gfx::PipelineLayout &layout, gfx::Pipeline &vertexPipeline
	) {

		c::Error *e_rr = &t->err;

		if(!(dev.info().capabilities.flags.features & c::EGraphicsFeatures_DirectRendering)) {
			c::Test_print(t, "Device lacks direct rendering, skipping transition bits tests");
			return false;
		}

		const c::Bool targetOk = c::Test_assert(t, "targetCreate", dev.createRenderTexture(
			8, 8, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Transition bits target", target,
			c::EMSAASamples_Off, nullptr, e_rr
		));

		if(!targetOk)
			return false;

		const c::PipelineLayoutInfo layoutInfo{};

		const c::Bool layoutOk = c::Test_assert(t, "layoutCreate", dev.createPipelineLayout(
			layoutInfo, "Transition bits pipeline layout", layout, e_rr
		));

		if(!layoutOk)
			return false;

		static const c::C8 *shaderPaths[] = {
			"//OxC3_gtest/test_shaders/test_vertex_vs.oiSH",        //vertex buffer + instancing
			"//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH"   //constant color, no registers
		};

		c::Bool loadedAll = true;

		for(c::U64 i = 0; i < 2; ++i)
			loadedAll &= gfxtest::loadFile(t, shaderPaths[i], files[i]);

		if(!loadedAll) {
			c::Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
			return false;
		}

		const c::PipelineGraphicsInfo flatInfo = {
			.attachmentFormatsExt = { c::ETextureFormatId_RGBA8 },
			.attachmentCountExt = 1
		};

		vertexInfo = flatInfo;
		vertexInfo.vertexLayout.bufferStrides12_isInstance1[0] = sizeof(c::F32) * 2;
		vertexInfo.vertexLayout.attributes[0] = { .format = c::ETextureFormatId_RG32f };

		const c::U32 vertexId = gfxtest::entry(t, dev, files[0], "main");
		const c::U32 pixelId = gfxtest::entry(t, dev, files[1], "main");

		if(vertexId == c::U32_MAX || pixelId == c::U32_MAX)
			return false;

		return c::Test_assert(t, "createGraphicsPipeline", dev.createGraphicsPipeline(
			vertexInfo, files, 2, { { "main", 0 }, { "main", 1 } },
			"Transition bits graphics pipeline", vertexPipeline, {}, &layout, e_rr
		));
	}

	//The primitive buffer every row binds: vertices, indices and indirect arguments in one buffer,
	// holding the quad.

	c::Bool createPrimitiveBuffers(c::Test *t, Device &dev, gfx::DeviceBuffer &shared) {

		c::U8 sharedData[sizeof(quad) + sizeof(quadIndices)]{};
		fillPrimitiveData(sharedData);
		c::Buffer dataRef = c::Buffer_createRefConst(sharedData, sizeof(sharedData));
		return c::Test_assert(t, "sharedBufferCreate", dev.createBufferData(
			primitiveBufferUsage, c::EGraphicsResourceFlag_None, "Transition bits shared primitives",
			&dataRef, shared, nullptr, &t->err
		));
	}

	//A second buffer holding the same quad that can also be a write target: the row's write lands on it.

	c::Bool createWritableShared(c::Test *t, Device &dev, gfx::DeviceBuffer &writable) {

		c::U8 writableData[sizeof(quad) + sizeof(quadIndices)]{};
		fillPrimitiveData(writableData);
		c::Buffer dataRef = c::Buffer_createRefConst(writableData, sizeof(writableData));
		const c::Bool created = dev.createBufferData(
			primitiveBufferUsage,
			(c::EGraphicsResourceFlag) (c::EGraphicsResourceFlag_ShaderWrite | c::EGraphicsResourceFlag_CPUBacked),
			"Transition bits writable primitives", &dataRef, writable, nullptr, nullptr
		);

		if(!created)
			c::Test_print(t, "Device refuses ShaderWrite with vertex usage, skipping the write rows");
		return created;
	}

	//The vertex and index primitives every setPrimitiveBuffers row binds: the same buffer as both, with
	// offsets as fillPrimitiveData lays them out

	c::SetPrimitiveBuffersCmd primitiveBuffers(const gfx::DeviceBuffer &buffer) {

		c::SetPrimitiveBuffersCmd primitives{};
		primitives.vertexBuffers[0] = buffer.handle();
		primitives.indexBuffer = buffer.handle();
		primitives.vertexOffsets[0] = 0;
		primitives.indexOffset = sizeof(quad);

		return primitives;
	}

	//Opens a cleared render into the target inside the scope and binds the vertex pipeline.

	CommandRender startDraw(
		c::Test *t, gfx::CommandScope &scope, gfx::RenderTexture &target,
		gfx::Pipeline &vertexPipeline
	) {

		c::Error *e_rr = &t->err;

		const c::AttachmentInfo color = { .image = target.handle(), .load = c::ELoadAttachmentType_Clear };

		CommandRender render = scope.render(c::I32x2_zero, c::I32x2_create2(8, 8), { color }, nullptr, e_rr);

		c::Test_assert(t, "renderStart", (c::Bool) render);

		const c::Bool viewportOk = render.setViewportAndScissor(c::I32x2_zero, c::I32x2_zero, e_rr);
		c::Test_assert(t, "viewport", viewportOk);

		const c::Bool pipelineOk = render.setGraphicsPipeline(vertexPipeline, e_rr);
		c::Test_assert(t, "pipeline", pipelineOk);

		return render;
	}

	c::Bool beginTestList(
		c::Test *t, Device &dev, gfx::CommandList &list, const c::C8 *createName, const c::C8 *beginName,
		c::Error *e_rr
	) {
		return c::Test_assert(t, createName, dev.createCommandList(c::KIBI, 16, 8, list, true, e_rr)) &&
			c::Test_assert(t, beginName, list.begin(true, e_rr));
	}
}

// -- refusedWriteThenRead: a declared write followed by a primitive read is refused -------

extern "C" void Test_graphicsTransitionRefusedWriteThenRead(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "Bindful/transitionRefusedWrite");

	Device dev = Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	c::SHFile files[2] = {};
	FileGuard fileGuard{ files, dev.alloc() };

	c::PipelineGraphicsInfo vertexInfo{};
	RenderTexture target;
	PipelineLayout layout;
	Pipeline vertexPipeline;
	DeviceBuffer sharedBuffer, writableShared;

	if(!setupTransitionBits(t, dev, files, vertexInfo, target, layout, vertexPipeline))
		return;

	if(!createPrimitiveBuffers(t, dev, sharedBuffer))
		return;

	if(!createWritableShared(t, dev, writableShared))
		return;

	CommandList list;

	if(beginTestList(t, dev, list, "refusedListCreate", "refusedBegin", e_rr)) {

		//The write is declared on the scope itself, so the buffer already carries it when the draw binds
		// it as vertex and index reads

		const c::Transition writeTransitions[1] = {
			{ .resource = writableShared.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true }
		};

		CommandScope scope = list.scopeSpan(writeTransitions, 1, 1, nullptr, 0, e_rr);

		c::Test_assert(t, "declaredWriteScope", (c::Bool) scope);

		CommandRender render = startDraw(t, scope, target, vertexPipeline);

		//A write combined with a different state stays refused: InvalidOperation, paramId 0, errorSubId 4

		c::Error err = c::Error_none();

		const c::Bool bound = render.setPrimitiveBuffers(primitiveBuffers(writableShared), &err);

		c::Test_assert(t, "refusedWriteThenRead", !bound);
		c::Test_assert(t, "refusedWriteError", err.genericError == c::EGenericError_InvalidOperation);
		c::Test_assert(t, "refusedWriteParam", err.paramId == 0);
		c::Test_assert(t, "refusedWriteSubId", err.errorSubId == 4);

		//A refused call invalidates its recording, so the list is ended without flushing it

		(void) list.end(nullptr);
	}
}

// -- writeTwiceMerges: a second identical declared write merges ---------------------------

extern "C" void Test_graphicsTransitionWriteTwiceMerges(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "Bindful/transitionWriteTwice");

	Device dev = Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	DeviceBuffer writableShared;

	if(!createWritableShared(t, dev, writableShared))
		return;

	CommandList list;

	if(beginTestList(t, dev, list, "writeTwiceListCreate", "writeTwiceBegin", e_rr)) {

		//The same write declared twice on one buffer: same-type writes merge, exactly as they do today

		const c::Transition writeTwice[2] = {
			{ .resource = writableShared.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true },
			{ .resource = writableShared.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true }
		};

		CommandScope scope = list.scopeSpan(writeTwice, 2, 1, nullptr, 0, e_rr);

		c::Test_assert(t, "writeTwiceMerges", (c::Bool) scope);

		(void) list.end(nullptr);
	}
}

// -- shaderReadWithPrimitives: a declared shader read combines with primitive reads -------

extern "C" void Test_graphicsTransitionShaderReadWithPrimitives(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "Bindful/transitionShaderRead");

	Device dev = Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	c::SHFile files[2] = {};
	FileGuard fileGuard{ files, dev.alloc() };

	c::PipelineGraphicsInfo vertexInfo{};
	RenderTexture target;
	PipelineLayout layout;
	Pipeline vertexPipeline;
	DeviceBuffer readableShared;

	if(!setupTransitionBits(t, dev, files, vertexInfo, target, layout, vertexPipeline))
		return;

	c::U8 readableData[sizeof(quad) + sizeof(quadIndices)]{};

	fillPrimitiveData(readableData);

	c::Buffer readableRef = c::Buffer_createRefConst(readableData, sizeof(readableData));

	const c::Bool readableCreated = dev.createBufferData(
		primitiveBufferUsage,
		c::EGraphicsResourceFlag_ShaderRead,
		"Transition bits readable primitives", &readableRef, readableShared, nullptr, e_rr
	);

	if(!readableCreated) {
		c::Test_print(t, "Device refuses ShaderRead with vertex usage, skipping the shader read row");
		return;
	}

	CommandList list;

	if(beginTestList(t, dev, list, "shaderReadListCreate", "shaderReadBegin", e_rr)) {

		//The scope declares the buffer a shader read; binding it as vertex and index reads and reading
		// indirect arguments from it are all reads, so all three combine into one transition

		const c::Transition readTransitions[1] = {
			{ .resource = readableShared.handle(), .stage = c::EPipelineStage_Vertex, .isWrite = false }
		};

		CommandScope scope = list.scopeSpan(readTransitions, 1, 1, nullptr, 0, e_rr);

		c::Test_assert(t, "declaredReadScope", (c::Bool) scope);

		CommandRender render = startDraw(t, scope, target, vertexPipeline);

		const c::Bool bound = render.setPrimitiveBuffers(primitiveBuffers(readableShared), e_rr);
		c::Test_assert(t, "shaderReadPrimitives", bound);

		const c::Bool indirect = render.drawIndirect(readableShared, 0, 1, false, e_rr);
		c::Test_assert(t, "shaderReadIndirect", indirect);

		(void) list.end(nullptr);
	}
}

// -- copySourceWithVertex: a copy source read combines with a primitive read --------------

extern "C" void Test_graphicsTransitionCopySourceWithVertex(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "Bindful/transitionCopySource");

	Device dev = Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	c::SHFile files[2] = {};
	FileGuard fileGuard{ files, dev.alloc() };

	c::PipelineGraphicsInfo vertexInfo{};
	RenderTexture target;
	PipelineLayout layout;
	Pipeline vertexPipeline;
	DeviceBuffer sharedBuffer, copyDst;

	if(!setupTransitionBits(t, dev, files, vertexInfo, target, layout, vertexPipeline))
		return;

	if(!createPrimitiveBuffers(t, dev, sharedBuffer))
		return;

	const c::Bool copyDstCreated = dev.createBuffer(
		c::EDeviceBufferUsage_None, c::EGraphicsResourceFlag_CPUBacked, "Transition bits copy dst",
		sizeof(quad) + sizeof(quadIndices), copyDst, nullptr, e_rr
	);

	if(!copyDstCreated) {
		c::Test_print(t, "Device refuses the copy destination buffer, skipping the copy source row");
		t->err = c::Error_none();
		return;
	}

	CommandList list;

	if(beginTestList(t, dev, list, "copySourceListCreate", "copySourceBegin", e_rr)) {

		//The scope copies the shared buffer out, then binds it as vertex and index reads. The copy source
		// is a read, so it combines with the primitive reads into one transition

		CommandScope scope = list.scope({}, 1, {}, e_rr);

		c::Test_assert(t, "copySourceScope", (c::Bool) scope);

		const c::CopyBufferRegion region = {
			.srcOffset = 0, .dstOffset = 0,
			.length = sizeof(quad) + sizeof(quadIndices)
		};

		const c::Bool copied = scope.copyBuffer(sharedBuffer, copyDst, region, e_rr);
		c::Test_assert(t, "copySourceCopy", copied);

		CommandRender render = startDraw(t, scope, target, vertexPipeline);

		const c::Bool bound = render.setPrimitiveBuffers(primitiveBuffers(sharedBuffer), e_rr);
		c::Test_assert(t, "copySourcePrimitives", bound);

		(void) list.end(nullptr);
	}
}

// -- predicateWithVertex: a scope predicate read combines with a primitive read -----------

extern "C" void Test_graphicsTransitionPredicateWithVertex(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "Bindful/transitionPredicate");

	Device dev = Device::share(deviceRef);
	c::Error *e_rr = &t->err;

	if(!(dev.info().capabilities.flags.features2 & c::EGraphicsFeatures2_Predication)) {
		c::Test_print(t, "Device has no Predication capability, skipping the predicate row");
		return;
	}

	c::SHFile files[2] = {};
	FileGuard fileGuard{ files, dev.alloc() };

	c::PipelineGraphicsInfo vertexInfo{};
	RenderTexture target;
	PipelineLayout layout;
	Pipeline vertexPipeline;
	DeviceBuffer predicateShared;

	if(!setupTransitionBits(t, dev, files, vertexInfo, target, layout, vertexPipeline))
		return;

	//The predicate value comes first, 8-byte aligned as the predicate read expects, then the quad the
	// vertex and index reads bind

	const c::U64 predicateValue = 1;

	c::U8 predicateData[sizeof(c::U64) + sizeof(quad) + sizeof(quadIndices)]{};

	fillPrimitiveData(predicateData + sizeof(c::U64));

	c::Buffer valueRef = c::Buffer_createRefConst(&predicateValue, sizeof(predicateValue));

	c::Buffer_memcpy(c::Buffer_createRef(predicateData, sizeof(predicateValue)), valueRef);

	c::Buffer predicateRef = c::Buffer_createRefConst(predicateData, sizeof(predicateData));

	const c::Bool predicateCreated = dev.createBufferData(
		(c::EDeviceBufferUsage) (c::EDeviceBufferUsage_Predicate | c::EDeviceBufferUsage_Vertex | c::EDeviceBufferUsage_Index),
		c::EGraphicsResourceFlag_None,
		"Transition bits predicate primitives", &predicateRef, predicateShared, nullptr, e_rr
	);

	if(!predicateCreated) {
		c::Test_print(t, "Device refuses the predicate buffer, skipping the predicate row");
		return;
	}

	CommandList list;

	if(beginTestList(t, dev, list, "predicateListCreate", "predicateBegin", e_rr)) {

		//The buffer is the scope's predicate, so startScope injects its read; binding it as vertex and
		// index reads adds more reads, and reads combine

		CommandScope scope = list.scope(
			{ .id = 1, .predicate = &predicateShared, .predicateOffset = 0 }, e_rr
		);

		c::Test_assert(t, "predicateScope", (c::Bool) scope);

		CommandRender render = startDraw(t, scope, target, vertexPipeline);

		c::SetPrimitiveBuffersCmd primitives{};
		primitives.vertexBuffers[0] = predicateShared.handle();
		primitives.indexBuffer = predicateShared.handle();
		primitives.vertexOffsets[0] = sizeof(c::U64);
		primitives.indexOffset = sizeof(c::U64) + sizeof(quad);

		const c::Bool bound = render.setPrimitiveBuffers(primitives, e_rr);
		c::Test_assert(t, "predicatePrimitives", bound);

		(void) list.end(nullptr);
	}
}
