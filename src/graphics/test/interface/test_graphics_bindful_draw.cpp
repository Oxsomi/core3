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

//graphics/test/interface/test_graphics_bindful_draw.cpp
//
//Bindful draws: a graphics pipeline sourcing its color through a table, indirect dispatch from CPU and
//GPU written arguments, and the fixed function suite on a layout with no bindings at all.
//Split out of test_graphics_bindful.c, which had grown to 24 modules in one file.

//The shared helpers in terms of the handle types. Both C++ headers come BEFORE the block below: a
//standard header included after the C headers landed in oxc::c finds its guard already tripped and
//leaves its symbols in that namespace.

#include "test_graphics_shared.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and
//so cannot be reached through the c namespace.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/string_base.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_file.h"
	#include "formats/oiSH/sh_registers.h"
	#include "platforms/platform.h"
	#include "graphics/generic/blas.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/commands.h"
	#include "graphics/generic/depth_stencil.h"
	#include "graphics/generic/descriptor_heap.h"
	#include "graphics/generic/descriptor_layout.h"
	#include "graphics/generic/descriptor_table.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/instance.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/sampler.h"
	#include "graphics/generic/tlas.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc::gfx;
using namespace oxc::c;
using namespace oxc::gfxtest;

//Same namespace the C headers landed in, so the definitions here match the declarations in
//test_graphics_shared.h and the macros in those headers still expand to names that resolve.

//The shaders test file keeps its own copies of these, but those pass a NULL pipeline layout, which means
//the device's default (bindless) layout; everything here brings its own layout instead.

static Bool TestBindful_graphicsPipeline(
	Test *t,
	Device &dev,
	const SHFile *files,
	U64 fileCount,
	U16 vertexFile,
	U16 pixelFile,
	const C8 *vertexEntry,
	const C8 *pixelEntry,
	const PipelineGraphicsInfo &info,
	const oxc::gfx::PipelineLayout &layout,
	oxc::gfx::Pipeline &pipeline
) {

	const U32 vertexId = entry(t, dev, files[vertexFile], vertexEntry);
	const U32 pixelId = entry(t, dev, files[pixelFile], pixelEntry);

	if(vertexId == U32_MAX || pixelId == U32_MAX)
		return false;

	return Test_assert(t, "createGraphicsPipeline", dev.createGraphicsPipeline(
		info, files, fileCount, { { vertexEntry, vertexFile }, { pixelEntry, pixelFile } },
		"Bindful test graphics pipeline", pipeline, {}, &layout, &t->err
	));
}

//Opens a scope, starts a cleared render into the 8x8 target and binds the pipeline with full viewport and scissor

static DrawPass TestBindful_openDraw(
	Test *t, oxc::gfx::CommandList &commandList, U32 scopeId, RefPtr *target, const oxc::gfx::Pipeline &pipeline
) {

	Error *e_rr = &t->err;

	oxc::gfx::CommandScope scope = commandList.scope({}, scopeId, {}, e_rr);
	Bool ok = Test_assert(t, "scope", (Bool) scope);

	const AttachmentInfo color = { .image = target, .load = ELoadAttachmentType_Clear };

	CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, nullptr, e_rr);

	ok &= Test_assert(t, "renderStart", (Bool) render);
	ok &= Test_assert(t, "viewportScissor", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));

	const Bool bound = Test_assert(t, "bindPipeline", render.setGraphicsPipeline(pipeline, e_rr));

	return DrawPass{
		static_cast<oxc::gfx::CommandScope&&>(scope), static_cast<CommandRender&&>(render), bound && ok
	};
}

//Taken as the two halves rather than as a DrawPass, because the cases that need their own attachments open
//the scope and the render themselves and still close them the same way.

static Bool TestBindful_closeDraw(
	Test *t, oxc::gfx::CommandScope &scope, CommandRender &render, oxc::gfx::CommandList &commandList
) {
	Bool ok = Test_assert(t, "renderEnd", render.end(&t->err));
	ok &= Test_assert(t, "scopeEnd", scope.end(&t->err));
	return Test_assert(t, "end", commandList.end(&t->err)) && ok;
}

static Bool TestBindful_closeDraw(Test *t, DrawPass &pass, oxc::gfx::CommandList &commandList) {
	return TestBindful_closeDraw(t, pass.scope, pass.render, commandList);
}

// -- 44. Bindful draw: a graphics pipeline sourcing its color through a table ----

//The draw work op validates the same custom layout state the dispatches do, but through the graphics bind
// point (its own root signature slot on D3D12, its own descriptor set bind on Vulkan), which nothing else
// covers. A fullscreen triangle reads its color from a classic register and every pixel has to match it.

extern "C" void Test_graphicsBindfulDraw(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/draw");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping bindful draw tests");
		return;
	}

	OwnedSHFile vertexFile(dev.alloc()), pixelFile(dev.alloc());

	if (
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", vertexFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_ps.oiSH", pixelFile.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping bindful draw tests");
		return;
	}

	const SHFile files[2] = { vertexFile.list, pixelFile.list };

	const U32 vertexId = entry(t, dev, files[0], "main");
	const U32 pixelId = entry(t, dev, files[1], "main");

	if(vertexId == U32_MAX || pixelId == U32_MAX)
		return;

	oxc::gfx::DescriptorHeap heap;
	oxc::gfx::DescriptorLayout layout;
	oxc::gfx::DescriptorTable table;
	oxc::gfx::PipelineLayout pipelineLayout;
	oxc::gfx::Pipeline pipeline;
	oxc::gfx::DeviceBuffer color;
	oxc::gfx::RenderTexture target;
	oxc::gfx::CommandList commandList, emptyList;

	//The table holds no reference of its own, so its descriptor goes back before the buffer it names does.

	TableGuard tableGuard{ { &table } };

	//Only the pixel shader owns a register, but the layout comes from both stages on principle

	const U32 entryIds[1] = { pixelId };

	OwnedLayoutInfo layoutInfo(dev.alloc());

	if(!Test_assert(t, "detectLayout", dev.detectLayoutFromEntries(
		files[1], entryIds, 1, layoutInfo.list, EDescriptorLayoutFlags_None,
		(EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(layoutInfo.list, "Bindful draw layout", layout, e_rr)))
		return;

	DescriptorHeapInfo heapInfo = { .maxBuffersRW = 1, .maxDescriptorTables = 1 };

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Bindful draw heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Bindful draw table", table, EDescriptorTableFlags_None, e_rr
	)))
		return;

	//The color the pixel shader reads; exact in 8 bit UNORM so the byte compare can't flake

	const F32 colorData[4] = { 1, 102.f / 255, 51.f / 255, 1 };
	Buffer colorRef = Buffer_createRefConst(colorData, sizeof(colorData));

	if(!Test_assert(t, "colorCreate", dev.createBufferData(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead,
		"Bindful draw color", &colorRef, color, nullptr, e_rr
	)))
		return;

	const Descriptor colorDesc = Descriptor_buffer(color.handle(), 0, 0, NULL, 0);

	Test_assert(t, "setColor", table.setByName("color", colorDesc, 0, false, e_rr));

	if(!Test_assert(t, "targetCreate", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Bindful draw target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	PipelineLayoutInfo pipelineLayoutInfo = { .bindings = layout.handle() };

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Bindful draw pipeline layout", pipelineLayout, e_rr
	)))
		return;

	const PipelineGraphicsInfo pipelineInfo = {
		.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
		.attachmentCountExt = 1
	};

	if(!Test_assert(t, "pipelineCreate", dev.createGraphicsPipeline(
		pipelineInfo, files, 2, { { "main", 0 }, { "main", 1 } }, "Bindful draw pipeline", pipeline,
		{}, &pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "listCreate", dev.createCommandList(2 * KIBI, 32, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		oxc::gfx::CommandScope scope = commandList.scope(
			{ { .resource = color.handle(), .stage = EPipelineStage_Pixel } }, 1, {}, e_rr
		);

		Test_assert(t, "scope", (Bool) scope);
		Test_assert(t, "bindHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTable", scope.bindDescriptorTable(table, e_rr));

		//The test's own handle goes before the draw and before end(): a bound table stays alive from the bind on

		table.release();

		{
			CommandRender render = scope.render(
				I32x2_zero, I32x2_create2(8, 8),
				{ { .image = target.handle(), .load = ELoadAttachmentType_Clear } }, nullptr, e_rr
			);

			Test_assert(t, "renderStart", (Bool) render);
			Test_assert(t, "viewportScissor", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));
			Test_assert(t, "bindPipeline", render.setGraphicsPipeline(pipeline, e_rr));
			Test_assert(t, "draw", render.drawUnindexed(3, 1, e_rr));
			Test_assert(t, "renderEnd", render.end(e_rr));
		}

		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (submitAndWait(t, dev, commandList))
		(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
}

// -- 51. Bindful indirect dispatch: CPU written and GPU written arguments --------

//Indirect execution was proven only through bindless, so a device without it had none. Two cases here:
// arguments uploaded by the CPU and read at a nonzero offset, and arguments a dispatch writes on the GPU
// that the next scope consumes in the same submit.
//The consumer is the same write shader module 41 uses, so the values (i * 3 + 7) prove which threads ran:
// one group means 64 slots, the GPU written { 2, 1, 1 } means 128.

extern "C" void Test_graphicsBindfulIndirect(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "Bindful/indirect");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	OwnedSHFile writeFile(dev.alloc()), argsFile(dev.alloc());

	if (
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_write.oiSH", writeFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_write_args.oiSH", argsFile.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping bindful indirect tests");
		return;
	}

	const U32 writeId = entry(t, dev, writeFile.list, "main");
	const U32 argsId = entry(t, dev, argsFile.list, "main");

	if(writeId == U32_MAX || argsId == U32_MAX)
		return;

	oxc::gfx::DescriptorHeap heap;
	oxc::gfx::DescriptorLayout layoutWrite, layoutArgs;
	oxc::gfx::DescriptorTable tableCpu, tableGpu, tableArgs;
	oxc::gfx::PipelineLayout pipelineLayoutWrite, pipelineLayoutArgs;
	oxc::gfx::Pipeline pipelineWrite, pipelineArgs;
	oxc::gfx::DeviceBuffer outputCpu, outputGpu, cpuArgs, gpuArgs;
	oxc::gfx::CommandList commandList, emptyList;

	TableGuard tableGuard{ { &tableCpu, &tableGpu, &tableArgs } };

	OwnedLayoutInfo layoutWriteInfo(dev.alloc()), layoutArgsInfo(dev.alloc());

	if(!Test_assert(t, "detectLayoutWrite", dev.detectLayout(
		writeFile.list, writeId, layoutWriteInfo.list, nullptr, nullptr, {}, nullptr,
		EDescriptorLayoutFlags_None, (EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "detectLayoutArgs", dev.detectLayout(
		argsFile.list, argsId, layoutArgsInfo.list, nullptr, nullptr, {}, nullptr,
		EDescriptorLayoutFlags_None, (EDetectDescriptorLayoutFlags) 0, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutWriteCreate", dev.createDescriptorLayout(
		layoutWriteInfo.list, "Bindful indirect write layout", layoutWrite, e_rr
	)))
		return;

	if(!Test_assert(t, "layoutArgsCreate", dev.createDescriptorLayout(
		layoutArgsInfo.list, "Bindful indirect args layout", layoutArgs, e_rr
	)))
		return;

	DescriptorHeapInfo heapInfo = { .maxBuffersRW = 3, .maxDescriptorTables = 3 };

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Bindful indirect heap", heap, e_rr)))
		return;

	if(!Test_assert(t, "tableCpuCreate", heap.createTable(
		layoutWrite, "Bindful indirect CPU args table", tableCpu, EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "tableGpuCreate", heap.createTable(
		layoutWrite, "Bindful indirect GPU args table", tableGpu, EDescriptorTableFlags_None, e_rr
	)))
		return;

	if(!Test_assert(t, "tableArgsCreate", heap.createTable(
		layoutArgs, "Bindful indirect args writer table", tableArgs, EDescriptorTableFlags_None, e_rr
	)))
		return;

	//Separate outputs per case, so a case that silently did nothing can't pass on the other's values

	const EGraphicsResourceFlag writeBacked =
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked);

	if(!Test_assert(t, "outputCpuCreate", dev.createBuffer(
		EDeviceBufferUsage_None, writeBacked, "Bindful indirect CPU output", 64 * sizeof(U32),
		outputCpu, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "outputGpuCreate", dev.createBuffer(
		EDeviceBufferUsage_None, writeBacked, "Bindful indirect GPU output", 128 * sizeof(U32),
		outputGpu, nullptr, e_rr
	)))
		return;

	//The dispatch arguments sit at byte 16, so the read also proves offset addressing into the buffer

	const U32 cpuArgsData[8] = { 0, 0, 0, 0, 1, 1, 1, 0 };
	Buffer cpuArgsRef = Buffer_createRefConst(cpuArgsData, sizeof(cpuArgsData));

	if(!Test_assert(t, "cpuArgsCreate", dev.createBufferData(
		EDeviceBufferUsage_Indirect, EGraphicsResourceFlag_None,
		"Bindful indirect CPU args", &cpuArgsRef, cpuArgs, nullptr, e_rr
	)))
		return;

	if(!Test_assert(t, "gpuArgsCreate", dev.createBuffer(
		EDeviceBufferUsage_Indirect, EGraphicsResourceFlag_ShaderWrite,
		"Bindful indirect GPU args", 32, gpuArgs, nullptr, e_rr
	)))
		return;

	const Descriptor outputCpuDesc = Descriptor_buffer(outputCpu.handle(), 0, 0, NULL, 0);
	const Descriptor outputGpuDesc = Descriptor_buffer(outputGpu.handle(), 0, 0, NULL, 0);
	const Descriptor gpuArgsDesc = Descriptor_buffer(gpuArgs.handle(), 0, 0, NULL, 0);

	Test_assert(t, "setOutputCpu", tableCpu.setByName("output", outputCpuDesc, 0, false, e_rr));
	Test_assert(t, "setOutputGpu", tableGpu.setByName("output", outputGpuDesc, 0, false, e_rr));
	Test_assert(t, "setGpuArgs", tableArgs.setByName("args", gpuArgsDesc, 0, false, e_rr));

	PipelineLayoutInfo pipelineLayoutWriteInfo = { .bindings = layoutWrite.handle() };

	if(!Test_assert(t, "pipelineLayoutWriteCreate", dev.createPipelineLayout(
		pipelineLayoutWriteInfo, "Bindful indirect write pipeline layout", pipelineLayoutWrite, e_rr
	)))
		return;

	PipelineLayoutInfo pipelineLayoutArgsInfo = { .bindings = layoutArgs.handle() };

	if(!Test_assert(t, "pipelineLayoutArgsCreate", dev.createPipelineLayout(
		pipelineLayoutArgsInfo, "Bindful indirect args pipeline layout", pipelineLayoutArgs, e_rr
	)))
		return;

	if(!Test_assert(t, "pipelineWriteCreate", dev.createComputePipeline(
		writeFile.list, "main", "Bindful indirect write pipeline", pipelineWrite, {}, &pipelineLayoutWrite, e_rr
	)))
		return;

	if(!Test_assert(t, "pipelineArgsCreate", dev.createComputePipeline(
		argsFile.list, "main", "Bindful indirect args pipeline", pipelineArgs, {}, &pipelineLayoutArgs, e_rr
	)))
		return;

	if(!Test_assert(t, "listCreate", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	//The indirect buffer itself needs no transition; only a buffer a shader writes does

	const Transition outputCpuWrite = {
		.resource = outputCpu.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	const Transition argsWrite = {
		.resource = gpuArgs.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	const Transition outputGpuWrite = {
		.resource = outputGpu.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	//CPU written arguments: one group, so exactly the first 64 slots come back written

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	{
		oxc::gfx::CommandScope scope = commandList.scope({ outputCpuWrite }, 1, {}, e_rr);
		Test_assert(t, "scopeCpu", (Bool) scope);
		Test_assert(t, "bindHeapCpu", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTableCpu", scope.bindDescriptorTable(tableCpu, e_rr));
		Test_assert(t, "bindPipelineCpu", scope.setComputePipeline(pipelineWrite, e_rr));
		Test_assert(t, "dispatchIndirectCpu", scope.dispatchIndirect(cpuArgs, 16, e_rr));
		Test_assert(t, "scopeCpuEnd", scope.end(e_rr));
	}

	//GPU written arguments: the writer dispatch and its consumer live in one submit, so the arguments never
	// travel through the CPU

	{
		oxc::gfx::CommandScope scope = commandList.scope({ argsWrite }, 2, {}, e_rr);
		Test_assert(t, "scopeArgs", (Bool) scope);
		Test_assert(t, "bindHeapArgs", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTableArgs", scope.bindDescriptorTable(tableArgs, e_rr));
		Test_assert(t, "bindPipelineArgs", scope.setComputePipeline(pipelineArgs, e_rr));
		Test_assert(t, "dispatchArgs", scope.dispatch1D(1, e_rr));
		Test_assert(t, "scopeArgsEnd", scope.end(e_rr));
	}

	{
		oxc::gfx::CommandScope scope = commandList.scope({ outputGpuWrite }, 3, {}, e_rr);
		Test_assert(t, "scopeGpu", (Bool) scope);
		Test_assert(t, "bindHeapGpu", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "bindTableGpu", scope.bindDescriptorTable(tableGpu, e_rr));
		Test_assert(t, "bindPipelineGpu", scope.setComputePipeline(pipelineWrite, e_rr));
		Test_assert(t, "dispatchIndirectGpu", scope.dispatchIndirect(gpuArgs, 16, e_rr));
		Test_assert(t, "scopeGpuEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if (submitAndWait(t, dev, commandList)) {

		Bool okCpu = pullBuffer(t, dev, emptyList, outputCpu);
		Bool okGpu = pullBuffer(t, dev, emptyList, outputGpu);

		if (okCpu && okGpu) {

			const U32 *cpuValues = (const U32*) outputCpu.data()->cpuData.ptr;
			const U32 *gpuValues = (const U32*) outputGpu.data()->cpuData.ptr;

			Bool cpuMatch = true;

			for(U32 i = 0; i < 64; ++i)
				cpuMatch &= cpuValues[i] == i * 3 + 7;

			Test_assert(t, "cpuIndirectValues", cpuMatch);

			Bool gpuMatch = true;

			for(U32 i = 0; i < 128; ++i)
				gpuMatch &= gpuValues[i] == i * 3 + 7;

			Test_assert(t, "gpuIndirectValues", gpuMatch);
		}
	}
}

// -- 52. Fixed function draws on a layout with no bindings ----------------------

//Every draw capability the suite proves through the bindless module is really fixed function: depth test,
// multiple render targets, vertex and index fetch, scissor, indirect arguments and MSAA resolve touch no
// descriptor at all. Their shaders declare zero registers, so one pipeline layout with NO bindings serves
// all of them and no heap or table is ever bound, which is also a layout shape nothing else exercises.

extern "C" void Test_graphicsBindfulDrawFixed(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc::c;

	Test_setModule(t, "Bindful/drawFixed");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if (!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping fixed function draw tests");
		return;
	}

	//Slot order in the file list below, so a pipeline names its stages by index

	static const C8 *shaderPaths[] = {
		"//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH",        //0: fullscreen triangle
		"//OxC3_gtest/test_shaders/test_bindful_flat_ps.oiSH",        //1: constant color, no registers
		"//OxC3_gtest/test_shaders/test_depth_vs.oiSH",               //2: three triangles at fixed depths
		"//OxC3_gtest/test_shaders/test_depth_ps.oiSH",               //3: interpolated color
		"//OxC3_gtest/test_shaders/test_vertex_vs.oiSH",              //4: vertex buffer + instancing
		"//OxC3_gtest/test_shaders/test_draw_mrt_ps.oiSH",            //5: two targets, constant colors
		"//OxC3_gtest/test_shaders/test_depth_partial_vs.oiSH"        //6: partial coverage, for the resolve leg
	};

	//One guard covers the set rather than a per file OwnedSHFile that each carry the same allocator.

	SHFile files[7] = {};

	struct FileGuard {

		SHFile (&files)[7];
		const Allocator *alloc;

		~FileGuard() {

			for(U64 i = 0; i < 7; ++i)
				SHFile_free(&files[i], alloc);
		}
	} fileGuard{ files, dev.alloc() };

	Bool loadedAll = true;

	for(U64 i = 0; i < 7; ++i)
		loadedAll &= loadFile(t, shaderPaths[i], files[i]);

	if (!loadedAll) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping fixed function draw tests");
		return;
	}

	oxc::gfx::PipelineLayout pipelineLayout;
	oxc::gfx::RenderTexture target, mrtTarget;
	oxc::gfx::DepthStencil depth, msaaDepth, resolvedDepth;
	oxc::gfx::RenderTexture msaaDepthColor;
	oxc::gfx::Pipeline msaaDepthPipeline;
	oxc::gfx::DeviceBuffer vertexBuffer, indexBuffer, sharedBuffer, drawArgs;
	oxc::gfx::Pipeline flatPipeline, depthPipeline, vertexPipeline, mrtPipeline;
	oxc::gfx::CommandList commandList, emptyList;

	//A custom pipeline layout that declares nothing: the work ops accept it without a heap or a table,
	// which is what makes every draw below independent of the binding model

	PipelineLayoutInfo pipelineLayoutInfo {};

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Fixed function pipeline layout", pipelineLayout, e_rr
	)))
		return;

	if(!Test_assert(t, "targetCreate", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Fixed function target", target,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	const PipelineGraphicsInfo flatInfo = {
		.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
		.attachmentCountExt = 1
	};

	if(!TestBindful_graphicsPipeline(t, dev, files, 7, 0, 1, "main", "main", flatInfo, pipelineLayout, flatPipeline))
		return;

	if(!Test_assert(t, "listCreate", dev.createCommandList(8 * KIBI, 128, 32, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "emptyListCreate", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmpty", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmpty", emptyList.end(e_rr));

	//A plain fullscreen triangle first, so the later cases have a known good baseline to differ from

	Test_assert(t, "beginFlat", commandList.begin(true, e_rr));

	{
		DrawPass pass = TestBindful_openDraw(t, commandList, 1, target.handle(), flatPipeline);

		if (pass) {

			Test_assert(t, "drawFlat", pass.render.drawUnindexed(3, 1, e_rr));

			if(TestBindful_closeDraw(t, pass, commandList) && submitAndWait(t, dev, commandList))
				(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
		}
	}

	//Scissor: only the left half is drawn, the right half keeps the clear

	Test_assert(t, "beginScissor", commandList.begin(true, e_rr));

	{
		DrawPass pass = TestBindful_openDraw(t, commandList, 1, target.handle(), flatPipeline);

		if (pass) {

			Test_assert(t, "scissorHalf", pass.render.setScissor(I32x2_zero, I32x2_create2(4, 8), e_rr));
			Test_assert(t, "drawScissor", pass.render.drawUnindexed(3, 1, e_rr));

			if(TestBindful_closeDraw(t, pass, commandList) && submitAndWait(t, dev, commandList)) {

				TestShaderPixels pixels {};

				if (pullPixels(t, dev, emptyList, target.handle(), pixels)) {

					U32 matching = 0;

					for(U64 i = 0; i < 64; ++i)
						matching += pixels.pixels[i] == ((i & 7) < 4 ? 0xFF3366FFu : 0u);

					Test_assert(t, "scissorPixels", matching == 64);
				}
			}
		}
	}

	//Depth story in one draw: a far triangle writes, a nearer one passes, the farthest after it is rejected,
	// so the survivor's color and its exact depth prove both the accept and the reject path

	Test_assert(t, "depthCreate", dev.createDepthStencil(
		8, 8, EDepthStencilFormat_D32, false, "Fixed function depth", depth, EMSAASamples_Off, e_rr
	));

	PipelineGraphicsInfo depthInfo = flatInfo;
	depthInfo.depthStencil = { .flags = EDepthStencilFlags_DepthWrite, .depthCompare = ECompareOp_Gt };
	depthInfo.depthFormatExt = EDepthStencilFormat_D32;

	if (
		depth &&
		TestBindful_graphicsPipeline(t, dev, files, 7, 2, 3, "main", "main", depthInfo, pipelineLayout, depthPipeline)
	) {

		Test_assert(t, "beginDepth", commandList.begin(true, e_rr));

		const DepthStencilAttachmentInfo depthAttach = {
			.image = depth.handle(),
			.depthLoad = ELoadAttachmentType_Clear,
			.clearDepth = 0
		};

		oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scopeDepth", (Bool) scope);

		CommandRender render = scope.render(
			I32x2_zero, I32x2_create2(8, 8),
			{ { .image = target.handle(), .load = ELoadAttachmentType_Clear } }, &depthAttach, e_rr
		);

		Test_assert(t, "renderStartDepth", (Bool) render);
		Test_assert(t, "viewportScissorDepth", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));
		Test_assert(t, "bindDepth", render.setGraphicsPipeline(depthPipeline, e_rr));
		Test_assert(t, "drawDepth", render.drawUnindexed(9, 1, e_rr));

		if(TestBindful_closeDraw(t, scope, render, commandList) && submitAndWait(t, dev, commandList)) {

			(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF00FF00u);

			TestShaderPixels depthPixels {};

			if (pullPixels(t, dev, emptyList, depth.handle(), depthPixels)) {

				U32 matching = 0;

				for(U64 i = 0; i < 64; ++i) {

					F32 depthValue = 0;
					Buffer_memcpy(
						Buffer_createRef(&depthValue, sizeof(depthValue)),
						Buffer_createRefConst(&depthPixels.pixels[i], sizeof(U32))
					);

					const F32 delta = depthValue - 0.7f;
					matching += delta > -1e-6f && delta < 1e-6f;
				}

				Test_assert(t, "depthValues", matching == 64);
			}
		}
	}

	//Indexed and instanced draw through real buffers: instance 0 covers the left half, instance 1 the right,
	// so full coverage proves the index buffer, the vertex fetch and both instances all worked.
	//Both streams sit past zeros and are bound at an offset: one that was ignored fetches zero vertices or indices,
	// whose triangles cover nothing.

	const F32 quad[12] = { 0, 0, 0, 0, -1, -1, 1, -1, -1, 1, 1, 1 };
	const U16 quadIndices[8] = { 0, 0, 0, 1, 2, 2, 1, 3 };

	Buffer dataRef = Buffer_createRefConst(quad, sizeof(quad));

	Test_assert(t, "vertexBufferCreate", dev.createBufferData(
		EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None,
		"Fixed function vertices", &dataRef, vertexBuffer, nullptr, e_rr
	));

	dataRef = Buffer_createRefConst(quadIndices, sizeof(quadIndices));

	Test_assert(t, "indexBufferCreate", dev.createBufferData(
		EDeviceBufferUsage_Index, EGraphicsResourceFlag_None,
		"Fixed function indices", &dataRef, indexBuffer, nullptr, e_rr
	));

	//Both streams in one buffer: the vertices start at byte 16 and the indices at byte 52

	U8 sharedData[sizeof(quad) + sizeof(quadIndices)]{};

	Buffer_memcpy(Buffer_createRef(sharedData, sizeof(quad)), Buffer_createRefConst(quad, sizeof(quad)));

	Buffer_memcpy(
		Buffer_createRef(sharedData + sizeof(quad), sizeof(quadIndices)),
		Buffer_createRefConst(quadIndices, sizeof(quadIndices))
	);

	dataRef = Buffer_createRefConst(sharedData, sizeof(sharedData));

	Test_assert(t, "sharedBufferCreate", dev.createBufferData(
		(EDeviceBufferUsage) (EDeviceBufferUsage_Vertex | EDeviceBufferUsage_Index | EDeviceBufferUsage_Indirect),
		EGraphicsResourceFlag_None,
		"Fixed function shared primitives", &dataRef, sharedBuffer, nullptr, e_rr
	));

	PipelineGraphicsInfo vertexInfo = flatInfo;
	vertexInfo.vertexLayout.bufferStrides12_isInstance1[0] = sizeof(F32) * 2;
	vertexInfo.vertexLayout.attributes[0] = { .format = ETextureFormatId_RG32f };

	if (
		vertexBuffer && indexBuffer &&
		TestBindful_graphicsPipeline(t, dev, files, 7, 4, 1, "main", "main", vertexInfo, pipelineLayout, vertexPipeline)
	) {

		//A refused call invalidates its recording, so each runs on a list of its own that isn't reused

		auto refused = [&](const C8 *name, U64 indexOffset, U64 emptySlotOffset) {

			oxc::gfx::CommandList list;

			if(!Test_assert(t, "refusedListCreate", dev.createCommandList(KIBI, 16, 8, list, true, e_rr)))
				return;

			Test_assert(t, "refusedBegin", list.begin(true, e_rr));

			{
				DrawPass pass = TestBindful_openDraw(t, list, 1, target.handle(), vertexPipeline);

				SetPrimitiveBuffersCmd primitives {};
				primitives.vertexBuffers[0] = vertexBuffer.handle();
				primitives.indexBuffer = indexBuffer.handle();
				primitives.indexOffset = indexOffset;
				primitives.vertexOffsets[1] = emptySlotOffset;

				if(pass)
					Test_assert(t, name, !pass.render.setPrimitiveBuffers(primitives, nullptr));
			}

			(void) list.end(nullptr);
		};

		refused("unalignedOffsetRefused", 2, 0);
		refused("offsetWithoutBufferRefused", 0, 4);
		refused("offsetPastBufferRefused", sizeof(quadIndices), 0);

		Test_assert(t, "beginVertex", commandList.begin(true, e_rr));

		DrawPass pass = TestBindful_openDraw(t, commandList, 1, target.handle(), vertexPipeline);

		if (pass) {

			SetPrimitiveBuffersCmd primitives {};
			primitives.vertexBuffers[0] = vertexBuffer.handle();
			primitives.indexBuffer = indexBuffer.handle();
			primitives.isIndex32Bit = false;
			primitives.vertexOffsets[0] = 4 * sizeof(F32);
			primitives.indexOffset = 4;

			Test_assert(t, "setPrimitiveBuffers", pass.render.setPrimitiveBuffers(primitives, e_rr));
			Test_assert(t, "drawIndexed", pass.render.drawIndexed(6, 2, e_rr));

			if(TestBindful_closeDraw(t, pass, commandList) && submitAndWait(t, dev, commandList))
				(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
		}
	}

	SetPrimitiveBuffersCmd sharedPrimitives{};
	sharedPrimitives.vertexBuffers[0] = sharedBuffer.handle();
	sharedPrimitives.indexBuffer = sharedBuffer.handle();
	sharedPrimitives.vertexOffsets[0] = 16;
	sharedPrimitives.indexOffset = sizeof(quad) + 4;

	if(sharedBuffer && vertexPipeline) {

		Test_assert(t, "beginShared", commandList.begin(true, e_rr));

		DrawPass pass = TestBindful_openDraw(t, commandList, 1, target.handle(), vertexPipeline);

		if(pass) {

			const Bool bound = Test_assert(
				t, "setSharedPrimitiveBuffers", pass.render.setPrimitiveBuffers(sharedPrimitives, e_rr)
			);

			//A buffer already merged into a vertex and an index read accepts both reads again

			const Bool boundAgain = Test_assert(
				t, "setSharedPrimitiveBuffersAgain", pass.render.setPrimitiveBuffers(sharedPrimitives, e_rr)
			);

			if(bound && boundAgain)
				Test_assert(t, "drawSharedIndexed", pass.render.drawIndexed(6, 2, e_rr));

			if (
				bound && boundAgain && TestBindful_closeDraw(t, pass, commandList) &&
				submitAndWait(t, dev, commandList)
			)
				(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
		}
	}

	//A vertex and index read and an indirect read are separate read bits that merge into one state, so
	// drawIndirect after setPrimitiveBuffers is accepted; it is not submitted, so it keeps its own list

	if(sharedBuffer && vertexPipeline) {

		oxc::gfx::CommandList list;

		if (
			Test_assert(t, "indirectListCreate", dev.createCommandList(KIBI, 16, 8, list, true, e_rr)) &&
			Test_assert(t, "indirectBegin", list.begin(true, e_rr))
		) {

			DrawPass pass = TestBindful_openDraw(t, list, 1, target.handle(), vertexPipeline);

			if(pass) {

				Test_assert(t, "indirectPrimitiveBuffers", pass.render.setPrimitiveBuffers(sharedPrimitives, e_rr));

				const Bool indirectResult = pass.render.drawIndirect(sharedBuffer, 0, 1, false, e_rr);

				Test_assert(t, "indirectAfterPrimitives", indirectResult);
			}

			(void) list.end(nullptr);
		}
	}

	//The reverse order merges the same way: setPrimitiveBuffers after drawIndirect adds the vertex and
	// index bits to the indirect read

	if(sharedBuffer && vertexPipeline) {

		oxc::gfx::CommandList list;

		if (
			Test_assert(t, "indirectFirstListCreate", dev.createCommandList(KIBI, 16, 8, list, true, e_rr)) &&
			Test_assert(t, "indirectFirstBegin", list.begin(true, e_rr))
		) {

			DrawPass pass = TestBindful_openDraw(t, list, 1, target.handle(), vertexPipeline);

			if(pass) {

				const Bool indirectResult = pass.render.drawIndirect(sharedBuffer, 0, 1, false, nullptr);

				Test_assert(t, "indirectBeforePrimitives", indirectResult);

				const Bool bound = pass.render.setPrimitiveBuffers(sharedPrimitives, e_rr);

				Test_assert(t, "primitivesAfterIndirect", bound);
			}

			(void) list.end(nullptr);
		}
	}

	//A write combined with a different state is refused: InvalidOperation, errorSubId 4

	oxc::gfx::DeviceBuffer writableBuffer;

	const Bool writableCreated = dev.createBufferData(
		(EDeviceBufferUsage) (EDeviceBufferUsage_Vertex | EDeviceBufferUsage_Index | EDeviceBufferUsage_Indirect),
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Fixed function writable primitives", &dataRef, writableBuffer, nullptr, nullptr
	);

	if(!writableCreated)
		Test_print(t, "Device refuses ShaderWrite with vertex usage, skipping the write rows");

	if(writableCreated) {

		oxc::gfx::CommandList list;

		if (
			Test_assert(t, "writeListCreate", dev.createCommandList(KIBI, 16, 8, list, true, e_rr)) &&
			Test_assert(t, "writeBegin", list.begin(true, e_rr))
		) {

			const Transition writeTransition = {
				.resource = writableBuffer.handle(), .stage = EPipelineStage_Compute, .isWrite = true
			};

			oxc::gfx::CommandScope scope = list.scopeSpan(&writeTransition, 1, 1, nullptr, 0, e_rr);

			const AttachmentInfo color = { .image = target.handle(), .load = ELoadAttachmentType_Clear };
			oxc::gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, nullptr, e_rr);

			SetPrimitiveBuffersCmd writablePrimitives{};
			writablePrimitives.vertexBuffers[0] = writableBuffer.handle();
			writablePrimitives.indexBuffer = writableBuffer.handle();
			writablePrimitives.vertexOffsets[0] = 16;
			writablePrimitives.indexOffset = sizeof(quad) + 4;

			Error err = Error_none();
			Test_assert(t, "writeThenReadRefused", !render.setPrimitiveBuffers(writablePrimitives, &err));
			Test_assert(t, "writeThenReadError", err.genericError == EGenericError_InvalidOperation);
			Test_assert(t, "writeThenReadSubId", err.errorSubId == 4);

			(void) list.end(nullptr);
		}
	}

	//A shader read combines with the vertex, index and indirect reads of the same buffer

	oxc::gfx::DeviceBuffer shaderReadBuffer;

	const Bool shaderReadCreated = dev.createBufferData(
		(EDeviceBufferUsage) (EDeviceBufferUsage_Vertex | EDeviceBufferUsage_Index | EDeviceBufferUsage_Indirect),
		EGraphicsResourceFlag_ShaderRead,
		"Fixed function shader read primitives", &dataRef, shaderReadBuffer, nullptr, nullptr
	);

	if(!shaderReadCreated)
		Test_print(t, "Device refuses ShaderRead with vertex usage, skipping the shader read row");

	if(shaderReadCreated && vertexPipeline) {

		oxc::gfx::CommandList list;

		if (
			Test_assert(t, "shaderReadListCreate", dev.createCommandList(KIBI, 16, 8, list, true, e_rr)) &&
			Test_assert(t, "shaderReadBegin", list.begin(true, e_rr))
		) {

			const Transition readTransition = {
				.resource = shaderReadBuffer.handle(), .stage = EPipelineStage_Vertex, .isWrite = false
			};

			oxc::gfx::CommandScope scope = list.scopeSpan(&readTransition, 1, 1, nullptr, 0, e_rr);

			const AttachmentInfo color = { .image = target.handle(), .load = ELoadAttachmentType_Clear };
			oxc::gfx::CommandRender render = scope.render(I32x2_zero, I32x2_create2(8, 8), { color }, nullptr, e_rr);
			(void) render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr);
			(void) render.setGraphicsPipeline(vertexPipeline, e_rr);

			SetPrimitiveBuffersCmd readPrimitives{};
			readPrimitives.vertexBuffers[0] = shaderReadBuffer.handle();
			readPrimitives.indexBuffer = shaderReadBuffer.handle();
			readPrimitives.vertexOffsets[0] = 16;
			readPrimitives.indexOffset = sizeof(quad) + 4;

			Test_assert(t, "shaderReadPrimitives", render.setPrimitiveBuffers(readPrimitives, e_rr));
			Test_assert(t, "shaderReadIndirect", render.drawIndirect(shaderReadBuffer, 0, 1, false, e_rr));

			(void) list.end(nullptr);
		}
	}

	//An attribute's bounds follow the stride of the buffer its bufferId4 names, not the slot it sits in

	using namespace oxc::c;

	PipelineGraphicsInfo slotInfo = vertexInfo;
	slotInfo.vertexLayout.bufferStrides12_isInstance1[0] = 0;
	slotInfo.vertexLayout.bufferStrides12_isInstance1[1] = sizeof(F32) * 2;
	slotInfo.vertexLayout.attributes[0] = { .bufferId4 = 1, .format = ETextureFormatId_RG32f };

	oxc::gfx::Pipeline slotPipeline;

	Test_assert(t, "vertexInSlotOne", dev.createGraphicsPipeline(
		slotInfo, files, 7, { { "main", 4 }, { "main", 1 } }, "Slot stride attribute", slotPipeline, {},
		&pipelineLayout, e_rr
	));

	PipelineGraphicsInfo slotInfoTwo = vertexInfo;
	slotInfoTwo.vertexLayout.bufferStrides12_isInstance1[0] = sizeof(F32) * 2;
	slotInfoTwo.vertexLayout.bufferStrides12_isInstance1[1] = sizeof(F32);
	slotInfoTwo.vertexLayout.attributes[0] = { .bufferId4 = 1, .format = ETextureFormatId_RG32f };

	Error slotErr = Error_none();
	oxc::gfx::Pipeline slotTwoPipeline;
	const Bool slotRefused = !dev.createGraphicsPipeline(
		slotInfoTwo, files, 7, { { "main", 4 }, { "main", 1 } }, "Slot stride attribute two", slotTwoPipeline, {},
		&pipelineLayout, &slotErr
	);

	Test_assert(t, "strideAtFetchBuffer", slotRefused && !slotTwoPipeline &&
		slotErr.genericError == EGenericError_OutOfBounds && slotErr.paramId == 0 &&
		slotErr.errorSubId == 0 && slotErr.paramValue0 == 8 && slotErr.paramValue1 == 4
	);

	//Indirect draw from CPU written arguments: 3 vertices, 1 instance, so it lands the same fullscreen pixels

	const U32 drawArgsData[4] = { 3, 1, 0, 0 };
	dataRef = Buffer_createRefConst(drawArgsData, sizeof(drawArgsData));

	Test_assert(t, "drawArgsCreate", dev.createBufferData(
		EDeviceBufferUsage_Indirect, EGraphicsResourceFlag_None,
		"Fixed function draw args", &dataRef, drawArgs, nullptr, e_rr
	));

	if (drawArgs) {

		Test_assert(t, "beginIndirect", commandList.begin(true, e_rr));

		DrawPass pass = TestBindful_openDraw(t, commandList, 1, target.handle(), flatPipeline);

		if (pass) {

			Test_assert(t, "drawIndirect", pass.render.drawIndirect(drawArgs, 0, 1, false, e_rr));

			if(TestBindful_closeDraw(t, pass, commandList) && submitAndWait(t, dev, commandList))
				(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
		}
	}

	//Multiple render targets: each target gets its own constant, so a swapped or shared attachment shows up

	Test_assert(t, "mrtTargetCreate", dev.createRenderTexture(
		8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Fixed function MRT target", mrtTarget,
		EMSAASamples_Off, nullptr, e_rr
	));

	PipelineGraphicsInfo mrtInfo = {
		.attachmentFormatsExt = { ETextureFormatId_RGBA8, ETextureFormatId_RGBA8 },
		.attachmentCountExt = 2
	};

	if (
		mrtTarget &&
		TestBindful_graphicsPipeline(t, dev, files, 7, 0, 5, "main", "mainMrt", mrtInfo, pipelineLayout, mrtPipeline)
	) {

		Test_assert(t, "beginMrt", commandList.begin(true, e_rr));

		oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scopeMrt", (Bool) scope);

		CommandRender render = scope.render(
			I32x2_zero, I32x2_create2(8, 8),
			{
				{ .image = target.handle(), .load = ELoadAttachmentType_Clear },
				{ .image = mrtTarget.handle(), .load = ELoadAttachmentType_Clear }
			},
			nullptr, e_rr
		);

		Test_assert(t, "renderStartMrt", (Bool) render);
		Test_assert(t, "viewportScissorMrt", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));
		Test_assert(t, "bindMrt", render.setGraphicsPipeline(mrtPipeline, e_rr));
		Test_assert(t, "drawMrt", render.drawUnindexed(3, 1, e_rr));

		if(TestBindful_closeDraw(t, scope, render, commandList) && submitAndWait(t, dev, commandList)) {
			(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
			(void) checkPixels(t, dev, emptyList, mrtTarget.handle(), 0xFF00CC00u);
		}
	}

	//MSAA: the multisampled target resolves into the readback target, so every resolved pixel is the constant

	const EMSAASamples msaaCounts[3] = { EMSAASamples_x4, EMSAASamples_x2Ext, EMSAASamples_x8Ext };
	const EGraphicsDataTypes msaaTypes[3] = {
		(EGraphicsDataTypes) 0, EGraphicsDataTypes_MSAA2x, EGraphicsDataTypes_MSAA8x
	};

	for (U64 m = 0; m < 3; ++m) {

		if(msaaTypes[m] && !(dev.info().capabilities.flags.dataTypes & msaaTypes[m]))
			continue;

		//Declared per iteration, so each count gets its own target and pipeline and the previous pair is
		//released on the way out rather than by hand.

		oxc::gfx::RenderTexture msaaTarget;
		oxc::gfx::Pipeline msaaPipeline;

		if(!Test_assert(t, "msaaTargetCreate", dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Fixed function MSAA target",
			msaaTarget, msaaCounts[m], nullptr, e_rr
		)))
			break;

		PipelineGraphicsInfo msaaInfo = flatInfo;
		msaaInfo.msaa = (U8) msaaCounts[m];

		if(!TestBindful_graphicsPipeline(t, dev, files, 7, 0, 1, "main", "main", msaaInfo, pipelineLayout, msaaPipeline))
			break;

		Test_assert(t, "beginMsaa", commandList.begin(true, e_rr));

		oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "scopeMsaa", (Bool) scope);

		const AttachmentInfo msaaColor = {
			.image = msaaTarget.handle(),
			.load = ELoadAttachmentType_Clear,
			.resolveMode = EMSAAResolveMode_Average,
			.resolveImage = target.handle()
		};

		CommandRender render = scope.render(
			I32x2_zero, I32x2_create2(8, 8), { msaaColor }, nullptr, e_rr
		);

		Test_assert(t, "renderStartMsaa", (Bool) render);
		Test_assert(t, "viewportScissorMsaa", render.setViewportAndScissor(I32x2_zero, I32x2_zero, e_rr));
		Test_assert(t, "bindMsaa", render.setGraphicsPipeline(msaaPipeline, e_rr));
		Test_assert(t, "drawMsaa", render.drawUnindexed(3, 1, e_rr));

		if(TestBindful_closeDraw(t, scope, render, commandList) && submitAndWait(t, dev, commandList))
			(void) checkPixels(t, dev, emptyList, target.handle(), 0xFF3366FFu);
	}

	//A multisampled DEPTH attachment resolving into a single sample one, which nothing exercised before and
	// which turned out to be broken on both backends: Vulkan wanted a color attachment scope for the resolve
	// even on depth, and D3D12 was handing ResolveSubresource a DSV format it refuses outright.
	//
	//The geometry covers only PART of the pixels it touches (mainPartial's diagonal), which is what makes the
	// resolve MODE observable: a fullscreen triangle leaves every sample of a pixel holding the same depth, so
	// min, max and average all agree and a backend that ignores the mode passes for the wrong reason. That is
	// exactly what hid D3D12 calling ResolveSubresource, which has no mode parameter and always averages.
	//
	//The same scene is resolved three times, once per mode, and the assertions are about how the three
	// RELATE rather than about which pixels the rasterizer decided to split: a pixel is fully covered
	// (0.7 everywhere), fully uncovered (the 0 clear) or split, and only a split one can make min and max
	// disagree. Position agnostic on purpose, since sample locations and the NDC y direction are not ours
	// to pin down here.

	const Bool canResolveDepth = (dev.info().capabilities.flags.dataTypes & EGraphicsDataTypes_MSAA2x) != 0;

	if (!canResolveDepth)
		Test_print(t, "Device lacks 2x MSAA, skipping the depth resolve leg");

	if (canResolveDepth) {

		Bool madeDepthResolve = Test_assert(t, "msaaDepthCreate", dev.createDepthStencil(
			8, 8, EDepthStencilFormat_D32, false, "Fixed function MSAA depth", msaaDepth,
			EMSAASamples_x2Ext, e_rr
		));

		madeDepthResolve &= Test_assert(t, "resolvedDepthCreate", dev.createDepthStencil(
			8, 8, EDepthStencilFormat_D32, true, "Fixed function resolved depth", resolvedDepth,
			EMSAASamples_Off, e_rr
		));

		madeDepthResolve &= Test_assert(t, "msaaDepthColorCreate", dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Fixed function MSAA depth color",
			msaaDepthColor, EMSAASamples_x2Ext, nullptr, e_rr
		));

		PipelineGraphicsInfo msaaDepthInfo = flatInfo;
		msaaDepthInfo.depthStencil = {
			.flags = EDepthStencilFlags_DepthWrite, .depthCompare = ECompareOp_Gt
		};

		msaaDepthInfo.depthFormatExt = EDepthStencilFormat_D32;
		msaaDepthInfo.msaa = EMSAASamples_x2Ext;

		madeDepthResolve = madeDepthResolve && TestBindful_graphicsPipeline(
			t, dev, files, 7, 6, 3, "main", "main", msaaDepthInfo, pipelineLayout, msaaDepthPipeline
		);

		//Min and Max only. Average is what startRenderExt now refuses for a depth plane, since it is the zero
		// value of the enum and so the one a caller lands on by forgetting the field, and averaging depth is
		// not something an implementation has to support.

		const EMSAAResolveMode resolveModes[2] = { EMSAAResolveMode_Min, EMSAAResolveMode_Max };

		F32 resolved[2][64] = {};
		Bool pulledAll = madeDepthResolve;

		for (U64 m = 0; m < 2 && pulledAll; ++m) {

			Test_assert(t, "beginDepthResolve", commandList.begin(true, e_rr));

			const AttachmentInfo depthResolveColor = {
				.image = msaaDepthColor.handle(),
				.load = ELoadAttachmentType_Clear,
				.resolveMode = EMSAAResolveMode_Average,
				.resolveImage = target.handle()
			};

			const DepthStencilAttachmentInfo depthResolveAttach = {
				.image = msaaDepth.handle(),
				.resolveImage = resolvedDepth.handle(),
				.depthLoad = ELoadAttachmentType_Clear,
				//U8 in the C struct, which documents the enum it carries (see PipelineGraphicsInfo::msaa)

				.depthStencilResolve = (U8) resolveModes[m],
				.clearDepth = 0
			};

			oxc::gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
			Test_assert(t, "scopeDepthResolve", (Bool) scope);

			CommandRender render = scope.render(
				I32x2_zero, I32x2_create2(8, 8), { depthResolveColor }, &depthResolveAttach, e_rr
			);

			Test_assert(t, "renderStartDepthResolve", (Bool) render);

			Test_assert(t, "viewportScissorDepthResolve", render.setViewportAndScissor(
				I32x2_zero, I32x2_zero, e_rr
			));

			Test_assert(t, "bindDepthResolve", render.setGraphicsPipeline(msaaDepthPipeline, e_rr));
			Test_assert(t, "drawDepthResolve", render.drawUnindexed(6, 1, e_rr));

			pulledAll =
				TestBindful_closeDraw(t, scope, render, commandList) &&
				submitAndWait(t, dev, commandList);

			if (!pulledAll)
				break;

			TestShaderPixels depthPixels {};
			pulledAll = pullPixels(t, dev, emptyList, resolvedDepth.handle(), depthPixels);

			if (!pulledAll)
				break;

			for(U64 i = 0; i < 64; ++i)
				Buffer_memcpy(
					Buffer_createRef(&resolved[m][i], sizeof(F32)),
					Buffer_createRefConst(&depthPixels.pixels[i], sizeof(U32))
				);
		}

		if (pulledAll) {

			//D32 holds both 0 and 0.7f exactly as they went in, so nothing here needs real tolerance; eps is
			// only there so the comparisons read as float ones.

			const F32 eps = 1e-6f;
			const F32 drawn = 0.7f;

			U32 ordered = 0, sampleValued = 0, covered = 0, uncovered = 0, split = 0, splitCorrect = 0;

			for (U64 i = 0; i < 64; ++i) {

				const F32 minV = resolved[0][i], maxV = resolved[1][i];

				ordered += minV <= maxV + eps;

				//Both modes hand back one of the samples, never a blend of them, which is what an averaging
				// backend would produce for a split pixel (0.35) and is caught right here.

				const Bool minIsSample = minV < eps || (minV > drawn - eps && minV < drawn + eps);
				const Bool maxIsSample = maxV < eps || (maxV > drawn - eps && maxV < drawn + eps);

				sampleValued += minIsSample && maxIsSample;

				if (maxV > minV + eps) {

					++split;

					//A split pixel holds one cleared sample and one the quad wrote, so min has to be the
					// clear and max the drawn depth. Swapped modes land here with the two the other way up.

					splitCorrect += minV < eps && maxV > drawn - eps && maxV < drawn + eps;
				}

				else if(minV > drawn - eps)
					++covered;

				else if(maxV < eps)
					++uncovered;
			}

			Test_assert(t, "depthResolveOrdered", ordered == 64);
			Test_assert(t, "depthResolveSampleValued", sampleValued == 64);

			//The whole point: a backend that ignores the mode resolves both passes the same way, so nothing
			// is split and this is the assert that catches it.

			Test_assert(t, "depthResolveModesDiffer", split > 0);
			Test_assert(t, "depthResolveSplitPixels", splitCorrect == split);

			//The edge has to leave pixels on both sides of it, or the split ones above prove nothing about
			// the geometry being partially covered rather than the resolve being noise.

			Test_assert(t, "depthResolveCovered", covered > 0);
			Test_assert(t, "depthResolveUncovered", uncovered > 0);
		}
	}
}
