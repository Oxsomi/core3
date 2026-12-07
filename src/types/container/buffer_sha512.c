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

#include "buffer_sha_common.h"
#include "types/container/buffer.h"
#include "types/base/mathi.h"
#include "types/base/endianness.h"

//SHA-512 and SHA-384 (FIPS 180-4), one shot over a Buffer, the same shape as the SHA256 API.
//This is the scalar fallback: hardware paths are selected at runtime when present. x86 has no
// SHA-512 extension outside very recent parts and ARMv8.2 SHA512 is optional.
//The round constants and initial values below are the FIPS 180-4 ones: the fractional parts of the
// cube roots of the first 80 primes and of the primes whose square roots seed the two variants.
//The test suite checks the digests against python hashlib, which covers K and H.

static const U64 SHA512_K[80] = {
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

static inline U64 U64_sha512sigma0(U64 x) {
	return (U64_ror(x, 1) ^ U64_ror(x, 8)) ^ (x >> 7);
}

static inline U64 U64_sha512sigma1(U64 x) {
	return (U64_ror(x, 19) ^ U64_ror(x, 61)) ^ (x >> 6);
}

static inline U64 U64_sha512Sigma0(U64 x) {
	return U64_ror(x, 28) ^ U64_ror(x, 34) ^ U64_ror(x, 39);
}

static inline U64 U64_sha512Sigma1(U64 x) {
	return U64_ror(x, 14) ^ U64_ror(x, 18) ^ U64_ror(x, 41);
}

//SHA words are big endian per the spec and core3 is little endian only, so a word is loaded with a
// Buffer_memcpy and then byte swapped.

static inline U64 Buffer_sha512LoadWord(const U8 *bytes) {

	U64 word;

	Buffer_memcpy(Buffer_createRef(&word, sizeof(word)), Buffer_createRefConst(bytes, sizeof(word)));

	return U64_swapEndianness(word);
}

//One 128 byte block: 16 words in, 80 schedule words, 80 rounds, then the feed back into the state.

static inline void Buffer_sha512Block(U64 state[8], const U8 block[128]) {

	U64 W[80];

	for(U64 i = 0; i < 16; ++i)
		W[i] = Buffer_sha512LoadWord(block + (i << 3));

	for(U64 i = 16; i < 80; ++i)
		W[i] = W[i - 16] + U64_sha512sigma0(W[i - 15]) + W[i - 7] + U64_sha512sigma1(W[i - 2]);

	U64 a = state[0], b = state[1], c = state[2], d = state[3];
	U64 e = state[4], f = state[5], g = state[6], h = state[7];

	for(U64 i = 0; i < 80; ++i) {

		U64 t1 = h + U64_sha512Sigma1(e) + U64_shaCh(e, f, g) + SHA512_K[i] + W[i];
		U64 t2 = U64_sha512Sigma0(a) + U64_shaMaj(a, b, c);

		h = g;
		g = f;
		f = e;
		e = d + t1;
		d = c;
		c = b;
		b = a;
		a = t1 + t2;
	}

	state[0] += a;
	state[1] += b;
	state[2] += c;
	state[3] += d;
	state[4] += e;
	state[5] += f;
	state[6] += g;
	state[7] += h;
}

//The full blocks stream straight from the Buffer, only the padded tail is built on the stack.
//The tail is the remainder, 0x80, zeros and the 128 bit big endian bit length; when the remainder
// leaves no room for the length, the padding runs over a zero block of its own.

static void Buffer_sha512Generic(const Buffer buf, const U64 init[8], U64 state[8]) {

	for(U64 i = 0; i < 8; ++i)
		state[i] = init[i];

	U64 bufLen = Buffer_length(buf);
	U64 fullBlocks = bufLen >> 7;

	for(U64 i = 0; i < fullBlocks; ++i)
		Buffer_sha512Block(state, buf.ptr + (i << 7));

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
		Buffer_sha512Block(state, tail);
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

	Buffer_sha512Block(state, tail);

	Buffer_clearAllSecure(Buffer_createRef(tail, sizeof(tail)));
}

void Buffer_sha512Fallback(const Buffer buf, U64 output[8]) {

	if(!output)
		return;

	U64 state[8];

	Buffer_sha512Generic(buf, SHA512_H, state);

	for(U64 i = 0; i < 8; ++i)
		output[i] = state[i];
}

void Buffer_sha384Fallback(const Buffer buf, U64 output[6]) {

	if(!output)
		return;

	U64 state[8];

	Buffer_sha512Generic(buf, SHA384_H, state);

	for(U64 i = 0; i < 6; ++i)
		output[i] = state[i];
}
