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

//types/math/vec4f.h

#pragma once
#include "types/base/buffer_base.h"
#include "types/base/mathf.h"
#include "types/math/vec4.h"
#include "types/math/type_cast.h"
#include "types/base/sin_cos_const.h"

#ifdef __cplusplus
	extern "C" {
#endif

BUFFER_OP_IMPL(F32x4);

//All backends use fused fma and adjacent-pair dot4/reduce rounding: (x + y) + (z + w).
//min/max select the second operand for unordered or equal inputs, including NaNs and signed zeros.
//negate flips the sign of every lane, including zeros.
//dot2/dot3 sum the unused lanes as +0 in the same pairs, so their values are ignored and a zero result is +0.
//round is to nearest with ties to even and keeps the sign of its input, so -0.4 and -0.5 give -0.
//fromI32x4Unsigned reads each lane as unsigned, and like fromI32x4 rounds to nearest with ties to even.

#if _SIMD == SIMD_SSE
	#define VEC4F_SSE_GUARD
	#include "types/math/vec4f_sse.inc.h"
#elif _SIMD == SIMD_WASM
	#define VEC4F_WASM_GUARD
	#include "types/math/vec4f_wasm.inc.h"
#elif _SIMD == SIMD_NEON
	#define VEC4F_NEON_GUARD
	#include "types/math/vec4f_neon.inc.h"
#else
	#define VEC4F_NONE_GUARD
	#include "types/math/vec4f_none.inc.h"
#endif

static inline F32x4 F32x4_bitsI32x4(I32x4 a) {
	const void *aptr = &a;
	return *(const F32x4*) aptr;
}

static inline F32 F32x4_get(F32x4 a, U8 i) {
	switch (i & 3) {
		case 0:        return F32x4_x(a);
		case 1:        return F32x4_y(a);
		case 2:        return F32x4_z(a);
		default:       return F32x4_w(a);
	}
}

//Swizzles and shizzle

#if _SIMD != SIMD_NONE

	static inline void F32x4_setXRef(F32x4 *a, F32 v) { if (a) *a = F32x4_setXCopy(*a, v); }
	static inline void F32x4_setYRef(F32x4 *a, F32 v) { if (a) *a = F32x4_setYCopy(*a, v); }
	static inline void F32x4_setZRef(F32x4 *a, F32 v) { if (a) *a = F32x4_setZCopy(*a, v); }
	static inline void F32x4_setWRef(F32x4 *a, F32 v) { if (a) *a = F32x4_setWCopy(*a, v); }

	static inline F32x4 F32x4_setCopy(F32x4 a, U8 i, F32 v) {
		switch (i & 3) {
			case 0:        return F32x4_setXCopy(a, v);
			case 1:        return F32x4_setYCopy(a, v);
			case 2:        return F32x4_setZCopy(a, v);
			default:       return F32x4_setWCopy(a, v);
		}
	}

	static inline void F32x4_setRef(F32x4 *a, U8 i, F32 v) {
		switch (i & 3) {
			case 0:        F32x4_setXRef(a, v);    break;
			case 1:        F32x4_setYRef(a, v);    break;
			case 2:        F32x4_setZRef(a, v);    break;
			default:       F32x4_setWRef(a, v);
		}
	}

#endif

//Fallbacks for transcendentals

#if !_SIMD_HAS_SVML

	static inline F32x4 F32x4_pow(F32x4 a, F32x4 e) { NONE_OP4F(F32_pow(F32x4_get(a, i), F32x4_get(e, i))); }
	static inline F32x4 F32x4_loge(F32x4 a) { NONE_OP4F(F32_loge(F32x4_get(a, i))); }
	static inline F32x4 F32x4_log10(F32x4 a) { NONE_OP4F(F32_log10(F32x4_get(a, i))); }
	static inline F32x4 F32x4_log2(F32x4 a) { NONE_OP4F(F32_log2(F32x4_get(a, i))); }

	static inline F32x4 F32x4_exp(F32x4 a) { NONE_OP4F(F32_expe(F32x4_get(a, i))); }
	static inline F32x4 F32x4_exp10(F32x4 a) { NONE_OP4F(F32_exp10(F32x4_get(a, i))); }
	static inline F32x4 F32x4_exp2(F32x4 a) { NONE_OP4F(F32_exp2(F32x4_get(a, i))); }

	static inline F32x4 F32x4_acos(F32x4 a) { NONE_OP4F(F32_acos(F32x4_get(a, i))); }
	static inline F32x4 F32x4_asin(F32x4 a) { NONE_OP4F(F32_asin(F32x4_get(a, i))); }
	static inline F32x4 F32x4_atan(F32x4 a) { NONE_OP4F(F32_atan(F32x4_get(a, i))); }
	static inline F32x4 F32x4_atan2(F32x4 a, F32x4 x) { NONE_OP4F(F32_atan2(F32x4_get(a, i), F32x4_get(x, i))); }

#endif

//Constants

static inline F32x4 F32x4_one() { return F32x4_xxxx4(1); }
static inline F32x4 F32x4_two() { return F32x4_xxxx4(2); }
static inline F32x4 F32x4_negOne() { return F32x4_xxxx4(-1); }
static inline F32x4 F32x4_negTwo() { return F32x4_xxxx4(-2); }

//Clamp (standardized)

//The maximum with the lower bound first, as HLSL's clamp, so a NaN lane becomes the lower bound.
static inline F32x4 F32x4_clamp(F32x4 a, F32x4 mi, F32x4 ma) { return F32x4_min(F32x4_max(a, mi), ma); }

//Saturate maps NaN and negative zero to positive zero.
static inline F32x4 F32x4_saturate(F32x4 a) { return F32x4_min(F32x4_max(a, F32x4_zero()), F32x4_one()); }

//sin, cos, sincos and tan are one evaluation on every backend and on x64 with SVML alike, within 4 ulps of F32_sin, F32_cos
// and F32_sincos and 8 of F32_tan on every lane.

static inline F32x4 F32x4_sinPoly(F32x4 f) {

	const F32x4 z = F32x4_mul(f, f);

	F32x4 r = F32x4_mul(F32x4_xxxx4(F32_SIN_TURN_C9), z);
	r = F32x4_add(r, F32x4_xxxx4(F32_SIN_TURN_C7));
	r = F32x4_mul(r, z);
	r = F32x4_add(r, F32x4_xxxx4(F32_SIN_TURN_C5));
	r = F32x4_mul(r, z);
	r = F32x4_add(r, F32x4_xxxx4(F32_SIN_TURN_C3));
	r = F32x4_mul(r, z);
	r = F32x4_add(r, F32x4_xxxx4(F32_SIN_TURN_C1));
	return F32x4_min(F32x4_one(), F32x4_max(F32x4_negOne(), F32x4_mul(f, r)));
}

//The quadrant q = k mod 4 in [-2, 2] picks a polynomial and its sign: sin is a ps + b pc and cos is a pc - b ps, with a and b
// the cos and sin of q pi/2, which are -1, 0 or 1, so the picking is exact.
//sin keeps x below TINY for the sign of a zero.

static inline void F32x4_sinCosInternal(F32x4 x, F32x4 *s, F32x4 *c) {

	const F32x4 k = F32x4_round(F32x4_mul(x, F32x4_xxxx4(F32_SINCOS_TWO_OVER_PI)));
	F32x4 r = F32x4_fma(k, F32x4_xxxx4(F32_SINCOS_NEG_HALF_PI_1), x);
	r = F32x4_fma(k, F32x4_xxxx4(F32_SINCOS_NEG_HALF_PI_2), r);
	r = F32x4_fma(k, F32x4_xxxx4(F32_SINCOS_NEG_HALF_PI_3), r);

	const F32x4 z = F32x4_mul(r, r);

	const F32x4 sinTail = F32x4_fma(
		F32x4_fma(F32x4_xxxx4(F32_SINCOS_S3), z, F32x4_xxxx4(F32_SINCOS_S2)), z, F32x4_xxxx4(F32_SINCOS_S1)
	);

	const F32x4 cosTail = F32x4_fma(
		F32x4_fma(F32x4_xxxx4(F32_SINCOS_C3), z, F32x4_xxxx4(F32_SINCOS_C2)), z, F32x4_xxxx4(F32_SINCOS_C1)
	);

	const F32x4 ps = F32x4_fma(F32x4_mul(r, z), sinTail, r);
	const F32x4 pc = F32x4_fma(F32x4_fma(cosTail, z, F32x4_xxxx4(-0.5f)), z, F32x4_one());

	const F32x4 q = F32x4_sub(k, F32x4_mul(F32x4_xxxx4(4), F32x4_round(F32x4_mul(k, F32x4_xxxx4(0.25f)))));
	const F32x4 e = F32x4_abs(q);
	const F32x4 a = F32x4_sub(F32x4_one(), e), b = F32x4_mul(q, F32x4_sub(F32x4_two(), e));

	if (s)
		*s = F32x4_select(F32x4_lt(F32x4_abs(x), F32x4_xxxx4(F32_SINCOS_TINY)), x, F32x4_fma(a, ps, F32x4_mul(b, pc)));

	if (c)
		*c = F32x4_fma(F32x4_negate(b), ps, F32x4_mul(a, pc));
}

//The lanes at or past the limit and the non finite ones, where in is 0, take the scalar function's result

static inline F32x4 F32x4_sinCosLanesInternal(F32x4 r, F32x4 x, F32x4 in, F32 (*f)(F32)) {

	if (F32x4_reduce(in) == 4)
		return r;

	for (U8 i = 0; i < 4; ++i)
		if (F32x4_get(in, i) == 0)
			r = F32x4_setCopy(r, i, f(F32x4_get(x, i)));

	return r;
}

static inline F32x4 F32x4_sinCosInInternal(F32x4 x) { return F32x4_lt(F32x4_abs(x), F32x4_xxxx4(F32_SINCOS_LIMIT)); }

static inline F32x4 F32x4_sin(F32x4 x) {
	F32x4 s;
	F32x4_sinCosInternal(x, &s, NULL);
	return F32x4_sinCosLanesInternal(s, x, F32x4_sinCosInInternal(x), F32_sin);
}

static inline F32x4 F32x4_cos(F32x4 x) {
	F32x4 c;
	F32x4_sinCosInternal(x, NULL, &c);
	return F32x4_sinCosLanesInternal(c, x, F32x4_sinCosInInternal(x), F32_cos);
}

static inline void F32x4_sincos(F32x4 x, F32x4 *s, F32x4 *c) {

	F32x4 sv, cv;
	F32x4_sinCosInternal(x, s ? &sv : NULL, c ? &cv : NULL);
	const F32x4 in = F32x4_sinCosInInternal(x);

	if (s)
		*s = F32x4_sinCosLanesInternal(sv, x, in, F32_sin);

	if (c)
		*c = F32x4_sinCosLanesInternal(cv, x, in, F32_cos);
}

static inline F32x4 F32x4_tan(F32x4 x) {
	F32x4 s, c;
	F32x4_sinCosInternal(x, &s, &c);
	return F32x4_sinCosLanesInternal(F32x4_div(s, c), x, F32x4_sinCosInInternal(x), F32_tan);
}

//sinTurn, cosTurn and sincosTurn are F32_sinTurn, F32_cosTurn and F32_sincosTurn on every lane, for any t.

static inline F32x4 F32x4_turnReduceInternal(F32x4 t) { return F32x4_sub(t, F32x4_round(t)); }

static inline F32x4 F32x4_sinTurnReducedInternal(F32x4 r) {
	const F32x4 c = F32x4_clamp(r, F32x4_xxxx4(-0.25f), F32x4_xxxx4(0.25f));
	return F32x4_sinPoly(F32x4_sub(F32x4_add(c, c), r));
}

static inline F32x4 F32x4_cosTurnReducedInternal(F32x4 r) {
	return F32x4_sinPoly(F32x4_sub(F32x4_xxxx4(0.25f), F32x4_max(r, F32x4_negate(r))));
}

static inline F32x4 F32x4_sinTurn(F32x4 t) { return F32x4_sinTurnReducedInternal(F32x4_turnReduceInternal(t)); }
static inline F32x4 F32x4_cosTurn(F32x4 t) { return F32x4_cosTurnReducedInternal(F32x4_turnReduceInternal(t)); }

static inline void F32x4_sincosTurn(F32x4 t, F32x4 *s, F32x4 *c) {

	const F32x4 r = F32x4_turnReduceInternal(t);

	if (s)
		*s = F32x4_sinTurnReducedInternal(r);

	if (c)
		*c = F32x4_cosTurnReducedInternal(r);
}

//Math (standardized)

static inline F32x4 F32x4_fract(F32x4 v) { return F32x4_sub(v, F32x4_floor(v)); }
static inline F32x4 F32x4_mod(F32x4 v, F32x4 d) { return F32x4_mul(F32x4_fract(F32x4_div(v, d)), d); }

static inline F32x4 F32x4_complement(F32x4 a) { return F32x4_sub(F32x4_one(), a); }
static inline F32x4 F32x4_inverse(F32x4 a) { return F32x4_div(F32x4_one(), a); }

static inline F32x4 F32x4_pow2(F32x4 a) { return F32x4_mul(a, a); }

static inline F32 F32x4_sqLen2(F32x4 v) { return F32x4_dot2(v, v); }
static inline F32 F32x4_sqLen3(F32x4 v) { return F32x4_dot3(v, v); }
static inline F32 F32x4_sqLen4(F32x4 v) { return F32x4_dot4(v, v); }

static inline F32 F32x4_len2(F32x4 v) { return F32_sqrt(F32x4_sqLen2(v)); }
static inline F32 F32x4_len3(F32x4 v) { return F32_sqrt(F32x4_sqLen3(v)); }
static inline F32 F32x4_len4(F32x4 v) { return F32_sqrt(F32x4_sqLen4(v)); }

//DIVIDED by the real length, which is correctly rounded on every backend, so one axis normalizes to exactly
//one everywhere and a normal written on one target matches the same normal written on another. Dividing also
// rounds twice where multiplying by a reciprocal rounds three times.
//Take the Fast twins only where a profile says to: they are built on F32x4_rsqrtFast, whose accuracy is the
// backend's and not the same on any two of them.

static inline F32x4 F32x4_normalize2(F32x4 v) { return F32x4_div(v, F32x4_xxxx4(F32x4_len2(v))); }
static inline F32x4 F32x4_normalize3(F32x4 v) { return F32x4_div(v, F32x4_xxxx4(F32x4_len3(v))); }
static inline F32x4 F32x4_normalize4(F32x4 v) { return F32x4_div(v, F32x4_xxxx4(F32x4_len4(v))); }

static inline F32x4 F32x4_normalize2Fast(F32x4 v) {
	return F32x4_mul(v, F32x4_rsqrtFast(F32x4_xxxx4(F32x4_sqLen2(v))));
}

static inline F32x4 F32x4_normalize3Fast(F32x4 v) {
	return F32x4_mul(v, F32x4_rsqrtFast(F32x4_xxxx4(F32x4_sqLen3(v))));
}

static inline F32x4 F32x4_normalize4Fast(F32x4 v) {
	return F32x4_mul(v, F32x4_rsqrtFast(F32x4_xxxx4(F32x4_sqLen4(v))));
}

//ZERO has no sign here, which is the answer the scalar F32_sign gives: the compares hand back 0 or 1, so
//their difference is -1, 0 or 1 directly.

static inline F32x4 F32x4_sign(F32x4 v) {
	return F32x4_sub(F32x4_gt(v, F32x4_zero()), F32x4_lt(v, F32x4_zero()));
}

//1 / v kept finite: v clamped away from zero to a magnitude of at least 1e-5, keeping its own sign bit, so an exactly
// zero component (a ray along an axis has two) gives a large reciprocal of its sign instead of an infinity, and a slab
// test over it never computes inf - inf. F32_sign is 0 for a zero, which is what this exists to avoid.
//Twin of math.hlsli's rcpSafe: the clamp is the same bits on both sides, the division as exact as each side makes it.

static inline F32 F32_rcpSafe(F32 v) {
	const U32 magnitude = U32_fromF32Bits(F32_max(F32_abs(v), 1e-5f));
	return 1 / F32_fromU32Bits(magnitude | (U32_fromF32Bits(v) & 0x80000000u));
}

static inline F32x4 F32x4_rcpSafe(F32x4 v) {
	return F32x4_create4(
		F32_rcpSafe(F32x4_x(v)), F32_rcpSafe(F32x4_y(v)), F32_rcpSafe(F32x4_z(v)), F32_rcpSafe(F32x4_w(v))
	);
}

static inline F32 F32x4_satDot2(F32x4 x, F32x4 y) { return F32_saturate(F32x4_dot2(x, y)); }
static inline F32 F32x4_satDot3(F32x4 x, F32x4 y) { return F32_saturate(F32x4_dot3(x, y)); }
static inline F32 F32x4_satDot4(F32x4 x, F32x4 y) { return F32_saturate(F32x4_dot4(x, y)); }

static inline F32x4 F32x4_lerp(F32x4 a, F32x4 b, F32 perc) {
	return perc == 0 ? a : (perc == 1 ? b : F32x4_fma(F32x4_sub(b, a), F32x4_xxxx4(perc), a));
}

//Texture packing

static inline F32x4 F32x4_rgb8Unpack(U32 v) {
	const F32x4 rgb8 = F32x4_floor(F32x4_div(F32x4_trunc3(F32x4_xxxx4((F32) v)), F32x4_create4(0x10000, 0x100, 0x1, 0x1)));
	return F32x4_div(F32x4_floor(F32x4_mod(rgb8, F32x4_xxxx4(0x100))), F32x4_xxxx4(0xFF));
}

static inline U32 F32x4_rgb8Pack(F32x4 v) {

	v = F32x4_saturate(v);

	const F32x4 v8 = F32x4_floor(F32x4_mul(v, F32x4_xxxx4(0xFF)));
	const F32x4 preShift = F32x4_mul(v8, F32x4_create3(0x10000, 0x100, 0x1));
	return (U32) F32x4_reduce(preShift);
}

//https://chilliant.blogspot.com/2012/08/srgb-approximations-for-hlsl.html

static inline F32x4 F32x4_srgbToLinear(F32x4 x) {
	return F32x4_mul(x, F32x4_add(
		F32x4_xxxx4(0.012522878f),
		F32x4_mul(x, F32x4_add(
			F32x4_xxxx4(0.682171111f),
			F32x4_mul(x, F32x4_xxxx4(0.305306011f))
		))
	));
}

static inline F32x4 F32x4_srgb8Unpack(U32 v) {
	return F32x4_srgbToLinear(F32x4_rgb8Unpack(v));
}

static inline F32x4 F32x4_linearToSrgb(F32x4 x) {

	F32x4 S1 = F32x4_sqrt(x);
	F32x4 S2 = F32x4_sqrt(S1);
	F32x4 S3 = F32x4_sqrt(S2);

	S1 = F32x4_mul(S1, F32x4_xxxx4(0.662002687f));
	S2 = F32x4_mul(S2, F32x4_xxxx4(0.684122060f));
	S3 = F32x4_mul(S3, F32x4_xxxx4(-0.323583601f));
	x = F32x4_mul(x, F32x4_xxxx4(-0.0225411470f));

	return F32x4_add(F32x4_add(S1, S2), F32x4_add(S3, x));
}

static inline U32 F32x4_srgb8Pack(F32x4 v) {
	v = F32x4_saturate(v);
	return F32x4_rgb8Pack(F32x4_linearToSrgb(v));
}

//Reflect incident direction around normal
//https://registry.khronos.org/OpenGL-Refpages/gl4/html/reflect.xhtml
static inline F32x4 F32x4_reflect2(F32x4 i, F32x4 n) {
	return F32x4_sub(i, F32x4_mul(n, F32x4_xxxx4(2 * F32x4_dot2(n, i))));
}

//Reflect incident direction around normal
//https://registry.khronos.org/OpenGL-Refpages/gl4/html/reflect.xhtml
static inline F32x4 F32x4_reflect3(F32x4 i, F32x4 n) {
	return F32x4_sub(i, F32x4_mul(n, F32x4_xxxx4(2 * F32x4_dot3(n, i))));
}

//Boolean

static inline Bool F32x4_all(F32x4 a) { return F32x4_reduce(F32x4_neqExact(a, F32x4_zero())) == 4; }
static inline Bool F32x4_any(F32x4 a) { return F32x4_reduce(F32x4_neqExact(a, F32x4_zero())); }

//The same over xyz and over xy alone, for the vectors that carry three or two components and pad the rest.
//The family stops at two. One lane is a scalar, and F32_approxEq in types/base/mathf.h is that compare.

static inline Bool F32x4_all3(F32x4 a) { return F32x4_reduce(F32x4_trunc3(F32x4_neqExact(a, F32x4_zero()))) == 3; }
static inline Bool F32x4_any3(F32x4 a) { return F32x4_reduce(F32x4_trunc3(F32x4_neqExact(a, F32x4_zero()))); }
static inline Bool F32x4_all2(F32x4 a) { return F32x4_reduce(F32x4_trunc2(F32x4_neqExact(a, F32x4_zero()))) == 2; }
static inline Bool F32x4_any2(F32x4 a) { return F32x4_reduce(F32x4_trunc2(F32x4_neqExact(a, F32x4_zero()))); }

//F32x4_select(cond, a, b), per backend: a where cond is set (a comparison's 1) and b where it isn't, as a bitwise
// blend on a mask rather than arithmetic, so a lane of the side not taken can hold inf or NaN, which a branch computed
// for every lane often does.

//For diffs that aren't exact with floats (reasonable relEpsilon = 1e-5, absEpsilon = 1e-6)
static inline F32x4 F32x4_epsilonDiff(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return F32x4_max(F32x4_mul(F32x4_max(F32x4_abs(a), F32x4_abs(b)), F32x4_xxxx4(relEpsilon)), F32x4_xxxx4(absEpsilon));
}
static inline F32x4 F32x4_eqApproxAdv(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	F32x4 eps = F32x4_epsilonDiff(a, b, relEpsilon, absEpsilon);
	return F32x4_leq(F32x4_abs(F32x4_sub(a, b)), eps);
}

static inline F32x4 F32x4_neqApproxAdv(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	F32x4 eps = F32x4_epsilonDiff(a, b, relEpsilon, absEpsilon);
	return F32x4_gt(F32x4_abs(F32x4_sub(a, b)), eps);
}

static inline F32x4 F32x4_eqApprox(F32x4 a, F32x4 b) { return F32x4_eqApproxAdv(a, b, 1e-5f, 1e-6f); }
static inline F32x4 F32x4_neqApprox(F32x4 a, F32x4 b) { return F32x4_neqApproxAdv(a, b, 1e-5f, 1e-6f); }

static inline Bool F32x4_eqExact4(F32x4 a, F32x4 b) { return F32x4_all(F32x4_eqExact(a, b)); }
static inline Bool F32x4_neqExact4(F32x4 a, F32x4 b) { return !F32x4_eqExact4(a, b); }
static inline Bool F32x4_eqExact3(F32x4 a, F32x4 b) { return F32x4_all3(F32x4_eqExact(a, b)); }
static inline Bool F32x4_neqExact3(F32x4 a, F32x4 b) { return !F32x4_eqExact3(a, b); }
static inline Bool F32x4_eqExact2(F32x4 a, F32x4 b) { return F32x4_all2(F32x4_eqExact(a, b)); }
static inline Bool F32x4_neqExact2(F32x4 a, F32x4 b) { return !F32x4_eqExact2(a, b); }

static inline Bool F32x4_eqApprox4(F32x4 a, F32x4 b) { return F32x4_all(F32x4_eqApprox(a, b)); }
static inline Bool F32x4_neqApprox4(F32x4 a, F32x4 b) { return !F32x4_eqApprox4(a, b); }
static inline Bool F32x4_eqApprox3(F32x4 a, F32x4 b) { return F32x4_all3(F32x4_eqApprox(a, b)); }
static inline Bool F32x4_neqApprox3(F32x4 a, F32x4 b) { return !F32x4_eqApprox3(a, b); }
static inline Bool F32x4_eqApprox2(F32x4 a, F32x4 b) { return F32x4_all2(F32x4_eqApprox(a, b)); }
static inline Bool F32x4_neqApprox2(F32x4 a, F32x4 b) { return !F32x4_eqApprox2(a, b); }

static inline Bool F32x4_eqApproxAdv4(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return F32x4_all(F32x4_eqApproxAdv(a, b, relEpsilon, absEpsilon));
}

static inline Bool F32x4_neqApproxAdv4(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return !F32x4_eqApproxAdv4(a, b, relEpsilon, absEpsilon);
}

static inline Bool F32x4_eqApproxAdv3(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return F32x4_all3(F32x4_eqApproxAdv(a, b, relEpsilon, absEpsilon));
}

static inline Bool F32x4_neqApproxAdv3(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return !F32x4_eqApproxAdv3(a, b, relEpsilon, absEpsilon);
}

static inline Bool F32x4_eqApproxAdv2(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return F32x4_all2(F32x4_eqApproxAdv(a, b, relEpsilon, absEpsilon));
}

static inline Bool F32x4_neqApproxAdv2(F32x4 a, F32x4 b, F32 relEpsilon, F32 absEpsilon) {
	return !F32x4_eqApproxAdv2(a, b, relEpsilon, absEpsilon);
}

//Construction
static inline F32x4 F32x4_load1(const void *arr) {
	F32x4 result = F32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(F32)), Buffer_createRefConst(arr, sizeof(F32)));
	return result;
}

static inline F32x4 F32x4_load2(const void *arr) {
	F32x4 result = F32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(F32) * 2), Buffer_createRefConst(arr, sizeof(F32) * 2));
	return result;
}

static inline F32x4 F32x4_load3(const void *arr) {
	F32x4 result = F32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(F32) * 3), Buffer_createRefConst(arr, sizeof(F32) * 3));
	return result;
}

#if _SIMD == SIMD_NONE

	static inline F32x4 F32x4_load4(const void *arr) {
		F32x4 result = F32x4_zero();

		if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(F32) * 4), Buffer_createRefConst(arr, sizeof(F32) * 4));
		return result;
	}

#endif

//Writes the low components to possibly misaligned memory, leaving whatever follows them untouched.
//NULL is a write that does nothing, which mirrors the loads above returning zero for it.

static inline void F32x4_store1(void *arr, F32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(F32)), Buffer_createRefConst(&a, sizeof(F32)));
}

static inline void F32x4_store2(void *arr, F32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(F32) * 2), Buffer_createRefConst(&a, sizeof(F32) * 2));
}

static inline void F32x4_store3(void *arr, F32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(F32) * 3), Buffer_createRefConst(&a, sizeof(F32) * 3));
}

#if _SIMD == SIMD_NONE

	static inline void F32x4_store4(void *arr, F32x4 a) {
		if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(F32) * 4), Buffer_createRefConst(&a, sizeof(F32) * 4));
	}

#endif

#ifdef __cplusplus
	}
#endif
