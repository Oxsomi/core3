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

//tools/oxc3_cli/shaders/profile_gpu_atomics.hlsl
//
//The kernels of `OxC3 profile gpu_atomics`: ways to sum across threads that each add every value exactly once, so the
// rates profile_gpu_int.c counts per contributing thread compare.
//Contended kernels hit one address masked by the seed (0 at runtime), so the compiler can't prove it uniform and merge a
// wave's atomics into one.
//Uncontended kernels give each participant its own groupshared word, or its own 128 byte buffer line (the widest GPU
// cache line) for the whole loop, so the atomics stay in cache however large the buffer.
//Wave entries declare SubgroupArithmetic and SubgroupOperations, since DXIL reports any wave intrinsic as the latter.

#include "profile_gpu_common.hlsli"

RWByteAddressBuffer profileWork : register(u2, space0);          //The work buffer, which the global sums add to

groupshared U32 profileShared[256];            //A word per thread of the group
groupshared U32 profileGroupTotal[2];          //Alternating per loop step, so one barrier per step keeps them apart

//Every thread adds its PROFILE_ROUNDS values per loop step to the group's word at slot.
//The word is read once every thread is done with it, so the compiler can't drop the atomics.

void profileSumGroup(U32 i, U32 local, U32 slot) {

	profileShared[local] = 0;
	GroupMemoryBarrierWithGroupSync();

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 r = 0; r < PROFILE_ROUNDS; ++r)
			InterlockedAdd(profileShared[slot], i + r);
	}

	GroupMemoryBarrierWithGroupSync();

	if(!profileShared[slot])
		profileOutput.Store<U32>(0, i);
}

//Every thread adds its PROFILE_ROUNDS values per loop step to the work buffer at the given byte offset.

void profileSumGlobal(U32 i, U32 address) {

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 r = 0; r < PROFILE_ROUNDS; ++r)
			profileWork.InterlockedAdd(address, i + r);
	}
}

#ifdef __OXC_EXT_SUBGROUPARITHMETIC

	//Each wave sums PROFILE_ROUNDS values per thread and loop step, and its first lane adds each sum to the group's word.
	//A value xors the round into the thread index, since an add would leave a sum of the indices to hoist out of the loop.

	void profileSumWaveGroup(U32 i, U32 local, U32 slot) {

		profileShared[local] = 0;
		GroupMemoryBarrierWithGroupSync();

		[loop]
		for(U32 j = 0; j < _push.iterations; ++j) {

			[unroll]
			for(U32 r = 0; r < PROFILE_ROUNDS; ++r) {

				const U32 sum = WaveActiveSum(i ^ (j * PROFILE_ROUNDS + r));

				if(WaveIsFirstLane())
					InterlockedAdd(profileShared[slot], sum);
			}
		}

		GroupMemoryBarrierWithGroupSync();

		if(!profileShared[slot])
			profileOutput.Store<U32>(0, i);
	}

	//Each loop step wave sums one value per thread into the step's group total, which the first thread empties into the
	// work buffer at address once the whole group is in.

	void profileSumWaveGroupGlobal(U32 i, U32 local, U32 address) {

		if(local < 2)
			profileGroupTotal[local] = 0;

		GroupMemoryBarrierWithGroupSync();

		[loop]
		for(U32 j = 0; j < _push.iterations; ++j) {

			const U32 sum = WaveActiveSum(i ^ j);

			if(WaveIsFirstLane())
				InterlockedAdd(profileGroupTotal[j & 1], sum);

			GroupMemoryBarrierWithGroupSync();

			if(!local) {
				U32 total;
				InterlockedExchange(profileGroupTotal[j & 1], 0, total);
				profileWork.InterlockedAdd(address, total);
			}
		}
	}

#endif

//Global: every thread adds to the work buffer

[shader("compute")]
[numthreads(256, 1, 1)]
void sumGlobal(U32 i : SV_DispatchThreadID) {
	profileSumGlobal(i, (i & _push.seed) << 2);
}

[shader("compute")]
[numthreads(256, 1, 1)]
void sumGlobalSpread(U32 i : SV_DispatchThreadID) {
	profileSumGlobal(i, ((i << 3) & _push.bufferMask) << 4);
}

//Group: every thread adds to groupshared memory

[shader("compute")]
[numthreads(256, 1, 1)]
void sumGroup(U32 i : SV_DispatchThreadID, U32 local : SV_GroupIndex) {
	profileSumGroup(i, local, local & _push.seed);
}

[shader("compute")]
[numthreads(256, 1, 1)]
void sumGroupSpread(U32 i : SV_DispatchThreadID, U32 local : SV_GroupIndex) {
	profileSumGroup(i, local, local);
}

//Wave: PROFILE_CHAINS chains of wave sums, each of its last total xor the thread index, so the values differ per lane
// and no sum can leave the loop.

[[oxc::extension("SubgroupArithmetic", "SubgroupOperations")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sumWave(U32 i : SV_DispatchThreadID) {

	#ifdef __OXC_EXT_SUBGROUPARITHMETIC

		U32 a[PROFILE_CHAINS];

		[unroll]
		for(U32 k = 0; k < PROFILE_CHAINS; ++k)
			a[k] = i + k;

		[loop]
		for(U32 j = 0; j < _push.iterations; ++j) {

			[unroll]
			for(U32 k = 0; k < PROFILE_CHAINS; ++k)
				a[k] = WaveActiveSum(a[k] ^ i);
		}

		U32 sum = a[0];

		[unroll]
		for(U32 k = 1; k < PROFILE_CHAINS; ++k)
			sum += a[k];

		if(!sum)
			profileOutput.Store<U32>(0, i);

	#endif
}

//Wave then group: wave sums, which one lane per wave adds to groupshared memory.
//The uncontended slot is the first lane's index in the group, which no other wave has.

[[oxc::extension("SubgroupArithmetic", "SubgroupOperations")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sumWaveGroup(U32 i : SV_DispatchThreadID, U32 local : SV_GroupIndex) {
	#ifdef __OXC_EXT_SUBGROUPARITHMETIC
		profileSumWaveGroup(i, local, local & _push.seed);
	#endif
}

[[oxc::extension("SubgroupArithmetic", "SubgroupOperations")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sumWaveGroupSpread(U32 i : SV_DispatchThreadID, U32 local : SV_GroupIndex) {
	#ifdef __OXC_EXT_SUBGROUPARITHMETIC
		profileSumWaveGroup(i, local, WaveReadLaneFirst(local));
	#endif
}

//Wave then group then global: the group totals, which one thread per group adds to the work buffer.

[[oxc::extension("SubgroupArithmetic", "SubgroupOperations")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sumWaveGroupGlobal(U32 i : SV_DispatchThreadID, U32 local : SV_GroupIndex, U32 group : SV_GroupID) {
	#ifdef __OXC_EXT_SUBGROUPARITHMETIC
		profileSumWaveGroupGlobal(i, local, (group & _push.seed) << 2);
	#endif
}

[[oxc::extension("SubgroupArithmetic", "SubgroupOperations")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sumWaveGroupGlobalSpread(U32 i : SV_DispatchThreadID, U32 local : SV_GroupIndex, U32 group : SV_GroupID) {
	#ifdef __OXC_EXT_SUBGROUPARITHMETIC
		profileSumWaveGroupGlobal(i, local, ((group << 3) & _push.bufferMask) << 4);
	#endif
}
