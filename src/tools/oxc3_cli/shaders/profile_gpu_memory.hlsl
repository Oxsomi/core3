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

//tools/oxc3_cli/shaders/profile_gpu_memory.hlsl
//
//The kernels of `OxC3 profile gpu_bandwidth`, reading, writing and copying the work buffer.
//`OxC3 devices gpu --measure` times bandwidthRead's WORKING_SET 0 row too, so its name, that row and what it reads are
// shared with that operation.
//Every entry declares WORKING_SET, which only bandwidthRead reads.
//Every address depends on the loop counter and every value read feeds a sum stored only on a value the compiler can't
// rule out, so nothing a kernel moves can stay in a register.

#include "profile_gpu_common.hlsli"

ByteAddressBuffer profileRead : register(t1, space0);            //The work buffer, for the kernels that only read it
RWByteAddressBuffer profileWork : register(u2, space0);          //The work buffer, for the kernels that write it

//A thread's accesses per loop step are independent, so they are in flight together and cover memory latency.
//PROFILE_GPU_BANDWIDTH_STEP_BYTES is their size, so the two change together.

#define PROFILE_BANDWIDTH_ACCESSES 8

//Each group streams through a contiguous range that starts where the previous group's ends, wrapping at the working set,
// so nothing is read twice before the whole working set was.
//A run continues where the last one stopped, so a run too short to cover its working set still reads fresh memory.
//PROFILE_BANDWIDTH_GROUP is the numthreads of every kernel here, so the two change together.

#define PROFILE_BANDWIDTH_GROUP 256

U32 profileBandwidthStart(U32 i) {
	const U32 groupSteps = _push.iterations * PROFILE_BANDWIDTH_ACCESSES * PROFILE_BANDWIDTH_GROUP;
	const U32 group = _push.run * (_push.threads / PROFILE_BANDWIDTH_GROUP) + i / PROFILE_BANDWIDTH_GROUP;
	return group * groupSteps + i % PROFILE_BANDWIDTH_GROUP;
}

U32 profileWorkingSet(U32 bytes) {
	return min(_push.bufferMask, (bytes >> 4) - 1);
}

U32x4 profileBandwidthRead(U32 i, U32 mask) {

	const U32 stride = PROFILE_BANDWIDTH_GROUP;

	U32x4 sum = 0;
	U32 at = profileBandwidthStart(i);

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 k = 0; k < PROFILE_BANDWIDTH_ACCESSES; ++k)
			sum += profileRead.Load<U32x4>(((at + k * stride) & mask) << 4);

		at += PROFILE_BANDWIDTH_ACCESSES * stride;
	}

	return sum;
}

//All four components decide, or the compiler could load fewer of them.

void profileBandwidthStore(U32x4 sum) {
	if(sum.x + sum.y + sum.z + sum.w == 0xFFFFFFFFu)
		profileOutput.Store<U32x4>(0, sum);
}

//WORKING_SET 0 reads the whole work buffer, which the host sizes far beyond the device's caches; the others read that
// many KiB.

[[oxc::uniforms(U32 WORKING_SET = 0)]]
[[oxc::uniforms(U32 WORKING_SET = 65536)]]
[[oxc::uniforms(U32 WORKING_SET = 4096)]]
[[oxc::uniforms(U32 WORKING_SET = 256)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void bandwidthRead(U32 i : SV_DispatchThreadID) {
	#ifdef $$WORKING_SET
		const U32 mask = $$WORKING_SET ? profileWorkingSet($$WORKING_SET << 10) : _push.bufferMask;
		profileBandwidthStore(profileBandwidthRead(i, mask));
	#endif
}

[[oxc::uniforms(U32 WORKING_SET = 0)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void bandwidthWrite(U32 i : SV_DispatchThreadID) {

	const U32 mask = _push.bufferMask;
	const U32 stride = PROFILE_BANDWIDTH_GROUP;
	const U32x4 value = U32x4(i, ~i, _push.seed, i ^ _push.seed);

	U32 at = profileBandwidthStart(i);

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 k = 0; k < PROFILE_BANDWIDTH_ACCESSES; ++k)
			profileWork.Store<U32x4>(((at + k * stride) & mask) << 4, value);

		at += PROFILE_BANDWIDTH_ACCESSES * stride;
	}
}

//The first half of the work buffer into the second, read through the view it writes with.
//All of a step's reads come before its writes, so they are in flight together as they are in bandwidthRead.

[[oxc::uniforms(U32 WORKING_SET = 0)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void bandwidthCopy(U32 i : SV_DispatchThreadID) {

	const U32 halfMask = _push.bufferMask >> 1;
	const U32 stride = PROFILE_BANDWIDTH_GROUP;

	U32 at = profileBandwidthStart(i);

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		U32x4 values[PROFILE_BANDWIDTH_ACCESSES];

		[unroll]
		for(U32 k = 0; k < PROFILE_BANDWIDTH_ACCESSES; ++k)
			values[k] = profileWork.Load<U32x4>(((at + k * stride) & halfMask) << 4);

		[unroll]
		for(U32 k = 0; k < PROFILE_BANDWIDTH_ACCESSES; ++k) {
			const U32 to = ((at + k * stride) & halfMask) + halfMask + 1;
			profileWork.Store<U32x4>(to << 4, values[k]);
		}

		at += PROFILE_BANDWIDTH_ACCESSES * stride;
	}
}
