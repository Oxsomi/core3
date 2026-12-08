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

//types/math/test/test_types_math_pack.c

#include "test_types_math_shared.h"
#include "types/math/pack.h"
#include "types/math/fixed_point_pack.h"
#include "types/base/bit_pack.h"
#include "types/math/tonemap.h"
#include "types/math/quat.h"

void Test_pack21x3(Test *test) {

	Test_setModule(test, "U64_pack21x3");

	U32 x = 0x1FFFFF, y = 0x0, z = 0x123456;
	U64 packed = U64_pack21x3(x, y, z);

	Test_assert(test, "U64_unpack21x3", U64_unpack21x3(packed, 0) == x);
	Test_assert(test, "U64_unpack21x3", U64_unpack21x3(packed, 1) == y);
	Test_assert(test, "U64_unpack21x3", U64_unpack21x3(packed, 2) == z);

	//Out of bounds indices return U32_MAX

	Test_assert(test, "U64_unpack21x3", U64_unpack21x3(U64_MAX, 0) == U32_MAX);
	Test_assert(test, "U64_unpack21x3", U64_unpack21x3(U64_MAX, 3) == U32_MAX);

	//setPacked

	Test_assert(test, "U64_setPacked21x3", U64_setPacked21x3(&packed, 1, 0xABCDE));
	Test_assert(test, "U64_setPacked21x3", U64_unpack21x3(packed, 1) == 0xABCDE);

	//Invalid offset

	Test_assert(test, "U64_setPacked21x3", !U64_setPacked21x3(&packed, 3, 1));
}

void Test_pack20x3u4(Test *test) {

	Test_setModule(test, "U64_pack20x3u4");

	U64 packed = 0;
	U32 x = 0xFFFFF, y = 0xABCDE, z = 0x12345;
	U8 u4 = 0xF;

	Test_assert(test, "U64_pack20x3u4",   U64_pack20x3u4(&packed, x, y, z, u4));
	Test_assert(test, "U64_unpack20x3u4", U64_unpack20x3u4(packed, 0) == x);
	Test_assert(test, "U64_unpack20x3u4", U64_unpack20x3u4(packed, 1) == y);
	Test_assert(test, "U64_unpack20x3u4", U64_unpack20x3u4(packed, 2) == z);
	Test_assert(test, "U64_unpack20x3u4", U64_unpack20x3u4(packed, 3) == u4);

	//Out of bounds index returns U32_MAX

	Test_assert(test, "U64_unpack20x3u4", U64_unpack20x3u4(U64_MAX, 4) == U32_MAX);

	//setPacked

	Test_assert(test, "U64_setPacked20x3u4", U64_setPacked20x3u4(&packed, 2, 0x54321));
	Test_assert(test, "U64_setPacked20x3u4", U64_unpack20x3u4(packed, 2) == 0x54321);

	//Value too large for u4 slot

	Test_assert(test, "U64_setPacked20x3u4", !U64_setPacked20x3u4(&packed, 3, 0x10));
}

void Test_packFP37f4x3(Test *test) {

	Test_setModule(test, "I32x4_packFP37f4x3");

	const FP37f4 x = 0x123456789, y = -1, z = -((FP37f4) 1 << 41);
	I32x4 packed = I32x4_zero();

	Test_assert(test, "I32x4_packFP37f4x3", I32x4_packFP37f4x3(&packed, x, y, z));

	Test_assert(test, "low x", (U32) I32x4_x(packed) == 0x23456789);
	Test_assert(test, "low y", (U32) I32x4_y(packed) == 0xFFFFFFFF);
	Test_assert(test, "low z", (U32) I32x4_z(packed) == 0);
	Test_assert(test, "high", (U32) I32x4_w(packed) == (0x1 | (0x3FF << 10) | (0x200 << 20)));

	Test_assert(test, "I32x4_unpackFP37f4x3", I32x4_unpackFP37f4x3(packed, 0) == x);
	Test_assert(test, "I32x4_unpackFP37f4x3", I32x4_unpackFP37f4x3(packed, 1) == y);
	Test_assert(test, "I32x4_unpackFP37f4x3", I32x4_unpackFP37f4x3(packed, 2) == z);
	Test_assert(test, "I32x4_unpackFP37f4x3", I32x4_unpackFP37f4x3(packed, 3) == 0);

	Test_assert(test, "too large", !I32x4_packFP37f4x3(&packed, (FP37f4) 1 << 41, 0, 0));
	Test_assert(test, "too small", !I32x4_packFP37f4x3(&packed, 0, -((FP37f4) 1 << 41) - 1, 0));
}

static Bool Test_floatBits(F32x4 v, U32 x, U32 y, U32 z) {
	return
		U32_fromF32Bits(F32x4_x(v)) == x && U32_fromF32Bits(F32x4_y(v)) == y && U32_fromF32Bits(F32x4_z(v)) == z &&
		F32x4_w(v) == 0;
}

//The values the fixedPoint capability shader runs on the GPU.

void Test_packFP37f4x3Twins(Test *test) {

	Test_setModule(test, "FP37f4x3 shader twins");

	const I32x4 first = I32x4_subFP37f4x3(I32x4_create4(0, 5, 5, 0x140000), I32x4_create4(1, 0, (I32) 0xFFFFFFFDu, 0x3FF00000));

	Test_assert(test, "sub crosses zero", I32x4_unpackFP37f4x3(first, 0) == -1);
	Test_assert(test, "sub wraps at 42 bits", I32x4_unpackFP37f4x3(first, 2) == ((FP37f4) 1 << 32) + 8);
	Test_assert(test, "sub float", Test_floatBits(F32x4_unpackFP37f4x3(first), 0xBD800000, 0x51800000, 0x4D800000));

	const I32x4 second = I32x4_subFP37f4x3(
		I32x4_create4((I32) 0xFFFFFFFFu, 0, 7, 0xC01FF), I32x4_create4((I32) 0xFFFFFFFFu, 0, 7, 0xFFF)
	);

	Test_assert(test, "sub wraps to -2^41", I32x4_unpackFP37f4x3(second, 0) == -((FP37f4) 1 << 41));
	Test_assert(test, "sub borrows", Test_floatBits(F32x4_unpackFP37f4x3(second), 0xD2000000, 0xD1818000, 0));

	//z: (2^32 - 1) + (2^31 + 258) is 2^32 + 2^31 + 257, where the halves round to 2^32 + 2^31.

	const I32x4 sum = I32x4_addFP37f4x3(
		I32x4_create4(5, 0, (I32) 0xFFFFFFFFu, 0x7FC01), I32x4_create4((I32) 0xFFFFFFFDu, 0, (I32) 0x80000102u, 0x7FF)
	);

	Test_assert(test, "add carries", I32x4_unpackFP37f4x3(sum, 0) == ((FP37f4) 1 << 32) + 2);
	Test_assert(test, "add wraps to -2^41", I32x4_unpackFP37f4x3(sum, 1) == -((FP37f4) 1 << 41));
	Test_assert(test, "add float", Test_floatBits(F32x4_unpackFP37f4x3(sum), 0x4D800000, 0xD2000000, 0x4DC00000));

	//Converting once would round z up instead

	const F32 once = (F32) FP37f4_toDouble(I32x4_unpackFP37f4x3(sum, 2));
	Test_assert(test, "float rounds in halves", U32_fromF32Bits(once) == 0x4DC00001);

	//-1975311.5 and 0.75 units truncate to -1975311 and 0, where flooring gives -1975312 and rounding gives 1

	I32x4 packed = I32x4_zero();
	Test_assert(test, "from float", I32x4_packFP37f4x3F32(&packed, F32x4_create3(-123456.96875f, 68719476736.f, 0.046875f)));

	Test_assert(test, "from float truncates", I32x4_eq4(packed, I32x4_create4((I32) 0xFFE1DBF1u, 0, 0, 0x403FF)));
	Test_assert(test, "from float -0", I32x4_packFP37f4x3F32(&packed, F32x4_create3(-0.f, -0.01f, 0)));
	Test_assert(test, "from float -0 is 0", I32x4_eq4(packed, I32x4_zero()));

	Test_assert(test, "from float too large", !I32x4_packFP37f4x3F32(&packed, F32x4_create3(0, -0x1p37f, 0)));
	Test_assert(test, "from float NaN", !I32x4_packFP37f4x3F32(&packed, F32x4_create3(0, 0, F32_fromU32Bits(0x7FC00000))));

	//A magnitude of 2^28 is 2^32 units, a low half of zero whose negation borrows from the high field, and so is -2^36.

	const F32 below = F32_fromU32Bits(0x51FFFFFF);
	const FP37f4 belowUnits = ((FP37f4) 1 << 41) - ((FP37f4) 1 << 17), unit = (FP37f4) 1 << 32;

	I32x4 expected = I32x4_zero();

	Test_assert(test, "from float below 2^37", I32x4_packFP37f4x3F32(&packed, F32x4_create3(below, -below, 0x1p28f)));
	Test_assert(test, "from float below 2^37 words", I32x4_packFP37f4x3(&expected, belowUnits, -belowUnits, unit));
	Test_assert(test, "from float below 2^37 matches", I32x4_eq4(packed, expected));

	Test_assert(test, "from float zero low half", I32x4_packFP37f4x3F32(&packed, F32x4_create3(-0x1p28f, -0x1p36f, 0x1p36f)));
	Test_assert(test, "from float zero low half words", I32x4_packFP37f4x3(&expected, -unit, -(unit << 8), unit << 8));
	Test_assert(test, "from float zero low half matches", I32x4_eq4(packed, expected));

	//From 2^31 units up needs the unsigned conversion, and the one below it must not

	Test_assert(
		test, "from float 2^31 units", I32x4_packFP37f4x3F32(&packed, F32x4_create3(0x1p27f, -0x1p27f, 0x1.fffffep26f))
	);

	Test_assert(test, "from float 2^31 units words", I32x4_packFP37f4x3(&expected, unit >> 1, -(unit >> 1), (unit >> 1) - 128));
	Test_assert(test, "from float 2^31 units matches", I32x4_eq4(packed, expected));

	//A failure leaves the destination as it was, and w is not read

	const F32 inf = F32_fromU32Bits(0x7F800000), nan = F32_fromU32Bits(0x7FC00000);

	packed = I32x4_xxxx4(7);

	Test_assert(test, "from float +inf", !I32x4_packFP37f4x3F32(&packed, F32x4_create3(inf, 0, 0)));
	Test_assert(test, "from float -inf", !I32x4_packFP37f4x3F32(&packed, F32x4_create3(0, -inf, 0)));
	Test_assert(test, "from float 2^37", !I32x4_packFP37f4x3F32(&packed, F32x4_create3(0, 0, 0x1p37f)));
	Test_assert(
		test, "from float negative NaN", !I32x4_packFP37f4x3F32(&packed, F32x4_create3(F32_fromU32Bits(0xFFC00000), 0, 0))
	);

	Test_assert(test, "from float failure keeps dst", I32x4_eq4(packed, I32x4_xxxx4(7)));

	Test_assert(test, "from float ignores w", I32x4_packFP37f4x3F32(&packed, F32x4_create4(1, 2, 3, nan)));
	Test_assert(test, "from float ignores w words", I32x4_packFP37f4x3(&expected, 16, 32, 48) && I32x4_eq4(packed, expected));
	Test_assert(test, "from float ignores an infinite w", I32x4_packFP37f4x3F32(&packed, F32x4_create4(1, 2, 3, -inf)));
	Test_assert(test, "from float ignores an infinite w words", I32x4_eq4(packed, expected));

	const I32x4 doubles = I32x4_create4(5, (I32) 0xFFFFFFFFu, 0, 0x200FFD00);

	Test_assert(test, "double x", U64_fromF64Bits(FP37f4_toDouble(I32x4_unpackFP37f4x3(doubles, 0))) == 0x4230000000005000);
	Test_assert(test, "double y", U64_fromF64Bits(FP37f4_toDouble(I32x4_unpackFP37f4x3(doubles, 1))) == 0xBFB0000000000000);
	Test_assert(test, "double z", U64_fromF64Bits(FP37f4_toDouble(I32x4_unpackFP37f4x3(doubles, 2))) == 0xC240000000000000);
}

void Test_packBit(Test *test) {

	Test_setModule(test, "U32 bit set/get");

	U32 val = 0;

	Test_assert(test, "U32_setBit", U32_setBit(&val, 5, true));
	Test_assert(test, "U32_getBit", U32_getBit(val, 5));
	Test_assert(test, "U32_setBit", U32_setBit(&val, 5, false));
	Test_assert(test, "U32_getBit", !U32_getBit(val, 5));

	//Other bits unaffected

	Test_assert(test, "U32_getBit", !U32_getBit(val, 4));
	Test_assert(test, "U32_getBit", !U32_getBit(val, 6));

	//Set multiple bits independently

	Test_assert(test, "U32_setBit", U32_setBit(&val, 0, true));
	Test_assert(test, "U32_setBit", U32_setBit(&val, 31, true));
	Test_assert(test, "U32_getBit", U32_getBit(val, 0));
	Test_assert(test, "U32_getBit", U32_getBit(val, 31));
	Test_assert(test, "U32_getBit", !U32_getBit(val, 1));

	//Out of bounds offset should fail

	Test_assert(test, "U32_setBit", !U32_setBit(&val, 32, true));
}

void Test_packQuat(Test *test) {

	Test_setModule(test, "QuatF32 pack/unpack");

	const QuatF32 quats[] = {
		QuatF32_create(0.3f,  0.5f,  0.4f,  0.7f),
		QuatF32_create(-0.3f,  0.5f,  0.4f,  0.7f),
		QuatF32_create(0.3f, -0.5f,  0.4f,  0.7f),
		QuatF32_create(-0.3f, -0.5f,  0.4f,  0.7f),
		QuatF32_create(0.3f,  0.5f, -0.4f,  0.7f),
		QuatF32_create(-0.3f,  0.5f, -0.4f,  0.7f),
		QuatF32_create(0.3f, -0.5f, -0.4f,  0.7f),
		QuatF32_create(-0.3f, -0.5f, -0.4f,  0.7f),
		QuatF32_create(0.3f,  0.5f,  0.4f, -0.7f),
		QuatF32_create(-0.3f,  0.5f,  0.4f, -0.7f),
		QuatF32_create(0.3f, -0.5f,  0.4f, -0.7f),
		QuatF32_create(-0.3f, -0.5f,  0.4f, -0.7f),
		QuatF32_create(0.3f,  0.5f, -0.4f, -0.7f),
		QuatF32_create(-0.3f,  0.5f, -0.4f, -0.7f),
		QuatF32_create(0.3f, -0.5f, -0.4f, -0.7f),
		QuatF32_create(-0.3f, -0.5f, -0.4f, -0.7f),

		//Axis-aligned unit quaternions

		QuatF32_create(1,  0,  0,  0),
		QuatF32_create(0,  1,  0,  0),
		QuatF32_create(0,  0,  1,  0),
		QuatF32_create(0,  0,  0,  1),
		QuatF32_create(-1,  0,  0,  0),
		QuatF32_create(0, -1,  0,  0),
		QuatF32_create(0,  0, -1,  0),
		QuatF32_create(0,  0,  0, -1)
	};

	//Due to re-normalization and floating point precision we lose some bits

	const F32 maxDelta = 256.f / (1 << 20);
	const F32 maxDeltaW = 1.f / 16.f;
	const F32x4 threshold = F32x4_create4(maxDelta, maxDelta, maxDelta, maxDeltaW);

	for (U64 i = 0; i < sizeof(quats) / sizeof(quats[0]); ++i) {
		const QuatF32 quat = QuatF32_normalize(quats[i]);
		const QuatS16 q16 = QuatF32_pack(quat);
		const QuatF32 qf = QuatS16_unpack(q16);
		const F32x4 delta = F32x4_abs(F32x4_sub(quat, qf));
		Test_assert(test, "QuatF32 pack/unpack", !F32x4_any(F32x4_gt(delta, threshold)));
	}
}

void Test_packRGB10A2(Test *test) {

	Test_setModule(test, "RGB10A2 pack/unpack");

	//The ends are exact, and the channels land where the format puts them.

	const U32 one = U32_packRGB10A2(F32x4_create4(1, 1, 1, 1));
	Test_assert(test, "ones", one == U32_MAX);
	Test_assert(test, "zeros", U32_packRGB10A2(F32x4_zero()) == 0);

	const U32 layout = U32_packRGB10A2(F32x4_create4(1, 0, 0, 0)) | U32_packRGB10A2(F32x4_create4(0, 0, 1, 0));
	Test_assert(test, "layout", layout == (0x3FFu | (0x3FFu << 20)));
	Test_assert(test, "alpha", U32_packRGB10A2(F32x4_create4(0, 0, 0, 2.f / 3)) == 2u << 30);

	const F32x4 back = F32x4_unpackRGB10A2(one);
	Test_assert(
		test, "ones round trip",
		F32x4_x(back) == 1 && F32x4_y(back) == 1 && F32x4_z(back) == 1 && F32x4_w(back) == 1
	);

	//Out of range clamps rather than wrapping into the neighboring channel.

	Test_assert(
		test, "clamps",
		U32_packRGB10A2(F32x4_create4(-1, 2, 0.5f, 7)) == ((0x3FFu << 10) | (512u << 20) | (3u << 30))
	);

	//Rounded to nearest: every value comes back within half a step.

	Bool within = true;

	for(U32 i = 0; i <= 1000; ++i) {
		const F32 v = (F32) i / 1000;
		const F32 r = F32x4_x(F32x4_unpackRGB10A2(U32_packRGB10A2(F32x4_create4(v, 0, 0, 0))));
		within &= F32_abs(r - v) <= 0.5f / 1023 + 1e-6f;
	}

	Test_assert(test, "half step", within);
}

void Test_tonemap(Test *test) {

	Test_setModule(test, "Tonemap");

	//Grey at 0, mid grey and a hot 4, against values computed independently from each curve's published formula.

	static const F32 grey[3] = { 0, 0.18f, 4 };

	static const F32 expected[ETonemap_Count][3] = {
		{ 0, 0.461356f, 1 },
		{ 0, 0.426946f, 0.906332f },
		{ 0, 0.358457f, 0.958888f },
		{ 0, 0.496676f, 0.934048f },
		{ 0, 0.410021f, 0.992603f }
	};

	Bool matches = true, neutral = true, monotonic = true, bounded = true;

	for(U32 op = 0; op < ETonemap_Count; ++op) {

		for(U32 i = 0; i < 3; ++i) {
			const F32x4 v = F32x4_tonemap(F32x4_create4(grey[i], grey[i], grey[i], 1), (ETonemap) op);
			matches &= F32_abs(F32x4_x(v) - expected[op][i]) <= 1e-4f;

			//Grey stays grey to a quarter of an 8 bit step: AgX's published matrices drift it by 2.3e-4 at most.

			neutral &= F32_abs(F32x4_x(v) - F32x4_z(v)) <= 1e-3f;
		}

		//Brighter never displays darker, and nothing leaves [0, 1], down to negative input and up past the sun.

		F32 prev = -1;

		for(F32 x = -1; x < 1e5f; x = x < 0.01f ? x + 0.01f : x * 1.25f) {

			const F32 y = F32x4_y(F32x4_tonemap(F32x4_create4(x, x, x, 1), (ETonemap) op));

			monotonic &= y >= prev - 1e-6f;
			bounded &= y >= 0 && y <= 1;
			prev = y;
		}
	}

	Test_assert(test, "reference values", matches);
	Test_assert(test, "grey stays neutral", neutral);
	Test_assert(test, "monotonic in grey", monotonic);
	Test_assert(test, "bounded to [0, 1]", bounded);

	//The sRGB pair inverts itself.

	Bool roundTrip = true;

	for(U32 i = 0; i <= 255; ++i) {
		const F32 v = (F32) i / 255;
		const F32x4 back = F32x4_srgbEncode(F32x4_srgbDecode(F32x4_xxxx4(v)));
		roundTrip &= F32_abs(F32x4_x(back) - v) <= 1e-5f && F32x4_w(back) == v;
	}

	Test_assert(test, "srgb round trip", roundTrip);

	//Luminance against F64 weights to 2^-22, and the primaries giving the weights exactly.

	static const F32 colors[][3] = {
		{ 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 1 }, { 0.18f, 0.18f, 0.18f }, { 0.5f, 0.25f, 0.75f }, { 4, 0.01f, 100 }
	};

	Bool luminance = true;

	for(U32 i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i) {

		const F32 got = F32x4_luminance(F32x4_create4(colors[i][0], colors[i][1], colors[i][2], 7));
		const F64 want = 0.2126 * colors[i][0] + 0.7152 * colors[i][1] + 0.0722 * colors[i][2];

		luminance &= F64_abs(got - want) <= want / (1 << 22);
	}

	Test_assert(test, "luminance of Rec.709 colors", luminance);
	Test_assert(test, "luminance of the primaries is the weights", (
		F32x4_luminance(F32x4_create4(1, 0, 0, 0)) == 0.2126f && F32x4_luminance(F32x4_create4(0, 1, 0, 0)) == 0.7152f &&
		F32x4_luminance(F32x4_create4(0, 0, 1, 0)) == 0.0722f
	));

	Test_assert(test, "luminance ignores alpha", (
		F32x4_luminance(F32x4_create4(0.5f, 0.25f, 0.75f, 0)) == F32x4_luminance(F32x4_create4(0.5f, 0.25f, 0.75f, 1e9f))
	));
}

void Test_pack(Test *test) {
	Test_pack21x3(test);
	Test_pack20x3u4(test);
	Test_packFP37f4x3(test);
	Test_packFP37f4x3Twins(test);
	Test_packBit(test);
	Test_packQuat(test);

	const QuatF32 nearHalfTurn = QuatF32_normalize(QuatF32_create(0, 1, 0, 0.0005f));

	Test_assert(test, "packed quaternion preserves near half turn", F32x4_eqApproxAdv4(
		QuatS16_unpack(QuatF32_pack(nearHalfTurn)), nearHalfTurn, 3e-6f, 3e-6f
	));

	Test_packRGB10A2(test);
	Test_tonemap(test);

	Test_setModule(test, "packing parity");

	Test_assert(test, "Oct18 ties round to even", U32_packOct18(F32x4_create3(1, 509, 0)) == (256 | (510u << 9)));
	Test_assert(test, "Oct32 ties round to even", U32_packOct32(F32x4_create3(1, 65533, 0)) == (32768 | (65534u << 16)));

	const U32 floatBits[] = { 0, 0x80000000, 0x2B000000, 0x30800000, 0x3F800000, 0x4F800000, 0x7F800000, 0x7FC00000 };
	const U32 uf21Bits[] = { 0, 0, 16, 0x8000, 0xF8000, 0x1F8000, 0x1F8000, 0x1FC000 };

	for(U8 i = 0; i < sizeof(floatBits) / sizeof(floatBits[0]); ++i) {

		const F32 input = F32_fromU32Bits(floatBits[i]);
		const U64 packed = U64_packF21x3(F32x4_create3(input, input, input));
		const U64 expected = uf21Bits[i] | ((U64) uf21Bits[i] << 21) | ((U64) uf21Bits[i] << 42);

		Test_assert(test, "UF21 shared wire pattern", packed == expected);
	}
}
