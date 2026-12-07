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

//types/container/simd/sse/buffer_sha512_avx2.c

#include "../../buffer_sha512_internal.h"
#include "../../sha512_round_internal.h"
#include <immintrin.h>
#include <stdalign.h>

//SHA-512 for x64 without the SHA512 extension (AVX2 + BMI2), after Intel's "Fast SHA-512 Implementations on Intel
// Architecture Processors" (2012): the rounds stay scalar, the message schedule makes four words per step in a ymm and its
// instructions sit between the four rounds that use W + K of sixteen words earlier, so they fill the ports the round
// chain leaves free. x0..x3 hold the sixteen word window, oldest first; W + K goes through a 16 word stack ring.
//Built with -mavx2 -mbmi -mbmi2 (ANDN and RORX) from simd/sse in the container CMakeLists.

//ror 1 ^ ror 8 ^ shr 7; ror 8 is a byte rotate.

static __forceinline__ __m256i sha512_sigma0x4(__m256i x, __m256i ror8) {
	__m256i t = _mm256_xor_si256(_mm256_srli_epi64(x, 1), _mm256_slli_epi64(x, 63));
	t = _mm256_xor_si256(t, _mm256_srli_epi64(x, 7));
	return _mm256_xor_si256(t, _mm256_shuffle_epi8(x, ror8));
}

//ror 19 ^ ror 61 ^ shr 6

static __forceinline__ __m256i sha512_sigma1x4(__m256i x) {
	__m256i t = _mm256_xor_si256(_mm256_srli_epi64(x, 19), _mm256_slli_epi64(x, 45));
	__m256i u = _mm256_xor_si256(_mm256_srli_epi64(x, 61), _mm256_slli_epi64(x, 3));
	return _mm256_xor_si256(_mm256_xor_si256(t, u), _mm256_srli_epi64(x, 6));
}

//Four rounds and the next four words: W[t..t+3] = W[t-16..] + sigma0(W[t-15..]) + W[t-7..] + sigma1(W[t-2..]).
//W[t-15..] and W[t-7..] straddle two vectors: vperm2i128 brings the next lane in, vpalignr shifts by one word.
//sigma1 of W[t-2], W[t-1] gives the low two words, sigma1 of those the high two; vperm2i128 moves the pair down or up and
// zeroes the other half (sigma1(0) = 0, so the add leaves that half alone). The new W + K overwrites the ring slots the
// four rounds just read.

#define SHA512_AVX2_STEP(x0, x1, x2, x3, a, b, c, d, e, f, g, h, wk, k) {                               \
	__m256i w15 = _mm256_permute2x128_si256(x0, x1, 0x21);                                              \
	__m256i w7 = _mm256_permute2x128_si256(x2, x3, 0x21);                                               \
	SHA512_ROUND(a, b, c, d, e, f, g, h, ab, bc, (wk)[0]);                                              \
	w15 = _mm256_alignr_epi8(w15, x0, 8);                                                               \
	w7 = _mm256_alignr_epi8(w7, x2, 8);                                                                 \
	x0 = _mm256_add_epi64(x0, w7);                                                                      \
	x0 = _mm256_add_epi64(x0, sha512_sigma0x4(w15, ror8));                                              \
	SHA512_ROUND(h, a, b, c, d, e, f, g, bc, ab, (wk)[1]);                                              \
	x0 = _mm256_add_epi64(x0, sha512_sigma1x4(_mm256_permute2x128_si256(x3, x3, 0x81)));                    \
	SHA512_ROUND(g, h, a, b, c, d, e, f, ab, bc, (wk)[2]);                                              \
	x0 = _mm256_add_epi64(x0, sha512_sigma1x4(_mm256_permute2x128_si256(x0, x0, 0x08)));                    \
	SHA512_ROUND(f, g, h, a, b, c, d, e, bc, ab, (wk)[3]);                                              \
	_mm256_store_si256((__m256i*) (wk), _mm256_add_epi64(x0, _mm256_loadu_si256((const __m256i*) (k))));        \
}

void Buffer_sha512BlocksAvx2(U64 state[8], const U8 *blocks, U64 blockCount) {

	//SHA words are big endian: reverse the bytes of every qword

	const __m256i bswap64 = _mm256_setr_epi8(
		7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8,
		7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8
	);

	const __m256i ror8 = _mm256_setr_epi8(
		1, 2, 3, 4, 5, 6, 7, 0, 9, 10, 11, 12, 13, 14, 15, 8,
		1, 2, 3, 4, 5, 6, 7, 0, 9, 10, 11, 12, 13, 14, 15, 8
	);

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
			SHA512_AVX2_STEP(x0, x1, x2, x3, a, b, c, d, e, f, g, h, wk, k);
			SHA512_AVX2_STEP(x1, x2, x3, x0, e, f, g, h, a, b, c, d, wk + 4, k + 4);
			SHA512_AVX2_STEP(x2, x3, x0, x1, a, b, c, d, e, f, g, h, wk + 8, k + 8);
			SHA512_AVX2_STEP(x3, x0, x1, x2, e, f, g, h, a, b, c, d, wk + 12, k + 12);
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
