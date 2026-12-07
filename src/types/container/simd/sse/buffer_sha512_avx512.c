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

//types/container/simd/sse/buffer_sha512_avx512.c

#include "../../buffer_sha512_internal.h"
#include "../../sha512_round_internal.h"
#include <immintrin.h>
#include <stdalign.h>

//SHA-512 for x64 without the SHA512 extension (AVX512F + AVX512VL + BMI2): the AVX2 kernel's structure with 256 bit vectors.
//VPRORQ is one rotate, VPTERNLOGQ one three way xor and VALIGNQ shifts two vectors by whole words, so a schedule step
// costs 22 vector instructions instead of 37. 512 bit vectors do not help one buffer: sigma1 still makes only two words
// per pass and the eight word window needs more shuffles.
//Built with -mavx512f -mavx512vl -mbmi -mbmi2 (ANDN and RORX) from simd/sse in the container CMakeLists.

static __forceinline__ __m256i sha512_sigma0x4(__m256i x) {
	return _mm256_ternarylogic_epi64(_mm256_ror_epi64(x, 1), _mm256_ror_epi64(x, 8), _mm256_srli_epi64(x, 7), 0x96);
}

static __forceinline__ __m256i sha512_sigma1x4(__m256i x) {
	return _mm256_ternarylogic_epi64(_mm256_ror_epi64(x, 19), _mm256_ror_epi64(x, 61), _mm256_srli_epi64(x, 6), 0x96);
}

//Four rounds and the next four words, as in the AVX2 kernel. sigma1 of W[t-4..t-1] moves down two words (the zero
// vector fills the top), sigma1 of the new low pair moves up two (zeros below), so each add touches only its own half.

#define SHA512_AVX512_STEP(x0, x1, x2, x3, a, b, c, d, e, f, g, h, wk, k) {                             \
	__m256i w15 = _mm256_alignr_epi64(x1, x0, 1);                                                       \
	__m256i w7 = _mm256_alignr_epi64(x3, x2, 1);                                                            \
	SHA512_ROUND(a, b, c, d, e, f, g, h, ab, bc, (wk)[0]);                                              \
	x0 = _mm256_add_epi64(x0, w7);                                                                      \
	x0 = _mm256_add_epi64(x0, sha512_sigma0x4(w15));                                                        \
	SHA512_ROUND(h, a, b, c, d, e, f, g, bc, ab, (wk)[1]);                                              \
	x0 = _mm256_add_epi64(x0, _mm256_alignr_epi64(zero, sha512_sigma1x4(x3), 2));                           \
	SHA512_ROUND(g, h, a, b, c, d, e, f, ab, bc, (wk)[2]);                                              \
	x0 = _mm256_add_epi64(x0, _mm256_alignr_epi64(sha512_sigma1x4(x0), zero, 2));                           \
	SHA512_ROUND(f, g, h, a, b, c, d, e, bc, ab, (wk)[3]);                                              \
	_mm256_store_si256((__m256i*) (wk), _mm256_add_epi64(x0, _mm256_loadu_si256((const __m256i*) (k))));        \
}

void Buffer_sha512BlocksAvx512(U64 state[8], const U8 *blocks, U64 blockCount) {

	//SHA words are big endian: reverse the bytes of every qword

	const __m256i bswap64 = _mm256_setr_epi8(
		7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8,
		7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8
	);

	const __m256i zero = _mm256_setzero_si256();

	alignas(32) U64 wk[16];

	U64 a = state[0], b = state[1], c = state[2], d = state[3];
	U64 e = state[4], f = state[5], g = state[6], h = state[7];

	for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

		__m256i x0 = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*) blocks), bswap64);
		__m256i x1 = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*) (blocks + 32)), bswap64);
		__m256i x2 = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*) (blocks + 64)), bswap64);
		__m256i x3 = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*) (blocks + 96)), bswap64);

		_mm256_store_si256((__m256i*) wk, _mm256_add_epi64(x0, _mm256_loadu_si256((const __m256i*) SHA512_K)));
		_mm256_store_si256((__m256i*) (wk + 4), _mm256_add_epi64(x1, _mm256_loadu_si256((const __m256i*) (SHA512_K + 4))));
		_mm256_store_si256((__m256i*) (wk + 8), _mm256_add_epi64(x2, _mm256_loadu_si256((const __m256i*) (SHA512_K + 8))));
		_mm256_store_si256((__m256i*) (wk + 12), _mm256_add_epi64(x3, _mm256_loadu_si256((const __m256i*) (SHA512_K + 12))));

		U64 bc = b ^ c, ab;

		//Rounds 0..63 make W[16..79]; rounds 64..79 only read the ring

		for(const U64 *k = SHA512_K + 16; k != SHA512_K + 80; k += 16) {
			SHA512_AVX512_STEP(x0, x1, x2, x3, a, b, c, d, e, f, g, h, wk, k);
			SHA512_AVX512_STEP(x1, x2, x3, x0, e, f, g, h, a, b, c, d, wk + 4, k + 4);
			SHA512_AVX512_STEP(x2, x3, x0, x1, a, b, c, d, e, f, g, h, wk + 8, k + 8);
			SHA512_AVX512_STEP(x3, x0, x1, x2, e, f, g, h, a, b, c, d, wk + 12, k + 12);
		}

		SHA512_RING_BARRIER(wk);
		SHA512_ROUNDS4(a, b, c, d, e, f, g, h, ab, bc, wk);
		SHA512_ROUNDS4(e, f, g, h, a, b, c, d, ab, bc, wk + 4);
		SHA512_ROUNDS4(a, b, c, d, e, f, g, h, ab, bc, wk + 8);
		SHA512_ROUNDS4(e, f, g, h, a, b, c, d, ab, bc, wk + 12);

		a = state[0] += a;
		b = state[1] += b;
		c = state[2] += c;
		d = state[3] += d;
		e = state[4] += e;
		f = state[5] += f;
		g = state[6] += g;
		h = state[7] += h;
	}
}
