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

//types/container/buffer_sha512_internal.h

#pragma once
#include "types/container/buffer.h"
#include "types/base/mathi.h"
#include "buffer_sha_common.h"

#ifdef __cplusplus
	extern "C" {
#endif

//The 80 round constants (buffer_sha512.c); a block function hashes whole 128 byte blocks into H0..H7.

extern const U64 SHA512_K[80];

typedef void (*Buffer_sha512BlockFn)(U64 state[8], const U8 *blocks, U64 blockCount);

//Implementations that need a CPU check: the I32x8 schedule (AVX2, simd/sse) and the Arm SHA-512 instructions, which build
// where the compiler takes the kernel's per-file target (container CMakeLists).

#if _SIMD == SIMD_SSE
	#define HAS_SHA512_SWFASTEST
	void Buffer_sha512BlocksSWFastest(U64 state[8], const U8 *blocks, U64 blockCount);
#endif

#if _SIMD == SIMD_NEON && _COMPILER != COMPILER_MSVC
	#define HAS_SHA512_HW
	void Buffer_sha512BlocksHW(U64 state[8], const U8 *blocks, U64 blockCount);
#endif

//Which of those this CPU runs (simd/<backend>/*_buffer_hash.c), detected once.

EHashImplFlags Buffer_sha512CPUImpls();

//Big sigma of the rounds (FIPS 180-4 4.1.3).

__forceinline__ static U64 U64_sha512Bsig0(U64 x) { return U64_ror(x, 28) ^ U64_ror(x, 34) ^ U64_ror(x, 39); }
__forceinline__ static U64 U64_sha512Bsig1(U64 x) { return U64_ror(x, 14) ^ U64_ror(x, 18) ^ U64_ror(x, 41); }

//Round r of a group of eight with wk = W[t] + K[t]. The names a..h move one place per round, so word j sits in
// s[(j - r) & 7] and only d and h change. ab[r & 1] keeps a ^ b, the next round's b ^ c for Maj.

__forceinline__ static void U64_sha512Round(U64 s[8], U64 ab[2], U8 r, U64 wk) {

	const U64 a = s[(8 - r) & 7], b = s[(9 - r) & 7];
	const U64 e = s[(12 - r) & 7], f = s[(13 - r) & 7], g = s[(14 - r) & 7];
	U64 *d = &s[(11 - r) & 7], *h = &s[(15 - r) & 7];

	*h += wk + U64_shaCh(e, f, g) + U64_sha512Bsig1(e);
	*d += *h;
	ab[r & 1] = a ^ b;
	*h += U64_sha512Bsig0(a) + ((ab[r & 1] & ab[(r + 1) & 1]) ^ b);
}

//Eight rounds without schedule work: the last sixteen rounds of a block.

__forceinline__ static void U64_sha512Rounds8(U64 s[8], U64 ab[2], const U64 wk[8]) {
	U64_sha512Round(s, ab, 0, wk[0]);
	U64_sha512Round(s, ab, 1, wk[1]);
	U64_sha512Round(s, ab, 2, wk[2]);
	U64_sha512Round(s, ab, 3, wk[3]);
	U64_sha512Round(s, ab, 4, wk[4]);
	U64_sha512Round(s, ab, 5, wk[5]);
	U64_sha512Round(s, ab, 6, wk[6]);
	U64_sha512Round(s, ab, 7, wk[7]);
}

//Adds the working words into the state and starts the next block from the result, with b ^ c ready in ab[1].

__forceinline__ static void U64_sha512FeedForward(U64 state[8], U64 s[8], U64 ab[2]) {
	s[0] = state[0] += s[0];
	s[1] = state[1] += s[1];
	s[2] = state[2] += s[2];
	s[3] = state[3] += s[3];
	s[4] = state[4] += s[4];
	s[5] = state[5] += s[5];
	s[6] = state[6] += s[6];
	s[7] = state[7] += s[7];
	ab[1] = s[1] ^ s[2];
}

#ifdef __cplusplus
	}
#endif
