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
#include "../../sha512_round_internal.h"
#include <arm_neon.h>

//SHA-512 with Arm FEAT_SHA512. The state lives in four vectors AB, CD, EF and GH; one SHA512H plus SHA512H2 pair
// does two rounds and the schedule needs one SHA512SU0 and one SHA512SU1 per two words.
//Built with -march=armv8.2-a+sha3 (simd/neon in the container CMakeLists).

void Buffer_sha512BlocksHwArm(U64 state[8], const U8 *blocks, U64 blockCount) {

	uint64x2_t ab = vld1q_u64(state);
	uint64x2_t cd = vld1q_u64(state + 2);
	uint64x2_t ef = vld1q_u64(state + 4);
	uint64x2_t gh = vld1q_u64(state + 6);

	for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

		const uint64x2_t oldAb = ab;
		const uint64x2_t oldCd = cd;
		const uint64x2_t oldEf = ef;
		const uint64x2_t oldGh = gh;

		uint64x2_t w[40];

		//SHA words are big endian: reverse the bytes of every qword

		for(U64 j = 0; j < 8; ++j)
			w[j] = vreinterpretq_u64_u8(vrev64q_u8(vld1q_u8(blocks + (j << 4))));

		//Two words per vector: SU0 adds sigma0 of the next word, SU1 adds sigma1 and the word seven back

		for(U64 j = 8; j < 40; ++j) {
			uint64x2_t su0 = vsha512su0q_u64(w[j - 8], w[j - 7]);
			w[j] = vsha512su1q_u64(su0, w[j - 1], vextq_u64(w[j - 4], w[j - 3], 1));
		}

		//Two rounds per step. The instructions want the round constant plus word pair swapped,
		// and the state vectors realigned as FG and DE.

		for(U64 j = 0; j < 40; ++j) {

			uint64x2_t wk = vaddq_u64(w[j], vld1q_u64(SHA512_K + (j << 1)));
			wk = vextq_u64(wk, wk, 1);

			uint64x2_t sum = vaddq_u64(gh, wk);
			sum = vsha512hq_u64(sum, vextq_u64(ef, gh, 1), vextq_u64(cd, ef, 1));

			uint64x2_t newEf = vaddq_u64(cd, sum);

			uint64x2_t newAb = vsha512h2q_u64(sum, cd, ab);

			gh = ef;
			cd = ab;
			ab = newAb;
			ef = newEf;
		}

		ab = vaddq_u64(ab, oldAb);
		cd = vaddq_u64(cd, oldCd);
		ef = vaddq_u64(ef, oldEf);
		gh = vaddq_u64(gh, oldGh);
	}

	vst1q_u64(state, ab);
	vst1q_u64(state + 2, cd);
	vst1q_u64(state + 4, ef);
	vst1q_u64(state + 6, gh);
}
