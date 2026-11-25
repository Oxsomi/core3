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

//types/math/pack.h

#pragma once
#include "types/math/flp.h"
#include "types/math/vec4i.h"
#include "types/math/vec4f.h"
#include "types/math/vec4f_swizzle.h"
#include "types/math/vec4i_swizzle.h"

#ifdef __cplusplus
	extern "C" {
#endif

//UF21x3

//Three UF21 in the 64 bits of an RG32u texel: x in bits 0..20, y in 21..41, z in 42..62, bit 63 spare.
//F16's 10 bit mantissa cannot hold a progressive mean, since the downward corrections round away under half an ulp.
//Round to nearest with ties to even, preserving subnormals, infinity and quiet NaNs.
//Negative inputs, including negative NaNs, clamp to zero.

//F32_castUF21 and UF21_castF32 on every lane at once, with the same bits.
//Below 2^-30, UF21's smallest normal, 2^-22 is added: the sum's ulp is UF21's subnormal spacing, so the F32 adder rounds
// onto it and the sum's low bits are the subnormal.

static inline I32x4 I32x4_packUF21(F32x4 v) {

	const I32x4 u = I32x4_bitsF32x4(v);
	const I32x4 shifted = I32x4_rsh32(u, 8);
	const I32x4 dropped = I32x4_and(u, I32x4_xxxx4(0xFF));

	const I32x4 roundUp = I32x4_or(
		I32x4_gt(dropped, I32x4_xxxx4(0x80)),
		I32x4_and(I32x4_eqMask(dropped, I32x4_xxxx4(0x80)), I32x4_and(shifted, I32x4_one()))
	);

	const I32x4 inf = I32x4_xxxx4(0x1F8000);
	const I32x4 normal = I32x4_min(I32x4_add(I32x4_sub(shifted, I32x4_xxxx4(96 << 15)), roundUp), inf);

	const F32x4 subnormalBias = F32x4_xxxx4(0x1p-22f);
	const I32x4 subnormal = I32x4_sub(I32x4_bitsF32x4(F32x4_add(v, subnormalBias)), I32x4_bitsF32x4(subnormalBias));

	//A NaN is made quiet, so one whose payload sat in the dropped byte stays a NaN

	const I32x4 quiet = I32x4_and(I32x4_neqMask(I32x4_and(u, I32x4_xxxx4(0x7FFFFF)), I32x4_zero()), I32x4_xxxx4(0x4000));
	const I32x4 special = I32x4_or(I32x4_or(inf, quiet), I32x4_and(shifted, I32x4_xxxx4(0x7FFF)));

	//The infinity and NaN test is u >= 0x7F800000, written strictly since SSE has no native geq

	const I32x4 magnitude = I32x4_selectMask(
		I32x4_gtMask(u, I32x4_xxxx4(0x7F7FFFFF)), special,
		I32x4_selectMask(I32x4_ltMask(u, I32x4_xxxx4(97 << 23)), subnormal, normal)
	);

	//A set sign bit makes the lane a negative I32, and a negative input clamps to zero

	return I32x4_andnot(I32x4_ltMask(u, I32x4_zero()), magnitude);
}

//Every lane holds a UF21 in its low 21 bits and nothing above them.

static inline F32x4 F32x4_unpackUF21(I32x4 packed) {

	const I32x4 mantissa = I32x4_and(packed, I32x4_xxxx4(0x7FFF));

	const I32x4 normal = I32x4_add(I32x4_mul(packed, I32x4_xxxx4(1 << 8)), I32x4_xxxx4(96 << 23));
	const I32x4 subnormal = I32x4_bitsF32x4(F32x4_mul(F32x4_fromI32x4(mantissa), F32x4_xxxx4(0x1p-45f)));

	const I32x4 quiet = I32x4_and(I32x4_neqMask(mantissa, I32x4_zero()), I32x4_xxxx4(0x400000));
	const I32x4 payload = I32x4_mul(mantissa, I32x4_xxxx4(1 << 8));
	const I32x4 special = I32x4_or(I32x4_or(I32x4_xxxx4(0x7F800000), quiet), payload);

	//Infinity and NaN are packed >= 0x1F8000, written strictly as in I32x4_packUF21

	return F32x4_bitsI32x4(I32x4_selectMask(
		I32x4_gtMask(packed, I32x4_xxxx4(0x1F7FFF)), special,
		I32x4_selectMask(I32x4_ltMask(packed, I32x4_xxxx4(0x8000)), subnormal, normal)
	));
}

static inline U64 U64_packF21x3(F32x4 v) {
	const I32x4 p = I32x4_packUF21(v);
	return (U64) (U32) I32x4_x(p) | ((U64) (U32) I32x4_y(p) << 21) | ((U64) (U32) I32x4_z(p) << 42);
}

static inline F32x4 F32x4_unpackF21x3(U64 packed) {
	return F32x4_unpackUF21(I32x4_create3(
		(I32) (packed & 0x1FFFFF), (I32) ((packed >> 21) & 0x1FFFFF), (I32) ((packed >> 42) & 0x1FFFFF)
	));
}

//A UF21 that rounds up with a probability equal to the dropped fraction, so the expected value of the unpacked result is the
// input and an accumulator updated with it does not drift.
//The random bits are the caller's, one U32 per channel, so the HLSL packF21Stochastic gives the same result.
//The dropped value is compared with as many bits as it has, taken from the top. A channel below 2^-53 packs zero.
//Negative inputs clamp to zero, and infinities and NaNs pack as in F32_castUF21.

static inline U32 U32_packUF21Stochastic(F32 v, U32 bits) {

	const U32 u = U32_fromF32Bits(v);

	if(u >> 31)
		return 0;

	const U32 exponent = (u >> 23) & 0xFF, mantissa = u & 0x7FFFFF;

	if(exponent == 255)
		return (63 << 15) | (mantissa ? (mantissa >> 8) | (1 << 14) : 0);

	const I32 e = (I32) exponent - 96;

	if(e <= 0) {

		const U32 shift = (U32) (9 - e);

		if(shift > 31)
			return 0;

		const U32 significand = mantissa | 0x800000;
		const U32 discarded = significand & ((1u << shift) - 1);

		return (significand >> shift) + ((bits >> (32 - shift)) < discarded);
	}

	if(e >= 63)
		return 63 << 15;

	return ((U32) e << 15) + (mantissa >> 8) + ((bits >> 24) < (mantissa & 0xFF));
}

//The lanes x, y and z of bits are the three channels' random words.

static inline U64 U64_packF21x3Stochastic(F32x4 v, I32x4 bits) {

	const U64 x = U32_packUF21Stochastic(F32x4_x(v), (U32) I32x4_x(bits));
	const U64 y = U32_packUF21Stochastic(F32x4_y(v), (U32) I32x4_y(bits));
	const U64 z = U32_packUF21Stochastic(F32x4_z(v), (U32) I32x4_z(bits));

	return x | (y << 21) | (z << 42);
}

//RGB9E5

//DXGI_FORMAT_R9G9B9E5_SHAREDEXP: r | g<<9 | b<<18 | (e+15)<<27, scale 2^(e-24).
//Channels far apart lose the dim ones, since they all pay for the brightest one's exponent.
//Written out rather than approximated, since the shader reads it back through unpackRGB9E5 and a disagreement would be a bias.
//Both powers of two are built from their exponent bits, which is exact, as they are always normal floats.
//A NaN channel packs as zero.

static inline U32 U32_packRGB9E5(F32x4 v) {

	const F32 maxV = (511.0f / 512) * 65536;               //((2^9-1)/2^9) * 2^(31-15)

	const F32x4 c = F32x4_clamp(v, F32x4_zero(), F32x4_xxxx4(maxV));
	const F32 maxC = F32_max(F32x4_x(c), F32_max(F32x4_y(c), F32x4_z(c)));

	//Lifts maxC so log2 stays defined and holds e at the lowest the field stores, as the HLSL packRGB9E5 does.

	I32 e = (I32) F32_max(F32_floor(F32_log2(F32_max(maxC, 0x1p-16f))) + 1, -15);

	F32 denom = F32_fromU32Bits((U32) (e - 9 + 127) << 23);

	//A mantissa that rounds up to 2^9 needs one more exponent step, so re-derive once

	if ((I32) F32_floor(maxC / denom + 0.5f) >= 512) {
		denom *= 2;
		++e;
	}

	//Every mantissa is below 2^9, so a multiply into its field and a sum is the or

	const F32x4 m = F32x4_floor(F32x4_add(F32x4_div(c, F32x4_xxxx4(denom)), F32x4_xxxx4(0.5f)));
	const I32x4 fields = I32x4_mul(I32x4_fromF32x4(m), I32x4_create3(1, 1 << 9, 1 << 18));

	return (U32) I32x4_reduce(fields) | ((U32) (e + 15) << 27);
}

//The power of two that moves each mantissa down is folded into the scale, so each channel is the shader's single exact product.

static inline F32x4 F32x4_unpackRGB9E5(U32 packed) {

	const F32 scale = F32_fromU32Bits(((packed >> 27) + (127 - 15 - 9)) << 23);
	const I32x4 fields = I32x4_and(I32x4_xxxx4((I32) packed), I32x4_create3(0x1FF, 0x1FF << 9, 0x1FF << 18));

	return F32x4_mul(F32x4_fromI32x4(fields), F32x4_mul(F32x4_create3(1, 0x1p-9f, 0x1p-18f), F32x4_xxxx4(scale)));
}

//RGB10A2

//DXGI_FORMAT_R10G10B10A2_UNORM: r | g<<10 | b<<20 | a<<30.
//Saturated to [0, 1] with NaN as zero and rounded to nearest. 0 and 1 are exact.
//A channel times its scale plus a half floors the same whether or not a fused multiply add contracts them.
//The unpack divides, which a GPU does to within 2.5 ulp, so the HLSL unpackRGB10A2 agrees with it to 3 ulp.

static inline U32 U32_packRGB10A2(F32x4 v) {

	const F32x4 scaled = F32x4_mul(F32x4_saturate(v), F32x4_create4(1023, 1023, 1023, 3));
	const I32x4 q = I32x4_fromF32x4(F32x4_floor(F32x4_add(scaled, F32x4_xxxx4(0.5f))));

	//The fields don't overlap, so a multiply into place and a sum is the or

	return (U32) I32x4_reduce(I32x4_mul(q, I32x4_create4(1, 1 << 10, 1 << 20, 1 << 30)));
}

static inline F32x4 F32x4_unpackRGB10A2(U32 packed) {

	const I32x4 masks = I32x4_create4(0x3FF, 0x3FF << 10, 0x3FF << 20, (I32) (3u << 30));
	const F32x4 fields = F32x4_fromI32x4Unsigned(I32x4_and(I32x4_xxxx4((I32) packed), masks));

	return F32x4_div(
		F32x4_mul(fields, F32x4_create4(1, 0x1p-10f, 0x1p-20f, 0x1p-30f)), F32x4_create4(1023, 1023, 1023, 3)
	);
}

//Unorm8

//Four unorm8 channels as x | y<<8 | z<<16 | w<<24, saturated to [0, 1] with NaN as zero and rounded to nearest, a tie up.
//Not F32x4_rgb8Pack, which truncates and orders the bytes as a color.
//The unpack divides, which a GPU does to within 2.5 ulp, so the HLSL unpackUnorm4x8 agrees with it to 3 ulp.

static inline U32 U32_packUnorm4x8(F32x4 v) {

	const F32x4 scaled = F32x4_mul(F32x4_saturate(v), F32x4_xxxx4(255));
	const I32x4 q = I32x4_fromF32x4(F32x4_floor(F32x4_add(scaled, F32x4_xxxx4(0.5f))));

	return (U32) I32x4_reduce(I32x4_mul(q, I32x4_create4(1, 1 << 8, 1 << 16, 1 << 24)));
}

static inline F32x4 F32x4_unpackUnorm4x8(U32 packed) {

	const I32x4 masks = I32x4_create4(0xFF, 0xFF << 8, 0xFF << 16, (I32) (0xFFu << 24));
	const F32x4 fields = F32x4_fromI32x4Unsigned(I32x4_and(I32x4_xxxx4((I32) packed), masks));

	return F32x4_div(F32x4_mul(fields, F32x4_create4(1, 0x1p-8f, 0x1p-16f, 0x1p-24f)), F32x4_xxxx4(255));
}

//Octahedral

//The packers divide by the L1 norm, which a GPU does to within 2.5 ulp, so the HLSL packers may land a tie one code off.
//The unpackers agree with the HLSL ones to 4 * 2^-23 absolute per component, since a small folded axis is a difference of
// nearly equal numbers.

//Round to nearest with ties to even, matching HLSL round() and F32x4_round, for a value that fits an I32.

static inline I32 I32_packRoundEven(F32 value) {

	const F32 lower = F32_floor(value);
	const F32 fraction = value - lower;
	const I32 integer = (I32) lower;

	return integer + (fraction > 0.5f || (fraction == 0.5f && (integer & 1)));
}

//The fold that maps the lower hemisphere onto the square's corners, and back, with zero counting as positive.

static inline F32x4 F32x4_foldOct(F32x4 e) {
	const F32x4 sign = F32x4_select(F32x4_geq(e, F32x4_zero()), F32x4_one(), F32x4_negOne());
	return F32x4_mul(F32x4_sub(F32x4_one(), F32x4_abs(F32x4_yxzw(e))), sign);
}

//The axes of n in x and y: n over its L1 norm, folded where z is negative, clamped to [-1, 1].
//An axis that comes out NaN (n zero, infinite or NaN) is zero, so such a direction packs as +z.
//It is selected to zero before the clamp, which alone would give it a bound or leave it to the integer conversion.

static inline F32x4 F32x4_octAxes(F32x4 n) {

	const F32 sum = F32x4_reduce(F32x4_trunc3(F32x4_abs(n)));     //(|x| + |y|) + |z| on every backend

	F32x4 e = F32x4_div(n, F32x4_xxxx4(sum));

	if(F32x4_z(n) < 0)
		e = F32x4_foldOct(e);

	return F32x4_select(F32x4_neqExact(e, e), F32x4_zero(), F32x4_clamp(e, F32x4_negOne(), F32x4_one()));
}

//The axes scaled to snorm, rounded to nearest with ties to even like HLSL round(), and biased into an unsigned field of the
// given bits, x low.

static inline U32 U32_packOct(F32x4 n, F32 scale, I32 bias, U8 bits) {

	const F32x4 c = F32x4_round(F32x4_mul(F32x4_octAxes(n), F32x4_xxxx4(scale)));
	const I32x4 q = I32x4_add(I32x4_fromF32x4(c), I32x4_xxxx4(bias));

	return (U32) I32x4_x(q) | ((U32) I32x4_y(q) << bits);
}

//The direction before it is normalized: the fields unbiased and scaled back, z the rest of the L1 norm, unfolded where z < 0.

static inline F32x4 F32x4_unfoldOct(I32x4 fields, I32 bias, F32 scale) {

	const F32x4 e = F32x4_div(F32x4_fromI32x4(I32x4_sub(fields, I32x4_xxxx4(bias))), F32x4_xxxx4(scale));
	const F32x4 a = F32x4_abs(e);
	const F32 z = 1 - F32x4_x(a) - F32x4_y(a);

	return F32x4_setZCopy(F32x4_trunc2(z < 0 ? F32x4_foldOct(e) : e), z);
}

//Oct12

//A unit vector as a 12 bit octahedral, 6 bits an axis in the low 12 bits, the top 20 left zero for the caller.
//Worst case 3.9 degrees. -1, 0 and 1 land exactly, so an axis aligned direction survives untouched.

static inline U32 U32_packOct12(F32x4 n) { return U32_packOct(n, 31, 32, 6); }

static inline F32x4 F32x4_unpackOct12(U32 packed) {
	const I32x4 fields = I32x4_create2((I32) (packed & 0x3F), (I32) ((packed >> 6) & 0x3F));
	return F32x4_normalize3(F32x4_unfoldOct(fields, 32, 31));
}

//Oct18

//A unit vector as an 18 bit octahedral, 9 bits an axis in the low 18 bits, the top 14 left zero for the caller.
//Its error is uniform over the sphere, worst case 0.48 degrees, so too coarse for shading, but plenty for deciding which side
// of a surface a ray is on.
//The snorm per axis is symmetric, so -1, 0 and 1 land exactly and an axis aligned face normal survives untouched.

static inline U32 U32_packOct18(F32x4 n) { return U32_packOct(n, 255, 256, 9); }

static inline F32x4 F32x4_unpackOct18(U32 packed) {
	const I32x4 fields = I32x4_create2((I32) (packed & 0x1FF), (I32) ((packed >> 9) & 0x1FF));
	return F32x4_normalize3(F32x4_unfoldOct(fields, 256, 255));
}

//Oct32

//A unit vector as two snorm16 octahedral axes, x | y<<16, each biased by 32768 so the word is unsigned.
//About 0.005 degrees, which no lobe can tell from exact, so fit for a shading normal.

static inline U32 U32_packOct32(F32x4 n) { return U32_packOct(n, 32767, 32768, 16); }

static inline F32x4 F32x4_unpackOct32(U32 packed) {
	const I32x4 fields = I32x4_create2((I32) (packed & 0xFFFF), (I32) (packed >> 16));
	return F32x4_normalize3(F32x4_unfoldOct(fields, 32768, 32767));
}

//OctUnorm16

//The axes of Oct32 as two floats in [0, 1], in x and y, for an R16G16_UNORM target whose conversion quantizes them.
//The map 32767 / 65535 * e + 32768 / 65535 puts e = 0 on 32768 / 65535, so zero stays exact.
//A float within 0.005 of a rounding boundary may land on either neighbour on another device, so the stored fields are Oct32's
// to within 1.
//Either side may fuse the multiply and the add, so this and the HLSL packOctUnorm16 agree with the map to 2^-23.
//The unpack rounds what a texel load returns back onto the fields, so it is Oct32's unpack of them.

static inline F32x4 F32x4_packOctUnorm16(F32x4 n) {
	const F32x4 axes = F32x4_octAxes(n);
	return F32x4_trunc2(F32x4_add(F32x4_mul(axes, F32x4_xxxx4(0.499992371f)), F32x4_xxxx4(0.500007629f)));
}

static inline F32x4 F32x4_unpackOctUnorm16(F32x4 uv) {
	const I32x4 fields = I32x4_fromF32x4(F32x4_round(F32x4_mul(uv, F32x4_xxxx4(65535))));
	return F32x4_normalize3(F32x4_unfoldOct(fields, 32768, 32767));
}

//Normal17

//A unit vector as 8 bits an axis and the sign of z: x | y<<8 | (z < 0)<<16.
//The axes are n * 0.5 + 0.5 saturated, a NaN as zero, scaled by 255 and rounded to nearest with ties to even.
//Up to 6 degrees near the equator and under 0.7 degrees from |z| 0.5 up, so not for shading: Oct18 is better for one more bit.
//The unpack divides and takes a square root that cancels where z is near 0, so the HLSL unpackNormal17 agrees with it to
// 4 * 2^-23 on x and y, and on z once squared to 8 * 2^-23.

static inline U32 U32_packNormal17(F32x4 n) {

	const F32x4 unit = F32x4_saturate(F32x4_add(F32x4_mul(n, F32x4_xxxx4(0.5f)), F32x4_xxxx4(0.5f)));
	const I32x4 q = I32x4_fromF32x4(F32x4_round(F32x4_mul(unit, F32x4_xxxx4(255))));

	return (U32) I32x4_x(q) | ((U32) I32x4_y(q) << 8) | (F32x4_z(n) < 0 ? 1u << 16 : 0);
}

//Clamped before the square root: the 8-bit quantisation can push x^2 + y^2 just past 1.

static inline F32x4 F32x4_unpackNormal17(U32 packed) {

	const F32x4 fields = F32x4_create2((F32) (packed & 0xFF), (F32) ((packed >> 8) & 0xFF));
	const F32x4 xy = F32x4_sub(F32x4_mul(F32x4_div(fields, F32x4_xxxx4(255)), F32x4_xxxx4(2)), F32x4_xxxx4(1));
	const F32 z = F32_sqrt(F32_saturate(1 - F32x4_dot2(xy, xy)));

	return F32x4_setZCopy(F32x4_trunc2(xy), (packed >> 16) & 1 ? -z : z);
}

//F16x2

//Two halves in one word, x low.
//This rounds to nearest with ties to even and keeps subnormal halves and infinity. A GPU's f32tof16 may round toward zero,
// clamp to the largest finite half where this gives infinity and flush a subnormal half to zero, so the HLSL packF16 and
// packF16x2 agree with it to one code per half, or zero where this gives a subnormal one.
//A NaN packs to a NaN, whose payload is the GPU's to choose.

static inline U32 U32_packF16x2(F32 x, F32 y) {
	return (U32) F32_castF16(x) | ((U32) F32_castF16(y) << 16);
}

#ifdef __cplusplus
	}
#endif
