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
#include "types/math/vec8i.h"

//The I32x8 (AVX2) SHA-512 block function: the scalar rounds of buffer_sha512_internal.h, with four schedule words per
// step. Built with -mavx2 (container CMakeLists); runs only where Buffer_sha512CPUImpls reports SWFastest.

//Small sigma (FIPS 180-4 4.1.3) on four schedule words at once.

__forceinline__ static I32x8 I32x8_sha512Ssig0(I32x8 x) {
	return I32x8_xor(I32x8_xor(I32x8_ror64(x, 1), I32x8_ror64(x, 8)), I32x8_rsh64(x, 7));
}

__forceinline__ static I32x8 I32x8_sha512Ssig1(I32x8 x) {
	return I32x8_xor(I32x8_xor(I32x8_ror64(x, 19), I32x8_ror64(x, 61)), I32x8_rsh64(x, 6));
}

//Rounds r..r + 3 from wk with, between them, the schedule step that makes x[i] (W[t - 16..t - 13] before) into
// W[t..t + 3] and their W + K into the same four wk slots. W[t + 2] and W[t + 3] need sigma1 of W[t] and W[t + 1],
// so sigma1 runs twice, on one half of the vector each time (the other half is zero).

__forceinline__ static void I32x8_sha512Rounds4(U64 s[8], U64 ab[2], U8 r, U64 wk[4], I32x8 x[4], U8 i, const U64 k[4]) {

	const I32x8 w15 = I32x8_combineRightShift(x[(i + 1) & 3], x[i & 3], 2);
	const I32x8 w7 = I32x8_combineRightShift(x[(i + 3) & 3], x[(i + 2) & 3], 2);

	U64_sha512Round(s, ab, r, wk[0]);
	I32x8 next = I32x8_addI64x4(I32x8_addI64x4(x[i & 3], w7), I32x8_sha512Ssig0(w15));

	U64_sha512Round(s, ab, r + 1, wk[1]);
	next = I32x8_addI64x4(next, I32x8_sha512Ssig1(I32x8_combineRightShift(I32x8_zero(), x[(i + 3) & 3], 4)));

	U64_sha512Round(s, ab, r + 2, wk[2]);
	next = I32x8_addI64x4(next, I32x8_sha512Ssig1(I32x8_combineRightShift(next, I32x8_zero(), 4)));

	U64_sha512Round(s, ab, r + 3, wk[3]);
	x[i & 3] = next;
	I32x8_store(wk, I32x8_addI64x4(next, I32x8_load(k)));
}

//As Buffer_sha512BlocksSWFast; W + K is cleared at the end, which also keeps the ring in memory.

void Buffer_sha512BlocksSWFastest(U64 state[8], const U8 *blocks, U64 blockCount) {

	U64 s[8], wk[16];
	Buffer_memcpy(Buffer_createRef(s, sizeof(s)), Buffer_createRefConst(state, sizeof(s)));

	U64 ab[2] = { 0, s[1] ^ s[2] };

	for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

		I32x8 x[4];

		for(U8 j = 0; j < 4; ++j) {
			x[j] = I32x8_swapEndianness64x4(I32x8_load(blocks + j * 32));
			I32x8_store(wk + j * 4, I32x8_addI64x4(x[j], I32x8_load(SHA512_K + j * 4)));
		}

		for(const U64 *k = SHA512_K + 16; k != SHA512_K + 80; k += 16) {
			I32x8_sha512Rounds4(s, ab, 0, wk, x, 0, k);
			I32x8_sha512Rounds4(s, ab, 4, wk + 4, x, 1, k + 4);
			I32x8_sha512Rounds4(s, ab, 0, wk + 8, x, 2, k + 8);
			I32x8_sha512Rounds4(s, ab, 4, wk + 12, x, 3, k + 12);
		}

		U64_sha512Rounds8(s, ab, wk);
		U64_sha512Rounds8(s, ab, wk + 8);
		U64_sha512FeedForward(state, s, ab);
	}

	Buffer_clearAllSecure(Buffer_createRef(wk, sizeof(wk)));
}
