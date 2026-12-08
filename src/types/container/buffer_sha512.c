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
#include "types/base/error.h"
#include "types/base/mathi.h"
#include "types/base/endianness.h"
#include "types/math/vec4i.h"
#include "buffer_sha512_internal.h"
#include "buffer_sha_common.h"

//SHA-512 and SHA-384 (FIPS 180-4) over a Buffer: the constants, the software block functions, the padding and the
// choice between the implementations. The test suite checks the digests against python hashlib.

//Round constants: the first 64 bits of the fractional parts of the cube roots of the first 80 primes.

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

//SHA-512 seeds: the fractional parts of the square roots of the first 8 primes.

static const U64 SHA512_H[8] = {
	0x6A09E667F3BCC908, 0xBB67AE8584CAA73B, 0x3C6EF372FE94F82B, 0xA54FF53A5F1D36F1,
	0x510E527FADE682D1, 0x9B05688C2B3E6C1F, 0x1F83D9ABFB41BD6B, 0x5BE0CD19137E2179
};

//SHA-384 seeds: the fractional parts of the square roots of the 9th through 16th primes.

static const U64 SHA384_H[8] = {
	0xCBBB9D5DC1059ED8, 0x629A292A367CD507, 0x9159015A3070DD17, 0x152FECD8F70E5939,
	0x67332667FFC00B31, 0x8EB44A8768581511, 0xDB0C2E0D64F98FA7, 0x47B5481DBEFA4FA4
};

//Small sigma of the schedule (FIPS 180-4 4.1.3).

__forceinline__ static U64 U64_sha512Ssig0(U64 x) { return U64_ror(x, 1) ^ U64_ror(x, 8) ^ (x >> 7); }
__forceinline__ static U64 U64_sha512Ssig1(U64 x) { return U64_ror(x, 19) ^ U64_ror(x, 61) ^ (x >> 6); }

//The scalar schedule: W[t] replaces W[t - 16] in slot i of the 16 word ring, its W + K goes to wk.

__forceinline__ static void U64_sha512Schedule1(U64 w[16], U8 i, U64 *wk, const U64 *k) {
	w[i] += U64_sha512Ssig0(w[(i + 1) & 15]) + w[(i + 9) & 15] + U64_sha512Ssig1(w[(i + 14) & 15]);
	*wk = w[i] + *k;
}

//Eight rounds from wk, each followed by the schedule step that refills the slot it read for the round 16 later.
//Written out: a loop over r is not unrolled at -O2, which would keep s in memory.

__forceinline__ static void U64_sha512Rounds8Schedule(U64 s[8], U64 ab[2], U64 wk[8], U64 w[16], U8 i, const U64 *k) {
	U64_sha512Round(s, ab, 0, wk[0]);
	U64_sha512Schedule1(w, i, wk, k);
	U64_sha512Round(s, ab, 1, wk[1]);
	U64_sha512Schedule1(w, i + 1, wk + 1, k + 1);
	U64_sha512Round(s, ab, 2, wk[2]);
	U64_sha512Schedule1(w, i + 2, wk + 2, k + 2);
	U64_sha512Round(s, ab, 3, wk[3]);
	U64_sha512Schedule1(w, i + 3, wk + 3, k + 3);
	U64_sha512Round(s, ab, 4, wk[4]);
	U64_sha512Schedule1(w, i + 4, wk + 4, k + 4);
	U64_sha512Round(s, ab, 5, wk[5]);
	U64_sha512Schedule1(w, i + 5, wk + 5, k + 5);
	U64_sha512Round(s, ab, 6, wk[6]);
	U64_sha512Schedule1(w, i + 6, wk + 6, k + 6);
	U64_sha512Round(s, ab, 7, wk[7]);
	U64_sha512Schedule1(w, i + 7, wk + 7, k + 7);
}

//Portable scalar code: W and W + K in 16 word rings, cleared after the last block.

static void Buffer_sha512BlocksSWSlow(U64 state[8], const U8 *blocks, U64 blockCount) {

	U64 s[8], w[16], wk[16];
	Buffer_memcpy(Buffer_createRef(s, sizeof(s)), Buffer_createRefConst(state, sizeof(s)));

	U64 ab[2] = { 0, s[1] ^ s[2] };

	for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

		Buffer_memcpy(Buffer_createRef(w, sizeof(w)), Buffer_createRefConst(blocks, sizeof(w)));

		for(U8 j = 0; j < 16; ++j) {
			w[j] = U64_swapEndianness(w[j]);
			wk[j] = w[j] + SHA512_K[j];
		}

		for(const U64 *k = SHA512_K + 16; k != SHA512_K + 80; k += 16) {
			U64_sha512Rounds8Schedule(s, ab, wk, w, 0, k);
			U64_sha512Rounds8Schedule(s, ab, wk + 8, w, 8, k + 8);
		}

		U64_sha512Rounds8(s, ab, wk);
		U64_sha512Rounds8(s, ab, wk + 8);
		U64_sha512FeedForward(state, s, ab);
	}

	Buffer_clearAllSecure(Buffer_createRef(w, sizeof(w)));
	Buffer_clearAllSecure(Buffer_createRef(wk, sizeof(wk)));
}

#if _SIMD != SIMD_NONE

	//Small sigma on two schedule words at once.

	__forceinline__ static I32x4 I32x4_sha512Ssig0(I32x4 x) {
		return I32x4_xor(I32x4_xor(I32x4_ror64(x, 1), I32x4_ror64(x, 8)), I32x4_rsh64(x, 7));
	}

	__forceinline__ static I32x4 I32x4_sha512Ssig1(I32x4 x) {
		return I32x4_xor(I32x4_xor(I32x4_ror64(x, 19), I32x4_ror64(x, 61)), I32x4_rsh64(x, 6));
	}

	//Two schedule words at once: w[i] holds W[t - 16], W[t - 15] and becomes W[t], W[t + 1]; their W + K go to wk.

	__forceinline__ static void I32x4_sha512Schedule2(I32x4 w[8], U8 i, U64 wk[2], const U64 k[2]) {

		const I32x4 w15 = I32x4_combineRightShift(w[(i + 1) & 7], w[i & 7], 2);
		const I32x4 w7 = I32x4_combineRightShift(w[(i + 5) & 7], w[(i + 4) & 7], 2);

		I32x4 next = I32x4_addI64x2(w[i & 7], w7);
		next = I32x4_addI64x2(next, I32x4_sha512Ssig0(w15));
		next = I32x4_addI64x2(next, I32x4_sha512Ssig1(w[(i + 7) & 7]));

		w[i & 7] = next;
		I32x4_store4(wk, I32x4_addI64x2(next, I32x4_load4(k)));
	}

	//As U64_sha512Rounds8Schedule, with a vector schedule step after each pair of rounds.

	__forceinline__ static void I32x4_sha512Rounds8Schedule(U64 s[8], U64 ab[2], U64 wk[8], I32x4 w[8], U8 i, const U64 *k) {
		U64_sha512Round(s, ab, 0, wk[0]);
		U64_sha512Round(s, ab, 1, wk[1]);
		I32x4_sha512Schedule2(w, i, wk, k);
		U64_sha512Round(s, ab, 2, wk[2]);
		U64_sha512Round(s, ab, 3, wk[3]);
		I32x4_sha512Schedule2(w, i + 1, wk + 2, k + 2);
		U64_sha512Round(s, ab, 4, wk[4]);
		U64_sha512Round(s, ab, 5, wk[5]);
		I32x4_sha512Schedule2(w, i + 2, wk + 4, k + 4);
		U64_sha512Round(s, ab, 6, wk[6]);
		U64_sha512Round(s, ab, 7, wk[7]);
		I32x4_sha512Schedule2(w, i + 3, wk + 6, k + 6);
	}

	//The rounds stay scalar (each needs the one before); the schedule runs in I32x4 beside them. Clearing W + K at
	// the end also passes its address out, which keeps the ring in memory where the rounds read it with their add.
	//The state is copied word by word: MSVC keeps an array passed to Buffer_memcpy in memory, storing it every round.

	static void Buffer_sha512BlocksSWFast(U64 state[8], const U8 *blocks, U64 blockCount) {

		U64 s[8], wk[16];

		for(U8 j = 0; j < 8; ++j)
			s[j] = state[j];

		U64 ab[2] = { 0, s[1] ^ s[2] };

		for(U64 i = 0; i < blockCount; ++i, blocks += 128) {

			I32x4 w[8];

			for(U8 j = 0; j < 8; ++j) {
				w[j] = I32x4_swapEndianness64x2(I32x4_load4(blocks + j * 16));
				I32x4_store4(wk + j * 2, I32x4_addI64x2(w[j], I32x4_load4(SHA512_K + j * 2)));
			}

			for(const U64 *k = SHA512_K + 16; k != SHA512_K + 80; k += 16) {
				I32x4_sha512Rounds8Schedule(s, ab, wk, w, 0, k);
				I32x4_sha512Rounds8Schedule(s, ab, wk + 8, w, 4, k + 8);
			}

			U64_sha512Rounds8(s, ab, wk);
			U64_sha512Rounds8(s, ab, wk + 8);
			U64_sha512FeedForward(state, s, ab);
		}

		Buffer_clearAllSecure(Buffer_createRef(wk, sizeof(wk)));
	}

#endif

//Indexed by EHashImpl; NULL where this build has no such implementation.

static const Buffer_sha512BlockFn Buffer_sha512BlockFns[EHashImpl_Count] = {

	#ifdef HAS_SHA512_HW
		Buffer_sha512BlocksHW,
	#else
		NULL,
	#endif

	#ifdef HAS_SHA512_SWFASTEST
		Buffer_sha512BlocksSWFastest,
	#else
		NULL,
	#endif

	#if _SIMD != SIMD_NONE
		Buffer_sha512BlocksSWFast,
	#else
		NULL,
	#endif

	Buffer_sha512BlocksSWSlow
};

EHashImplFlags Buffer_sha512Supported() {

	EHashImplFlags supported = Buffer_sha512CPUImpls() | EHashImplFlags_SWFast | EHashImplFlags_SWSlow;

	for(U8 i = 0; i < EHashImpl_Count; ++i)
		if(!Buffer_sha512BlockFns[i])
			supported &= ~(1 << i);

	return supported;
}

//Hashes the full blocks straight from the Buffer, then builds the padded tail on the stack: the remainder, 0x80,
// zeros and the 128 bit big endian bit length, over a second block when the remainder leaves no room for it.

static void Buffer_sha512Generic(const Buffer buf, const U64 init[8], Buffer_sha512BlockFn blockFn, U64 state[8]) {

	Buffer_memcpy(Buffer_createRef(state, sizeof(U64) * 8), Buffer_createRefConst(init, sizeof(U64) * 8));

	const U64 bufLen = Buffer_length(buf);
	const U64 fullBlocks = bufLen >> 7;
	const U64 tailLen = bufLen & 127;

	if(fullBlocks)
		blockFn(state, buf.ptr, fullBlocks);

	U8 tail[128];

	if(tailLen)
		Buffer_memcpy(Buffer_createRef(tail, 128), Buffer_createRefConst(buf.ptr + (fullBlocks << 7), tailLen));

	tail[tailLen] = (U8) 0x80;
	Buffer_unsetAllBits(Buffer_createRef(tail + tailLen + 1, 127 - tailLen), NULL);

	if(tailLen >= 112) {
		blockFn(state, tail, 1);
		Buffer_unsetAllBits(Buffer_createRef(tail, 128), NULL);
	}

	//A Buffer holds at most 48 bits of length, so the high word of the bit length stays zero.

	const U64 bitLen = U64_swapEndianness(bufLen << 3);
	Buffer_memcpy(Buffer_createRef(tail + 120, sizeof(bitLen)), Buffer_createRefConst(&bitLen, sizeof(bitLen)));

	blockFn(state, tail, 1);
	Buffer_clearAllSecure(Buffer_createRef(tail, sizeof(tail)));
}

//The fastest implementation in allowed that this CPU and build support; EHashImpl_Count if there is none.

static EHashImpl Buffer_sha512Pick(EHashImplFlags allowed) {
	const U8 lowest = U64_bitScanReverse(allowed & Buffer_sha512Supported());
	return lowest == U8_MAX ? EHashImpl_Count : (EHashImpl) lowest;
}

//Validates the call, then hashes into the first words of output with the fastest implementation allowed.

static Bool Buffer_sha512Run(
	const Buffer buf, EHashImplFlags allowed, const U64 init[8], U64 *output, U8 words, Error *e_rr
) {

	Bool s_uccess = true;
	EHashImpl chosen = EHashImpl_Count;
	U64 state[8];

	if(!output)
		retError(clean, Error_nullPointer(2, "Buffer_sha512Impl()::output is required"));

	if(allowed & ~EHashImplFlags_All)
		retError(clean, Error_invalidEnum(
			1, (U64) allowed, (U64) EHashImplFlags_All, "Buffer_sha512Impl()::allowed only takes EHashImplFlags bits"
		));

	chosen = Buffer_sha512Pick(allowed);

	if(chosen == EHashImpl_Count)
		retError(clean, Error_unsupportedOperation(
			0, "Buffer_sha512Impl()::allowed needs a bit that Buffer_sha512Supported() reports"
		));

	Buffer_sha512Generic(buf, init, Buffer_sha512BlockFns[chosen], state);
	Buffer_memcpy(Buffer_createRef(output, sizeof(U64) * words), Buffer_createRefConst(state, sizeof(U64) * words));

clean:
	return s_uccess;
}

Bool Buffer_sha512Impl(const Buffer buf, EHashImplFlags allowed, U64 output[8], Error *e_rr) {
	return Buffer_sha512Run(buf, allowed, SHA512_H, output, 8, e_rr);
}

//SHA-384 is SHA-512 with other seeds, cut to six words.

Bool Buffer_sha384Impl(const Buffer buf, EHashImplFlags allowed, U64 output[6], Error *e_rr) {
	return Buffer_sha512Run(buf, allowed, SHA384_H, output, 6, e_rr);
}

void Buffer_sha512(const Buffer buf, U64 output[8]) {
	Buffer_sha512Impl(buf, EHashImplFlags_All, output, NULL);
}

void Buffer_sha384(const Buffer buf, U64 output[6]) {
	Buffer_sha384Impl(buf, EHashImplFlags_All, output, NULL);
}
