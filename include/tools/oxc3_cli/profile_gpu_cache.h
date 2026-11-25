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

//tools/oxc3_cli/profile_gpu_cache.h
//
//The GPU's cache sizes, which no graphics API reports, measured as `OxC3 profile gpu_cache` does:
// the latency of one load at working sets from 4 KiB up, and the sizes where that latency steps up.
//`OxC3 devices gpu --measure` shows the sizes too. Finding them in a sweep needs no device, so a test can drive it.

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct CharString CharString;
typedef struct Allocator Allocator;
typedef struct Error Error;

#define PROFILE_GPU_CACHE_MAX_LEVELS 8

//A level is the largest working set measured before latency started to rise towards the next level, so its size is
// an estimate as fine as the sweep's steps.

typedef struct ProfileGpuCacheLevels {

	U64 bytes[PROFILE_GPU_CACHE_MAX_LEVELS];        //Working set each level still holds
	F64 nsPerLoad[PROFILE_GPU_CACHE_MAX_LEVELS];    //Latency at that working set

	U64 lastBytes;                                  //The largest working set the sweep measured
	F64 lastNsPerLoad;                              //Its latency, which is memory's when it lies past every level

	U8 count;
	U8 padding[7];

} ProfileGpuCacheLevels;

//Finds the levels in a sweep of count working sets in ascending bytes, each with its latency per load in ns.
//A level ends where latency starts to climb and keeps climbing over the next few working sets.
//A climb that starts within twice the size of the previous level is still that level's climb.
//A sweep with fewer than two working sets finds none.

void ProfileGpuCache_detectLevels(const U64 *bytes, const F64 *nsPerLoad, U64 count, ProfileGpuCacheLevels *levels);

//Appends the levels to out: "~16 KiB, ~1 MiB, then DRAM", or "no step up to 128 MiB" without one.
//latencies adds each level's latency and memory's: "~16 KiB (31.0 ns), then DRAM (612.3 ns at 128 MiB)".

Bool ProfileGpuCacheLevels_format(
	const ProfileGpuCacheLevels *levels, Bool latencies, const Allocator *alloc, CharString *out, Error *e_rr
);

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

	typedef struct RefPtr RefPtr;
	typedef RefPtr GraphicsDeviceRef;

	//Sweeps working sets on one device and finds its levels; print logs each working set's latency as it's measured.
	//quick takes fewer and shorter timed runs, for a rough result in a fraction of the time.
	//False with no error when the device can't run the kernels or has no GPU timestamps to time them with.

	Bool ProfileGpuCache_measure(
		GraphicsDeviceRef *dev, Bool quick, Bool print, ProfileGpuCacheLevels *levels, Error *e_rr
	);

#endif

#ifdef __cplusplus
	}
#endif
