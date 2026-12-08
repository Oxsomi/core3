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
//The integer and atomic profiles of `OxC3 profile gpu_*`, run by the kernel harness over the int and atomics kernels.
//gpu_int reports operations per second, gpu_atomics additions per second per thread that contributes a value.
//Each kernel is compared to the first of its table: the 32 bit add or the contended global atomic, which any device runs.

#include "tools/oxc3_cli/profile_gpu.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "types/base/constants.h"

//The OP uniform of the int kernel, mirroring PROFILE_INT_* there.

#define PROFILE_GPU_INT_ADD "0"
#define PROFILE_GPU_INT_MUL "1"
#define PROFILE_GPU_INT_MAD "2"
#define PROFILE_GPU_INT_BITS "3"

//An integer kernel is a TYPE and OP row of the integer entry.
//A loop step is PROFILE_CHAINS (8) times PROFILE_ROUNDS (4) operations, with two lanes each for packed 16 bit.
//A multiply add counts as two operations and the bit operations as three.

Bool CLI_profileGpuInt(const ParsedArgs *args) {

	const C8 *file = "profile_gpu_int.oiSH", *entry = "integer";
	const U32 most = PROFILE_GPU_MAX_ITERATIONS;
	const EProfileGpuKernelFlags none = EProfileGpuKernelFlags_None;

	const C8 *u32 = PROFILE_GPU_TYPE_32, *u64 = PROFILE_GPU_TYPE_I64, *u16 = PROFILE_GPU_TYPE_16;
	const C8 *add = PROFILE_GPU_INT_ADD, *mul = PROFILE_GPU_INT_MUL, *mad = PROFILE_GPU_INT_MAD;
	const C8 *bits = PROFILE_GPU_INT_BITS;

	const ProfileGpuKernel kernels[] = {
		{ file, entry, "U32 add", 8 * 4, most, none, { "TYPE", u32, "OP", add } },
		{ file, entry, "U32 multiply", 8 * 4, most, none, { "TYPE", u32, "OP", mul } },
		{ file, entry, "U32 multiply add (2 ops)", 8 * 4 * 2, most, none, { "TYPE", u32, "OP", mad } },
		{ file, entry, "U32 and, xor, shift (3 ops)", 8 * 4 * 3, most, none, { "TYPE", u32, "OP", bits } },

		{ file, entry, "U64 add", 8 * 4, most, none, { "TYPE", u64, "OP", add } },
		{ file, entry, "U64 multiply", 8 * 4, most, none, { "TYPE", u64, "OP", mul } },
		{ file, entry, "U64 multiply add (2 ops)", 8 * 4 * 2, most, none, { "TYPE", u64, "OP", mad } },
		{ file, entry, "U64 and, xor, shift (3 ops)", 8 * 4 * 3, most, none, { "TYPE", u64, "OP", bits } },

		{ file, entry, "U16 add (packed x2)", 8 * 4 * 2, most, none, { "TYPE", u16, "OP", add } },
		{ file, entry, "U16 multiply (packed x2)", 8 * 4 * 2, most, none, { "TYPE", u16, "OP", mul } },
		{ file, entry, "U16 multiply add (packed x2, 2 ops)", 8 * 4 * 2 * 2, most, none, { "TYPE", u16, "OP", mad } },
		{ file, entry, "U16 and, xor, shift (packed x2, 3 ops)", 8 * 4 * 2 * 3, most, none, { "TYPE", u16, "OP", bits } }
	};

	//The seed has every bit set so the bit operations' mask keeps every bit, while staying unknown to the compiler.

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "OPS", .seed = U32_MAX, .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

//The LEVEL and SPREAD uniforms of the atomics kernel, mirroring PROFILE_SUM_* there.
//LEVEL is what sums the values before the atomics and SPREAD gives every participant an address of its own.

#define PROFILE_GPU_SUM_THREAD "0"
#define PROFILE_GPU_SUM_WAVE "1"
#define PROFILE_GPU_SUM_WAVE_GROUP "2"
#define PROFILE_GPU_SUM_WAVE_TREE "3"

typedef enum EProfileGpuAtomics {
	EProfileGpuAtomics_Global,
	EProfileGpuAtomics_GlobalSpread,
	EProfileGpuAtomics_Group,
	EProfileGpuAtomics_GroupSpread,
	EProfileGpuAtomics_Wave,
	EProfileGpuAtomics_WaveGroup,
	EProfileGpuAtomics_WaveGroupSpread,
	EProfileGpuAtomics_WaveGroupGlobal,
	EProfileGpuAtomics_WaveGroupGlobalSpread,
	EProfileGpuAtomics_WaveTreeGlobal,
	EProfileGpuAtomics_WaveTreeGlobalSpread,
	EProfileGpuAtomics_Count
} EProfileGpuAtomics;

//The sum of the values every thread contributes, as the atomics kernels make them.
//U32 sums wrap the same in any order, so only the wave chain depends on the wave size, past its first step.

static Bool CLI_profileGpuAtomicsCheck(U8 kernel, U32 threads, U32 *steps, U32 *expected) {

	*steps = kernel == EProfileGpuAtomics_Wave ? 1 : 3;
	*expected = 0;

	for(U32 i = 0; i < threads; ++i)
		for(U32 j = 0; j < *steps; ++j)
			switch (kernel) {

				case EProfileGpuAtomics_Wave:

					for(U32 k = 0; k < 8; ++k)
						*expected += (i + k) ^ i;

					break;

				case EProfileGpuAtomics_WaveGroup:
				case EProfileGpuAtomics_WaveGroupSpread:

					for(U32 r = 0; r < 4; ++r)
						*expected += i ^ (j * 4 + r);

					break;

				case EProfileGpuAtomics_WaveGroupGlobal:
				case EProfileGpuAtomics_WaveGroupGlobalSpread:
				case EProfileGpuAtomics_WaveTreeGlobal:
				case EProfileGpuAtomics_WaveTreeGlobalSpread:
					*expected += i ^ j;
					break;

				case EProfileGpuAtomics_Global:
				case EProfileGpuAtomics_GlobalSpread:
				case EProfileGpuAtomics_Group:
				case EProfileGpuAtomics_GroupSpread:

					for(U32 r = 0; r < 4; ++r)
						*expected += i + r;

					break;
			}

	return true;
}

//The count per row is the values a thread contributes per loop step.
//Every kernel writes the work buffer, as its check run adds what it summed there.

Bool CLI_profileGpuAtomics(const ParsedArgs *args) {

	const C8 *file = "profile_gpu_atomics.oiSH";
	const U32 most = PROFILE_GPU_MAX_ITERATIONS;
	const EProfileGpuKernelFlags writes = EProfileGpuKernelFlags_WriteBuffer;

	const C8 *global = "sumGlobal", *group = "sumGroup", *thread = PROFILE_GPU_SUM_THREAD, *wave = PROFILE_GPU_SUM_WAVE;
	const C8 *waveGroup = PROFILE_GPU_SUM_WAVE_GROUP, *waveTree = PROFILE_GPU_SUM_WAVE_TREE;
	const C8 *contended = "0", *spread = "1";

	const ProfileGpuKernel kernels[EProfileGpuAtomics_Count] = {

		[EProfileGpuAtomics_Global] = {
			file, global, "global, contended", 4, most, writes, { "LEVEL", thread, "SPREAD", contended }
		},

		[EProfileGpuAtomics_GlobalSpread] = {
			file, global, "global, uncontended", 4, most, writes, { "LEVEL", thread, "SPREAD", spread }
		},

		[EProfileGpuAtomics_Group] = {
			file, group, "group, contended", 4, most, writes, { "LEVEL", thread, "SPREAD", contended }
		},

		[EProfileGpuAtomics_GroupSpread] = {
			file, group, "group, uncontended", 4, most, writes, { "LEVEL", thread, "SPREAD", spread }
		},

		[EProfileGpuAtomics_Wave] = { file, group, "wave", 8, most, writes, { "LEVEL", wave, "SPREAD", contended } },

		[EProfileGpuAtomics_WaveGroup] = {
			file, group, "wave then group, contended", 4, most, writes, { "LEVEL", waveGroup, "SPREAD", contended }
		},

		[EProfileGpuAtomics_WaveGroupSpread] = {
			file, group, "wave then group, uncontended", 4, most, writes, { "LEVEL", waveGroup, "SPREAD", spread }
		},

		[EProfileGpuAtomics_WaveGroupGlobal] = {
			file, global, "wave then group then global, contended", 1, most, writes,
			{ "LEVEL", waveGroup, "SPREAD", contended }
		},

		[EProfileGpuAtomics_WaveGroupGlobalSpread] = {
			file, global, "wave then group then global, uncontended", 1, most, writes,
			{ "LEVEL", waveGroup, "SPREAD", spread }
		},

		[EProfileGpuAtomics_WaveTreeGlobal] = {
			file, global, "wave tree then global, contended", 1, most, writes, { "LEVEL", waveTree, "SPREAD", contended }
		},

		[EProfileGpuAtomics_WaveTreeGlobalSpread] = {
			file, global, "wave tree then global, uncontended", 1, most, writes, { "LEVEL", waveTree, "SPREAD", spread }
		}
	};

	//A seed of 0 is the contended kernels' address mask, which sends every participant to the first word.
	//Each thread of the largest dispatch gets a 128 byte line of the work buffer.

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels,
		.unit = "additions/s",
		.bufferBytes = (U64) PROFILE_GPU_GROUPS * PROFILE_GPU_GROUP_THREADS * 128,
		.seed = 0,
		.check = CLI_profileGpuAtomicsCheck,
		.count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

#endif
