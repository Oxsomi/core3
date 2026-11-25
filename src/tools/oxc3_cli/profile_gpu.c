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

//tools/oxc3_cli/profile_gpu.c
//
//The harness of `OxC3 profile gpu_*` (profile_gpu.h), and the arithmetic and ray profiles built on it: each kernel is
// timed with GPU timestamps on every device the run selects, so one table answers how two representations of the same
// work compare on that device.
//The kernels are shaders/profile_gpu*.hlsl, packaged into the CLI as //OxC3/gpu_profile, so the build compiles them for
// every backend and this only loads them.
//The FMA kernels report FLOPS the way vendors quote them, two per fused multiply add; the fixed point ones report
// camera relative position conversions per second, and the ray ones tests or rays per second.
//A kernel a device can't run (no F64, no 16 bit types, no ray queries) is reported as such rather than failing the run.

#include "tools/oxc3_cli/profile_gpu.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "platforms/platform.h"
#include "platforms/file.h"
#include "platforms/logx.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/instance.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/descriptor_layout.h"
#include "graphics/generic/blas.h"
#include "graphics/generic/tlas.h"
#include "graphics/generic/bindless_descriptor.h"
#include "types/container/memory_stream.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"
#include "types/base/constants.h"
#include "types/base/error.h"

//Loading what the build packaged

static Bool ProfileGpu_loadVirtual(const C8 *sectionStr, const C8 *file, Buffer *data, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const CharString section = CharString_createRefCStrConst(sectionStr);
	const RefPtrType memStreamType = MemoryStream_makeType(alloc);
	const RefPtrType fileHandleType = FileHandle_makeType(alloc);

	CharString path = CharString_createNull();

	gotoIfError3(clean, File_loadVirtual(&section, &memStreamType, NULL, NULL, alloc, e_rr));
	gotoIfError3(clean, CharString_format(alloc, &path, e_rr, "%s/%s", sectionStr, file));
	gotoIfError3(clean, File_read(&path, U64_MAX, 0, 0, &fileHandleType, data, e_rr));

clean:
	CharString_free(&path, alloc);
	return s_uccess;
}

Bool ProfileGpu_loadShader(const C8 *file, SHFile *shFile, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const RefPtrType memStreamType = MemoryStream_makeType(alloc);

	Buffer data = Buffer_createNull();
	MemoryStreamRef *stream = NULL;
	U64 offset = 0;

	gotoIfError3(clean, ProfileGpu_loadVirtual("//OxC3/gpu_profile", file, &data, e_rr));

	gotoIfError3(clean, MemoryStream_createFromBufferRegion(
		Buffer_createRefFromBuffer(data, true), 0, Buffer_length(data), EMemoryStreamFlags_None, &memStreamType, &stream, e_rr
	));

	gotoIfError3(clean, SHFile_read((StreamRef*) stream, &offset, false, alloc, shFile, e_rr));

clean:
	RefPtr_dec(&stream);
	Buffer_free(&data, alloc);
	return s_uccess;
}

Bool ProfileGpu_loadSource(const C8 *file, CharString *source, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	Buffer data = Buffer_createNull();

	gotoIfError3(clean, ProfileGpu_loadVirtual("//OxC3/gpu_profile_src", file, &data, e_rr));

	gotoIfError3(clean, CharString_createCopy(
		CharString_createRefSizedConst((const C8*) data.ptr, Buffer_length(data), false), alloc, source, e_rr
	));

clean:
	Buffer_free(&data, alloc);
	return s_uccess;
}

//Submitting and timing

Bool ProfileGpu_submit(GraphicsDeviceRef *dev, CommandListRef *list, Error *e_rr) {

	Bool s_uccess = true;
	ListCommandListRef lists = (ListCommandListRef) { 0 };
	const ListSwapchainRef swapchains = (ListSwapchainRef) { 0 };

	gotoIfError3(clean, ListCommandListRef_createRefConst(&list, 1, &lists, e_rr));
	gotoIfError3(clean, GraphicsDeviceRef_submitCommands(dev, &lists, &swapchains, 0, 0, e_rr));
	gotoIfError3(clean, GraphicsDeviceRef_wait(dev, e_rr));

clean:
	return s_uccess;
}

Bool ProfileGpu_timeScopes(
	GraphicsDeviceRef *dev,
	CommandListRef *list,
	const ListTransition *transitions,
	U32 runs,
	const C8 *label,
	ProfileGpuRecordFunc record,
	void *user,
	U64 *bestNs,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const CharString name = CharString_createRefCStrConst(label);

	CommandListRef *emptyList = NULL;
	ListGraphicsTiming timings = (ListGraphicsTiming) { 0 };

	*bestNs = U64_MAX;

	gotoIfError3(clean, GraphicsDeviceRef_createCommandList(dev, KIBI, 16, 8, true, &emptyList, e_rr));
	gotoIfError3(clean, CommandListRef_begin(emptyList, true, U64_MAX, e_rr));
	gotoIfError3(clean, CommandListRef_end(emptyList, e_rr));

	gotoIfError3(clean, CommandListRef_begin(list, true, U64_MAX, e_rr));
	gotoIfError3(clean, CommandListRef_setScopeTimingExt(list, true, e_rr));

	for (U32 run = 0; run <= runs; ++run) {

		gotoIfError3(clean, CommandListRef_startScope(
			list, transitions, run, NULL, ECommandScopeFlags_None, &name, NULL, 0, e_rr
		));

		gotoIfError3(clean, record(list, run, user, e_rr));
		gotoIfError3(clean, CommandListRef_endScope(list, e_rr));
	}

	gotoIfError3(clean, CommandListRef_end(list, e_rr));
	gotoIfError3(clean, ProfileGpu_submit(dev, list, e_rr));

	//A timestamp is only readable framesInFlight submits later, so empty frames clear the ring before it's read

	for(U32 i = 0; i < 5; ++i)
		gotoIfError3(clean, ProfileGpu_submit(dev, emptyList, e_rr));

	gotoIfError3(clean, GraphicsDeviceRef_getTimings(dev, &timings, e_rr));

	for(U64 i = 0; i < timings.length; ++i)
		if(timings.ptr[i].id >= 1 && timings.ptr[i].id <= runs && timings.ptr[i].gpuNs)
			*bestNs = timings.ptr[i].gpuNs < *bestNs ? timings.ptr[i].gpuNs : *bestNs;

	if(*bestNs == U64_MAX)
		retError(clean, Error_invalidState(0, "ProfileGpu_timeScopes() no timing came back for the scopes"));

clean:
	ListGraphicsTiming_freeUnderlying(&timings, alloc);
	RefPtr_dec(&emptyList);
	return s_uccess;
}

Bool ProfileGpu_calibrate(
	U32 groupThreads,
	U32 maxIterations,
	U64 targetNs,
	ProfileGpuMeasureFunc measure,
	void *user,
	U32 *groups,
	U32 *iterations,
	Error *e_rr
) {

	U32 g = PROFILE_GPU_PROBE_GROUPS, it = 1;

	if(!targetNs)
		targetNs = PROFILE_GPU_TARGET_NS;

	for (U8 pass = 0; pass < 2; ++pass) {

		U64 probeNs = 0;

		if(!measure(g, it, 1, user, &probeNs, e_rr))
			return false;

		//How many thread iterations fit the target, spent on iterations first and on groups only below one each

		const F64 done = (F64) it * g * groupThreads;
		const F64 budget = (F64) targetNs / ((F64) probeNs / done);
		const F64 iterationsFit = budget / ((F64) PROFILE_GPU_GROUPS * groupThreads);

		if (iterationsFit >= 1) {
			g = PROFILE_GPU_GROUPS;
			it = iterationsFit > maxIterations ? maxIterations : (U32) iterationsFit;
		}

		else {
			const F64 groupsFit = budget / groupThreads;
			g = groupsFit < PROFILE_GPU_PROBE_GROUPS ? PROFILE_GPU_PROBE_GROUPS : (U32) groupsFit;
			it = 1;
		}
	}

	*groups = g;
	*iterations = it;
	return true;
}

void ProfileGpu_report(ProfileGpuBaseline *baseline, const C8 *label, F64 ops, U64 ns, const C8 *unit) {

	const F64 perSecond = ops / ((F64) ns * 1e-9);
	const C8 *const prefixes[] = { "", "K", "M", "G", "T", "P" };

	F64 scaled = perSecond;
	U8 prefix = 0;

	while(scaled >= 1000 && prefix + 1 < (U8) (sizeof(prefixes) / sizeof(prefixes[0]))) {
		scaled /= 1000;
		++prefix;
	}

	Log_debugLnx("\t%s: %.3f %s%s (%.3f ms)", label, scaled, prefixes[prefix], unit, (F64) ns * 1e-6);

	if(!baseline)
		return;

	if (!baseline->label) {
		baseline->label = label;
		baseline->rate = perSecond;
	}

	else Log_debugLnx("\t\t%.3fx %s", perSecond / baseline->rate, baseline->label);
}

Bool ProfileGpu_hasFeature(GraphicsDeviceRef *dev, EGraphicsFeatures feature) {
	const GraphicsDeviceCapabilities caps = GraphicsDeviceRef_ptr(dev)->info.capabilities;
	return (caps.flags.features & feature) == feature && !(caps.experimentalFeatures & feature);
}

//Devices

Bool ProfileGpu_forEachDevice(const ParsedArgs *args, ProfileGpuDeviceFunc func, void *user) {

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	const Allocator *alloc = Platform_instance->alloc;

	RefPtrType instanceType = (RefPtrType) { 0 };        //Must outlive the instance
	GraphicsInstanceRef *instanceRef = NULL;
	ListGraphicsDeviceInfo infos = (ListGraphicsDeviceInfo) { 0 };
	U64 entry = U64_MAX;

	//A machine without a graphics stack has nothing to profile, which isn't a failure

	if(!GraphicsInterface_create(&err)) {
		Log_debugLnx("No graphics interface available (headless / no driver); nothing to profile");
		err = Error_none();
		goto clean;
	}

	const U64 queried = CLI_parseGraphicsAPIs(args);

	if(queried == U64_MAX)
		retError(clean, Error_invalidParameter(0, 0, "ProfileGpu_forEachDevice() -graphics-api is invalid"));

	if(args->parameters & EOperationHasParameter_Entry) {

		CharString arg = CharString_createNull();
		gotoIfError3(clean, ParsedArgs_getArg(args, EOperationHasParameter_EntryShift, &arg, e_rr));

		if(!CharString_parseU64(arg, &entry))
			retError(clean, Error_invalidParameter(0, 0, "ProfileGpu_forEachDevice() -entry has to be a device index"));
	}

	for(U64 a = 0; a < EGraphicsApi_Count; ++a) {

		const EGraphicsApi api = (EGraphicsApi) a;

		if(!((queried >> a) & 1) || !GraphicsInterface_supportsApi(api))
			continue;

		const GraphicsApplicationInfo appInfo = (GraphicsApplicationInfo) {
			.name = CharString_createRefCStrConst("OxC3 profile"),
			.version = OXC3_MAKE_VERSION(OXC3_MAJOR, OXC3_MINOR, OXC3_PATCH)
		};

		//Without the debug layers, which a debug build would otherwise turn on: GPU based validation instruments
		// every shader, and a timing of that is a timing of the validation.

		instanceType = GraphicsInstance_makeType(api, alloc);
		const EGraphicsInstanceFlags instanceFlags = EGraphicsInstanceFlags_DisableDebug;

		if (
			!GraphicsInstance_create(&appInfo, api, instanceFlags, alloc, &instanceType, &instanceRef, &err) ||
			!GraphicsInstance_getDeviceInfos(GraphicsInstanceRef_ptr(instanceRef), &infos, NULL, &err)
		) {
			Log_debugLnx("Couldn't create a %s instance or list its devices; skipping", EGraphicsApi_name[api]);
			RefPtr_dec(&instanceRef);
			err = Error_none();
			continue;
		}

		for(U64 d = 0; d < infos.length; ++d) {

			if(entry != U64_MAX && d != entry)
				continue;

			GraphicsDeviceRef *deviceRef = NULL;

			if(!GraphicsDeviceRef_create(
				instanceRef, &infos.ptr[d], EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default,
				NULL, NULL, &deviceRef, &err
			)) {
				Log_warnLnx("%s %s: couldn't create a device; skipping", EGraphicsApi_name[api], infos.ptr[d].name);
				err = Error_none();
				continue;
			}

			Log_debugLnx("%s %"PRIu64": %s", EGraphicsApi_name[api], d, infos.ptr[d].name);
			func(deviceRef, user);
			RefPtr_dec(&deviceRef);
		}

		ListGraphicsDeviceInfo_free(&infos, alloc);
		RefPtr_dec(&instanceRef);
	}

clean:

	if(!s_uccess)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	ListGraphicsDeviceInfo_free(&infos, alloc);
	RefPtr_dec(&instanceRef);
	return s_uccess;
}

//What a kernel needs on one device, created once and reused by the calibration and the timed runs.

typedef struct ProfileGpuState {
	PipelineLayoutRef *layout;
	PipelineRef *pipeline;
	CommandListRef *list;
} ProfileGpuState;

static void ProfileGpuState_free(ProfileGpuState *state) {
	RefPtr_dec(&state->list);
	RefPtr_dec(&state->pipeline);
	RefPtr_dec(&state->layout);
}

//False with no error when the device can't run the entry.

static Bool ProfileGpuState_create(
	GraphicsDeviceRef *dev, const SHFile *file, const ProfileGpuKernel *kernel, ProfileGpuState *state, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const CharString entry = CharString_createRefCStrConst(kernel->entry);
	const CharString label = CharString_createRefCStrConst(kernel->label);
	const U32 entryId = GraphicsDeviceRef_getFirstShaderEntry(dev, file, &entry, NULL, NULL, 0, 0);

	DescriptorLayoutInfo layoutInfo = (DescriptorLayoutInfo) { 0 };
	DescriptorBinding pushConstants = (DescriptorBinding) { 0 };

	if(entryId == U32_MAX)
		return false;

	gotoIfError3(clean, GraphicsDeviceRef_detectLayoutFromEntry(
		dev, file, entryId, EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants,
		NULL, NULL, &pushConstants, &layoutInfo, NULL, e_rr
	));

	pushConstants.visibility = (U32) 1 << EGfxPipelineStage_Compute;

	const PipelineLayoutInfo pipelineLayoutInfo = (PipelineLayoutInfo) {
		.bindings = GraphicsDeviceRef_ptr(dev)->defaultDescLayout,
		.pushDescriptors = GraphicsDeviceRef_ptr(dev)->defaultCBufferLayout,
		.pushConstants = pushConstants
	};

	gotoIfError3(clean, GraphicsDeviceRef_createPipelineLayout(dev, &pipelineLayoutInfo, &label, &state->layout, e_rr));

	gotoIfError3(clean, GraphicsDeviceRef_createPipelineCompute(
		dev, file, &label, entryId, &entry, EPipelineFlags_None, state->layout, &state->pipeline, e_rr
	));

	gotoIfError3(clean, GraphicsDeviceRef_createCommandList(dev, 4 * KIBI, 64, 16, true, &state->list, e_rr));

clean:
	DescriptorLayoutInfo_free(&layoutInfo, alloc);
	return s_uccess;
}

typedef struct ProfileGpuKernelRun {
	GraphicsDeviceRef *dev;
	ProfileGpuState *state;
	const ListTransition *transitions;
	const C8 *label;
	ProfileGpuPush push;
	U32 groups;
	U32 padding;
} ProfileGpuKernelRun;

static Bool ProfileGpu_recordKernel(CommandListRef *list, U32 run, void *user, Error *e_rr) {

	(void) run;

	Bool s_uccess = true;
	const ProfileGpuKernelRun *kernelRun = (const ProfileGpuKernelRun*) user;

	gotoIfError3(clean, CommandListRef_setComputePipeline(list, kernelRun->state->pipeline, e_rr));

	gotoIfError3(clean, CommandListRef_setPushConstants(
		list, Buffer_createRefConst(&kernelRun->push, sizeof(kernelRun->push)), e_rr
	));

	gotoIfError3(clean, CommandListRef_dispatch1D(list, kernelRun->groups, e_rr));

clean:
	return s_uccess;
}

static Bool ProfileGpu_measureKernel(U32 groups, U32 iterations, U32 runs, void *user, U64 *bestNs, Error *e_rr) {

	ProfileGpuKernelRun *kernelRun = (ProfileGpuKernelRun*) user;

	kernelRun->groups = groups;
	kernelRun->push.iterations = iterations;

	return ProfileGpu_timeScopes(
		kernelRun->dev, kernelRun->state->list, kernelRun->transitions, runs, kernelRun->label,
		ProfileGpu_recordKernel, kernelRun, bestNs, e_rr
	);
}

//The fastest timed run in nanoseconds and the thread iterations it did, or 0 when the device can't run the kernel or
// it failed, which leaves the error behind.

static U64 ProfileGpu_time(
	GraphicsDeviceRef *dev,
	const SHFile *file,
	const ProfileGpuKernel *kernel,
	const ProfileGpuKernels *profile,
	ProfileGpuPush push,
	const ListTransition *transitions,
	F64 *threadIterations,
	Error *e_rr
) {

	ProfileGpuState state = (ProfileGpuState) { 0 };
	U64 ns = 0;
	U32 groups = 0, iterations = 0;

	if(!ProfileGpuState_create(dev, file, kernel, &state, e_rr))
		goto clean;

	ProfileGpuKernelRun kernelRun = (ProfileGpuKernelRun) {
		.dev = dev,
		.state = &state,
		.transitions = transitions,
		.label = kernel->label,
		.push = push
	};

	if(!ProfileGpu_calibrate(
		PROFILE_GPU_GROUP_THREADS, kernel->iterations, profile->targetNs, ProfileGpu_measureKernel, &kernelRun,
		&groups, &iterations, e_rr
	))
		goto clean;

	const U32 runs = profile->runs ? profile->runs : PROFILE_GPU_RUNS;

	if(!ProfileGpu_measureKernel(groups, iterations, runs, &kernelRun, &ns, e_rr))
		ns = 0;

	*threadIterations = (F64) iterations * groups * PROFILE_GPU_GROUP_THREADS;

clean:
	ProfileGpuState_free(&state);
	return ns;
}

//The ray query scene: a bumpy 128 x 128 quad grid as one BLAS, instanced 32 x 32 times side by side in the TLAS, so
// every ray walks the top level before it reaches triangles. What the driver allocates for it and how long each build
// took are printed on the way, since a scene that size is also a fair build benchmark.

typedef struct ProfileGpuScene {
	DeviceBufferRef *positions, *indices;
	BLASRef *blas;
	TLASRef *tlas;
} ProfileGpuScene;

static void ProfileGpuScene_free(ProfileGpuScene *scene) {
	RefPtr_dec(&scene->tlas);
	RefPtr_dec(&scene->blas);
	RefPtr_dec(&scene->indices);
	RefPtr_dec(&scene->positions);
}

static const U32 ProfileGpu_gridQuads = 128;
static const U32 ProfileGpu_gridInstances = 32;

static void ProfileGpu_fillGrid(Buffer vertices, Buffer indices) {

	const U32 side = ProfileGpu_gridQuads + 1;
	F32 *v = (F32*) vertices.ptr;

	for(U32 y = 0; y < side; ++y)
		for(U32 x = 0; x < side; ++x) {
			F32 *vert = v + ((U64) y * side + x) * 4;
			vert[0] = (F32) x;
			vert[1] = (F32) y;
			vert[2] = (F32) ((x * 7 + y * 13) & 15) * (1 / 16.f);
			vert[3] = 1;
		}

	U16 *ind = (U16*) indices.ptr;

	for(U32 y = 0; y < ProfileGpu_gridQuads; ++y)
		for(U32 x = 0; x < ProfileGpu_gridQuads; ++x) {

			const U16 i0 = (U16) (y * side + x), i1 = (U16) (i0 + 1), i2 = (U16) (i0 + side), i3 = (U16) (i2 + 1);
			U16 *quad = ind + ((U64) y * ProfileGpu_gridQuads + x) * 6;

			quad[0] = i0;
			quad[1] = i1;
			quad[2] = i2;
			quad[3] = i1;
			quad[4] = i3;
			quad[5] = i2;
		}
}

//Both builds in a timed scope of their own; the TLAS scope comes after the BLAS one, as it reads that build.

static Bool ProfileGpu_buildTimed(
	GraphicsDeviceRef *dev, ProfileGpuScene *scene, U64 triangles, U64 instances, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const CharString blasName = CharString_createRefCStrConst("BLAS build");
	const CharString tlasName = CharString_createRefCStrConst("TLAS build");

	CommandListRef *list = NULL, *emptyList = NULL;
	ListGraphicsTiming timings = (ListGraphicsTiming) { 0 };

	gotoIfError3(clean, GraphicsDeviceRef_createCommandList(dev, 2 * KIBI, 64, 16, true, &list, e_rr));
	gotoIfError3(clean, GraphicsDeviceRef_createCommandList(dev, KIBI, 16, 8, true, &emptyList, e_rr));

	gotoIfError3(clean, CommandListRef_begin(list, true, U64_MAX, e_rr));
	gotoIfError3(clean, CommandListRef_setScopeTimingExt(list, true, e_rr));

	gotoIfError3(clean, CommandListRef_startScope(list, NULL, 1, NULL, ECommandScopeFlags_None, &blasName, NULL, 0, e_rr));
	gotoIfError3(clean, CommandListRef_updateBLASExt(list, scene->blas, e_rr));
	gotoIfError3(clean, CommandListRef_endScope(list, e_rr));

	gotoIfError3(clean, CommandListRef_startScope(list, NULL, 2, NULL, ECommandScopeFlags_None, &tlasName, NULL, 0, e_rr));
	gotoIfError3(clean, CommandListRef_updateTLASExt(list, scene->tlas, e_rr));
	gotoIfError3(clean, CommandListRef_endScope(list, e_rr));

	gotoIfError3(clean, CommandListRef_end(list, e_rr));
	gotoIfError3(clean, CommandListRef_begin(emptyList, true, U64_MAX, e_rr));
	gotoIfError3(clean, CommandListRef_end(emptyList, e_rr));

	gotoIfError3(clean, ProfileGpu_submit(dev, list, e_rr));

	for(U32 i = 0; i < 5; ++i)
		gotoIfError3(clean, ProfileGpu_submit(dev, emptyList, e_rr));

	gotoIfError3(clean, GraphicsDeviceRef_getTimings(dev, &timings, e_rr));

	for(U64 i = 0; i < timings.length; ++i) {

		const F64 ms = (F64) timings.ptr[i].gpuNs * 1e-6;

		if(timings.ptr[i].id == 1)
			Log_debugLnx("\tBLAS build: %.3f ms (%.3f Mtriangles/s)", ms, (F64) triangles / ms * 1e-3);

		else if(timings.ptr[i].id == 2)
			Log_debugLnx("\tTLAS build: %.3f ms (%.3f Minstances/s)", ms, (F64) instances / ms * 1e-3);
	}

clean:
	ListGraphicsTiming_freeUnderlying(&timings, alloc);
	RefPtr_dec(&emptyList);
	RefPtr_dec(&list);
	return s_uccess;
}

//The bindless TLAS handle, or 0 when the scene couldn't be made.

static U32 ProfileGpu_buildScene(GraphicsDeviceRef *dev, ProfileGpuScene *scene, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	const U32 side = ProfileGpu_gridQuads + 1;
	const U64 triangles = (U64) ProfileGpu_gridQuads * ProfileGpu_gridQuads * 2;
	const U64 instanceCount = (U64) ProfileGpu_gridInstances * ProfileGpu_gridInstances;

	const CharString positionsName = CharString_createRefCStrConst("Profile grid positions");
	const CharString indicesName = CharString_createRefCStrConst("Profile grid indices");
	const CharString blasName = CharString_createRefCStrConst("Profile BLAS");
	const CharString tlasName = CharString_createRefCStrConst("Profile TLAS");

	Buffer vertices = Buffer_createNull(), indices = Buffer_createNull(), instanceData = Buffer_createNull();
	ListBLASGeometry geometries = (ListBLASGeometry) { 0 };
	ListTLASInstance instances = (ListTLASInstance) { 0 };
	U64 asSize = 0, scratchSize = 0;

	gotoIfError3(clean, Buffer_createUninitializedBytes((U64) side * side * 4 * sizeof(F32), alloc, &vertices, e_rr));
	gotoIfError3(clean, Buffer_createUninitializedBytes(triangles * 3 * sizeof(U16), alloc, &indices, e_rr));
	gotoIfError3(clean, Buffer_createEmptyBytes(instanceCount * sizeof(TLASInstance), alloc, &instanceData, e_rr));

	ProfileGpu_fillGrid(vertices, indices);

	//A ref of each, so the device buffer copies from it and the data stays this function's to free

	Buffer vertexRef = Buffer_createRefFromBuffer(vertices, true);
	Buffer indexRef = Buffer_createRefFromBuffer(indices, true);

	gotoIfError3(clean, GraphicsDeviceRef_createBufferData(
		dev, EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, NULL, &positionsName, &vertexRef, &scene->positions, e_rr
	));

	gotoIfError3(clean, GraphicsDeviceRef_createBufferData(
		dev, EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, NULL, &indicesName, &indexRef, &scene->indices, e_rr
	));

	const BLASGeometry geometry = BLASGeometry_indexed(
		ETextureFormatId_RGBA32f, 0, 4 * sizeof(F32), (DeviceData) { .buffer = scene->positions },
		ETextureFormatId_R16u, (DeviceData) { .buffer = scene->indices }
	);

	gotoIfError3(clean, ListBLASGeometry_createRefConst(&geometry, 1, &geometries, e_rr));

	const BLASCreateInfo blasInfo = BLASCreateInfo_geometries(ERTASBuildFlags_DefaultBLAS, geometries);

	gotoIfError3(clean, GraphicsDeviceRef_getBLASSizesExt(dev, &blasInfo, &asSize, &scratchSize, e_rr));
	gotoIfError3(clean, GraphicsDeviceRef_createBLASExt(dev, &blasInfo, &blasName, &scene->blas, e_rr));

	Log_debugLnx(
		"\tBLAS: %"PRIu64" triangles in %.3f MiB (%.1f bytes per triangle), %.3f MiB build scratch",
		triangles, (F64) asSize / MIBI, (F64) asSize / (F64) triangles, (F64) scratchSize / MIBI
	);

	TLASInstance *inst = (TLASInstance*) instanceData.ptr;

	for(U32 y = 0; y < ProfileGpu_gridInstances; ++y)
		for(U32 x = 0; x < ProfileGpu_gridInstances; ++x)
			inst[y * ProfileGpu_gridInstances + x] = (TLASInstance) {
				.transform = {
					{ 1, 0, 0, (F32) (x * ProfileGpu_gridQuads) },
					{ 0, 1, 0, (F32) (y * ProfileGpu_gridQuads) },
					{ 0, 0, 1, 0 }
				},
				.data = {
					.instanceId24_mask8 = 0xFFu << 24,
					.sbtOffset24_flags8 = (U32) ETLASInstanceFlag_Default << 24,
					.blasCpu = scene->blas
				}
			};

	gotoIfError3(clean, ListTLASInstance_createRefConst(inst, instanceCount, &instances, e_rr));

	gotoIfError3(clean, GraphicsDeviceRef_createTLASExt(
		dev, ERTASBuildFlags_DefaultTLAS, &instances, false, NULL, &tlasName, &scene->tlas, e_rr
	));

	gotoIfError3(clean, ProfileGpu_buildTimed(dev, scene, triangles, instanceCount, e_rr));

clean:
	Buffer_free(&vertices, alloc);
	Buffer_free(&indices, alloc);
	Buffer_free(&instanceData, alloc);

	if(!s_uccess || !scene->tlas)
		return 0;

	const U32 handle = TLASRef_ptr(scene->tlas)->handle;
	return handle == BindlessDescriptor_None ? 0 : handle;
}

//The kernels' oiSH files, each loaded once per device run

#define PROFILE_GPU_MAX_FILES 8

typedef struct ProfileGpuFiles {
	SHFile files[PROFILE_GPU_MAX_FILES];
	const C8 *names[PROFILE_GPU_MAX_FILES];
	U8 count;
	U8 padding[7];
} ProfileGpuFiles;

static const SHFile *ProfileGpuFiles_get(ProfileGpuFiles *files, const C8 *name, Error *e_rr) {

	const CharString wanted = CharString_createRefCStrConst(name);

	for (U8 i = 0; i < files->count; ++i) {

		const CharString loaded = CharString_createRefCStrConst(files->names[i]);

		if(CharString_equalsStringSensitive(&loaded, &wanted))
			return &files->files[i];
	}

	if (files->count == PROFILE_GPU_MAX_FILES) {

		if(e_rr)
			*e_rr = Error_outOfBounds(1, files->count, PROFILE_GPU_MAX_FILES, "ProfileGpuFiles_get() too many kernel files");

		return NULL;
	}

	if(!ProfileGpu_loadShader(name, &files->files[files->count], e_rr))
		return NULL;

	files->names[files->count] = name;
	return &files->files[files->count++];
}

static void ProfileGpuFiles_free(ProfileGpuFiles *files) {

	for(U8 i = 0; i < files->count; ++i)
		SHFile_free(&files->files[i], Platform_instance->alloc);

	files->count = 0;
}

Bool ProfileGpu_kernelsOnDevice(GraphicsDeviceRef *dev, const ProfileGpuKernels *profile, Bool print, F64 *rates) {

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	const Allocator *alloc = Platform_instance->alloc;

	ProfileGpuFiles files = (ProfileGpuFiles) { 0 };
	ProfileGpuScene scene = (ProfileGpuScene) { 0 };
	DeviceBufferRef *output = NULL, *work = NULL;
	ProfileGpuBaseline baseline = (ProfileGpuBaseline) { 0 };
	U32 tlas = 0;
	U64 workBytes = profile->bufferBytes;

	for(U8 k = 0; k < profile->count; ++k)
		rates[k] = 0;

	if (profile->needsScene) {

		if(ProfileGpu_hasFeature(dev, EGraphicsFeatures_RayQuery))
			tlas = ProfileGpu_buildScene(dev, &scene, &err);

		if (!tlas) {

			if(print)
				Log_debugLnx("\tunsupported on this device (needs ray queries)");

			err = Error_none();
			goto clean;
		}
	}

	const CharString outputName = CharString_createRefCStrConst("Profile output");

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		dev, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderWriteBindless, NULL, &outputName, 64, &output, e_rr
	));

	//The largest power of two the device can create, down from what the profile asked for

	if (workBytes) {

		const U64 maxBufferSize = GraphicsDeviceRef_ptr(dev)->info.capabilities.maxBufferSize;

		while(workBytes > maxBufferSize)
			workBytes >>= 1;

		const CharString workName = CharString_createRefCStrConst("Profile work buffer");

		gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
			dev, EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRWBindless, NULL, &workName, workBytes, &work, e_rr
		));
	}

	const ProfileGpuPush basePush = (ProfileGpuPush) {
		.output = DeviceBufferRef_ptr(output)->writeHandle,
		.iterations = 1,
		.mul = 0.5f, .add = 0.5f,

		//The camera sits a few hundred km out and steps a few cm, so the fixed point kernels cross 32 bits every run

		.camera = { 0x9C400000u, 0x12345678u, 0x0BADF00Du, 0x00100001u },
		.step = { 37, 1, 3, 0 },

		.tlas = tlas,
		.bufferMask = work ? (U32) (workBytes / (4 * sizeof(U32)) - 1) : 0,
		.seed = profile->seed
	};

	for(U8 k = 0; k < profile->count; ++k) {

		const ProfileGpuKernel *kernel = &profile->kernels[k];
		const SHFile *file = ProfileGpuFiles_get(&files, kernel->file, e_rr);

		if(!file)
			goto clean;

		//The work buffer is read through its read handle, or read and written through its write handle

		const Bool readsWork = !!(kernel->flags & EProfileGpuKernelFlags_ReadBuffer);
		const Bool writesWork = !!(kernel->flags & EProfileGpuKernelFlags_WriteBuffer);

		if((readsWork || writesWork) && !work)
			retError(clean, Error_invalidState(0, "ProfileGpu_kernelsOnDevice() kernel needs a work buffer, set bufferBytes"));

		Transition transitionArr[2] = {
			(Transition) { .resource = output, .stage = EPipelineStage_Compute, .isWrite = true },
			(Transition) { .resource = work, .stage = EPipelineStage_Compute, .isWrite = writesWork }
		};

		ListTransition transitions = (ListTransition) { 0 };
		gotoIfError3(clean, ListTransition_createRefConst(transitionArr, readsWork || writesWork ? 2 : 1, &transitions, e_rr));

		ProfileGpuPush push = basePush;

		if(readsWork)
			push.buffer = DeviceBufferRef_ptr(work)->readHandle;

		else if(writesWork)
			push.buffer = DeviceBufferRef_ptr(work)->writeHandle;

		F64 threadIterations = 0;
		const U64 ns = ProfileGpu_time(dev, file, kernel, profile, push, &transitions, &threadIterations, &err);

		if (!ns) {

			if(print && err.genericError)
				Log_warnLnx("\t%s: failed: %s", kernel->label, err.errorStr ? err.errorStr : "unknown error");

			else if(print)
				Log_debugLnx("\t%s: unsupported on this device", kernel->label);

			err = Error_none();
			continue;
		}

		const F64 ops = kernel->opsPerIteration * threadIterations;
		rates[k] = ops / ((F64) ns * 1e-9);

		if(print)
			ProfileGpu_report(&baseline, kernel->label, ops, ns, profile->unit);
	}

clean:

	if(!s_uccess)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	RefPtr_dec(&work);
	RefPtr_dec(&output);
	ProfileGpuScene_free(&scene);
	ProfileGpuFiles_free(&files);
	return s_uccess;
}

static void ProfileGpu_kernelsDevice(GraphicsDeviceRef *dev, void *user) {
	F64 rates[U8_MAX];
	ProfileGpu_kernelsOnDevice(dev, (const ProfileGpuKernels*) user, true, rates);
}

Bool ProfileGpu_runKernels(const ParsedArgs *args, const ProfileGpuKernels *profile) {
	return ProfileGpu_forEachDevice(args, ProfileGpu_kernelsDevice, (void*) profile);
}

//The arithmetic and ray profiles

Bool CLI_profileGpuFixedPoint(const ParsedArgs *args) {

	static const ProfileGpuKernel kernels[] = {
		{ "profile_gpu.oiSH", "fixedPointF64", "F64 (doubles)", 1, 256, EProfileGpuKernelFlags_None },
		{ "profile_gpu.oiSH", "fixedPointI64", "I64 (U64x3)", 1, 256, EProfileGpuKernelFlags_None },
		{ "profile_gpu.oiSH", "fixedPointPacked", "packed (U32x4)", 1, 256, EProfileGpuKernelFlags_None }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "conversions/s", .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

Bool CLI_profileGpuF64vF32(const ParsedArgs *args) {

	static const ProfileGpuKernel kernels[] = {
		{ "profile_gpu.oiSH", "fmaF32", "F32", 8 * 4 * 2, 128, EProfileGpuKernelFlags_None },
		{ "profile_gpu.oiSH", "fmaF64", "F64", 8 * 4 * 2, 128, EProfileGpuKernelFlags_None }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "FLOPS", .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

Bool CLI_profileGpuF32vF16(const ParsedArgs *args) {

	static const ProfileGpuKernel kernels[] = {
		{ "profile_gpu.oiSH", "fmaF32", "F32", 8 * 4 * 2, 128, EProfileGpuKernelFlags_None },
		{ "profile_gpu.oiSH", "fmaF16", "F16 (packed x2)", 8 * 4 * 2 * 2, 128, EProfileGpuKernelFlags_None }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "FLOPS", .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

Bool CLI_profileGpuRayTriangle(const ParsedArgs *args) {

	static const ProfileGpuKernel kernels[] = {
		{ "profile_gpu.oiSH", "rayTriangle", "Moller-Trumbore (software)", 4, 256, EProfileGpuKernelFlags_None }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "tests/s", .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

//Ray queries per second, after the scene's BLAS memory and both build times.

Bool CLI_profileGpuRayQuery(const ParsedArgs *args) {

	static const ProfileGpuKernel kernels[] = {
		{ "profile_gpu_rayquery.oiSH", "rayQuery", "closest hit ray query", 1, 64, EProfileGpuKernelFlags_None }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "rays/s", .count = ProfileGpu_count(kernels), .needsScene = true
	};

	return ProfileGpu_runKernels(args, &profile);
}

#endif
