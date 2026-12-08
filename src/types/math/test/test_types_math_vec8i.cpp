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
//I32x8 on U64 lanes: the AVX2 register on SSE (runs where the CPU has AVX2), two I32x4 halves elsewhere.

#include "types/math/vec4i.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/vec8i.h"
	#include "types/base/mathi.h"
}}

using namespace oxc::c;

static Bool Test_vec8iEquals(I32x8 v, const U64 expected[4]) {
	U64 got[4];
	I32x8_store(got, v);
	return Buffer_eq(Buffer_createRefConst(got, sizeof(got)), Buffer_createRefConst(expected, sizeof(got)));
}

extern "C" void Test_vec8i(Test *t) {

	Test_setModule(t, "I32x8");

	const Bool native = _SIMD != SIMD_SSE || (Platform_detectCPUFeatures() & ECPUFeatures_Vec8i);

	if(!native) {
		Test_print(t, "Skipped: this CPU has no AVX2");
		return;
	}

	//The lanes cross the I32 halves on purpose: a lane bit set at 0 and 63, a pattern, all ones, the low half only

	static const U64 lanes[4] = { 0x8000000000000001, 0x0123456789ABCDEF, 0xFFFFFFFFFFFFFFFF, 0x00000000FFFFFFFF };
	static const U64 ones[4] = { 1, 1, 1, 1 };
	const I32x8 v = I32x8_load(lanes);

	Test_assert(t, "I32x8_load and I32x8_store", Test_vec8iEquals(v, lanes));

	//Adds carry from the low I32 into the high one and wrap at 2^64

	static const U64 sum[4] = { 0x8000000000000002, 0x0123456789ABCDF0, 0, 0x0000000100000000 };
	Test_assert(t, "I32x8_addI64x4", Test_vec8iEquals(I32x8_addI64x4(v, I32x8_load(ones)), sum));

	static const U64 lsh63[4] = { 0x8000000000000000, 0x8000000000000000, 0x8000000000000000, 0x8000000000000000 };
	static const U64 rsh63[4] = { 1, 0, 1, 0 };
	static const U64 zeros[4] = { 0, 0, 0, 0 };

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
}
