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

//tools/oxc3_cli/profile_gpu_overhead.c
//
//`OxC3 profile gpu_overhead`: what a command costs by itself, timed with commands that do nothing.
//GPU tests are timed by timestamps and CPU tests by the clock.
//A timed run aims at PROFILE_GPU_TARGET_NS, but does no more than the test's maximum count.
//The pipelines use the leanest bindful layout, which stays within the 13 DWORDs past which OxC3 warns on D3D12.

#include "tools/oxc3_cli/profile_gpu.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "platforms/platform.h"
#include "platforms/logx.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/render_texture.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/descriptor_table.h"
#include "types/container/texture_format.h"
#include "types/math/vec2i.h"
#include "types/base/time.h"
#include "types/base/constants.h"
#include "types/base/error.h"

//A calibration starts from runs of PROFILE_GPU_OVERHEAD_PROBE, which is also the fewest a timed run does.
//The most differ per test: a dependent dispatch takes a scope of its own, which costs far more recording memory.

#define PROFILE_GPU_OVERHEAD_PROBE 16
#define PROFILE_GPU_OVERHEAD_MAX_COMMANDS 16384
#define PROFILE_GPU_OVERHEAD_MAX_SCOPES 4096
#define PROFILE_GPU_OVERHEAD_MAX_SUBMITS 4096
#define PROFILE_GPU_OVERHEAD_RENDER_SIZE 8

//Mirrors the HLSL OverheadPush.

typedef struct ProfileGpuOverheadPush {
	U32 key;                   //U32_MAX, which no thread index of one group reaches
	U32 padding[3];
} ProfileGpuOverheadPush;

//Mirrors the HLSL OverheadDrawPush.

typedef struct ProfileGpuOverheadDrawPush {
	F32 scale;                 //0: the corners of every triangle coincide
	U32 padding[3];
} ProfileGpuOverheadDrawPush;

typedef struct ProfileGpuOverhead {

	GraphicsDeviceRef *dev;
	SHFile file, drawFile;
	CommandListRef *emptyList;         //Recorded once, to wait out timestamps and to time a round trip with

	//A test's own, released after it, the list too so a failed recording can't leave the next test an open list

	CommandListRef *list;
	DeviceBufferRef *output;
	RenderTextureRef *target;
	PipelineLayoutRef *layout;
	PipelineRef *pipeline;

	const C8 *unsupported;             //What the device lacks, when a test's prepare found it can't run there

	ProfileGpuOverheadPush dispatchPush;
	ProfileGpuOverheadDrawPush drawPush;
	Buffer push;                       //One of the two, as large as the pipeline's layout reflected it
	Descriptor outputDescriptor;
	U32 count;
	U32 padding;

} ProfileGpuOverhead;

//Prepare returns false without an error and sets unsupported when the device can't run the test.
//Measure times `runs` runs after an untimed one and returns the fastest in ns.

typedef Bool (*ProfileGpuOverheadPrepare)(ProfileGpuOverhead *o, Error *e_rr);
typedef Bool (*ProfileGpuOverheadMeasure)(ProfileGpuOverhead *o, U32 count, U32 runs, U64 *bestNs, Error *e_rr);

//Pipelines

//The entry's layout from ProfileGpu_createLayout, and push constants that the given ones cover.

static Bool ProfileGpuOverhead_createLayout(
	ProfileGpuOverhead *o, const SHFile *file, U32 entryId, U32 visibility, Buffer push, Error *e_rr
) {

	Bool s_uccess = true;
	U32 pushSize = 0;

	gotoIfError3(clean, ProfileGpu_createLayout(
		o->dev, file, entryId, visibility, "Profile overhead layout", &pushSize, &o->layout, e_rr
	));

	if(!pushSize || pushSize > Buffer_length(push))
		retError(clean, Error_invalidState(
			0, "ProfileGpuOverhead_createLayout() the entry's push constants aren't the ones profile_gpu_overhead.c mirrors"
		));

	o->push = Buffer_createRefConst(push.ptr, pushSize);

clean:
	return s_uccess;
}

static Bool ProfileGpuOverhead_prepareDispatch(ProfileGpuOverhead *o, Error *e_rr) {

	Bool s_uccess = true;
	const CharString entry = CharString_createRefCStrConst("emptyDispatch");
	const CharString name = CharString_createRefCStrConst("Profile empty dispatch");
	const CharString outputName = CharString_createRefCStrConst("Profile overhead output");
	const U32 entryId = GraphicsDeviceRef_getFirstShaderEntry(o->dev, &o->file, &entry, NULL, NULL, 0, 0);

	const Buffer push = Buffer_createRefConst(&o->dispatchPush, sizeof(o->dispatchPush));

	if (entryId == U32_MAX) {
		o->unsupported = "no binary of the shader runs on it";
		return false;
	}

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		o->dev, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderWrite, NULL, &outputName, 64, &o->output, e_rr
	));

	gotoIfError3(clean, ProfileGpuOverhead_createLayout(
		o, &o->file, entryId, (U32) 1 << EGfxPipelineStage_Compute, push, e_rr
	));

	gotoIfError3(clean, GraphicsDeviceRef_createPipelineCompute(
		o->dev, &o->file, &name, entryId, &entry, EPipelineFlags_None, o->layout, &o->pipeline, e_rr
	));

	o->outputDescriptor = Descriptor_buffer(o->output, 0, 0, NULL, 0);

clean:
	return s_uccess;
}

//The draw's push constants are visible to both of its stages.

static Bool ProfileGpuOverhead_prepareDraw(ProfileGpuOverhead *o, Error *e_rr) {

	Bool s_uccess = true;
	const CharString vertex = CharString_createRefCStrConst("emptyDrawVertex");
	const CharString pixel = CharString_createRefCStrConst("emptyDrawPixel");
	const CharString name = CharString_createRefCStrConst("Profile empty draw");
	const CharString targetName = CharString_createRefCStrConst("Profile overhead target");
	const U32 vertexId = GraphicsDeviceRef_getFirstShaderEntry(o->dev, &o->drawFile, &vertex, NULL, NULL, 0, 0);
	const U32 pixelId = GraphicsDeviceRef_getFirstShaderEntry(o->dev, &o->drawFile, &pixel, NULL, NULL, 0, 0);
	const U32 stagesReading = ((U32) 1 << EGfxPipelineStage_Vertex) | ((U32) 1 << EGfxPipelineStage_Pixel);
	const Buffer push = Buffer_createRefConst(&o->drawPush, sizeof(o->drawPush));

	const PipelineStage stageArr[2] = {
		(PipelineStage) { .binaryId = vertexId },
		(PipelineStage) { .binaryId = pixelId }
	};

	ListPipelineStage stages = (ListPipelineStage) { 0 };
	ListSHFile files = (ListSHFile) { 0 };

	if (!ProfileGpu_hasFeature(o->dev, EGraphicsFeatures_DirectRendering)) {
		o->unsupported = "needs direct rendering";
		return false;
	}

	if (vertexId == U32_MAX || pixelId == U32_MAX) {
		o->unsupported = "no binary of the shaders runs on it";
		return false;
	}

	gotoIfError3(clean, GraphicsDeviceRef_createRenderTexture(
		o->dev, ETextureType_2D, PROFILE_GPU_OVERHEAD_RENDER_SIZE, PROFILE_GPU_OVERHEAD_RENDER_SIZE, 1, ETextureFormatId_RGBA8,
		EGraphicsResourceFlag_None, EMSAASamples_Off, NULL, &targetName, &o->target, e_rr
	));

	gotoIfError3(clean, ProfileGpuOverhead_createLayout(o, &o->drawFile, vertexId, stagesReading, push, e_rr));
	gotoIfError3(clean, ListPipelineStage_createRefConst(stageArr, 2, &stages, e_rr));
	gotoIfError3(clean, ListSHFile_createRefConst(&o->drawFile, 1, &files, e_rr));

	const PipelineGraphicsInfo info = (PipelineGraphicsInfo) {
		.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
		.attachmentCountExt = 1
	};

	gotoIfError3(clean, GraphicsDeviceRef_createPipelineGraphics(
		o->dev, &files, &stages, &info, &name, EPipelineFlags_None, o->layout, &o->pipeline, e_rr
	));

clean:
	return s_uccess;
}

//GPU timings

static Bool ProfileGpuOverhead_bindDispatch(CommandListRef *list, const ProfileGpuOverhead *o, Error *e_rr) {

	Bool s_uccess = true;
	ListDescriptor outputs = (ListDescriptor) { 0 };

	gotoIfError3(clean, ListDescriptor_createRefConst(&o->outputDescriptor, 1, &outputs, e_rr));
	gotoIfError3(clean, CommandListRef_setComputePipeline(list, o->pipeline, e_rr));
	gotoIfError3(clean, CommandListRef_setPushConstants(list, o->push, e_rr));
	gotoIfError3(clean, CommandListRef_setPushDescriptors(list, &outputs, e_rr));

clean:
	return s_uccess;
}

static Bool ProfileGpuOverhead_recordDispatches(CommandListRef *list, U32 run, void *user, Error *e_rr) {

	(void) run;

	Bool s_uccess = true;
	const ProfileGpuOverhead *o = (const ProfileGpuOverhead*) user;

	gotoIfError3(clean, ProfileGpuOverhead_bindDispatch(list, o, e_rr));

	for(U32 i = 0; i < o->count; ++i)
		gotoIfError3(clean, CommandListRef_dispatch1D(list, 1, e_rr));

clean:
	return s_uccess;
}

//One scope of dispatches, which nothing orders, so a GPU can start the next before the last one finished.

static Bool ProfileGpuOverhead_measureDispatches(ProfileGpuOverhead *o, U32 count, U32 runs, U64 *bestNs, Error *e_rr) {

	Bool s_uccess = true;
	const Transition write = (Transition) { .resource = o->output, .stage = EPipelineStage_Compute, .isWrite = true };
	ListTransition transitions = (ListTransition) { 0 };

	o->count = count;

	gotoIfError3(clean, ListTransition_createRefConst(&write, 1, &transitions, e_rr));

	gotoIfError3(clean, ProfileGpu_timeScopes(
		o->dev, o->list, &transitions, runs, "Empty dispatches", ProfileGpuOverhead_recordDispatches, o, bestNs, e_rr
	));

clean:
	return s_uccess;
}

//Every dispatch in a scope of its own that declares a write to the same buffer, which is how OxC3 orders two
// dispatches.
//A scope starts with nothing bound, so each binds everything again.
//A timestamp pair per dispatch would add to what's timed, so the points are after the first and last dispatch instead.

static Bool ProfileGpuOverhead_measureChain(ProfileGpuOverhead *o, U32 count, U32 runs, U64 *bestNs, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const Transition write = (Transition) { .resource = o->output, .stage = EPipelineStage_Compute, .isWrite = true };

	ListTransition transitions = (ListTransition) { 0 };
	ListGraphicsTiming timings = (ListGraphicsTiming) { 0 };

	*bestNs = U64_MAX;

	gotoIfError3(clean, ListTransition_createRefConst(&write, 1, &transitions, e_rr));
	gotoIfError3(clean, CommandListRef_begin(o->list, true, U64_MAX, e_rr));

	for(U32 run = 0; run <= runs; ++run)
		for (U32 i = 0; i <= count; ++i) {

			gotoIfError3(clean, CommandListRef_startScope(
				o->list, &transitions, run * (count + 1) + i, NULL, ECommandScopeFlags_DisableTimestamp, NULL, NULL, 0, e_rr
			));

			gotoIfError3(clean, ProfileGpuOverhead_bindDispatch(o->list, o, e_rr));
			gotoIfError3(clean, CommandListRef_dispatch1D(o->list, 1, e_rr));

			if(run && (!i || i == count))
				gotoIfError3(clean, CommandListRef_insertTimingExt(o->list, run * 2 + (i != 0), NULL, e_rr));

			gotoIfError3(clean, CommandListRef_endScope(o->list, e_rr));
		}

	gotoIfError3(clean, CommandListRef_end(o->list, e_rr));
	gotoIfError3(clean, ProfileGpu_submit(o->dev, o->list, e_rr));
	gotoIfError3(clean, ProfileGpu_readTimings(o->dev, o->emptyList, &timings, e_rr));

	//A run whose counter wrapped between its points measured nothing

	for (U32 run = 1; run <= runs; ++run) {

		U64 first = U64_MAX, last = U64_MAX;

		for (U64 i = 0; i < timings.length; ++i) {

			if(timings.ptr[i].id == run * 2)
				first = timings.ptr[i].gpuNs;

			else if(timings.ptr[i].id == run * 2 + 1)
				last = timings.ptr[i].gpuNs;
		}

		if(first != U64_MAX && last != U64_MAX && last > first && last - first < *bestNs)
			*bestNs = last - first;
	}

	if(*bestNs == U64_MAX)
		retError(clean, Error_invalidState(0, "ProfileGpuOverhead_measureChain() no timing came back for the dispatches"));

clean:
	ListGraphicsTiming_freeUnderlying(&timings, alloc);
	return s_uccess;
}

static Bool ProfileGpuOverhead_recordDraws(CommandListRef *list, U32 run, void *user, Error *e_rr) {

	(void) run;

	Bool s_uccess = true;
	const ProfileGpuOverhead *o = (const ProfileGpuOverhead*) user;

	//Stored but not loaded, so no driver can prove the render unused and skip it

	const AttachmentInfo color = (AttachmentInfo) { .image = o->target, .load = ELoadAttachmentType_Any };
	ListAttachmentInfo colors = (ListAttachmentInfo) { 0 };

	gotoIfError3(clean, ListAttachmentInfo_createRefConst(&color, 1, &colors, e_rr));

	gotoIfError3(clean, CommandListRef_startRenderExt(
		list, I32x2_zero, I32x2_xx2(PROFILE_GPU_OVERHEAD_RENDER_SIZE), &colors, NULL, e_rr
	));

	gotoIfError3(clean, CommandListRef_setViewportAndScissor(list, I32x2_zero, I32x2_zero, e_rr));
	gotoIfError3(clean, CommandListRef_setGraphicsPipeline(list, o->pipeline, e_rr));
	gotoIfError3(clean, CommandListRef_setPushConstants(list, o->push, e_rr));

	for(U32 i = 0; i < o->count; ++i)
		gotoIfError3(clean, CommandListRef_drawUnindexed(list, 3, 1, e_rr));

	gotoIfError3(clean, CommandListRef_endRenderExt(list, e_rr));

clean:
	return s_uccess;
}

//One render of draws, whose triangles the rasterizer drops after their vertices were shaded.

static Bool ProfileGpuOverhead_measureDraws(ProfileGpuOverhead *o, U32 count, U32 runs, U64 *bestNs, Error *e_rr) {
	o->count = count;
	return ProfileGpu_timeScopes(o->dev, o->list, NULL, runs, "Empty draws", ProfileGpuOverhead_recordDraws, o, bestNs, e_rr);
}

//CPU timings

//The fastest timed run so far, run 0 being the untimed warm up; a clock that didn't advance measured nothing.

static void ProfileGpuOverhead_keepFastest(U32 run, Ns start, U64 *bestNs) {

	const DNs ns = Time_elapsed(start);

	if(run && ns > 0 && (U64) ns < *bestNs)
		*bestNs = (U64) ns;
}

//Submitting the empty list and waiting until the GPU ran it: a round trip through the driver and back.

static Bool ProfileGpuOverhead_measureRoundTrip(ProfileGpuOverhead *o, U32 count, U32 runs, U64 *bestNs, Error *e_rr) {

	Bool s_uccess = true;

	*bestNs = U64_MAX;

	for (U32 run = 0; run <= runs; ++run) {

		const Ns start = Time_now();

		for(U32 i = 0; i < count; ++i)
			gotoIfError3(clean, ProfileGpu_submit(o->dev, o->emptyList, e_rr));

		ProfileGpuOverhead_keepFastest(run, start, bestNs);
	}

	if(*bestNs == U64_MAX)
		retError(clean, Error_invalidState(0, "ProfileGpuOverhead_measureRoundTrip() the clock didn't advance"));

clean:
	return s_uccess;
}

//Recording an empty list and submitting it without waiting, as a renderer does every frame.
//A submit only blocks once it's framesInFlight frames ahead of the GPU, so this runs at the pace of the slower side.
//The wait that ends a run is timed too.

static Bool ProfileGpuOverhead_measureSubmit(ProfileGpuOverhead *o, U32 count, U32 runs, U64 *bestNs, Error *e_rr) {

	Bool s_uccess = true;
	const ListSwapchainRef swapchains = (ListSwapchainRef) { 0 };
	ListCommandListRef lists = (ListCommandListRef) { 0 };

	*bestNs = U64_MAX;

	gotoIfError3(clean, ListCommandListRef_createRefConst(&o->list, 1, &lists, e_rr));

	for (U32 run = 0; run <= runs; ++run) {

		const Ns start = Time_now();

		for (U32 i = 0; i < count; ++i) {
			gotoIfError3(clean, CommandListRef_begin(o->list, true, U64_MAX, e_rr));
			gotoIfError3(clean, CommandListRef_end(o->list, e_rr));
			gotoIfError3(clean, GraphicsDeviceRef_submitCommands(o->dev, &lists, &swapchains, 0, 0, e_rr));
		}

		gotoIfError3(clean, GraphicsDeviceRef_wait(o->dev, e_rr));
		ProfileGpuOverhead_keepFastest(run, start, bestNs);
	}

	if(*bestNs == U64_MAX)
		retError(clean, Error_invalidState(0, "ProfileGpuOverhead_measureSubmit() the clock didn't advance"));

clean:
	return s_uccess;
}

//Running the tests

//How many a timed run does: about PROFILE_GPU_TARGET_NS worth, between PROFILE_GPU_OVERHEAD_PROBE and maxCount.
//Measured twice, the second time at the count the first one picked, since a short run overstates the per command cost.
//Every measurement returns at least 1 ns, so the division is defined.

static Bool ProfileGpuOverhead_calibrate(
	ProfileGpuOverhead *o, ProfileGpuOverheadMeasure measure, U32 maxCount, U32 *count, Error *e_rr
) {

	U32 n = PROFILE_GPU_OVERHEAD_PROBE;

	for (U8 pass = 0; pass < 2; ++pass) {

		U64 ns = 0;

		if(!measure(o, n, 1, &ns, e_rr))
			return false;

		const F64 fit = (F64) PROFILE_GPU_TARGET_NS * n / (F64) ns;
		n = fit >= maxCount ? maxCount : (fit <= PROFILE_GPU_OVERHEAD_PROBE ? PROFILE_GPU_OVERHEAD_PROBE : (U32) fit);
	}

	*count = n;
	return true;
}

//One line of the profile.

typedef struct ProfileGpuOverheadTest {
	const C8 *label;
	const C8 *unit;                         //What count counts, per second
	ProfileGpuOverheadPrepare prepare;      //NULL for a test that only submits
	ProfileGpuOverheadMeasure measure;
	U32 maxCount;                           //The most a timed run does
	Bool gpuTimed;                          //By GPU timestamps rather than the CPU's clock
	U8 padding[3];
} ProfileGpuOverheadTest;

static const ProfileGpuOverheadTest ProfileGpuOverhead_tests[] = {
	{
		"empty dispatch", "dispatches/s",
		ProfileGpuOverhead_prepareDispatch, ProfileGpuOverhead_measureDispatches, PROFILE_GPU_OVERHEAD_MAX_COMMANDS, true
	},
	{
		"dependent dispatch", "dispatches/s",
		ProfileGpuOverhead_prepareDispatch, ProfileGpuOverhead_measureChain, PROFILE_GPU_OVERHEAD_MAX_SCOPES, true
	},
	{
		"empty draw", "draws/s",
		ProfileGpuOverhead_prepareDraw, ProfileGpuOverhead_measureDraws, PROFILE_GPU_OVERHEAD_MAX_COMMANDS, true
	},
	{
		"submit and wait (CPU)", "submits/s",
		NULL, ProfileGpuOverhead_measureRoundTrip, PROFILE_GPU_OVERHEAD_MAX_SUBMITS, false
	},
	{
		"record and submit (CPU)", "submits/s",
		NULL, ProfileGpuOverhead_measureSubmit, PROFILE_GPU_OVERHEAD_MAX_SUBMITS, false
	}
};

static void ProfileGpuOverhead_run(ProfileGpuOverhead *o, const ProfileGpuOverheadTest *test, ProfileGpuBaseline *baseline) {

	Error err = Error_none();
	U32 count = 0;
	U64 ns = 0;

	const EGraphicsFeatures2 features2 = GraphicsDeviceRef_ptr(o->dev)->info.capabilities.flags.features2;

	o->push = Buffer_createNull();
	o->unsupported = NULL;

	if (test->gpuTimed && !(features2 & EGraphicsFeatures2_Timestamps)) {
		Log_debugLnx("\t%s: unsupported on this device (needs GPU timestamps)", test->label);
		return;
	}

	if (test->prepare && !test->prepare(o, &err)) {

		if(o->unsupported && !err.genericError)
			Log_debugLnx("\t%s: unsupported on this device (%s)", test->label, o->unsupported);

		else ProfileGpu_failed(test->label, &err);

		goto clean;
	}

	if (
		!GraphicsDeviceRef_createCommandList(o->dev, 64 * KIBI, 4 * KIBI, 16, true, &o->list, &err) ||
		!ProfileGpuOverhead_calibrate(o, test->measure, test->maxCount, &count, &err) ||
		!test->measure(o, count, PROFILE_GPU_RUNS, &ns, &err)
	) {
		ProfileGpu_failed(test->label, &err);
		goto clean;
	}

	ProfileGpu_reportEach(baseline, test->label, count, ns, test->unit);

clean:
	RefPtr_dec(&o->list);
	RefPtr_dec(&o->pipeline);
	RefPtr_dec(&o->layout);
	RefPtr_dec(&o->target);
	RefPtr_dec(&o->output);
}

//The GPU timed tests compare to the empty dispatch and the CPU timed ones to the round trip.

static void ProfileGpuOverhead_device(GraphicsDeviceRef *dev, void *user) {

	(void) user;

	Error err = Error_none();
	ProfileGpuBaseline gpuBaseline = (ProfileGpuBaseline) { 0 }, cpuBaseline = (ProfileGpuBaseline) { 0 };
	ProfileGpuOverhead o = (ProfileGpuOverhead) {
		.dev = dev,
		.dispatchPush = (ProfileGpuOverheadPush) { .key = U32_MAX },
		.drawPush = (ProfileGpuOverheadDrawPush) { .scale = 0 }
	};

	if (
		!ProfileGpu_loadShader("profile_gpu_overhead.oiSH", &o.file, &err) ||
		!ProfileGpu_loadShader("profile_gpu_overhead_draw.oiSH", &o.drawFile, &err) ||
		!GraphicsDeviceRef_createCommandList(dev, KIBI, 16, 8, true, &o.emptyList, &err) ||
		!CommandListRef_begin(o.emptyList, true, U64_MAX, &err) ||
		!CommandListRef_end(o.emptyList, &err)
	) {
		ProfileGpu_failed(NULL, &err);
		goto clean;
	}

	for (U8 i = 0; i < ProfileGpu_count(ProfileGpuOverhead_tests); ++i) {
		const ProfileGpuOverheadTest *test = &ProfileGpuOverhead_tests[i];
		ProfileGpuOverhead_run(&o, test, test->gpuTimed ? &gpuBaseline : &cpuBaseline);
	}

clean:
	RefPtr_dec(&o.emptyList);
	SHFile_free(&o.drawFile, Platform_instance->alloc);
	SHFile_free(&o.file, Platform_instance->alloc);
}

Bool CLI_profileGpuOverhead(const ParsedArgs *args) {
	return ProfileGpu_forEachDevice(args, ProfileGpuOverhead_device, NULL);
}

#endif
