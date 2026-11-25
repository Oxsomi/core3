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

//types/base/math.c

#include "types/base/mathf.h"
#include "types/base/platform_types.h"
#include "types/base/sin_cos_const.h"

#include <math.h>

//MSVC calls its library for fmaf, which costs more than the whole polynomial; the other compilers emit the instruction.

#if _COMPILER == COMPILER_MSVC && _SIMD == SIMD_NEON
	#include <arm_neon.h>
	static inline F32 F32_fmaInternal(F32 a, F32 b, F32 c) { return vfmas_lane_f32(c, a, vdup_n_f32(b), 0); }
#elif _COMPILER == COMPILER_MSVC && _SIMD == SIMD_SSE
	#include <immintrin.h>
	static inline F32 F32_fmaInternal(F32 a, F32 b, F32 c) {
		return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c)));
	}
#else
	static inline F32 F32_fmaInternal(F32 a, F32 b, F32 c) { return fmaf(a, b, c); }
#endif

#define FLP_OP_IMPL(T, TInt, suffix)                                                        \
																							\
T T##_mod(T v, T mod) { return fmod##suffix(v, mod); }                                      \
																							\
Bool T##_isNaN(T v) { return isnan(v); }                                                    \
Bool T##_isInf(T v) { return isinf(v); }                                                    \
Bool T##_isValid(T v) { return isfinite(v); }                                               \
																							\
T T##_fract(T v) { return v - T##_floor(v); }                                               \
																							\
T T##_sqrt(T v) { return sqrt##suffix(v); }                                                 \
																							\
T T##_log10(T v) { return log10##suffix(v); }                                               \
T T##_loge(T v) { return log##suffix(v); }                                                  \
T T##_log2(T v) { return log2##suffix(v); }                                                 \
																							\
T T##_asin(T v) { return asin##suffix(v); }                                                 \
T T##_acos(T v) { return acos##suffix(v); }                                                 \
T T##_atan(T v) { return atan##suffix(v); }                                                 \
T T##_atan2(T y, T x) { return atan2##suffix(y, x); }                                       \
																							\
T T##_round(T v) {                                                                          \
	T fl = T##_floor(v);                                                                    \
	T diff = v - fl;                                                                        \
																							\
	/* exactly 0.5 rounds to even (banker's), and a zero result keeps the sign of v */      \
	T r = fl;                                                                               \
	if (diff > 0.5##suffix) r = fl + 1.##suffix;                                            \
	else if (diff == 0.5##suffix && T##_mod(fl, 2.##suffix) != 0.##suffix)                  \
		r = fl + 1.##suffix;                                                                \
																							\
	return copysign##suffix(r, v);                                                          \
}                                                                                           \
																							\
T T##_ceil(T v) { return ceil##suffix(v); }                                                 \
T T##_floor(T v) { return floor##suffix(v); }                                               \
																							\
T T##_pow(T v, T exp) { return pow##suffix(v, exp); }                                       \
																							\
T T##_expe(T v) { return exp##suffix(v); }                                                  \
T T##_exp2(T v) { return exp2##suffix(v); }

FLP_OP_IMPL(F32, U32, f);
FLP_OP_IMPL(F64, U64, );

F64 F64_sin(F64 v) { return sin(v); }
F64 F64_cos(F64 v) { return cos(v); }
F64 F64_tan(F64 v) { return tan(v); }

//The scalar form of F32x4_sincos, in the same order and with the same rounding.
//Adding 1.5 2^23 rounds to nearest even for |t| < 2^22 without a library call.

static inline F32 F32_sinCosRoundInternal(F32 t) { return (t + 12582912.f) - 12582912.f; }

static inline void F32_sinCosInternal(F32 x, F32 *s, F32 *c) {

	const F32 k = F32_sinCosRoundInternal(F32_mulPrecise(x, F32_SINCOS_TWO_OVER_PI));
	F32 r = F32_fmaInternal(k, F32_SINCOS_NEG_HALF_PI_1, x);
	r = F32_fmaInternal(k, F32_SINCOS_NEG_HALF_PI_2, r);
	r = F32_fmaInternal(k, F32_SINCOS_NEG_HALF_PI_3, r);

	const F32 z = r * r;
	const F32 sinTail = F32_fmaInternal(F32_fmaInternal(F32_SINCOS_S3, z, F32_SINCOS_S2), z, F32_SINCOS_S1);
	const F32 cosTail = F32_fmaInternal(F32_fmaInternal(F32_SINCOS_C3, z, F32_SINCOS_C2), z, F32_SINCOS_C1);
	const F32 ps = F32_fmaInternal(r * z, sinTail, r);
	const F32 pc = F32_fmaInternal(F32_fmaInternal(cosTail, z, -0.5f), z, 1);

	const F32 q = k - 4 * F32_sinCosRoundInternal(k * 0.25f);
	const F32 e = fabsf(q), a = 1 - e, b = q * (2 - e);

	if (s) *s = fabsf(x) < F32_SINCOS_TINY ? x : F32_fmaInternal(a, ps, b * pc);
	if (c) *c = F32_fmaInternal(-b, ps, a * pc);
}

//Past the limit the C library answers, and every non finite input gives the same NaN.

static F32 F32_sinCosSlowInternal(F32 x, F32 (*f)(F32)) { return isfinite(x) ? f(x) : F32_fromU32Bits(0x7FC00000U); }

F32 F32_sin(F32 x) {

	if (!(fabsf(x) < F32_SINCOS_LIMIT))
		return F32_sinCosSlowInternal(x, sinf);

	F32 s;
	F32_sinCosInternal(x, &s, NULL);
	return s;
}

F32 F32_cos(F32 x) {

	if (!(fabsf(x) < F32_SINCOS_LIMIT))
		return F32_sinCosSlowInternal(x, cosf);

	F32 c;
	F32_sinCosInternal(x, NULL, &c);
	return c;
}

void F32_sincos(F32 x, F32 *s, F32 *c) {

	if (!(fabsf(x) < F32_SINCOS_LIMIT)) {
		if (s) *s = F32_sinCosSlowInternal(x, sinf);
		if (c) *c = F32_sinCosSlowInternal(x, cosf);
		return;
	}

	F32_sinCosInternal(x, s, c);
}

F32 F32_tan(F32 x) {

	if (!(fabsf(x) < F32_SINCOS_LIMIT))
		return F32_sinCosSlowInternal(x, tanf);

	F32 s, c;
	F32_sinCosInternal(x, &s, &c);
	return s / c;
}
