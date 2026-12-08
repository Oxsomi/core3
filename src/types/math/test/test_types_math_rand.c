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

//types/math/test/test_types_math_rand.c

#include "test_types_math_shared.h"
#include "types/base/mathf.h"
#include "types/math/rand.h"

//Known answers from an implementation of the paper's formula outside the tree.

static void Test_randPcg(Test *test) {

	static const U32 hashes[][2] = {
		{ 0x00000000, 0x07BB2FE2 },
		{ 0x00000001, 0xA8BEEA3C },
		{ 0x00000002, 0x7A7ECC88 },
		{ 0x00000003, 0x7F0EF6BC },
		{ 0x00003039, 0xF45EAD0E },
		{ 0x7FFFFFFF, 0xE99F49CE },
		{ 0x80000000, 0x21C72646 },
		{ 0xDEADBEEF, 0x67299972 },
		{ 0xFFFFFFFF, 0xE62A4902 }
	};

	Bool hashesMatch = true;

	for (U32 i = 0; i < sizeof(hashes) / sizeof(hashes[0]); ++i)
		hashesMatch &= Random_pcgHash(hashes[i][0]) == hashes[i][1];

	Test_assert(test, "Random_pcgHash known answers", hashesMatch);

	static const U32 seeds[][4] = {
		{ 0x0, 0x0, 0x0, 0x7FDDB461 },
		{ 0x1, 0x0, 0x0, 0xC9369417 },
		{ 0x0, 0x1, 0x0, 0xCB8B5B66 },
		{ 0x0, 0x0, 0x1, 0x2370168F },
		{ 0x3039, 0x7, 0x3, 0x04193CB6 },
		{ 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0x691F55F0 }
	};

	Bool seedsMatch = true;

	for (U32 i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i)
		seedsMatch &= Random_pcgSeed(seeds[i][0], seeds[i][1], seeds[i][2]) == seeds[i][3];

	Test_assert(test, "Random_pcgSeed known answers", seedsMatch);

	static const U32 chain[4] = { 0xA8BEEA3C, 0xE92A518A, 0x2370168F, 0x2118BC7B };

	U32 state = 1;
	Bool chainMatches = true;

	for (U32 i = 0; i < 4; ++i) {
		state = Random_pcgHash(state);
		chainMatches &= state == chain[i];
	}

	Test_assert(test, "Random_pcgHash chain", chainMatches);

	//The float takes the top 24 bits, so the 8 below them change nothing and the ends are exact

	Test_assert(test, "Random_pcgFloat zero", Random_pcgFloat(0) == 0 && Random_pcgFloat(0xFF) == 0);
	Test_assert(test, "Random_pcgFloat half", Random_pcgFloat(0x80000000) == 0.5f);
	Test_assert(test, "Random_pcgFloat one step", Random_pcgFloat(0x100) == 1.f / 16777216.f);
	Test_assert(test, "Random_pcgFloat max below one", U32_fromF32Bits(Random_pcgFloat(0xFFFFFFFF)) == 0x3F7FFFFF);
	Test_assert(test, "Random_pcgFloat bits", U32_fromF32Bits(Random_pcgFloat(0xA8BEEA3C)) == 0x3F28BEEA);

	//Every bit mixes, unlike the LCG whose lowest bit alternates, and the floats average one half.

	U32 lowOnes = 0, alternations = 0;
	F64 sum = 0;
	Bool inRange = true;

	for (U32 i = 0; i < 65536; ++i) {

		const U32 h = Random_pcgHash(i);
		const F32 f = Random_pcgFloat(h);

		if (i < 4096) {
			lowOnes += h & 1;
			alternations += (h & 1) != (Random_pcgHash(i + 1) & 1);
		}

		sum += f;
		inRange &= f >= 0 && f < 1;
	}

	Test_assert(test, "Random_pcgHash low bit is balanced", lowOnes > 1900 && lowOnes < 2200);
	Test_assert(test, "Random_pcgHash low bit does not alternate", alternations > 1900 && alternations < 2200);
	Test_assert(test, "Random_pcgFloat in [0, 1>", inRange);
	Test_assert(test, "Random_pcgFloat mean", sum / 65536 > 0.49 && sum / 65536 < 0.51);

	Test_assert(test, "Random_pcgSeed argument order",
		Random_pcgSeed(1, 2, 3) != Random_pcgSeed(2, 1, 3) &&
		Random_pcgSeed(1, 2, 3) != Random_pcgSeed(3, 2, 1) &&
		Random_pcgSeed(1, 2, 3) != Random_pcgSeed(1, 3, 2)
	);

	static U32 all[16 * 16 * 8];
	U32 count = 0;
	Bool distinct = true;

	for (U32 pixel = 0; pixel < 16; ++pixel)
		for (U32 sample = 0; sample < 16; ++sample)
			for (U32 bounce = 0; bounce < 8; ++bounce) {

				const U32 seed = Random_pcgSeed(pixel, sample, bounce);

				for (U32 i = 0; i < count; ++i)
					distinct &= all[i] != seed;

				all[count++] = seed;
			}

	Test_assert(test, "Random_pcgSeed neighbouring values are distinct", distinct);
}

void Test_rand(Test *test) {

	Test_setModule(test, "Random");

	//Output is in [0, 1>

	U32 seed = Random_seed(123, 456);

	static const U32 sampleCount = 16;

	for (U32 i = 0; i < sampleCount; ++i) {
		const F32 r = Random_nextFloat(&seed);
		Test_assert(test, "Random_nextFloat >= 0", r >= 0.0f);
		Test_assert(test, "Random_nextFloat < 1", r < 1.0f);
	}

	//Determinism

	U32 seedA = Random_seed(123, 456);
	U32 seedB = Random_seed(123, 456);

	for (U32 i = 0; i < sampleCount; ++i)
		Test_assert(test, "Random determinism", Random_nextFloat(&seedA) == Random_nextFloat(&seedB));

	//Different seeds

	U32 seedC = Random_seed(123, 456);
	U32 seedD = Random_seed(789, 101);

	Bool anyDiffer = false;

	for (U32 i = 0; i < sampleCount; ++i)
		if (Random_nextFloat(&seedC) != Random_nextFloat(&seedD))
			anyDiffer = true;

	Test_assert(test, "Random seeds", anyDiffer);

	//Seed state advances after each sample

	U32 seedE = Random_seed(123, 456);
	const U32 stateBefore = seedE;
	Random_nextFloat(&seedE);
	Test_assert(test, "Random_nextFloat advances", seedE != stateBefore);

	//Same seed inputs with swapped params produce different seeds

	const U32 seedXY = Random_seed(111, 222);
	const U32 seedYX = Random_seed(222, 111);
	Test_assert(test, "Random_seed", seedXY != seedYX);

	//From the high bits: an LCG's lowest bit flips on every call, so a value taken from the low bits would have its
	// last mantissa bit alternate from one sample to the next.

	U32 seedF = Random_seed(5, 6);
	Bool alternates = true;
	U32 previousBit = 2;

	for (U32 i = 0; i < 64; ++i) {
		const U32 bit = (U32) (Random_nextFloat(&seedF) * (F32) (0x01000000)) & 1;
		alternates &= bit != previousBit;
		previousBit = bit;
	}

	Test_assert(test, "Random_nextFloat takes the high bits", !alternates);

	//Lanes come in order from the scalar stream: four scalar draws from one seed give the same lanes and seed state

	U32 seedVec = Random_seed(123, 456), seedRef = Random_seed(123, 456);
	Bool lanesMatch = true, lanesInRange = true;

	for (U32 i = 0; i < sampleCount; ++i) {
		F32 lanes[4];
		F32x4_store4(lanes, Random_nextF32x4(&seedVec));
		for (U32 j = 0; j < 4; ++j) {
			const F32 r = Random_nextFloat(&seedRef);
			lanesMatch &= lanes[j] == r;
			lanesInRange &= lanes[j] >= 0 && lanes[j] < 1;
		}
	}

	Test_assert(test, "Random_nextF32x4 lanes match scalar draws", lanesMatch && seedVec == seedRef);
	Test_assert(test, "Random_nextF32x4 lanes in [0, 1>", lanesInRange);

	U32 seedSignedVec = Random_seed(123, 456), seedSignedRef = Random_seed(123, 456);
	Bool signedMatch = true, signedInRange = true;

	for (U32 i = 0; i < sampleCount; ++i) {
		F32 lanes[4];
		F32x4_store4(lanes, Random_nextSignedF32x4(&seedSignedVec));
		for (U32 j = 0; j < 4; ++j) {
			const F32 r = Random_nextSignedFloat(&seedSignedRef);
			signedMatch &= lanes[j] == r;
			signedInRange &= lanes[j] >= -1 && lanes[j] < 1;
		}
	}

	Test_assert(test, "Random_nextSignedF32x4 lanes match scalar draws", signedMatch && seedSignedVec == seedSignedRef);
	Test_assert(test, "Random_nextSignedF32x4 lanes in [-1, 1>", signedInRange);

	Test_randPcg(test);
}
