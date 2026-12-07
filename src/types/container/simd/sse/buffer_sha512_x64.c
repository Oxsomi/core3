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

//types/container/simd/sse/buffer_sha512_x64.c

#include "../../buffer_sha512_internal.h"
#include "../../sha512_round_internal.h"
#include <immintrin.h>

//SHA-512 with the Intel SHA512 extension. The compression keeps the state as ABEF and CDGH (words in reverse order,
// as VSHA512RNDS2 wants them); two rounds per instruction, so four rounds per message vector of four words.
//Built with -mavx2 -msha512 (simd/sse in the container CMakeLists).

void Buffer_sha512BlocksHwX64(U64 state[8], const U8 *blocks, U64 blockCount) {

	//SHA words are big endian: reverse the bytes of every qword

	const __m256i bswap64 = _mm256_setr_epi8(
		7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8,
		7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8
	);

	//The state is H0..H3 and H4..H7; ABEF and CDGH are those words reordered and reversed

	__m256i abcd = _mm256_loadu_si256((const __m256i*) state);
	__m256i efgh = _mm256_loadu_si256((const __m256i*) (state + 4));

	__m256i abef = _mm256_permute4x64_epi64(_mm256_permute2x128_si256(abcd, efgh, 0x20), 0x1B);
	__m256i cdgh = _mm256_permute4x64_epi64(_mm256_permute2x128_si256(abcd, efgh, 0x31), 0x1B);

	for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

		const __m256i oldAbef = abef;
		const __m256i oldCdgh = cdgh;

		__m256i w[20];

		for(U64 j = 0; j < 4; ++j)
			w[j] = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*) (blocks + (j << 5))), bswap64);

		//Next four words: msg1 adds sigma0, the word seven back is added here and msg2 adds sigma1.
		//The words t-7..t-4 straddle two vectors, so both rotate by one qword and the last lane comes from the newer one.

		for(U64 j = 4; j < 20; ++j) {

			__m256i msg1 = _mm256_sha512msg1_epi64(w[j - 4], _mm256_castsi256_si128(w[j - 3]));

			__m256i back7 = _mm256_blend_epi32(
				_mm256_permute4x64_epi64(w[j - 2], 0x39),
				_mm256_permute4x64_epi64(w[j - 1], 0x39),
				0xC0
			);

			w[j] = _mm256_sha512msg2_epi64(_mm256_add_epi64(msg1, back7), w[j - 1]);
		}

		//After every second rnds2 the roles of ABEF and CDGH are back to normal.

		for(U64 j = 0; j < 20; ++j) {

			__m256i wk = _mm256_add_epi64(w[j], _mm256_loadu_si256((const __m256i*) (SHA512_K + (j << 2))));

			cdgh = _mm256_sha512rnds2_epi64(cdgh, abef, _mm256_castsi256_si128(wk));
			abef = _mm256_sha512rnds2_epi64(abef, cdgh, _mm256_extracti128_si256(wk, 1));
		}

		abef = _mm256_add_epi64(abef, oldAbef);
		cdgh = _mm256_add_epi64(cdgh, oldCdgh);
	}

	abef = _mm256_permute4x64_epi64(abef, 0x1B);
	cdgh = _mm256_permute4x64_epi64(cdgh, 0x1B);

	_mm256_storeu_si256((__m256i*) state, _mm256_permute2x128_si256(abef, cdgh, 0x20));
	_mm256_storeu_si256((__m256i*) (state + 4), _mm256_permute2x128_si256(abef, cdgh, 0x31));
}
