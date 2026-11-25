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

//shader_compiler/shaders/pack.hlsli
//
//Narrow float and normal packing, for the places a value has to survive a trip through storage it does not fit:
// a ray payload, a G-buffer texel, an accumulator.
//Everything here is plain 32-bit math, so none of it needs 16BitTypes.
//
//packF21 and packF21x3 round to nearest even, since a truncating pack of a running mean drifts: what rounds away is the
// small corrections while the rare large ones still land.
//The oct and normal packers use round(), also to even. packUnorm4x8, packRGB10A2 and packRGB9E5 round a tie up, and
// packF16 and packF16x2 take the GPU's own rounding.

#pragma once
#include "@types.hlsli"

//---------------------------------------------------------------- F16

//Upcast/downcast without 16BitTypes:
// f32tof16/f16tof32 are U32-in, U32-out intrinsics, so the half only ever exists as bits.
//Use these when a struct field must stay a U32.
//f32tof16 rounds as the GPU does: U32_packF16x2 states how far that strays from round to nearest.

F32 unpackF16(U32 v)            { return f16tof32(v & 0xFFFF); }
U32 packF16(F32 v)              { return f32tof16(v); }

F32x2 unpackF16x2(U32 v)        { return F32x2(f16tof32(v & 0xFFFF), f16tof32(v >> 16)); }
U32 packF16x2(F32x2 v)          { return f32tof16(v.x) | (f32tof16(v.y) << 16); }

//---------------------------------------------------------------- unorm8

//Four unorm8 channels as x | y<<8 | z<<16 | w<<24, the byte order an RGBA8 texel is laid out in.
//Out of range channels SATURATE rather than wrap: every format this packs into clamps, and a wrap would put
// an overshoot at the opposite end of the range instead of at the end it overshot.
//The lanes are summed with a dot against ones rather than or'd together, since the shifts leave them disjoint
// and the vector form keeps all four in one operation.

U32 packUnorm4x8(F32x4 v) {
	return dot(U32x4(saturate(v) * 255 + 0.5) << U32x4(0, 8, 16, 24), 1.xxxx);
}

F32x4 unpackUnorm4x8(U32 p) {
	return F32x4((p.xxxx >> U32x4(0, 8, 16, 24)) & 0xFF) / 255;
}

//---------------------------------------------------------------- F21, unsigned

//21 bits:
// 6 exponent (bias 31), 15 mantissa, NO sign.
//Three fit in a U64 with one bit spare, which is what an RG32u accumulator wants.
//The exponent spans 2^-30..2^32, wider than F16 both ways,
// so neither an emissive value nor a deep-shadow one leaves the range.
//Matches EFloatType_UF21 on the CPU side, including subnormals, infinity and quiet NaNs.
//Negative inputs, including negative NaNs, clamp to zero; finite inputs round to nearest with ties to even.
//
//F16 is not an alternative here:
// its 10-bit mantissa cannot hold a progressive mean.
//Once the increment falls under half an ulp the downward corrections round away while the upward ones still land,
// and a non-negative heavy-tailed signal then drifts UP by tens of percent.

static const U32 F21_MANT = 15, F21_BIAS = 31, F21_EXP_MAX = 63;
static const U32 F21_DROP = 23 - F21_MANT;        //Mantissa bits an F32 has beyond an F21

U32 packF21(F32 v) {

	const U32 u = asuint(v);

	if(u >> 31)
		return 0;

	const U32 exponent = (u >> 23) & 0xFF, mantissa = u & 0x7FFFFF;

	if(exponent == 255)
		return (F21_EXP_MAX << F21_MANT) | (mantissa ? (mantissa >> F21_DROP) | (1u << (F21_MANT - 1)) : 0);

	const I32 e = asint(exponent) - asint(127 - F21_BIAS);

	if(e <= 0) {

		const U32 shift = asuint(asint(F21_DROP + 1) - e);

		if(shift > 24)
			return 0;

		const U32 significand = mantissa | 0x800000;
		const U32 half = 1u << (shift - 1);
		const U32 discarded = significand & ((half << 1) - 1);
		const U32 rounded = significand >> shift;

		return rounded + U32(discarded > half || (discarded == half && (rounded & 1)));
	}

	if(e >= asint(F21_EXP_MAX))
		return F21_EXP_MAX << F21_MANT;

	const U32 rounding = (1u << (F21_DROP - 1)) - 1 + ((mantissa >> F21_DROP) & 1);        //Ties to even
	return (asuint(e) << F21_MANT) + ((mantissa + rounding) >> F21_DROP);
}

F32 unpackF21(U32 p) {

	const U32 e = (p >> F21_MANT) & F21_EXP_MAX, mantissa = p & ((1u << F21_MANT) - 1);

	if(!e) {

		if(!mantissa)
			return 0;

		//A subnormal is mantissa * 2^(1 - F21_BIAS - F21_MANT), so its highest bit decides the F32 exponent

		const U32 highest = firstbithigh(mantissa);

		return asfloat(
			((highest + 127 + 1 - F21_BIAS - F21_MANT) << 23) | ((mantissa << (23 - highest)) & 0x7FFFFF)
		);
	}

	if(e == F21_EXP_MAX)
		return asfloat(0x7F800000 | (mantissa << F21_DROP) | (mantissa ? 0x400000 : 0));

	return asfloat(((e - F21_BIAS + 127) << 23) | (mantissa << F21_DROP));
}

//Three F21 in the 64 bits of an RG32u texel:
// x in w0[0:20], y across w0[21:31] and w1[0:9], z in w1[10:30].
//Bit 63 is free.

U32x2 packF21x3(F32x3 v) {
	const U32 x = packF21(v.r), y = packF21(v.g), z = packF21(v.b);
	return U32x2(x | (y << 21), (y >> 11) | (z << 10));
}

F32x3 unpackF21x3(U32x2 v) {
	return F32x3(
		unpackF21(v.x & 0x1FFFFF),
		unpackF21(((v.x >> 21) & 0x7FF) | ((v.y & 0x3FF) << 11)),
		unpackF21((v.y >> 10) & 0x1FFFFF)
	);
}

//A packF21 that rounds up with a probability equal to the dropped fraction, from the top bits of the caller's random word, so
// an accumulator does not drift. Mirrors U32_packUF21Stochastic bit for bit, which states the rule.

U32 packF21Stochastic(F32 v, U32 bits) {

	const U32 u = asuint(v);

	if(u >> 31)
		return 0;

	const U32 exponent = (u >> 23) & 0xFF, mantissa = u & 0x7FFFFF;

	if(exponent == 255)
		return (F21_EXP_MAX << F21_MANT) | (mantissa ? (mantissa >> F21_DROP) | (1u << (F21_MANT - 1)) : 0);

	const I32 e = asint(exponent) - asint(127 - F21_BIAS);

	if(e <= 0) {

		const U32 shift = asuint(asint(F21_DROP + 1) - e);

		if(shift > 31)
			return 0;

		const U32 significand = mantissa | 0x800000;
		const U32 discarded = significand & ((1u << shift) - 1);

		return (significand >> shift) + U32((bits >> (32 - shift)) < discarded);
	}

	if(e >= asint(F21_EXP_MAX))
		return F21_EXP_MAX << F21_MANT;

	const U32 discarded = mantissa & ((1u << F21_DROP) - 1);
	return (asuint(e) << F21_MANT) + (mantissa >> F21_DROP) + U32((bits >> (32 - F21_DROP)) < discarded);
}

U32x2 packF21x3Stochastic(F32x3 v, U32x3 bits) {
	const U32 x = packF21Stochastic(v.r, bits.x), y = packF21Stochastic(v.g, bits.y), z = packF21Stochastic(v.b, bits.z);
	return U32x2(x | (y << 21), (y >> 11) | (z << 10));
}

//---------------------------------------------------------------- RGB9E5

//DXGI_FORMAT_R9G9B9E5_SHAREDEXP:
// three 9-bit mantissas over one 5-bit exponent. 32 bits for an HDR triple whose channels are within a few stops of
// each other, emission, irradiance, a probe.
//Channels far apart lose the dim ones, since they all pay for the brightest one's exponent.
//The powers of two are built from their exponent bits, as exp2 is not exact on every GPU.

static const F32 rgb9e5Max = (511.0 / 512) * 65536;      //((2^9-1)/2^9) * 2^(31-15)

U32 packRGB9E5(F32x3 v) {

	v = clamp(v, 0.xxx, rgb9e5Max.xxx);

	const F32 maxC = max(v.r, max(v.g, v.b));

	//log2(0) is undefined on SPIR-V, so maxC is lifted first, and the max on e holds -15 if a GPU's log2 lands below -16.
	I32 e = (I32) max(floor(log2(max(maxC, 1.0 / 65536))) + 1, -15);

	F32 denom = asfloat((U32) (e - 9 + 127) << 23);

	//A mantissa that rounds up to 2^9 needs one more exponent step, so re-derive once
	if((I32) floor(maxC / denom + 0.5) >= 512) {
		denom *= 2;
		++e;
	}

	const U32x3 m = (U32x3) floor(v / denom + 0.5.xxx);

	return m.r | (m.g << 9) | (m.b << 18) | ((U32) (e + 15) << 27);
}

F32x3 unpackRGB9E5(U32 p) {
	const F32 scale = asfloat(((p >> 27) + (127 - 15 - 9)) << 23);
	return F32x3(p & 0x1FF, (p >> 9) & 0x1FF, (p >> 18) & 0x1FF) * scale;
}

//---------------------------------------------------------------- RGB10A2

//DXGI_FORMAT_R10G10B10A2_UNORM: r | g<<10 | b<<20 | a<<30, unorm10 channels and a unorm2 alpha.
//Mirrors U32_packRGB10A2 in types/math/pack.h. 0 and 1 are exact.

U32 packRGB10A2(F32x4 v) {
	const U32x4 q = (U32x4) floor(saturate(v) * F32x4(1023, 1023, 1023, 3) + 0.5);
	return q.r | (q.g << 10) | (q.b << 20) | (q.a << 30);
}

F32x4 unpackRGB10A2(U32 p) {
	return F32x4((p.xxxx >> U32x4(0, 10, 20, 30)) & U32x4(0x3FF, 0x3FF, 0x3FF, 3)) / F32x4(1023, 1023, 1023, 3);
}

//---------------------------------------------------------------- octahedral

//A unit vector as two octahedral axes, packed as snorm of `scale` steps biased by `bias`, with everything above the two
// fields left to the caller. Mirrors U32_packOct and F32x4_unpackOct*.
//An axis that comes out NaN (n zero, infinite or NaN) is taken as zero, so such a direction packs as +z on every API,
// where clamp alone gives a NaN the lower bound on one and leaves it undefined on another.
//Snorm is symmetric on purpose: -1, 0 and 1 all land exactly, so an axis aligned direction survives untouched.

F32x2 octAxes(F32x3 n) {
	precise F32x2 p = n.xy / (abs(n.x) + abs(n.y) + abs(n.z));
	const F32x2 e = n.z >= 0 ? p : (1.xx - abs(p.yx)) * select(p >= 0, 1.xx, (-1).xx);
	return select(isnan(e), 0.xx, clamp(e, -1, 1));
}

U32 packOct(F32x3 n, F32 scale, I32 bias, U32 bits) {
	const U32x2 q = U32x2((I32x2) round(octAxes(n) * scale) + bias);
	return q.x | (q.y << bits);
}

//The axes unbiased and scaled back, with z the rest of the L1 norm and x and y unfolded where z is negative, normalized.

F32x3 unpackOct(I32x2 fields, I32 bias, F32 scale) {

	const F32x2 e = F32x2(fields - bias) / scale;
	F32x3 n = F32x3(e, 1 - abs(e.x) - abs(e.y));

	if(n.z < 0)
		n.xy = (1.xx - abs(n.yx)) * select(n.xy >= 0, 1.xx, (-1).xx);

	return normalize(n);
}

//oct12: worst case 3.9 degrees.

U32 packOct12(F32x3 n)          { return packOct(n, 31, 32, 6); }
F32x3 unpackOct12(U32 v)        { return unpackOct(I32x2(v & 0x3F, (v >> 6) & 0x3F), 32, 31); }

//oct18: the top 14 bits are left to the caller.
//It is the geometric normal a hit loads instead of three positions and a cross product, which only has to decide which
// side of a surface a ray is on. Worst case 0.48 degrees.

U32 packOct18(F32x3 n)          { return packOct(n, 255, 256, 9); }
F32x3 unpackOct18(U32 v)        { return unpackOct(I32x2(v & 0x1FF, (v >> 9) & 0x1FF), 256, 255); }

//oct32: two snorm16 axes, x | y<<16, each biased by 32768. About 0.005 degrees.

U32 packOct32(F32x3 n)          { return packOct(n, 32767, 32768, 16); }
F32x3 unpackOct32(U32 v)        { return unpackOct(I32x2(v & 0xFFFF, v >> 16), 32768, 32767); }

//oct unorm16: the axes of oct32 as two floats in [0, 1] for an R16G16_UNORM target, whose conversion quantizes them.
//The map puts e = 0 on 32768 / 65535, so zero stays exact and the stored fields are oct32's to within 1.
//The decode rounds what a load of the texel returns back onto the fields. Mirrors F32x4_packOctUnorm16.

F32x2 packOctUnorm16(F32x3 n)   { return octAxes(n) * 0.499992371 + 0.500007629; }

F32x3 unpackOctUnorm16(F32x2 v) {
	const I32x2 fields = (I32x2) round(v * 65535);
	return unpackOct(fields, 32768, 32767);
}

//---------------------------------------------------------------- normals

//17 bits:
// 8:8 for x/y plus one sign bit for the reconstructed z. Coarse for SHADING, up to 6 degrees near the equator,
// but exact enough for what a geometric normal is used for, which is deciding which side of a surface a ray starts on.
//Prefer octahedral for a shading normal at the same bit count.

U32 packNormal17(F32x3 n) {

	const U32x2 xy = (U32x2) round(saturate(n.xy * 0.5 + 0.5.xx) * 255);

	return xy.x | (xy.y << 8) | (n.z < 0 ? (1u << 16) : 0);
}

F32x3 unpackNormal17(U32 p) {

	const F32x2 xy = F32x2(p & 0xFF, (p >> 8) & 0xFF) / 255 * 2 - 1.xx;

	//Clamped before the sqrt:
	// the 8-bit quantisation can push x^2 + y^2 just past 1
	const F32 z = sqrt(saturate(1 - dot(xy, xy)));

	return F32x3(xy, (p >> 16) & 1 ? -z : z);
}
