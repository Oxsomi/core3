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

//types/math/rand.h

#pragma once
#include "types/base/types.h"
#include "types/math/vec4f.h"

#ifdef __cplusplus
	extern "C" {
#endif

//These are Pseudo RNG (PRNG), don't use these for critical uses!
//More info:
//    https://cheatsheetseries.owasp.org/cheatsheets/Cryptographic_Storage_Cheat_Sheet.html#secure-random-number-generation
//    https://github.com/TeamWisp/WispRenderer/blob/master/resources/shaders/rand_util.hlsl

static inline U32 Random_seed(U32 val0, U32 val1) {

	U32 v0 = val0, v1 = val1, s0 = 0;

	for (U32 n = 0; n < 16; n++) {
		s0 += 0x9E3779B9;
		v0 += ((v1 << 4) + 0xA341316C) ^ (v1 + s0) ^ ((v1 >> 5) + 0xC8013EA4);
		v1 += ((v0 << 4) + 0xAD90777D) ^ (v0 + s0) ^ ((v0 >> 5) + 0x7E95761E);
	}

	return v0;
}

//Generate 'random' value [0, 1>; from the high bits as Random_nextInt, since an LCG's low bits repeat quickly

static inline F32 Random_nextFloat(U32 *seed) {

	if (!seed)
		return 0;

	*seed = (1664525 * *seed + 1013904223);
	return (F32) (*seed >> 8) / (F32) (0x01000000);
}

//Generate 'random' value [-1, 1>, from the same bits as Random_nextFloat, which the mapping keeps exact in an F32

static inline F32 Random_nextSignedFloat(U32 *seed) {
	return Random_nextFloat(seed) * 2 - 1;
}

//Four 'random' values [0, 1>, one per lane, drawn in lane order from the stream of Random_nextFloat

static inline F32x4 Random_nextF32x4(U32 *seed) {
	const F32 x = Random_nextFloat(seed), y = Random_nextFloat(seed);
	const F32 z = Random_nextFloat(seed), w = Random_nextFloat(seed);
	return F32x4_create4(x, y, z, w);
}

//Four 'random' values [-1, 1>, one per lane, drawn in lane order from the stream of Random_nextSignedFloat

static inline F32x4 Random_nextSignedF32x4(U32 *seed) {
	const F32 x = Random_nextSignedFloat(seed), y = Random_nextSignedFloat(seed);
	const F32 z = Random_nextSignedFloat(seed), w = Random_nextSignedFloat(seed);
	return F32x4_create4(x, y, z, w);
}

//Generate 'random' value [0, max>; from the high bits, since an LCG's low bits repeat quickly

static inline U32 Random_nextInt(U32 *seed, U32 max) {

	if (!seed || !max)
		return 0;

	*seed = (1664525 * *seed + 1013904223);
	return (U32) (((U64) (*seed >> 8) * max) >> 24);
}

//The PCG hash (Jarzynski and Olano, "Hash Functions for GPU Rendering", JCGT 9(3), 2020).
//Integer only, so the HLSL twin returns the same bits on every device.
//Stateless: a stream feeds each result back in as the next input.
//Unlike the LCG of Random_nextFloat, every output bit is mixed.

static inline U32 Random_pcgHash(U32 v) {
	const U32 state = v * 747796405U + 2891336453U;
	const U32 word = ((state >> ((state >> 28) + 4)) ^ state) * 277803737U;
	return (word >> 22) ^ word;
}

//The first state of the stream of a pixel (its linear index), sample and bounce, each hashed so neighbours are unrelated.

static inline U32 Random_pcgSeed(U32 pixel, U32 sample, U32 bounce) {
	return Random_pcgHash(pixel + Random_pcgHash(sample + Random_pcgHash(bounce)));
}

//[0, 1> from the top 24 bits of a hash, which an F32 holds exactly.

static inline F32 Random_pcgFloat(U32 hash) { return (F32) (hash >> 8) * (1.f / 16777216.f); }

#ifdef __cplusplus
	}
#endif
