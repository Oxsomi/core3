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

//types/container/buffer_sha512.c

#include "types/container/buffer.h"
#include "buffer_sha512_internal.h"
#include "sha512_round_internal.h"
#include "types/base/mathi.h"
#include "types/base/endianness.h"

//SHA-512 and SHA-384 (FIPS 180-4), one shot over a Buffer, the same shape as the SHA256 API.
//This file holds the portable block function (the kernel every other one has to match), the round
// constants and the two seeds, the padding (Buffer_sha512Generic, which takes the block function as
// a parameter) and the drivers the dispatch in simd/ calls with the kernel it picked. Hardware paths
// are selected at runtime when present: x86 has no SHA-512 extension outside very recent parts and
// ARMv8.2 SHA512 is optional.
//The test suite checks the digests against python hashlib, which covers K and H.

//The 80 round constants are the fractional parts of the cube roots of the first 80 primes; this is
// the one copy sha512_round_internal.h declares for every kernel.

const U64 SHA512_K[80] = {
	0x428A2F98D728AE22, 0x7137449123EF65CD,
	0xB5C0FBCFEC4D3B2F, 0xE9B5DBA58189DBBC,
	0x3956C25BF348B538, 0x59F111F1B605D019,
	0x923F82A4AF194F9B, 0xAB1C5ED5DA6D8118,
	0xD807AA98A3030242, 0x12835B0145706FBE,
	0x243185BE4EE4B28C, 0x550C7DC3D5FFB4E2,
	0x72BE5D74F27B896F, 0x80DEB1FE3B1696B1,
	0x9BDC06A725C71235, 0xC19BF174CF692694,
	0xE49B69C19EF14AD2, 0xEFBE4786384F25E3,
	0x0FC19DC68B8CD5B5, 0x240CA1CC77AC9C65,
	0x2DE92C6F592B0275, 0x4A7484AA6EA6E483,
	0x5CB0A9DCBD41FBD4, 0x76F988DA831153B5,
	0x983E5152EE66DFAB, 0xA831C66D2DB43210,
	0xB00327C898FB213F, 0xBF597FC7BEEF0EE4,
	0xC6E00BF33DA88FC2, 0xD5A79147930AA725,
	0x06CA6351E003826F, 0x142929670A0E6E70,
	0x27B70A8546D22FFC, 0x2E1B21385C26C926,
	0x4D2C6DFC5AC42AED, 0x53380D139D95B3DF,
	0x650A73548BAF63DE, 0x766A0ABB3C77B2A8,
	0x81C2C92E47EDAEE6, 0x92722C851482353B,
	0xA2BFE8A14CF10364, 0xA81A664BBC423001,
	0xC24B8B70D0F89791, 0xC76C51A30654BE30,
	0xD192E819D6EF5218, 0xD69906245565A910,
	0xF40E35855771202A, 0x106AA07032BBD1B8,
	0x19A4C116B8D2D0C8, 0x1E376C085141AB53,
	0x2748774CDF8EEB99, 0x34B0BCB5E19B48A8,
	0x391C0CB3C5C95A63, 0x4ED8AA4AE3418ACB,
	0x5B9CCA4F7763E373, 0x682E6FF3D6B2B8A3,
	0x748F82EE5DEFB2FC, 0x78A5636F43172F60,
	0x84C87814A1F0AB72, 0x8CC702081A6439EC,
	0x90BEFFFA23631E28, 0xA4506CEBDE82BDE9,
	0xBEF9A3F7B2C67915, 0xC67178F2E372532B,
	0xCA273ECEEA26619C, 0xD186B8C721C0C207,
	0xEADA7DD6CDE0EB1E, 0xF57D4F7FEE6ED178,
	0x06F067AA72176FBA, 0x0A637DC5A2C898A6,
	0x113F9804BEF90DAE, 0x1B710B35131C471B,
	0x28DB77F523047D84, 0x32CAAB7B40C72493,
	0x3C9EBE0A15C9BEBC, 0x431D67C49C100D4C,
	0x4CC5D4BECB3E42B6, 0x597F299CFC657E2A,
	0x5FCB6FAB3AD6FAEC, 0x6C44198C4A475817
};

//SHA-512 seeds with the fractional parts of the square roots of the first 8 primes.

static const U64 SHA512_H[8] = {
	0x6A09E667F3BCC908, 0xBB67AE8584CAA73B, 0x3C6EF372FE94F82B, 0xA54FF53A5F1D36F1,
	0x510E527FADE682D1, 0x9B05688C2B3E6C1F, 0x1F83D9ABFB41BD6B, 0x5BE0CD19137E2179
};

//SHA-384 seeds with the fractional parts of the square roots of the 9th through 16th primes.

static const U64 SHA384_H[8] = {
	0xCBBB9D5DC1059ED8, 0x629A292A367CD507, 0x9159015A3070DD17, 0x152FECD8F70E5939,
	0x67332667FFC00B31, 0x8EB44A8768581511, 0xDB0C2E0D64F98FA7, 0x47B5481DBEFA4FA4
};

static __forceinline__ U64 sha512_sigma0(U64 x) {
	return U64_ror(x, 1) ^ U64_ror(x, 8) ^ (x >> 7);
}

static __forceinline__ U64 sha512_sigma1(U64 x) {
	return U64_ror(x, 19) ^ U64_ror(x, 61) ^ (x >> 6);
}

//W[t] for t >= 16 replaces W[t - 16] in the ring; t & 15 is the slot, so the four other words sit
// at fixed offsets.

#define SHA512_SCHED(w, i)                                                                          \
	w[i] += sha512_sigma0(w[((i) + 1) & 15]) + w[((i) + 9) & 15] + sha512_sigma1(w[((i) + 14) & 15])

#define SHA512_SCHED_ROUND(a, b, c, d, e, f, g, h, ab, bc, w, i, k) {                                   \
	SHA512_SCHED(w, i);                                                                             \
	SHA512_ROUND(a, b, c, d, e, f, g, h, ab, bc, w[i] + (k)[i]);                                        \
}

#define SHA512_ROUND16(a, b, c, d, e, f, g, h, ab, bc, w, k, round)                                     \
	round(a, b, c, d, e, f, g, h, ab, bc, w, 0, k);                                                     \
	round(h, a, b, c, d, e, f, g, bc, ab, w, 1, k);                                                     \
	round(g, h, a, b, c, d, e, f, ab, bc, w, 2, k);                                                     \
	round(f, g, h, a, b, c, d, e, bc, ab, w, 3, k);                                                     \
	round(e, f, g, h, a, b, c, d, ab, bc, w, 4, k);                                                     \
	round(d, e, f, g, h, a, b, c, bc, ab, w, 5, k);                                                     \
	round(c, d, e, f, g, h, a, b, ab, bc, w, 6, k);                                                     \
	round(b, c, d, e, f, g, h, a, bc, ab, w, 7, k);                                                     \
	round(a, b, c, d, e, f, g, h, ab, bc, w, 8, k);                                                     \
	round(h, a, b, c, d, e, f, g, bc, ab, w, 9, k);                                                     \
	round(g, h, a, b, c, d, e, f, ab, bc, w, 10, k);                                                    \
	round(f, g, h, a, b, c, d, e, bc, ab, w, 11, k);                                                    \
	round(e, f, g, h, a, b, c, d, ab, bc, w, 12, k);                                                    \
	round(d, e, f, g, h, a, b, c, bc, ab, w, 13, k);                                                    \
	round(c, d, e, f, g, h, a, b, ab, bc, w, 14, k);                                                    \
	round(b, c, d, e, f, g, h, a, bc, ab, w, 15, k)

#define SHA512_PLAIN_ROUND(a, b, c, d, e, f, g, h, ab, bc, w, i, k)                                     \
	SHA512_ROUND(a, b, c, d, e, f, g, h, ab, bc, w[i] + (k)[i])

//The portable SHA-512 block function (FIPS 180-4). The schedule keeps a 16 word ring and makes W[t]
// inside round t - 16's group of sixteen, so the rounds read W from a few cache lines and the
// schedule fills the ALUs between the round chains. SHA words are big endian per the spec and core3
// is little endian only, so a word is loaded with a Buffer_memcpy and then byte swapped.

void Buffer_sha512BlocksFallback(U64 state[8], const U8 *blocks, U64 blockCount) {

	U64 a = state[0], b = state[1], c = state[2], d = state[3];
	U64 e = state[4], f = state[5], g = state[6], h = state[7];

	for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

		U64 w[16];
		Buffer_memcpy(Buffer_createRef(w, sizeof(w)), Buffer_createRefConst(blocks, sizeof(w)));

		for(U64 j = 0; j < 16; ++j)
			w[j] = U64_swapEndianness(w[j]);

		U64 bc = b ^ c, ab;

		SHA512_ROUND16(a, b, c, d, e, f, g, h, ab, bc, w, SHA512_K, SHA512_PLAIN_ROUND);

		for(const U64 *k = SHA512_K + 16; k != SHA512_K + 80; k += 16) {
			SHA512_ROUND16(a, b, c, d, e, f, g, h, ab, bc, w, k, SHA512_SCHED_ROUND);
		}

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

//The full blocks stream straight from the Buffer, only the padded tail is built on the stack.
//The tail is the remainder, 0x80, zeros and the 128 bit big endian bit length; when the remainder
// leaves no room for the length, the padding runs over a zero block of its own.

static void Buffer_sha512Generic(const Buffer buf, const U64 init[8], Buffer_sha512BlockFn blockFn, U64 state[8]) {

	for(U64 i = 0; i < 8; ++i)
		state[i] = init[i];

	U64 bufLen = Buffer_length(buf);
	U64 fullBlocks = bufLen >> 7;

	blockFn(state, buf.ptr, fullBlocks);

	U8 tail[128];
	U64 tailLen = bufLen & 127;

	if(tailLen)
		Buffer_memcpy(
			Buffer_createRef(tail, 128),
			Buffer_createRefConst(buf.ptr + (fullBlocks << 7), tailLen)
		);

	tail[tailLen] = (U8) 0x80;
	Buffer_unsetAllBits(Buffer_createRef(tail + tailLen + 1, 127 - tailLen), NULL);

	if(tailLen >= 112) {
		blockFn(state, tail, 1);
		Buffer_unsetAllBits(Buffer_createRef(tail, 128), NULL);
	}

	//A Buffer carries at most 48 bits of length, so the bit length fits one word and the high
	// half of the 128 bit field stays zero.

	U64 bitLen = bufLen << 3;
	U64 be = U64_swapEndianness(bitLen);

	Buffer_memcpy(
		Buffer_createRef(tail + 120, sizeof(be)),
		Buffer_createRefConst(&be, sizeof(be))
	);

	blockFn(state, tail, 1);

	Buffer_clearAllSecure(Buffer_createRef(tail, sizeof(tail)));
}

//The full hash (padding and final block(s) included) with a chosen block function: the drivers the
// dispatch in simd/ calls, and the Buffer_sha512Fallback / Buffer_sha384Fallback entries delegate to.

void Buffer_sha512Run(const Buffer buf, Buffer_sha512BlockFn blockFn, U64 output[8]) {

	if(!output)
		return;

	U64 state[8];

	Buffer_sha512Generic(buf, SHA512_H, blockFn, state);

	for(U64 i = 0; i < 8; ++i)
		output[i] = state[i];
}

void Buffer_sha384Run(const Buffer buf, Buffer_sha512BlockFn blockFn, U64 output[6]) {

	if(!output)
		return;

	U64 state[8];

	Buffer_sha512Generic(buf, SHA384_H, blockFn, state);

	for(U64 i = 0; i < 6; ++i)
		output[i] = state[i];
}

void Buffer_sha512Fallback(const Buffer buf, U64 output[8]) {
	Buffer_sha512Run(buf, Buffer_sha512BlocksFallback, output);
}

void Buffer_sha384Fallback(const Buffer buf, U64 output[6]) {
	Buffer_sha384Run(buf, Buffer_sha512BlocksFallback, output);
}
