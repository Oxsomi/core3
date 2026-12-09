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

//types/container/test/test_types_container_sha256_impl.cpp

#include "types/container/string.hpp"
#include "types/container/buffer.hpp"

//test.h has an extern "C" guard, so it is included inside oxc::c
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/endianness.h"
	#include "types/base/platform_types.h"

	//xorshift64 step used to fill the test data

	static U64 Test_sha256Xorshift(U64 *state) {

		*state ^= *state << 13;
		*state ^= *state >> 7;
		*state ^= *state << 17;

		return *state;
	}

	//Plain rolled FIPS 180-4 compression of one 64-byte block, an independent oracle for the fallback

	static void Test_sha256OracleBlock(const U8 *block, U32 h[8]) {

		static const U32 K[64] = {
			0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5, 0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5,
			0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3, 0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
			0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC, 0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA,
			0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7, 0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
			0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13, 0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85,
			0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3, 0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
			0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5, 0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3,
			0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208, 0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2
		};

		U32 w[64];

		for(U64 i = 0; i < 16; ++i) {

			const U8 *const p = block + (i << 2);

			w[i] = ((U32) p[0]) << 24 | ((U32) p[1]) << 16 | ((U32) p[2]) << 8 | (U32) p[3];
		}

		for(U64 i = 16; i < 64; ++i) {

			const U32 wi15 = w[i - 15];
			const U32 wi2 = w[i - 2];
			const U32 s0 = (wi15 >> 7 | wi15 << 25) ^ (wi15 >> 18 | wi15 << 14) ^ (wi15 >> 3);
			const U32 s1 = (wi2 >> 17 | wi2 << 15) ^ (wi2 >> 19 | wi2 << 13) ^ (wi2 >> 10);

			w[i] = w[i - 16] + s0 + w[i - 7] + s1;
		}

		U32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];

		for(U64 i = 0; i < 64; ++i) {

			const U32 s1 = (e >> 6 | e << 26) ^ (e >> 11 | e << 21) ^ (e >> 25 | e << 7);
			const U32 ch = (e & f) ^ (~e & g);
			const U32 temp1 = hh + s1 + ch + K[i] + w[i];
			const U32 s0 = (a >> 2 | a << 30) ^ (a >> 13 | a << 19) ^ (a >> 22 | a << 10);
			const U32 maj = (a & b) ^ (a & c) ^ (b & c);
			const U32 temp2 = s0 + maj;

			hh = g; g = f; f = e; e = d + temp1; d = c; c = b; b = a; a = temp1 + temp2;
		}

		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
	}

	//Plain rolled FIPS 180-4 hash of an arbitrary length message

	static void Test_sha256Oracle(const U8 *data, U64 len, U32 out[8]) {

		U32 h[8] = { 0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19 };

		for(U64 off = 0; off + 64 <= len; off += 64)
			Test_sha256OracleBlock(data + off, h);

		//Tail: leftover bytes, 0x80, zeros, 64-bit big endian bit length, in one or two blocks

		U8 block[128];
		const U64 rem = len & 63;
		U64 m = 0;

		for(U64 i = 0; i < rem; ++i)
			block[m++] = data[(len - rem) + i];

		block[m++] = 0x80;

		if(m > 56) {
			while(m < 64)
				block[m++] = 0;
			while(m < 120)
				block[m++] = 0;
		}

		else
			while(m < 56)
				block[m++] = 0;

		for(U8 k = 0; k < 8; ++k)
			block[m + k] = (U8) ((len << 3) >> ((7 - k) * 8));

		m += 8;

		Test_sha256OracleBlock(block, h);

		if(m > 64)
			Test_sha256OracleBlock(block + 64, h);

		for(U8 i = 0; i < 8; ++i)
			out[i] = h[i];
	}
}}

using namespace oxc::c;

extern "C" void Test_sha256Impl(Test *t) {

	using namespace oxc;

	//The wrappers share their names with the C types; this picks the wrapper
	using oxc::Buffer;

	Test_setModule(t, "SHA256Impl");

	//Native and fallback agree on every length up to 300 at unaligned offsets

	U8 row2Data[320];
	U64 xs = 0x9E3779B97F4A7C15;

	for(U64 i = 0; i < sizeof(row2Data); ++i)
		row2Data[i] = (U8) Test_sha256Xorshift(&xs);

	const U8 row2Offsets[] = { 0, 1, 3, 7 };

	Bool row2Ok = true;

	for(U64 len = 0; len <= 300; ++len) {

		for(U8 o = 0; o < 4; ++o) {

			U32 native[8];
			U32 fallback[8];

			Buffer_sha256(Buffer_createRefConst(row2Data + row2Offsets[o], len), native);
			Buffer_sha256Fallback(Buffer_createRefConst(row2Data + row2Offsets[o], len), fallback);

			row2Ok &= Buffer_eq(Buffer_createRefConst(native, 32), Buffer_createRefConst(fallback, 32));
		}
	}

	Test_assert(t, "SHA256: native equals fallback, lengths 0-300, offsets 0/1/3/7", row2Ok);

	//Two hundred pseudo random lengths up to 70000, plus 1 MiB and 16 MiB

	U8 row3Data[70000];

	for(U64 i = 0; i < sizeof(row3Data); ++i)
		row3Data[i] = (U8) Test_sha256Xorshift(&xs);

	Bool row3Ok = true;
	Bool bigAllocOk = true;

	for(U64 i = 0; i < 200; ++i) {

		const U64 len = Test_sha256Xorshift(&xs) % 70001;
		U32 native[8];
		U32 fallback[8];

		Buffer_sha256(Buffer_createRefConst(row3Data, len), native);
		Buffer_sha256Fallback(Buffer_createRefConst(row3Data, len), fallback);

		row3Ok &= Buffer_eq(Buffer_createRefConst(native, 32), Buffer_createRefConst(fallback, 32));
	}

	for(U64 size = MEGA; size <= 16 * MEGA; size *= 16) {

		Buffer big(*t->alloc);
		const Bool allocOk = big.createUninitializedBytes(size);

		bigAllocOk &= allocOk;

		if(allocOk) {

			for(U64 i = 0; i < size; ++i)
				big.handle().ptrNonConst[i] = (U8) Test_sha256Xorshift(&xs);

			U32 native[8];
			U32 fallback[8];

			big.sha256(native);
			big.sha256Fallback(fallback);

			row3Ok &= Buffer_eq(Buffer_createRefConst(native, 32), Buffer_createRefConst(fallback, 32));
		}
	}

	Test_assert(t, "SHA256: big buffer allocation", bigAllocOk);
	Test_assert(t, "SHA256: native equals fallback, random lengths, 1 MiB, 16 MiB", row3Ok);

	//The fallback matches the independent oracle, and both match digests from Python's hashlib over the
	// same data (byte i is (i * 7 + 3) mod 256)

	static const U32 vectorHashes[][8] = {
		{ 0x084FED08, 0xB978AF4D, 0x7D196A74, 0x46A86B58, 0x009E636B, 0x611DB162, 0x11B65A9A, 0xADFF29C5 },
		{ 0xE7313D33, 0x3C272E63, 0x9F790978, 0x283F9EB3, 0x92E843D0, 0xF29B7016, 0x828BB1DA, 0xA4AAC70B },
		{ 0x4324D65F, 0x3C103567, 0xF5589C71, 0x0BC08F85, 0x23F929A9, 0x272E3AF3, 0x6FC968E5, 0x2ABC6C27 },
		{ 0x81C80242, 0x132F230C, 0x3BD41B3E, 0x63BBCFF1, 0x61073395, 0x49214A99, 0x614FF266, 0x64625055 },
		{ 0x39E3D7B6, 0xB5D075D3, 0x7D053AD8, 0x9B24B41B, 0xEF4F3C29, 0x760C8444, 0x7CAB3F3B, 0xE1882241 },
		{ 0xAACCA6FF, 0x74FDBB29, 0x6D165A45, 0xCECFA04E, 0x5127BC00, 0x8770FBBD, 0xD48006F2, 0xD2FAE95E },
		{ 0x1E9BC38C, 0xBF860B9E, 0xC31918B0, 0x65F9B524, 0x76C549A7, 0x82E0E799, 0x0BED8CE3, 0x868D2371 },
		{ 0xFEAACF5D, 0xFEADA48F, 0xF99357AB, 0xD0998DD8, 0xB350C8B0, 0x603A81F5, 0x73CF3EA5, 0x77885F99 }
	};

	static const U64 vectorLens[] = { 1, 55, 56, 63, 64, 65, 1000, 65535 };

	U8 vectorData[65535];

	for(U64 i = 0; i < sizeof(vectorData); ++i)
		vectorData[i] = (U8) ((i * 7 + 3) & 0xFF);

	Bool row4Ok = true;

	for(U64 len = 0; len <= 300; ++len) {

		U32 fallback[8];
		U32 oracle[8];

		Buffer_sha256Fallback(Buffer_createRefConst(row2Data, len), fallback);
		Test_sha256Oracle(row2Data, len, oracle);

		row4Ok &= Buffer_eq(Buffer_createRefConst(fallback, 32), Buffer_createRefConst(oracle, 32));
	}

	for(U64 v = 0; v < sizeof(vectorLens) / sizeof(vectorLens[0]); ++v) {

		const U64 len = vectorLens[v];
		U32 native[8];
		U32 fallback[8];
		U32 oracle[8];

		Buffer_sha256(Buffer_createRefConst(vectorData, len), native);
		Buffer_sha256Fallback(Buffer_createRefConst(vectorData, len), fallback);
		Test_sha256Oracle(vectorData, len, oracle);

		row4Ok &= Buffer_eq(Buffer_createRefConst(native, 32), Buffer_createRefConst(vectorHashes[v], 32));
		row4Ok &= Buffer_eq(Buffer_createRefConst(fallback, 32), Buffer_createRefConst(vectorHashes[v], 32));
		row4Ok &= Buffer_eq(Buffer_createRefConst(oracle, 32), Buffer_createRefConst(vectorHashes[v], 32));
	}

	Test_assert(t, "SHA256: fallback and native match the oracle and the hashlib vectors", row4Ok);

	//Hostile inputs

	//A null output returns without writing; a NULL dereference would fail the test here

	const CharString abc = CharString_createRefCStrConst("abc");

	Buffer_sha256(CharString_bufferConst(abc), NULL);

	//An empty buffer hashes to the empty message digest

	static const U32 emptyHash[8] = {
		0xE3B0C442, 0x98FC1C14, 0x9AFBF4C8, 0x996FB924,
		0x27AE41E4, 0x649B934C, 0xA495991B, 0x7852B855
	};

	U32 emptyResult[8];

	Buffer_sha256(Buffer_createRefConst(row2Data, 0), emptyResult);

	Test_assert(t, "SHA256: empty buffer matches the empty message digest",
		Buffer_eq(Buffer_createRefConst(emptyResult, 32), Buffer_createRefConst(emptyHash, 32))
	);
}
