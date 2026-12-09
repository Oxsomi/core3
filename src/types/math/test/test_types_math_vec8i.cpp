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

//types/math/test/test_types_math_vec8i.cpp
//I32x8 on every target with the same results: two I32x4 halves here, the AVX2 register in test_types_math_vec8i_avx2.cpp.

#ifndef TEST_VEC8I_FUNCTION
	#define TEST_VEC8I_FUNCTION Test_vec8i
	#define TEST_VEC8I_MODULE "I32x8"
#endif

#include "types/math/vec4i.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/vec8i.h"
	#include "types/math/vec2.h"
	#include "types/math/vec4f.h"
	#include "types/base/mathi.h"
}}

using namespace oxc::c;

//Built with or without AVX2, the vector types this file shares with the rest of the library keep the same layout.

static_assert(sizeof(I32x2) == 8 && alignof(I32x2) == 8, "I32x2 layout");
static_assert(sizeof(F32x2) == 8 && alignof(F32x2) == 8, "F32x2 layout");
static_assert(sizeof(I32x4) == 16 && alignof(I32x4) == 16, "I32x4 layout");
static_assert(sizeof(F32x4) == 16 && alignof(F32x4) == 16, "F32x4 layout");
static_assert(sizeof(I32x8) == 32, "I32x8 size");

static Bool Test_vec8iEquals(I32x8 v, const void *expected) {
	U64 got[4];
	I32x8_store(got, v);
	return Buffer_eq(Buffer_createRefConst(got, sizeof(got)), Buffer_createRefConst(expected, sizeof(got)));
}

extern "C" void TEST_VEC8I_FUNCTION(Test *t) {

	Test_setModule(t, TEST_VEC8I_MODULE);

	//The lanes cross the I32 halves on purpose: a lane bit set at 0 and 63, a pattern, all ones, the low half only

	static const U64 lanes[4] = { 0x8000000000000001, 0x0123456789ABCDEF, 0xFFFFFFFFFFFFFFFF, 0x00000000FFFFFFFF };
	static const U64 ones[4] = { 1, 1, 1, 1 };
	static const U64 zeros[4] = { 0, 0, 0, 0 };
	const I32x8 v = I32x8_load(lanes);

	Test_assert(t, "I32x8_load and I32x8_store", Test_vec8iEquals(v, lanes));
	Test_assert(t, "I32x8_zero", Test_vec8iEquals(I32x8_zero(), zeros));

	//Adds carry from the low I32 into the high one and wrap at 2^64

	static const U64 sum[4] = { 0x8000000000000002, 0x0123456789ABCDF0, 0, 0x0000000100000000 };
	Test_assert(t, "I32x8_addI64x4", Test_vec8iEquals(I32x8_addI64x4(v, I32x8_load(ones)), sum));

	static const U64 lsh63[4] = { 0x8000000000000000, 0x8000000000000000, 0x8000000000000000, 0x8000000000000000 };
	static const U64 rsh63[4] = { 1, 0, 1, 0 };

	Test_assert(t, "I32x8_lsh64 by 63", Test_vec8iEquals(I32x8_lsh64(v, 63), lsh63));
	Test_assert(t, "I32x8_lsh64 by 64", Test_vec8iEquals(I32x8_lsh64(v, 64), zeros));
	Test_assert(t, "I32x8_rsh64 by 63", Test_vec8iEquals(I32x8_rsh64(v, 63), rsh63));
	Test_assert(t, "I32x8_rsh64 by 64", Test_vec8iEquals(I32x8_rsh64(v, 64), zeros));

	//Rotates by 32 swap the halves; by 8 they take the whole-byte path

	static const U64 ror32[4] = { 0x0000000180000000, 0x89ABCDEF01234567, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFF00000000 };
	static const U64 rol8[4] = { 0x0000000000000180, 0x23456789ABCDEF01, 0xFFFFFFFFFFFFFFFF, 0x000000FFFFFFFF00 };

	Test_assert(t, "I32x8_ror64 by 32", Test_vec8iEquals(I32x8_ror64(v, 32), ror32));
	Test_assert(t, "I32x8_rol64 by 8", Test_vec8iEquals(I32x8_rol64(v, 8), rol8));

	//Every rotate amount from 0 to 64 against the scalar U64 rotates, per lane

	Bool rotates = true;

	for (U8 bits = 0; bits <= 64; ++bits) {

		U64 right[4], left[4];
		I32x8_store(right, I32x8_ror64(v, bits));
		I32x8_store(left, I32x8_rol64(v, bits));

		for (U8 i = 0; i < 4; ++i)
			rotates &= right[i] == U64_ror(lanes[i], bits) && left[i] == U64_rol(lanes[i], bits);
	}

	Test_assert(t, "I32x8_ror64 and I32x8_rol64 match U64_ror and U64_rol", rotates);

	static const U64 swapped[4] = { 0x0100000000000080, 0xEFCDAB8967452301, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFF00000000 };
	Test_assert(t, "I32x8_swapEndianness64x4", Test_vec8iEquals(I32x8_swapEndianness64x4(v), swapped));

	//combineRightShift: the I32 elements of b then a, shifted down by 0 to 8 elements, zero filled

	static const U32 lowI32[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	static const U32 highI32[8] = { 9, 10, 11, 12, 13, 14, 15, 16 };

	const I32x8 b = I32x8_load(lowI32), a = I32x8_load(highI32);
	Bool shifts = true;

	for (U8 count = 0; count <= 8; ++count) {

		U32 got[8];
		I32x8_store(got, I32x8_combineRightShift(a, b, count));

		for (U8 i = 0; i < 8; ++i)
			shifts &= got[i] == (count < 8 && i + count < 16 ? (U32) (i + count + 1) : 0);
	}

	Test_assert(t, "I32x8_combineRightShift", shifts);

	//Bitwise ops on every element

	U32 xored[8], ored[8];
	I32x8_store(xored, I32x8_xor(a, b));
	I32x8_store(ored, I32x8_or(a, b));
	Bool bitwise = true;

	for (U8 i = 0; i < 8; ++i)
		bitwise &= xored[i] == (highI32[i] ^ lowI32[i]) && ored[i] == (highI32[i] | lowI32[i]);

	Test_assert(t, "I32x8_xor and I32x8_or", bitwise);

	//Halves: read one at a time, put together again, the low one twice, and swapped

	static const U32 lowTwice[8] = { 1, 2, 3, 4, 1, 2, 3, 4 };
	static const U32 swappedHalves[8] = { 5, 6, 7, 8, 1, 2, 3, 4 };

	const I32x4 low = I32x8_getI32x4(b, 0), high = I32x8_getI32x4(b, 1);

	Test_assert(
		t, "I32x8_getI32x4", oxc::I32x4(low) == oxc::I32x4(1, 2, 3, 4) && oxc::I32x4(high) == oxc::I32x4(5, 6, 7, 8)
	);

	Test_assert(t, "I32x8_create4_4", Test_vec8iEquals(I32x8_create4_4(low, high), lowI32));
	Test_assert(t, "I32x8_xx4", Test_vec8iEquals(I32x8_xx4(low), lowTwice));
	Test_assert(t, "I32x8_yxI32x4", Test_vec8iEquals(I32x8_yxI32x4(b), swappedHalves));

	//Element shifts by 0 to 4 stay within each half, as the AVX2 instructions do: past the half gives zero

	Bool elementShifts = true;

	for (U8 count = 0; count <= 4; ++count) {

		U32 left[8], right[8];
		I32x8_store(left, I32x8_lshElements(b, count));
		I32x8_store(right, I32x8_rshElements(b, count));

		for (U8 i = 0; i < 8; ++i) {
			elementShifts &= left[i] == ((i & 3) >= count ? lowI32[i - count] : 0);
			elementShifts &= right[i] == ((i & 3) + count < 4 ? lowI32[i + count] : 0);
		}
	}

	Test_assert(t, "I32x8_lshElements and I32x8_rshElements", elementShifts);

	//Every 32 bit shift from 0 to 32 against the scalar shifts, per element; 32 gives zero

	U32 words[8];
	I32x8_store(words, v);
	Bool bitShifts = true;

	for (U8 bits = 0; bits <= 32; ++bits) {

		U32 left[8], right[8];
		I32x8_store(left, I32x8_lsh32(v, bits));
		I32x8_store(right, I32x8_rsh32(v, bits));

		for (U8 i = 0; i < 8; ++i)
			bitShifts &=
				left[i] == (bits < 32 ? words[i] << bits : 0) && right[i] == (bits < 32 ? words[i] >> bits : 0);
	}

	Test_assert(t, "I32x8_lsh32 and I32x8_rsh32", bitShifts);

	//Both byte swaps reverse the 16 bytes of each half

	static const U32 halvesReversed[8] = {
		0x04000000, 0x03000000, 0x02000000, 0x01000000, 0x08000000, 0x07000000, 0x06000000, 0x05000000
	};

	Test_assert(t, "I32x8_swapEndianness", Test_vec8iEquals(I32x8_swapEndianness(b), halvesReversed));
	Test_assert(t, "I32x8_swapEndiannessI32x4", Test_vec8iEquals(I32x8_swapEndiannessI32x4(b), halvesReversed));
}
