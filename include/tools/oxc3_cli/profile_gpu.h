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

//tools/oxc3_cli/profile_gpu.h
//
//What the `OxC3 profile gpu_*` operations share: the devices a run selects, the kernels the build
// packaged, timing recorded work with GPU timestamps and printing rates.
//A profile made of compute kernels that loop a calibrated number of times is a ProfileGpuKernels table handed to
// ProfileGpu_runKernels. Anything else runs per device through ProfileGpu_forEachDevice and the helpers below.

#pragma once
#include "tools/oxc3_cli/cli.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "graphics/generic/device.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "formats/oiSH/sh_file.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A kernel whose smallest dispatch already takes several times the target, as ray queries do on a CPU device, is timed once.
//PROFILE_GPU_MAX_ITERATIONS only guards against a runaway calibration; the target decides how long a run is.
//PROFILE_GPU_WARM_UP_NS is how long a device is kept busy before the first thing timed on it.

#define PROFILE_GPU_TARGET_NS (20 * MS)
#define PROFILE_GPU_WARM_UP_NS (1000 * MS)
#define PROFILE_GPU_RUNS 5
#define PROFILE_GPU_GROUPS 2048
#define PROFILE_GPU_PROBE_GROUPS 64
#define PROFILE_GPU_GROUP_THREADS 256
#define PROFILE_GPU_MAX_ITERATIONS (1 << 16)

#define ProfileGpu_count(arr) ((U8) (sizeof(arr) / sizeof((arr)[0])))

//Mirrors the HLSL ProfilePush, which every compute kernel run by ProfileGpu_runKernels uses.
//The kernels reach their buffers and the ray query scene through registers the harness binds with a descriptor table,
// by the names the HLSL gives them, so they run on devices without bindless.

typedef struct ProfileGpuPush {
	U32 iterations;            //Loop steps per thread, picked by the calibration
	U32 threads;
	U32 run;                   //0 is the untimed run before the timed ones
	F32 mul, add;              //Operands the compiler can't see
	U32 bufferMask;            //The work buffer's length in U32x4 minus one
	U32 seed;
	U32 check;                 //Nonzero for the run ProfileGpuKernels::check describes
} ProfileGpuPush;

typedef enum EProfileGpuKernelFlags {
	EProfileGpuKernelFlags_None         = 0,
	EProfileGpuKernelFlags_WriteBuffer  = 1 << 0         //Writes the work buffer, and may read it as well
} EProfileGpuKernelFlags;

//A kernel is an entry's binary of the given uniforms, as name and value pairs up to the first NULL.
//Its file has to have that binary, which a device may still be unable to run.

#define PROFILE_GPU_KERNEL_UNIFORMS 2

typedef struct ProfileGpuKernel {
	const C8 *file;            //An oiSH the build packaged under //OxC3/gpu_profile, such as "profile_gpu.oiSH"
	const C8 *entry;
	const C8 *label;
	F64 opsPerIteration;       //Per thread and loop step, in the profile's unit
	U32 iterations;            //The most a thread does: PROFILE_GPU_MAX_ITERATIONS unless the kernel needs fewer
	EProfileGpuKernelFlags flags;
	const C8 *uniforms[PROFILE_GPU_KERNEL_UNIFORMS * 2];
} ProfileGpuKernel;

//The TYPE uniform of the kernels run per type, mirroring PROFILE_TYPE_* in the HLSL.

#define PROFILE_GPU_TYPE_32 "0"        //F32, U32 or fixed point packed in U32x4
#define PROFILE_GPU_TYPE_16 "1"        //F16x2 or U16x2
#define PROFILE_GPU_TYPE_F64 "2"
#define PROFILE_GPU_TYPE_I64 "3"

//The FMA kernels that `OxC3 profile gpu_f64vf32`, `gpu_f32vf16` and `devices gpu --measure` time, counting two FLOPS
// per fused multiply add.

typedef enum EProfileGpuFma {
	EProfileGpuFma_F32,
	EProfileGpuFma_F16,
	EProfileGpuFma_F64,
	EProfileGpuFma_Count
} EProfileGpuFma;

extern const ProfileGpuKernel ProfileGpu_fmaKernels[EProfileGpuFma_Count];

//With a check, a kernel that timed runs once more, untimed: PROFILE_GPU_CHECK_GROUPS groups for steps loop steps with
// ProfileGpuPush::check set, adding only to the work buffer's first PROFILE_GPU_CHECK_LINE bytes per thread.
//The U32 words there have to grow by expected in total, wrapping; check returns false for a kernel it doesn't check.

#define PROFILE_GPU_CHECK_GROUPS 2
#define PROFILE_GPU_CHECK_LINE 128

typedef Bool (*ProfileGpuCheckFunc)(U8 kernel, U32 threads, U32 *steps, U32 *expected);

typedef struct ProfileGpuKernels {

	const ProfileGpuKernel *kernels;
	const C8 *unit;            //What opsPerIteration counts, per second: "FLOPS", "B/s"

	U64 bufferBytes;           //The work buffer for kernels that use one, a power of two, or 0 for none
	U64 targetNs;              //What a timed run aims at; 0 is PROFILE_GPU_TARGET_NS
	U32 runs;                  //Timed runs, the fastest of which counts; 0 is PROFILE_GPU_RUNS
	U32 seed;                  //ProfileGpuPush::seed

	ProfileGpuCheckFunc check; //NULL for none

	U8 count;
	Bool needsScene;           //Builds the ray query scene first, and reports a device without ray queries unsupported
	U8 padding[6];

} ProfileGpuKernels;

typedef enum EProfileGpuStatus {
	EProfileGpuStatus_Ok,
	EProfileGpuStatus_Unsupported,        //The device lacks what the kernel needs
	EProfileGpuStatus_Failed              //Anything else, which a printing run reports with the error
} EProfileGpuStatus;

//Prints the device's rates as ProfileGpu_report does when print is set, and stores each kernel's ops per second in
// rates and how it went in statuses (NULL when not needed), which both hold count values.
//A kernel that didn't run has a rate of 0, and one whose check summed wrong counts as failed.
//A device without GPU timestamps has every kernel unsupported.
//False when a kernel failed or the run couldn't start, but not for a kernel the device can't run.

Bool ProfileGpu_kernelsOnDevice(
	GraphicsDeviceRef *dev, const ProfileGpuKernels *profile, Bool print, F64 *rates, EProfileGpuStatus *statuses
);

//The largest power of two up to bufferBytes that the device can create and a view of it can span, capped lower on a
// device that isn't a dedicated GPU.
U64 ProfileGpu_workBufferBytes(GraphicsDeviceRef *dev, U64 bufferBytes);

//The memory profiles' bandwidthRead kernel reads this many bytes of the work buffer per thread and loop step in every
// row, which makes it its opsPerIteration for a rate in B/s.

#define PROFILE_GPU_BANDWIDTH_STEP_BYTES 128

//ProfileGpu_kernelsOnDevice on every device ProfileGpu_forEachDevice visits; false when it failed on any of them.

Bool ProfileGpu_runKernels(const ParsedArgs *args, const ProfileGpuKernels *profile);

//Runs func on every device of every API the arguments select (-graphics-api, -entry), created without debug layers,
// which instrument what's timed, after printing "<api> <index>: <name>".
//A machine without a graphics stack has nothing to profile, which isn't a failure; nor is an API that can't create its
// instance or list its devices, which is reported with the reason and skipped.
//False when the arguments are invalid, when -entry names a device none of the selected APIs has, when a selected
// device can't be created (the other devices still run), or when func marked its device failed.
//A device that can't run something isn't a failure: func prints that as unsupported and doesn't mark it.

typedef void (*ProfileGpuDeviceFunc)(GraphicsDeviceRef *dev, void *user);

Bool ProfileGpu_forEachDevice(const ParsedArgs *args, ProfileGpuDeviceFunc func, void *user);

//Marks the device func is running for as failed, for a failure already reported.
void ProfileGpu_markFailed();

//Prints "\t<label>: failed: <why>", or "\tfailed: <why>" without a label, and marks the device failed.
void ProfileGpu_failed(const C8 *label, const Error *err);

//Why no device can be profiled, or NULL when a selected API lists one or the arguments are invalid.
//Lists devices only, so a device that then fails to create still fails the profiles.
const C8 *ProfileGpu_skipReason(const ParsedArgs *args);

//An oiSH the build compiled from shaders/, as //OxC3/gpu_profile/<file>.
Bool ProfileGpu_loadShader(const C8 *file, SHFile *shFile, Error *e_rr);

//Whether the file has a binary of the entry with exactly these uniforms ([name, value][], NULL for none).
//GraphicsDeviceRef_getFirstShaderEntry can't tell a missing binary from one the device can't run, and only the first is
// an error.
Bool ProfileGpu_holdsBinary(const SHFile *file, const CharString *entry, const ListCharString *uniforms);

//An oiSH held in memory, such as one a runtime compile produced.
Bool ProfileGpu_readShader(Buffer data, SHFile *shFile, Error *e_rr);

//A source the build packaged as text from shader_sources/, as //OxC3/gpu_profile_src/<file>, for compiling at runtime.
Bool ProfileGpu_loadSource(const C8 *file, CharString *source, Error *e_rr);

//Submits one recorded list and waits for the device to finish it.
Bool ProfileGpu_submit(GraphicsDeviceRef *dev, CommandListRef *list, Error *e_rr);

//Records an untimed warm up as scope 0 and `runs` timed scopes after it, each by calling record inside a scope named
// label that starts with the given transitions (NULL for none), submits them and returns the fastest timed scope in ns.
//No timing coming back (a device without timestamps) is an error.

typedef Bool (*ProfileGpuRecordFunc)(CommandListRef *list, U32 run, void *user, Error *e_rr);

//Reads the timings of what was submitted before, which takes submits of emptyList (a begun and ended list) to become readable.
//The caller frees timings with ListGraphicsTiming_freeUnderlying.

Bool ProfileGpu_readTimings(GraphicsDeviceRef *dev, CommandListRef *emptyList, ListGraphicsTiming *timings, Error *e_rr);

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
);

//Runs run untimed once, then over and over until ns passed or it fails; a failure is left to the caller.

typedef Bool (*ProfileGpuWarmUpFunc)(void *user);

void ProfileGpu_warmUp(U64 ns, ProfileGpuWarmUpFunc run, void *user);

//A pipeline layout of the entry's push constants, visible to the given stages, and of its other registers as push
// descriptors in reflection order, which CommandListRef_setPushDescriptors writes.
//It has no bindless set and no descriptor table, so it works on a device without bindless.
//pushSize is what the entry's push constants reflect as, which every CommandListRef_setPushConstants has to write.
//An entry with a register that can't be a push descriptor, such as a sampler or an array, is refused.

Bool ProfileGpu_createLayout(
	GraphicsDeviceRef *dev,
	const SHFile *file,
	U32 entryId,
	U32 visibility,
	const C8 *name,
	U32 *pushSize,
	PipelineLayoutRef **layout,
	Error *e_rr
);

//Picks a dispatch of up to PROFILE_GPU_GROUPS groups doing up to maxIterations loop steps per thread that takes about
// targetNs: iterations first, and fewer groups only once a single iteration takes too long, though never fewer than
// PROFILE_GPU_PROBE_GROUPS, which a CPU device needs to stay busy.
//measure times `runs` dispatches of the given size and returns the fastest.
//A small probe overstates a thread iteration's cost, since fixed overhead dominates it, so the picked size is probed again.

typedef Bool (*ProfileGpuMeasureFunc)(U32 groups, U32 iterations, U32 runs, void *user, U64 *bestNs, Error *e_rr);

Bool ProfileGpu_calibrate(
	U32 groupThreads,
	U32 maxIterations,
	U64 targetNs,
	ProfileGpuMeasureFunc measure,
	void *user,
	U32 *groups,
	U32 *iterations,
	Error *e_rr
);

//Picks a count from least (at least 1) to most that takes about PROFILE_GPU_TARGET_NS, for work that grows with one
// count, such as a draw's instances. measure times `runs` runs of count and returns the fastest.
//Each probe sets the count to what it says fits, until one took at least half the target, as a probe's fixed cost makes
// every fit fall short.

typedef Bool (*ProfileGpuCountFunc)(U32 count, U32 runs, void *user, U64 *bestNs, Error *e_rr);

Bool ProfileGpu_fitCount(U32 least, U32 most, ProfileGpuCountFunc measure, void *user, U32 *count, Error *e_rr);

//Profile_report, then how the rate compares to the first one reported against the same baseline.
//A zeroed baseline starts a new comparison.

typedef struct ProfileGpuBaseline {
	const C8 *label;
	F64 rate;
} ProfileGpuBaseline;

void ProfileGpu_report(ProfileGpuBaseline *baseline, const C8 *label, F64 ops, U64 ns, const C8 *unit);

//Profile_reportEach, for a cost that is a time per operation rather than a throughput, compared as ProfileGpu_report does.

void ProfileGpu_reportEach(ProfileGpuBaseline *baseline, const C8 *label, F64 count, U64 ns, const C8 *unit);

//Whether a capability is there and final rather than an experimental preview, which a profile shouldn't time.
Bool ProfileGpu_hasFeature(GraphicsDeviceRef *dev, EGraphicsFeatures feature);

#ifdef __cplusplus
	}
#endif

#endif
