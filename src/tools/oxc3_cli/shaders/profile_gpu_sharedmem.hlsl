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

//tools/oxc3_cli/shaders/profile_gpu_sharedmem.hlsl
//
//The kernels of `OxC3 profile gpu_sharedmem`, reading and writing groupshared memory at a stride.
//Every address depends on the loop counter and every word moved may reach a store the compiler can't rule out, so
// nothing a kernel moves can stay in a register.

#include "profile_gpu_common.hlsli"

//16 KiB, what a group gets on every device: the graphics spec requires it of Vulkan, and D3D12 guarantees 32 KiB.
//Thread t accesses word t * stride, an n way bank conflict at stride n on 32 banks of 4 bytes, which is what's measured.
//A step's base, a hash of the loop counter, moves every lane by the same multiple of 32 words, so it keeps that pattern
// and no step's addresses follow from another's.
//A step's accesses are 256 words apart, so none share a word, and they end inside the array at the largest base and stride.
//The host counts a loop step as PROFILE_SHARED_ACCESSES words of 4 bytes, so the two change together.

#define PROFILE_SHARED_WORDS 4096
#define PROFILE_SHARED_ACCESSES 8

groupshared U32 profileShared[PROFILE_SHARED_WORDS];

U32 profileSharedBase(U32 j) {
	return (((j + _push.seed) * 0x9E3779B9u) >> 29) << 5;
}

//Every word holds a value before the timed loop starts, so no kernel reads memory nothing wrote.

void profileSharedInit(U32 t) {

	[unroll]
	for(U32 k = 0; k < PROFILE_SHARED_WORDS / 256; ++k)
		profileShared[k * 256 + t] = t ^ (k << 8) ^ _push.seed;

	GroupMemoryBarrierWithGroupSync();
}

void profileSharedRead(U32 t, U32 stride) {

	profileSharedInit(t);

	const U32 lane = t * stride;
	U32 sum = 0;

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		const U32 at = profileSharedBase(j) + lane;

		[unroll]
		for(U32 k = 0; k < PROFILE_SHARED_ACCESSES; ++k)
			sum += profileShared[at + k * 256];
	}

	if(sum == 0xFFFFFFFFu)
		profileOutput.Store<U32>(0, sum);
}

//After the writes the group reads a word back at an index the compiler can't predict, so any write may be the one read.

void profileSharedWrite(U32 t, U32 stride) {

	profileSharedInit(t);

	const U32 lane = t * stride;

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		const U32 at = profileSharedBase(j) + lane;

		[unroll]
		for(U32 k = 0; k < PROFILE_SHARED_ACCESSES; ++k)
			profileShared[at + k * 256] = at + j;
	}

	GroupMemoryBarrierWithGroupSync();

	const U32 last = profileShared[(t + _push.seed) & (PROFILE_SHARED_WORDS - 1)];

	if(last == 0xFFFFFFFFu)
		profileOutput.Store<U32>(0, last);
}

[[oxc::uniforms(U32 STRIDE = 1)]]
[[oxc::uniforms(U32 STRIDE = 2)]]
[[oxc::uniforms(U32 STRIDE = 4)]]
[[oxc::uniforms(U32 STRIDE = 8)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sharedRead(U32 t : SV_GroupIndex) {
	#ifdef $$STRIDE
		profileSharedRead(t, $$STRIDE);
	#endif
}

[[oxc::uniforms(U32 STRIDE = 1)]]
[[oxc::uniforms(U32 STRIDE = 2)]]
[[oxc::uniforms(U32 STRIDE = 4)]]
[[oxc::uniforms(U32 STRIDE = 8)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sharedWrite(U32 t : SV_GroupIndex) {
	#ifdef $$STRIDE
		profileSharedWrite(t, $$STRIDE);
	#endif
}
