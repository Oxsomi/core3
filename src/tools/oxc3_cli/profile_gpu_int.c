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

//tools/oxc3_cli/profile_gpu_int.c
//
//The integer and atomic profiles of `OxC3 profile gpu_*`, run by the kernel harness in profile_gpu.c over
// shaders/profile_gpu_int.hlsl and shaders/profile_gpu_atomics.hlsl.
//gpu_int reports operations per second, gpu_atomics additions per second per thread that contributes a value.
//Each kernel is compared to the first of its table: the 32 bit add or the contended global atomic, which any device runs.

#include "tools/oxc3_cli/profile_gpu.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "types/base/constants.h"

//An integer kernel does PROFILE_CHAINS (8) operations per round and PROFILE_ROUNDS (4) rounds per loop step, as
// shaders/profile_gpu_common.hlsli defines them, with two lanes each for packed 16 bit.
//A multiply add counts as two operations and the bit operations as three, an and, an xor and a shift, whatever
// instructions a GPU runs them as.

Bool CLI_profileGpuInt(const ParsedArgs *args) {

	const C8 *file = "profile_gpu_int.oiSH";
	const U32 most = PROFILE_GPU_MAX_ITERATIONS;
	const EProfileGpuKernelFlags none = EProfileGpuKernelFlags_None;

	const ProfileGpuKernel kernels[] = {
		{ file, "intAddU32", "U32 add", 8 * 4, most, none },
		{ file, "intMulU32", "U32 multiply", 8 * 4, most, none },
		{ file, "intMadU32", "U32 multiply add (2 ops)", 8 * 4 * 2, most, none },
		{ file, "intBitsU32", "U32 and, xor, shift (3 ops)", 8 * 4 * 3, most, none },

		{ file, "intAddU64", "U64 add", 8 * 4, most, none },
		{ file, "intMulU64", "U64 multiply", 8 * 4, most, none },
		{ file, "intMadU64", "U64 multiply add (2 ops)", 8 * 4 * 2, most, none },
		{ file, "intBitsU64", "U64 and, xor, shift (3 ops)", 8 * 4 * 3, most, none },

		{ file, "intAddU16", "U16 add (packed x2)", 8 * 4 * 2, most, none },
		{ file, "intMulU16", "U16 multiply (packed x2)", 8 * 4 * 2, most, none },
		{ file, "intMadU16", "U16 multiply add (packed x2, 2 ops)", 8 * 4 * 2 * 2, most, none },
		{ file, "intBitsU16", "U16 and, xor, shift (packed x2, 3 ops)", 8 * 4 * 2 * 3, most, none }
	};

	//Every bit of the seed is set, so the bit operations' mask keeps every bit; the kernels only need it to be unknown
	// when they compile.

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "OPS", .seed = U32_MAX, .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

//Values per thread and loop step: PROFILE_ROUNDS (4) for the atomics and the wave then group sums, one per chain for
// the wave sums, PROFILE_CHAINS (8), and one for the sums that reach the work buffer, whose group waits for its whole
// total every step.

Bool CLI_profileGpuAtomics(const ParsedArgs *args) {

	const C8 *file = "profile_gpu_atomics.oiSH";
	const U32 most = PROFILE_GPU_MAX_ITERATIONS;
	const EProfileGpuKernelFlags none = EProfileGpuKernelFlags_None, writes = EProfileGpuKernelFlags_WriteBuffer;

	const ProfileGpuKernel kernels[] = {
		{ file, "sumGlobal", "global, contended", 4, most, writes },
		{ file, "sumGlobalSpread", "global, uncontended", 4, most, writes },
		{ file, "sumGroup", "group, contended", 4, most, none },
		{ file, "sumGroupSpread", "group, uncontended", 4, most, none },
		{ file, "sumWave", "wave", 8, most, none },
		{ file, "sumWaveGroup", "wave then group, contended", 4, most, none },
		{ file, "sumWaveGroupSpread", "wave then group, uncontended", 4, most, none },
		{ file, "sumWaveGroupGlobal", "wave then group then global, contended", 1, most, writes },
		{ file, "sumWaveGroupGlobalSpread", "wave then group then global, uncontended", 1, most, writes }
	};

	//A seed of 0 is the contended kernels' address mask, which sends every participant to the first word.
	//The work buffer gives each thread of the largest dispatch (PROFILE_GPU_GROUPS groups) a 128 byte line of its own.

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels,
		.unit = "additions/s",
		.bufferBytes = (U64) PROFILE_GPU_GROUPS * PROFILE_GPU_GROUP_THREADS * 128,
		.seed = 0,
		.count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

#endif
