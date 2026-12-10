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

//types/container/simd/neon/buffer_sha512_arm.c

#include "../../buffer_sha512_internal.h"
#include "types/math/vec4i.h"

#ifdef HAS_SHA512_HW

	#if !defined(__ARM_FEATURE_SHA512) && _COMPILER != COMPILER_MSVC
		#error The container CMakeLists builds this file with the SHA-512 instructions (-march=armv8.2-a+sha3)
	#endif

	//SHA-512 with the Arm SHA-512 instructions: the state is AB, CD, EF and GH, two words per I32x4; SHA512H and
	// SHA512H2 do two rounds, SHA512SU0 and SHA512SU1 two schedule words.

	//Rounds 2t and 2t + 1. From t = 8 on, w[t & 7] first becomes W[2t], W[2t + 1] (it held the pair eight before).
	//The instructions take W + K with its two words swapped and the state realigned as FG and DE.

	__forceinline__ static void I32x4_sha512Rounds2(
		I32x4 *ab, I32x4 *cd, I32x4 *ef, I32x4 *gh, I32x4 w[8], U8 t, const U64 *k, Bool schedule
	) {

		if(schedule)
			w[t & 7] = I32x4_sha512su1(
				I32x4_sha512su0(w[t & 7], w[(t + 1) & 7]),
				w[(t + 7) & 7],
				I32x4_combineRightShift(w[(t + 5) & 7], w[(t + 4) & 7], 2)
			);

		I32x4 wk = I32x4_addI64x2(w[t & 7], I32x4_load4(k + t * 2));
		wk = I32x4_combineRightShift(wk, wk, 2);

		I32x4 sum = I32x4_addI64x2(*gh, wk);
		sum = I32x4_sha512h(sum, I32x4_combineRightShift(*gh, *ef, 2), I32x4_combineRightShift(*ef, *cd, 2));

		const I32x4 nextEf = I32x4_addI64x2(*cd, sum);
		const I32x4 nextAb = I32x4_sha512h2(sum, *cd, *ab);

		*gh = *ef;
		*ef = nextEf;
		*cd = *ab;
		*ab = nextAb;
	}

	//Sixteen rounds, written out so the schedule ring stays in registers (constant indices).

	__forceinline__ static void I32x4_sha512Rounds16(
		I32x4 *ab, I32x4 *cd, I32x4 *ef, I32x4 *gh, I32x4 w[8], const U64 *k, Bool schedule
	) {
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 0, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 1, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 2, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 3, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 4, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 5, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 6, k, schedule);
		I32x4_sha512Rounds2(ab, cd, ef, gh, w, 7, k, schedule);
	}

	void Buffer_sha512BlocksHW(U64 state[8], const U8 *blocks, U64 blockCount) {

		I32x4 ab = I32x4_load4(state), cd = I32x4_load4(state + 2), ef = I32x4_load4(state + 4), gh = I32x4_load4(state + 6);

		for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

			const I32x4 ab0 = ab, cd0 = cd, ef0 = ef, gh0 = gh;

			I32x4 w[8];

			for(U8 j = 0; j < 8; ++j)
				w[j] = I32x4_swapEndianness64x2(I32x4_load4(blocks + j * 16));

			I32x4_sha512Rounds16(&ab, &cd, &ef, &gh, w, SHA512_K, false);

			for(const U64 *k = SHA512_K + 16; k != SHA512_K + 80; k += 16)
				I32x4_sha512Rounds16(&ab, &cd, &ef, &gh, w, k, true);

			ab = I32x4_addI64x2(ab, ab0);
			cd = I32x4_addI64x2(cd, cd0);
			ef = I32x4_addI64x2(ef, ef0);
			gh = I32x4_addI64x2(gh, gh0);
		}

		I32x4_store4(state, ab);
		I32x4_store4(state + 2, cd);
		I32x4_store4(state + 4, ef);
		I32x4_store4(state + 6, gh);
	}

#endif
