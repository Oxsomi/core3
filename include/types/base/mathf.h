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

//types/base/mathf.h

#pragma once
#include "types/base/math_common.h"
#include "types/shared/f32_const.h"
#include "types/shared/sin_turn_const.h"

#ifdef __cplusplus
	extern "C" {
#endif

#define FLP_CONSTS(T, suffix)                                                                           \
static const T T##_E                = 2.718281828459045##suffix;                                        \
static const T T##_PI                = 3.141592653589793##suffix;                                       \
static const T T##_RAD_TO_DEG        = 57.29577951308232##suffix;                                       \
static const T T##_DEG_TO_RAD        = 0.017453292519943295##suffix;

FLP_CONSTS(F64, );

#undef FLP_CONSTS

#define FLP_OP(T, suffix)                                                                               \
																										\
ARIT_OP(T);                                                                                             \
																										\
static inline T T##_saturate(T v) { return T##_clamp(v, 0, 1); }                                        \
																										\
static inline T T##_lerp(T a, T b, T perc) { return perc == 0 ? a : (perc == 1 ? b : a + (b - a) * perc); }  \
																										\
/* ZERO is compared, not branched past: -0 < 0 is FALSE, v < 0 ? -v : v hands -0 straight back  */      \
/* with its sign set, where abs has to clear. The SIMD backends mask the bit and agree by doing so. */  \
																										\
static inline T T##_abs(T v) { return v == 0 ? (T) 0 : (v < 0 ? -v : v); }                              \
T T##_sqrt(T v);                                                                                        \
																										\
Bool T##_isNaN(T v);                                                                                    \
Bool T##_isInf(T v);                                                                                    \
Bool T##_isValid(T v);                                                                                  \
																										\
T T##_pow(T v, T exp);                                                                                  \
																										\
/* exp and exp2 are their own libm calls; a third cheaper than raising a base to a power. exp10 */      \
/* has no standard C spelling (it is a POSIX extension MSVC lacks), so that one stays a pow.    */      \
																										\
T T##_expe(T v);                                                                                        \
T T##_exp2(T v);                                                                                        \
static inline T T##_exp10(T v) { return T##_pow(10, v); }                                               \
																										\
T T##_log10(T v);                                                                                       \
T T##_loge(T v);                                                                                        \
T T##_log2(T v);                                                                                        \
																										\
T T##_asin(T v);                                                                                        \
T T##_sin(T v);                                                                                         \
T T##_cos(T v);                                                                                         \
T T##_acos(T v);                                                                                        \
T T##_tan(T v);                                                                                         \
T T##_atan(T v);                                                                                        \
T T##_atan2(T y, T x);                                                                                  \
																										\
T T##_round(T v);                                                                                       \
T T##_ceil(T v);                                                                                        \
T T##_floor(T v);                                                                                       \
T T##_fract(T v);                                                                                       \
																										\
T T##_mod(T v, T mod);                                                                                  \
																										\
static inline T T##_sign(T v) { return v < 0 ? -1.##suffix : (v > 0 ? 1.##suffix : 0.##suffix); }       \
static inline T T##_signInc(T v) { return v < 0 ? -1.##suffix : 1.##suffix; }                           \
static inline Bool T##_approxEq(T a, T b, T eps) { return T##_abs(a - b) <= eps; }                      \
																										\
/* Same, but eps is scaled by magnitude so it keeps meaning the same number of ULP as values grow. */   \
/* A fixed eps silently tightens: 1e-7f is already under one ULP of an F32 at 1.5, so comparing */      \
/* results around PI against it is really demanding the two agree bit for bit. */                       \
																										\
static inline Bool T##_approxEqRel(T a, T b, T eps) {                                                   \
	const T scale = T##_max(1, T##_max(T##_abs(a), T##_abs(b)));                                        \
	return T##_abs(a - b) <= eps * scale;                                                               \
}

FLP_OP(F32, f);
FLP_OP(F64, );

//F32_sin, F32_cos and F32_sincos of a radian x are within 8e-8 and 1.6 ulp of the exact value for |x| < 2^19, and never
// outside [-1, 1]. F32_tan is within 4 ulp.
//They agree with their F32x4 forms to 4 ulps, tan to 8: a compiler may fuse the reduction's multiply and add, which takes a
// value next to a quadrant boundary to the neighbouring quadrant's polynomials.
//|x| < 2^-12 gives x for sin and tan and 1 for cos, a non finite x gives the NaN 0x7FC00000, and from 2^19 on it is sinf,
// cosf or tanf. Either sincos output can be NULL. The F64 forms are the C library's.

void F32_sincos(F32 v, F32 *s, F32 *c);

//sin(2 pi f) for f in [-1/4, 1/4], the F32_SIN_TURN_C* polynomial.
//It is clamped to [-1, 1], as its rounding can land one ulp past a peak, where sqrt(1 - s * s) or acos(s) would fail.
//The bounds go first in min and max so a NaN passes through.

static inline F32 F32_sinPoly(F32 f) {

	const F32 z = f * f;

	F32 r = F32_SIN_TURN_C9 * z;
	r += F32_SIN_TURN_C7;
	r *= z;
	r += F32_SIN_TURN_C5;
	r *= z;
	r += F32_SIN_TURN_C3;
	r *= z;
	r += F32_SIN_TURN_C1;

	return F32_min(1, F32_max(-1, f * r));
}

//sin(2 pi t) and cos(2 pi t), a turn per unit, for any t: t less its whole turns is exact, so they keep the polynomial's
// 2^-22 at every magnitude, are exact at the quarters and never leave [-1, 1]. A non finite t gives a NaN.
//They agree with the F32x4 forms, and for a finite t with the HLSL lane_sinTurn and lane_cosTurn, to 4 ulps, as a compiler
// may fuse the polynomial's multiplies and adds.
//Either sincosTurn output can be NULL.

//t less its whole turns, folded to [-1/2, 1/2]: truncation is exact below 2^23 and every F32 from there on is whole.
//The F32x4 and HLSL forms round to the nearest integer instead, which differs only in the sign of a half turn or a zero.

static inline F32 F32_turnReduceInternal(F32 t) {
	const F32 f = t > -8388608.f && t < 8388608.f ? t - (F32) (I32) t : t - t;
	return f > 0.5f ? f - 1 : (f < -0.5f ? f + 1 : f);
}

//A fold takes r in [-1/2, 1/2] to the polynomial's range: 2 clamp(r, -1/4, 1/4) - r for sin, 1/4 - |r| for cos.
//|r| is max(r, -r), which gives a NaN the same bits on every side, where abs only clears its sign in SIMD.

static inline F32 F32_sinTurnReducedInternal(F32 r) {
	const F32 c = F32_clamp(r, -0.25f, 0.25f);
	return F32_sinPoly((c + c) - r);
}

static inline F32 F32_cosTurnReducedInternal(F32 r) { return F32_sinPoly(0.25f - F32_max(r, -r)); }

static inline F32 F32_sinTurn(F32 t) { return F32_sinTurnReducedInternal(F32_turnReduceInternal(t)); }
static inline F32 F32_cosTurn(F32 t) { return F32_cosTurnReducedInternal(F32_turnReduceInternal(t)); }

static inline void F32_sincosTurn(F32 t, F32 *s, F32 *c) {

	const F32 r = F32_turnReduceInternal(t);

	if (s)
		*s = F32_sinTurnReducedInternal(r);

	if (c)
		*c = F32_cosTurnReducedInternal(r);
}

//Bit casts go through a union, as a pointer cast between float and integer aliases incompatible types.

typedef union F32_U32 {
	F32 f;
	U32 u;
} F32_U32;

typedef union F64_U64 {
	F64 f;
	U64 u;
} F64_U64;

static inline U32 U32_fromF32Bits(F32 v) {
	F32_U32 bits;
	bits.f = v;
	return bits.u;
}

static inline U64 U64_fromF64Bits(F64 v) {
	F64_U64 bits;
	bits.f = v;
	return bits.u;
}

static inline F32 F32_fromU32Bits(U32 v) {
	F32_U32 bits;
	bits.u = v;
	return bits.f;
}

static inline F64 F64_fromU64Bits(U64 v) {
	F64_U64 bits;
	bits.u = v;
	return bits.f;
}

#ifdef __cplusplus
	}
#endif
