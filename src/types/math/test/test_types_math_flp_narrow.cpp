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

//types/math/test/test_types_math_flp_narrow.cpp
//F32 narrowing, the special NaN/zero/clamp rows and the exhaustive BF16/F8 round trips.

#include "types/math/flp.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/type_cast.h"
}}

using namespace oxc::c;

static U64 Test_flpF32RoundHalfEven(const U64 v, const U32 shift) {

	const U64 half = (U64) 1 << (shift - 1);
	const U64 rounded = (v + half) >> shift;

	if((v & ((half << 1) - 1)) == half && (rounded & 1))
		return rounded - 1;

	return rounded;
}

//F32 -> BF16/TF19/PXR24/FP24/UF21 on finite inputs: round half to even in integer arithmetic.
static U64 Test_flpF32OracleNarrow(const U32 f32bits, const EFloatType dst) {

	const U64 dstMantissaBits = EFloatType_mantissaBits(dst);
	const U64 dstExponentMask = EFloatType_exponentMask(dst);
	const U64 sign = (f32bits >> 31) ? EFloatType_signMask(dst) : 0;
	const U32 exponent32 = (f32bits >> 23) & 0xFF;
	const U32 mantissa32 = f32bits & 0x7FFFFF;
	const I32 dstBias = (I32) (dstExponentMask >> 1);

	if(!exponent32) {

		const U32 shift = 150 - (U32) dstBias - (U32) dstMantissaBits;

		if(shift >= 25)
			return sign;

		return sign | Test_flpF32RoundHalfEven(mantissa32, shift);
	}

	const U64 significand = (U64) mantissa32 | ((U64) 1 << 23);
	const I32 exponent = (I32) exponent32 - 127 + dstBias;

	if(exponent >= (I32) dstExponentMask)
		return sign | (dstExponentMask << dstMantissaBits);

	if (
		exponent == (I32) dstExponentMask - 1 &&
		Test_flpF32RoundHalfEven(significand, (U32) (23 - dstMantissaBits)) == ((U64) 1 << (dstMantissaBits + 1))
	)
		return sign | (dstExponentMask << dstMantissaBits);

	if(exponent <= 0) {

		const U32 shift = 24 - (U32) exponent - (U32) dstMantissaBits;

		if(shift >= 25)
			return sign;

		return sign | Test_flpF32RoundHalfEven(significand, shift);
	}

	const U64 rounded = Test_flpF32RoundHalfEven(significand, (U32) (23 - dstMantissaBits));

	return sign | (((U64) exponent << dstMantissaBits) + rounded - ((U64) 1 << dstMantissaBits));
}

static void Test_flpSpecialRow(Test *t, const C8 *name, U32 input, EFloatType dst, U64 want) {
	const F32 value = F32_fromU32Bits(input);
	const U64 got = dst == EFloatType_UF21 ? (U64) F32_castUF21(value) : (U64) F32_castBF16(value);
	Test_assert(t, name, got == want);
}

extern "C" void Test_flpNarrow(Test *t) {

	Test_setModule(t, "F32 narrowing");

	static const U32 narrowTests[] = {
		0x00000000,        //0
		0x00000001,        //Smallest subnormal
		0x007FFFFF,        //Biggest subnormal
		0x00800000,        //Smallest normal
		0x3F800000,        //1
		0x3F800040,        //FP24 tie above 1: rounds down to the even neighbour
		0x7F7F7FFF,        //One below the BF16 overflow carry: the largest BF16
		0x7F7FFFFF,        //Float max: the BF16 and FP24 overflow carry to Inf
	};

	static const struct { EFloatType dst; const C8 *name; } narrowTypes[] = {
		{ EFloatType_BF16, "BF16 narrowing" },
		{ EFloatType_TF19, "TF19 narrowing" },
		{ EFloatType_PXR24, "PXR24 narrowing" },
		{ EFloatType_FP24, "FP24 narrowing" },
		{ EFloatType_UF21, "UF21 narrowing" },
	};

	static const U64 narrowSeed = 0x243F6A8885A308D3;
	static const U64 narrowMultiplier = 2685821657736338717;

	for(U64 d = 0; d < sizeof(narrowTypes) / sizeof(narrowTypes[0]); ++d) {

		const EFloatType dst = narrowTypes[d].dst;
		U64 bad = 0;
		U64 state = narrowSeed;

		for(U64 i = 0; i < sizeof(narrowTests) / sizeof(narrowTests[0]); ++i) {

			U32 bits = narrowTests[i];

			bad += EFloatType_convert(EFloatType_F32, bits, dst) != Test_flpF32OracleNarrow(bits, dst);

			if(EFloatType_hasSign(dst)) {
				bits |= (U32) 1 << 31;
				bad += EFloatType_convert(EFloatType_F32, bits, dst) != Test_flpF32OracleNarrow(bits, dst);
			}
		}

		for(U64 i = 0; i < 4096; ++i) {

			state ^= state << 13;
			state ^= state >> 7;
			state ^= state << 17;
			U32 bits = (U32) ((state * narrowMultiplier) >> 32);

			if(((bits >> 23) & 0xFF) == 0xFF)
				continue;

			if(!EFloatType_hasSign(dst))
				bits &= 0x7FFFFFFF;

			bad += EFloatType_convert(EFloatType_F32, bits, dst) != Test_flpF32OracleNarrow(bits, dst);
		}

		Test_assert(t, narrowTypes[d].name, bad == 0);
	}

	static const struct { const C8 *name; U32 input; EFloatType dst; U64 want; } specialTests[] = {
		{ "-0 to BF16 keeps its sign", 0x80000000, EFloatType_BF16, 0x8000 },
		{ "NaN to BF16 stays quiet", 0x7F800001, EFloatType_BF16, 0x7FC0 },
		{ "-NaN to BF16 stays quiet", 0xFF800001, EFloatType_BF16, 0xFFC0 },
		{ "-Inf to UF21 clamps to zero", 0xFF800000, EFloatType_UF21, 0 },
		{ "-NaN to UF21 clamps to zero", 0xFF800001, EFloatType_UF21, 0 }
	};

	for(U64 i = 0; i < sizeof(specialTests) / sizeof(specialTests[0]); ++i)
		Test_flpSpecialRow(t, specialTests[i].name, specialTests[i].input, specialTests[i].dst, specialTests[i].want);
}

extern "C" void Test_flpRoundTripExhaustive(Test *t) {

	Test_setModule(t, "Flp round trip exhaustive");

	U64 bad = 0;

	for(U32 pattern = 0; pattern < 65536; ++pattern) {
		const U64 bits = (U64) pattern << 16;
		const U64 want = EFloatType_isNaN(EFloatType_BF16, pattern) ? bits | ((U64) 1 << 22) : bits;
		bad += U32_fromF32Bits(BF16_castF32((BF16) pattern)) != want;
	}

	Test_assert(t, "BF16 widen to F32", bad == 0);

	bad = 0;

	for(U32 pattern = 0; pattern < 65536; ++pattern) {

		if((pattern & 0x7F80) == 0x7F80)
			continue;

		const U64 midpoint = ((U64) pattern << 16) | ((U64) 1 << 15);
		const U64 got = F32_castBF16(F32_fromU32Bits((U32) midpoint));
		U64 want = pattern;

		if(pattern & 1)
			want = (pattern & 0x7FFF) == 0x7F7F ? (U64) ((pattern & 0x8000) | 0x7F80) : (U64) pattern + 1;

		bad += got != want;
	}

	Test_assert(t, "BF16 midpoint ties", bad == 0);

	bad = 0;

	for(U32 pattern = 0; pattern < 256; ++pattern) {

		const F8 f8 = (F8) pattern;
		const F8 back = F32_castF8(F8_castF32(f8));

		if(EFloatType_isNaN(EFloatType_F8, pattern)) {
			const Bool keptNaN = EFloatType_isNaN(EFloatType_F8, back) &&
				EFloatType_sign(EFloatType_F8, back) == EFloatType_sign(EFloatType_F8, pattern);
			bad += !keptNaN;
		}

		else bad += back != f8;
	}

	Test_assert(t, "F8 round trip through F32", bad == 0);
}
