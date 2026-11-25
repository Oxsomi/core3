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

//types/math/fixed_point_pack.h

#pragma once
#include "types/base/fixed_point.h"
#include "types/math/vec4i.h"
#include "types/math/vec4f.h"
#include "types/math/vec4f_swizzle.h"
#include "types/math/vec4i_swizzle.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Fixed point positions

//Three FP37f4 in a U32x4, each as 42 bit two's complement: the low 32 bits of x, y and z in the first three words,
// and their high 10 bits at bits 0, 10 and 20 of the fourth.
//This is the packed form the HLSL fixed point positions read and write.
//Each low half has a word of its own, so a shader adds or subtracts with one carry per component.
//
//Fixed point rather than F32 because a POSITION wants uniform absolute precision, where F32's is proportional to magnitude.
//
//The intended use is a world REBASED against a moving anchor: the fixed point value is the truth and the
// instance's F32 transform is derived from it.
//The scale and a whole-unit anchor step are powers of two, so subtraction is exact in F32 and traversal is bit identical
// across a rebase.

//Packs the low 42 bits of each component, which is how arithmetic on the packed form wraps.

static inline I32x4 I32x4_packFP37f4x3Wrap(U64 x, U64 y, U64 z) {

	const U32 high =
		((U32) (x >> 32) & 0x3FF) | (((U32) (y >> 32) & 0x3FF) << 10) | (((U32) (z >> 32) & 0x3FF) << 20);

	return I32x4_create4((I32) (U32) x, (I32) (U32) y, (I32) (U32) z, (I32) high);
}

static inline Bool I32x4_packFP37f4x3(I32x4 *dst, FP37f4 x, FP37f4 y, FP37f4 z) {

	const I64 lo = -((I64) 1 << 41), hi = ((I64) 1 << 41) - 1;

	if (!dst || x < lo || x > hi || y < lo || y > hi || z < lo || z > hi)
		return false;                                      //Returns false on invalid

	*dst = I32x4_packFP37f4x3Wrap((U64) x, (U64) y, (U64) z);
	return true;
}

static inline FP37f4 I32x4_unpackFP37f4x3(I32x4 packed, U8 off) {

	if (off >= 3)
		return 0;

	const U64 high = ((U32) I32x4_w(packed) >> (10 * off)) & 0x3FF;
	const U64 v = (high << 32) | (U32) I32x4_get(packed, off);

	//Sign extend from the 42nd bit: the field is two's complement in 42 bits, not in 64.

	return (FP37f4)((v ^ ((U64) 1 << 41)) - ((U64) 1 << 41));
}

//The arithmetic and conversions the HLSL fixed point positions run on the packed form, with the same bits as its results.
//Addition and subtraction wrap at 42 bits.
//
//The low words add or subtract as lanes, and each one's carry or borrow is an unsigned compare.
//The three high fields add or subtract inside the fourth word.
//Each field's top bit is set aside so the carry can't reach the next field, and is put back as the xor of the operands'
// top bits.

//Bits 0, 10 and 20 set for x, y and z where a's word is below b's as unsigned.
//That is a carry for a sum and a borrow for a difference.

static inline U32 U32_carriesFP37f4x3(I32x4 a, I32x4 b) {
	return (U32) I32x4_reduce(I32x4_and(I32x4_ltUnsignedMask(a, b), I32x4_create3(1, 1 << 10, 1 << 20)));
}

//The two's complement of each lane's 42 bits, as halves, where negative is all ones, as fixedPointNegateHalves does.
//The high field comes back masked to its 10 bits.

static inline void I32x4_negateHalvesFP37f4x3(I32x4 negative, I32x4 *low, I32x4 *high) {

	const I32x4 borrow = I32x4_and(negative, I32x4_eqMask(*low, I32x4_zero()));

	*high = I32x4_and(I32x4_sub(I32x4_xor(*high, negative), borrow), I32x4_xxxx4(0x3FF));
	*low = I32x4_sub(I32x4_xor(*low, negative), negative);
}

static inline I32x4 I32x4_addFP37f4x3(I32x4 a, I32x4 b) {

	const U32 low9 = 0x1FF | (0x1FF << 10) | (0x1FF << 20), top = 0x200 | (0x200 << 10) | (0x200 << 20);
	const U32 ha = (U32) I32x4_w(a), hb = (U32) I32x4_w(b);

	const I32x4 low = I32x4_add(a, b);
	const U32 high = ((ha & low9) + (hb & low9) + U32_carriesFP37f4x3(low, a)) ^ ((ha ^ hb) & top);

	return I32x4_setWCopy(low, (I32) high);
}

static inline I32x4 I32x4_subFP37f4x3(I32x4 a, I32x4 b) {

	const U32 low9 = 0x1FF | (0x1FF << 10) | (0x1FF << 20), top = 0x200 | (0x200 << 10) | (0x200 << 20);
	const U32 ha = (U32) I32x4_w(a), hb = (U32) I32x4_w(b);

	const I32x4 low = I32x4_sub(a, b);
	const U32 high = (((ha & low9) | top) - (hb & low9) - U32_carriesFP37f4x3(a, b)) ^ ((ha ^ ~hb) & top);

	return I32x4_setWCopy(low, (I32) high);
}

//To cm in x, y and z, with w 0.
//The magnitude's low 32 bits and the bits above them are converted on their own and then added, as fixedPointToFloat
// does, which can be one ulp off converting the value once.
//The high fields are cut from the scalar w word, since 32 bit lanes have no shift by a different amount per lane.

static inline F32x4 F32x4_unpackFP37f4x3(I32x4 packed) {

	const U32 w = (U32) I32x4_w(packed);
	I32x4 high = I32x4_create3((I32) (w & 0x3FF), (I32) ((w >> 10) & 0x3FF), (I32) ((w >> 20) & 0x3FF));

	const I32x4 negative = I32x4_gtMask(high, I32x4_xxxx4(0x1FF));      //All ones where bit 41 is set
	I32x4 low = packed;

	I32x4_negateHalvesFP37f4x3(negative, &low, &high);

	const F32x4 f = F32x4_add(
		F32x4_mul(F32x4_fromI32x4(high), F32x4_xxxx4(4294967296.f)), F32x4_fromI32x4Unsigned(low)
	);

	const I32x4 sign = I32x4_and(negative, I32x4_xxxx4((I32) 0x80000000u));
	const F32x4 cm = F32x4_bitsI32x4(I32x4_xor(I32x4_bitsF32x4(F32x4_mul(f, F32x4_xxxx4(1.f / 16))), sign));

	return F32x4_trunc3(cm);
}

//From cm in x, y and z, truncated toward zero like fixedPointPackedFromFloat, whose steps this follows.
//Returns false when a component isn't below 2^37 cm either way, NaN included, which the format can't hold.
//The magnitude's bits compare like the float does, with every NaN above infinity, so one unsigned compare is the range test.
//The sign is the float's sign bit, which also flags -0, whose halves negate to zero.
//The three high fields are placed in w through scalars, as 32 bit lanes have no shift by a different amount per lane.

static inline Bool I32x4_packFP37f4x3F32(I32x4 *dst, F32x4 v) {

	if(!dst)
		return false;

	const F32x4 magnitude = F32x4_abs(F32x4_trunc3(v));

	if(I32x4_reduce(I32x4_geqUnsignedMask(I32x4_bitsF32x4(magnitude), I32x4_xxxx4(0x52000000))))      //2^37's bits
		return false;

	const F32x4 scaled = F32x4_mul(magnitude, F32x4_xxxx4(16));

	I32x4 high = I32x4_fromF32x4Unsigned(F32x4_mul(scaled, F32x4_xxxx4(0x1p-32f)));

	I32x4 low = I32x4_fromF32x4Unsigned(
		F32x4_sub(scaled, F32x4_mul(F32x4_fromI32x4(high), F32x4_xxxx4(0x1p32f)))
	);

	I32x4_negateHalvesFP37f4x3(I32x4_ltMask(I32x4_bitsF32x4(v), I32x4_zero()), &low, &high);

	const U32 fields = (U32) I32x4_x(high) | ((U32) I32x4_y(high) << 10) | ((U32) I32x4_z(high) << 20);

	*dst = I32x4_setWCopy(low, (I32) fields);
	return true;
}

#ifdef __cplusplus
	}
#endif
