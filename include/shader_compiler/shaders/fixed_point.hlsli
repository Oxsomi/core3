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

//shader_compiler/shaders/fixed_point.hlsli
//
//Fixed point world positions, for coordinates too large to keep in F32 without cracking.
//The format is FP37f4: 42 bit two's complement in 1/16th cm, about 1.4M km either way.
//Two forms hold the same bits, and arithmetic in either wraps at 42 bits, so a difference is exact whenever it fits:
// Packed, U32x4: I32x4_packFP37f4x3's layout, which needs no extension.
// Unpacked, U64x3: behind __OXC_EXT_I64.
//Behind __OXC_EXT_F64, fixedPointToDouble turns the packed form into doubles in cm, exactly.
//fixedPointAdd, fixedPointSub and fixedPointToFloat take every form, the doubles included, so one template serves a
// kernel in any of them.
//The CPU twins compute the same bits.

#pragma once
#include "@types.hlsli"

static const U32 fixedPointFraction = 4;                       //1/16th cm
static const U32 fixedPointHighMask = (1 << 10) - 1;           //The bits above each component's low 32
static const F32 fixedPointMultiplier = 1.f / (1 << fixedPointFraction);

//Packed form

U32x3 fixedPointPackedHigh(U32x4 packed) {
	return (packed.www >> U32x3(0, 10, 20)) & fixedPointHighMask;
}

U32x4 fixedPointPackedCreate(U32x3 low, U32x3 high) {
	high &= fixedPointHighMask;
	return U32x4(low, high.x | (high.y << 10) | (high.z << 20));
}

U32x4 fixedPointAdd(U32x4 a, U32x4 b) {
	U32x3 low = a.xyz + b.xyz;
	return fixedPointPackedCreate(low, fixedPointPackedHigh(a) + fixedPointPackedHigh(b) + (U32x3) (low < a.xyz));
}

U32x4 fixedPointSub(U32x4 a, U32x4 b) {
	U32x3 borrow = (U32x3) (a.xyz < b.xyz);
	return fixedPointPackedCreate(a.xyz - b.xyz, fixedPointPackedHigh(a) - fixedPointPackedHigh(b) - borrow);
}

//Negates a value given as its low 32 bits and the 10 above them.

void fixedPointNegateHalves(inout U32x3 low, inout U32x3 high) {
	high = (~high + (U32x3) (low == 0)) & fixedPointHighMask;
	low = 0 - low;
}

//Returns the sign of a packed value, and its magnitude as the low 32 bits and the 10 above them.

Boolx3 fixedPointPackedMagnitude(U32x4 packed, out U32x3 low, out U32x3 high) {

	low = packed.xyz;
	high = fixedPointPackedHigh(packed);

	Boolx3 sign = (high >> 9) != 0;

	U32x3 negLow = low, negHigh = high;
	fixedPointNegateHalves(negLow, negHigh);

	low = select(sign, negLow, low);
	high = select(sign, negHigh, high);
	return sign;
}

//Each half is converted on its own, because DXC's SPIR-V backend truncates an integer to the float's width before
// converting it.
//The high half scales exactly; the sum can be one ulp off a single rounding.

F32x3 fixedPointMagnitudeToFloat(U32x3 low, U32x3 high) {
	return (F32x3) high * 4294967296.f + (F32x3) low;
}

F32x3 fixedPointToFloat(U32x4 packed) {
	U32x3 low, high;
	Boolx3 sign = fixedPointPackedMagnitude(packed, low, high);
	return fixedPointMagnitudeToFloat(low, high) * select(sign, -fixedPointMultiplier, fixedPointMultiplier);
}

//Truncates toward zero, like FP37f4_fromDouble; |v| has to be below 2^37.
//The subtraction splitting off the high half is exact by Sterbenz's lemma, since high * 2^32 is either 0 or between half
// the scaled value and all of it.

U32x4 fixedPointPackedFromFloat(F32x3 v) {

	Boolx3 sign = v < 0;
	F32x3 scaled = abs(v) * (1 << fixedPointFraction);

	U32x3 high = (U32x3) (scaled * (1.f / 4294967296.f));
	U32x3 low = (U32x3) (scaled - (F32x3) high * 4294967296.f);

	U32x3 negLow = low, negHigh = high;
	fixedPointNegateHalves(negLow, negHigh);

	return fixedPointPackedCreate(select(sign, negLow, low), select(sign, negHigh, high));
}

//Unpacked form

#ifdef __OXC_EXT_I64

	static const U64 fixedPointMask = ((U64) 1 << 42) - 1;

	U64x3 fixedPointUnpack(U32x4 packed) {
		return ((U64x3) fixedPointPackedHigh(packed) << 32) | packed.xyz;
	}

	U32x4 fixedPointPack(U64x3 unpacked) {
		return fixedPointPackedCreate((U32x3) unpacked, (U32x3) (unpacked >> 32));
	}

	U64x3 fixedPointAdd(U64x3 a, U64x3 b) { return (a + b) & fixedPointMask; }
	U64x3 fixedPointSub(U64x3 a, U64x3 b) { return (a - b) & fixedPointMask; }

	F32x3 fixedPointToFloat(U64x3 value) {

		Boolx3 sign = (value >> 41) != 0;
		U64x3 magnitude = select(sign, (0 - value) & fixedPointMask, value);

		F32x3 f = fixedPointMagnitudeToFloat((U32x3) magnitude, (U32x3) (magnitude >> 32));
		return f * select(sign, -fixedPointMultiplier, fixedPointMultiplier);
	}

	//Truncates toward zero, like FP37f4_fromDouble; |v| has to be below 2^37.

	U64x3 fixedPointFromFloat(F32x3 v) {
		U64x3 res = (U64x3) (abs(v) * (1 << fixedPointFraction));
		return select(v < 0, (0 - res) & fixedPointMask, res);
	}

#endif

//Doubles

#ifdef __OXC_EXT_F64

	//The magnitude goes in as the low bits of 2^52's significand, which holds 42 bits exactly, rather than through a cast:
	// DXC's SPIR-V backend widens an integer to 64 bits before converting it to a double, which would need I64.

	F64x3 fixedPointToDouble(U32x4 packed) {
		U32x3 low, high;
		Boolx3 sign = fixedPointPackedMagnitude(packed, low, high);
		F64x3 magnitude = asdouble(low, 0x43300000 | high) - 4503599627370496.0;
		return magnitude * select(sign, -(F64) fixedPointMultiplier, (F64) fixedPointMultiplier);
	}

	//The doubles don't wrap; a result stays exact while it fits in 53 bits of 1/16th cm.

	F64x3 fixedPointAdd(F64x3 a, F64x3 b) { return a + b; }
	F64x3 fixedPointSub(F64x3 a, F64x3 b) { return a - b; }
	F32x3 fixedPointToFloat(F64x3 value) { return (F32x3) value; }

#endif
