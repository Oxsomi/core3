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

//types/container/buffer_hash.c

#include "buffer_sha_common.h"
#include "buffer_sha256_internal.h"
#include "types/container/buffer.h"
#include "types/math/vec4i_swizzle.h"
#include "types/math/type_cast.h"
#include "types/base/endianness.h"
#include "types/base/constants.h"
#include "types/base/mathi.h"

//SHA state

const U32 SHA256_STATE[8] = {
	0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
	0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19
};

//Round constants of FIPS 180-4, shared by every SHA256 path

const U32 SHA256_K[64] = {
	0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5,
	0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5,
	0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3,
	0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
	0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC,
	0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA,
	0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7,
	0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
	0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13,
	0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85,
	0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3,
	0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
	0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5,
	0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3,
	0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208,
	0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2
};

static inline U32 sigma0(U32 x) {
	return (U32_ror(x, 7) ^ U32_ror(x, 18)) ^ (x >> 3);
}

static inline U32 sigma1(U32 x) {
	return (U32_ror(x, 17) ^ U32_ror(x, 19)) ^ (x >> 10);
}

static inline U32 Sigma0(U32 x) {
	return U32_ror(x, 2) ^ U32_ror(x, 13) ^ U32_ror(x, 22);
}

static inline U32 Sigma1(U32 x) {
	return U32_ror(x, 6) ^ U32_ror(x, 11) ^ U32_ror(x, 25);
}

//Plain FIPS 180-4 compression: a local w[64] schedule and eight working variables

static inline void Buffer_sha256CompressFallback(U32 *state, const U8 *blocks, U64 blockCount) {

	U32 w[64];

	for(U64 blk = 0; blk < blockCount; ++blk) {

		const U8 *p = blocks + (blk << 6);

		for(U64 i = 0; i < 16; ++i) {
			U32 word;
			Buffer_memcpy(Buffer_createRef(&word, sizeof(word)), Buffer_createRefConst(p + (i << 2), sizeof(word)));
			w[i] = U32_swapEndianness(word);
		}

		for(U64 i = 16; i < 64; ++i)
			w[i] = sigma1(w[i - 2]) + w[i - 7] + sigma0(w[i - 15]) + w[i - 16];

		U32 a = state[0], b = state[1], c = state[2], d = state[3];
		U32 e = state[4], f = state[5], g = state[6], h = state[7];

		for(U64 i = 0; i < 64; ++i) {

			const U32 t1 = h + Sigma1(e) + U32_shaCh(e, f, g) + SHA256_K[i] + w[i];
			const U32 t2 = Sigma0(a) + U32_shaMaj(a, b, c);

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
}

#define SIMD_SHA256_LINKING
#define SIMD_SHA256_COMPRESS Buffer_sha256CompressFallback
#define SIMD_SHA256_SUFFIX(x) x##Fallback
#include "types/container/simd/buffer_simd_sha.inc.h"

//Indexed by EHashImpl; NULL where this build has no such implementation.

static const Buffer_sha256Fn Buffer_sha256Fns[EHashImpl_Count] = {

	#ifdef HAS_SHA256_HW
		Buffer_sha256HW,
	#else
		NULL,
	#endif

	NULL,                       //SHA-256 has no SWSimd

	Buffer_sha256Fallback
};

EHashImplFlags Buffer_sha256Supported() {

	EHashImplFlags supported = Buffer_sha256CPUImpls() | EHashImplFlags_SWFallback;

	for(U8 i = 0; i < EHashImpl_Count; ++i)
		if(!Buffer_sha256Fns[i])
			supported &= ~(1 << i);

	return supported;
}

//The fastest implementation in allowed that this CPU and build support; EHashImpl_Count if there is none.

static EHashImpl Buffer_sha256Pick(EHashImplFlags allowed) {
	const U8 lowest = U64_bitScanReverse(allowed & Buffer_sha256Supported());
	return lowest == U8_MAX ? EHashImpl_Count : (EHashImpl) lowest;
}

Bool Buffer_sha256Impl(const Buffer buf, EHashImplFlags allowed, U32 output[8], Error *e_rr) {

	Bool s_uccess = true;
	EHashImpl chosen = EHashImpl_Count;

	if(!output)
		retError(clean, Error_nullPointer(2, "Buffer_sha256Impl()::output is required"));

	if(allowed & ~EHashImplFlags_All)
		retError(clean, Error_invalidEnum(
			1, (U64) allowed, (U64) EHashImplFlags_All, "Buffer_sha256Impl()::allowed only takes EHashImplFlags bits"
		));

	chosen = Buffer_sha256Pick(allowed);

	if(chosen == EHashImpl_Count)
		retError(clean, Error_unsupportedOperation(
			0, "Buffer_sha256Impl()::allowed needs a bit that Buffer_sha256Supported() reports"
		));

	Buffer_sha256Fns[chosen](buf, output);

clean:
	return s_uccess;
}

//Fallback CRC32 implementation

//CRC32C ported from:
//https://github.com/rurban/smhasher/blob/master/crc32c.cpp

extern const U32 CRC32C_TABLE[16][256];

U32 Buffer_crc32cFallbackChained(const Buffer buf, U32 prevCrc) {

	U64 crc = prevCrc ^ U32_MAX;

	const U64 bufLen = Buffer_length(buf);

	if(!bufLen)
		return (U32) crc ^ U32_MAX;

	U64 len = bufLen;
	U64 it = (U64) (void*) buf.ptr;
	const U64 align8 = U64_min(it + len, (it + 7) & ~7);

	while (it < align8) {
		crc = CRC32C_TABLE[0][(U8) (crc ^ *(const U8*) it)] ^ (crc >> 8);
		++it;
		--len;
	}

	while (len >= sizeof(U64) * 2) {

		crc ^= *(const U64*) it;
		const U64 next = *((const U64*) it + 1);

		U64 res = 0;

		for(U64 i = 0; i < sizeof(U64); ++i)        //Compiler will unroll for us
			res ^= CRC32C_TABLE[15 - i][(U8) (crc >> (i * 8))];

		for(U64 i = 0; i < sizeof(U64); ++i)        //Compiler will unroll for us
			res ^= CRC32C_TABLE[7 - i][(U8) (next >> (i * 8))];

		crc = res;

		it += sizeof(U64) * 2;
		len -= sizeof(U64) * 2;
	}

	while (len > 0) {
		crc = CRC32C_TABLE[0][(U8) (crc ^ *(const U8*) it)] ^ (crc >> 8);
		++it;
		--len;
	}

	return (U32) crc ^ U32_MAX;
}

//Ported from https://github.com/krisprice/simd_md5/blob/master/simd_md5/md5_sse.c#L9
//But removed SIMD, since it was incredibly (and I can't stress this enough!) badly done.
//Found locally that:
//    Their SIMD version does 1GiB in 52s (Debug) and 22s (Release)
//    My non-SIMD version does 1GiB in 12s (Debug) and 4s (Release).
//    It is clear that due to the data dependencies in MD5, it's just not a good fit for SSE.
//    Moving to and from SIMD registers and wasting cycles computing data that is duplicated makes no sense.
//    The only way is if we compute multiple MD5 hashes of different data at the same time.
//    Or if we could split up in blocks (impossible with MD5).

//This is layed out as constants per step per round.
//As each step per round has their different constants.

static const U32 MD5_consts[][16] = {
	{
		0xD76AA478, 0xE8C7B756, 0x242070DB, 0xC1BDCEEE, 0xF57C0FAF, 0x4787C62A, 0xA8304613, 0xFD469501,
		0x698098D8, 0x8B44F7AF, 0xFFFF5BB1, 0x895CD7BE, 0x6B901122, 0xFD987193, 0xA679438E, 0x49B40821,
	},
	{
		0xF61E2562, 0xC040B340, 0x265E5A51, 0xE9B6C7AA, 0xD62F105D, 0x02441453, 0xD8A1E681, 0xE7D3FBC8,
		0x21E1CDE6, 0xC33707D6, 0xF4D50D87, 0x455A14ED, 0xA9E3E905, 0xFCEFA3F8, 0x676F02D9, 0x8D2A4C8A,
	},
	{
		0xFFFA3942, 0x8771F681, 0x6D9D6122, 0xFDE5380C, 0xA4BEEA44, 0x4BDECFA9, 0xF6BB4B60, 0xBEBFBC70,
		0x289B7EC6, 0xEAA127FA, 0xD4EF3085, 0x04881D05, 0xD9D4D039, 0xE6DB99E5, 0x1FA27CF8, 0xC4AC5665,
	},
	{
		0xF4292244, 0x432AFF97, 0xAB9423A7, 0xFC93A039, 0x655B59C3, 0x8F0CCC92, 0xFFEFF47D, 0x85845DD1,
		0x6FA87E4F, 0xFE2CE6E0, 0xA3014314, 0x4E0811A1, 0xF7537E82, 0xBD3AF235, 0x2AD7D2BB, 0xEB86D391
	}
};
static const U8 MD5_rotateLeft[][4] = {
	{  7, 12, 17, 22 },
	{  5,  9, 14, 20 },
	{  4, 11, 16, 23 },
	{  6, 10, 15, 21 }
};

static const U8 MD5_offsets[][16] = {
	{ 0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },        //i
	{ 1,  6, 11,  0,  5, 10, 15,  4,  9, 14,  3,  8, 13,  2,  7, 12 },        //(1 + 5 * i) & 15
	{ 5,  8, 11, 14,  1,  4,  7, 10, 13,  0,  3,  6,  9, 12, 15,  2 },        //(5 + 3 * i) & 15
	{ 0,  7, 14,  5, 12,  3, 10,  1,  8, 15,  6, 13,  4, 11,  2,  9 }         //(0 + 7 * i) & 15
};

typedef union MD5State {
	I32x4 vec;
	U32 v[4];
} MD5State;

static inline void MD5State_update(MD5State *stateOut, const Buffer buf) {

	MD5State state = *stateOut;
	U32 data[16];
	Buffer_memcpy(Buffer_createRef(data, sizeof(data)), buf);

	//This contains all rounds.
	//Since j and i are constant, it will magically unroll for us.
	//No need to complicate this any further.

	for (U8 j = 0; j < 4; ++j) {

		for (U8 i = 0; i < 16; ++i) {

			U32 f = data[MD5_offsets[j][i]] + MD5_consts[j][i];

			U32 a = state.v[(16 - i) & 3];
			U32 b = state.v[(17 - i) & 3];
			U32 c = state.v[(18 - i) & 3];
			U32 d = state.v[(19 - i) & 3];

			U32 e;

			switch (j) {
				case 0:        e = (b & c) | ((~b) & d);     break;
				case 1:        e = (b & d) | ((~d) & c);     break;
				case 2:        e = b ^ c ^ d;                break;
				default:       e = c ^ (b | (~d));           break;
			}

			a = a + e + f;
			a = U32_rol(a, MD5_rotateLeft[j][i & 3]);
			state.v[(16 - i) & 3] = a + b;
		}
	}

	for(U8 i = 0; i < 4; ++i)
		stateOut->v[i] += state.v[i];
}

static inline void Buffer_md5Generic(const Buffer buf, MD5State *state) {

	//Create state for first perfectly filled blocks

	*state = (MD5State) { .v = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 } };

	U64 bufLen = Buffer_length(buf);
	U64 lastBlock = bufLen >> 6;

	for(U64 i = 0; i < lastBlock; ++i)
		MD5State_update(state, Buffer_createRefConst(buf.ptr + (i << 6), 64));
}

MD5Hash Buffer_md5(const Buffer buf) {

	MD5State state;
	Buffer_md5Generic(buf, &state);

	//Final block is located with padding of \x80 and \0s filling the remaining space.
	//After that, we have a U8 bit count.

	U64 bufLen = Buffer_length(buf);
	U64 lastBlock = bufLen >> 6;
	U64 blocks = (bufLen + 63) >> 6;

	U8 tmp[64] = { 0 };
	U8 off = 0;

	if(lastBlock != blocks) {
		Buffer bufTmp = Buffer_createRefConst(buf.ptr + (lastBlock << 6), (off += (bufLen & 63)));
		Buffer_memcpy(Buffer_createRef(tmp, 64), bufTmp);
	}

	tmp[off] = (U8) '\x80';

	if (off >= 56) {
		MD5State_update(&state, Buffer_createRefConst(tmp, 64));
		Buffer_unsetAllBits(Buffer_createRef(tmp, 64), NULL);
	}

	*(U64*) (tmp + 56) = bufLen << 3;
	MD5State_update(&state, Buffer_createRefConst(tmp, 64));

	//Finish

	MD5Hash hash = (MD5Hash) { 0 };

	for(U8 i = 0; i < 4; ++i)
		hash.v[i] = U32_swapEndianness(state.v[i]);

	return hash;
}

U64 Buffer_fnv1a64(const Buffer buf, U64 hash) {

	U64 len = Buffer_length(buf);
	U64 off = 0;

	for(; off < (len &~ 7); off += sizeof(U64)) {
		U64 tmp = Buffer_readU64(buf, off, NULL, NULL);
		hash = Buffer_fnv1a64Single(tmp, hash);
	}

	if (len & 4) {
		U32 tmp = Buffer_readU32(buf, off, NULL, NULL);
		hash = Buffer_fnv1a64Single(tmp, hash);
		off += 4;
	}

	if (len & 2) {
		U16 tmp = Buffer_readU16(buf, off, NULL, NULL);
		hash = Buffer_fnv1a64Single(tmp, hash);
		off += 2;
	}

	if (len & 1)
		hash = Buffer_fnv1a64Single(buf.ptr[off], hash);

	return hash;
}
