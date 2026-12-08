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

//tools/oxc3_cli/shaders/profile_gpu_cache.hlsl
//
//The pointer chase of `OxC3 profile gpu_cache` and of the cache sizes `OxC3 devices gpu --measure` shows.
//The chain is a node per 64 bytes holding the next node's byte offset, in a random cycle the host builds, so
// neither prefetching nor coalescing can hide a miss.

#include "@types.hlsli"

//Mirrored by ProfileGpuCachePush.

struct CachePush {
	U32 loads;            //A multiple of CACHE_UNROLL
	U32 nodes;
	U32 threads;
	U32 padding;
};

PUSH_CONSTANT CachePush _push;

ByteAddressBuffer cacheChain : register(t0, space0);

//Word 0 is where the last chase stopped and the next one picks up, so a run doesn't walk the nodes the run before it
// left in cache.

RWByteAddressBuffer cacheState : register(u1, space0);

#define CACHE_NODE_BYTES 64
#define CACHE_UNROLL 8

//One thread, so every load waits for the one before it; more threads would overlap their misses and measure bandwidth.

[shader("compute")]
[numthreads(1, 1, 1)]
void cacheChase() {

	U32 at = cacheState.Load(0);

	[loop]
	for(U32 j = 0; j < _push.loads; j += CACHE_UNROLL) {

		[unroll]
		for(U32 k = 0; k < CACHE_UNROLL; ++k)
			at = cacheChain.Load(at);
	}

	cacheState.Store(0, at);
}

//Reads every node of the working set once before a size is timed, so the chase starts from warm caches.
//A link is a multiple of CACHE_NODE_BYTES, so the sum is never 1 and the store that keeps the loads alive never happens.

[shader("compute")]
[numthreads(256, 1, 1)]
void cacheWarm(U32 i : SV_DispatchThreadID) {

	U32 sum = 0;

	[loop]
	for(U32 node = i; node < _push.nodes; node += _push.threads)
		sum += cacheChain.Load(node * CACHE_NODE_BYTES);

	if(sum == 1)
		cacheState.Store(4, sum);
}
