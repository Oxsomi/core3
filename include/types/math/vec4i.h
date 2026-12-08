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

//types/math/vec4i.h

#pragma once
#include "types/base/buffer_base.h"
#include "types/math/vec4.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Truncate toward zero; NaN and values outside I32 return I32_MIN on every backend.
static inline I32 I32_truncateF32(F32 value) {
	return value >= -2147483648.0f && value < 2147483648.0f ? (I32) value : (-2147483647 - 1);
}

BUFFER_OP_IMPL(I32x4)

//The compares give 1 or 0 per lane, and their Mask forms all ones or zero.
//I32x4_selectMask(mask, a, b) takes a where the mask is all ones and b where it is zero, and needs every lane to be one of
// the two, since a backend may blend by the top bit of each byte only.
//I32x4_fromF32x4Unsigned truncates a lane in (-1, 2^32) toward zero to its U32 bits; any other lane is unspecified.
//The Const shifts take n as a constant, 1 to 3 lanes for I32x4_lshElementsConst and I32x4_rshElementsConst and 1 to 31 bits
// for I32x4_lsh32Const and I32x4_rsh32Const, as the SIMD backends spell them as the instruction's immediate form.
//I32x4_swapEndianness reverses all 16 bytes, I32x4_swapEndianness32 the 4 of each lane.

#if _SIMD == SIMD_SSE
	#define VEC4I_SSE_GUARD
	#include "types/math/vec4i_sse.inc.h"
#elif _SIMD == SIMD_WASM
	#define VEC4I_WASM_GUARD
	#include "types/math/vec4i_wasm.inc.h"
#elif _SIMD == SIMD_NEON
	#define VEC4I_NEON_GUARD
	#include "types/math/vec4i_neon.inc.h"
#else
	#define VEC4I_NONE_GUARD
	#include "types/math/vec4i_none.inc.h"
#endif

#if _SIMD != SIMD_SSE && _SIMD != SIMD_WASM
	static inline I32x4 I32x4_negate(I32x4 a) { return I32x4_sub(I32x4_zero(), a); }
	static inline I32x4 I32x4_one() { return I32x4_xxxx4(1); }
#endif

static inline I32x4 I32x4_bitsF32x4(F32x4 a) {
	const void *aptr = &a;
	return *(const I32x4*) aptr;
}

//Constants

static inline I32x4 I32x4_two() { return I32x4_xxxx4(2); }
static inline I32x4 I32x4_negOne() { return I32x4_xxxx4(-1); }
static inline I32x4 I32x4_negTwo() { return I32x4_xxxx4(-2); }

//Swizzles and shizzle

#if _SIMD != SIMD_NONE

	static inline void I32x4_setXRef(I32x4 *a, I32 v) { if (a) *a = I32x4_create4(v, I32x4_y(*a), I32x4_z(*a), I32x4_w(*a)); }
	static inline void I32x4_setYRef(I32x4 *a, I32 v) { if (a) *a = I32x4_create4(I32x4_x(*a), v, I32x4_z(*a), I32x4_w(*a)); }
	static inline void I32x4_setZRef(I32x4 *a, I32 v) { if (a) *a = I32x4_create4(I32x4_x(*a), I32x4_y(*a), v, I32x4_w(*a)); }
	static inline void I32x4_setWRef(I32x4 *a, I32 v) { if (a) *a = I32x4_create4(I32x4_x(*a), I32x4_y(*a), I32x4_z(*a), v); }

	static inline I32x4 I32x4_setCopy(I32x4 a, U8 i, I32 v) {
		switch (i & 3) {
			case 0:        return I32x4_setXCopy(a, v);
			case 1:        return I32x4_setYCopy(a, v);
			case 2:        return I32x4_setZCopy(a, v);
			default:       return I32x4_setWCopy(a, v);
		}
	}

	static inline void I32x4_setRef(I32x4 *a, U8 i, I32 v) {
		switch (i & 3) {
			case 0:        I32x4_setXRef(a, v);    break;
			case 1:        I32x4_setYRef(a, v);    break;
			case 2:        I32x4_setZRef(a, v);    break;
			default:       I32x4_setWRef(a, v);
		}
	}

	static inline I32 I32x4_get(I32x4 a, U8 i) {
		switch (i & 3) {
			case 0:        return I32x4_x(a);
			case 1:        return I32x4_y(a);
			case 2:        return I32x4_z(a);
			default:       return I32x4_w(a);
		}
	}

#endif

#if !_SIMD_HAS_SVML
	static inline I32x4 I32x4_div(I32x4 a, I32x4 b) { NONE_OP4I(I32x4_get(a, i) / I32x4_get(b, i)); }
#endif

//Arithmetic

static inline I32x4 I32x4_complement(I32x4 a) { return I32x4_sub(I32x4_one(), a); }

//Rotate left (<<<)
static inline I32x4 I32x4_rol(I32x4 a, U8 bits) {
	bits &= 31;
	return I32x4_or(I32x4_lsh32(a, bits), I32x4_rsh32(a, 32 - bits));
}

//Rotate right (>>>)
static inline I32x4 I32x4_ror(I32x4 a, U8 bits) {
	bits &= 31;
	return I32x4_or(I32x4_rsh32(a, bits), I32x4_lsh32(a, 32 - bits));
}

static inline I32x4 I32x4_pow2(I32x4 a) { return I32x4_mul(a, a); }

//Floor modulo has the divisor's sign; a zero divisor is undefined.
static inline I32x4 I32x4_mod(I32x4 v, I32x4 d) {

	//Multiples of -1 have zero remainder; zero the dividend to keep I32_MIN / -1 representable.
	v = I32x4_and(v, I32x4_neqMask(d, I32x4_negOne()));

	const I32x4 zero = I32x4_zero();
	const I32x4 r = I32x4_sub(v, I32x4_mul(I32x4_div(v, d), d));
	const I32x4 adjust = I32x4_and(I32x4_neqMask(r, zero), I32x4_ltMask(I32x4_xor(r, d), zero));

	return I32x4_add(r, I32x4_and(adjust, d));
}

static inline I32x4 I32x4_clamp(I32x4 a, I32x4 mi, I32x4 ma) { return I32x4_max(mi, I32x4_min(ma, a)); }

//Zero has no sign here either, and abs is the difference rather than a multiply by one.

static inline I32x4 I32x4_sign(I32x4 v) {
	return I32x4_sub(I32x4_ltMask(v, I32x4_zero()), I32x4_gtMask(v, I32x4_zero()));
}

static inline I32x4 I32x4_abs(I32x4 v) { return I32x4_max(v, I32x4_sub(I32x4_zero(), v)); }

//Boolean

static inline Bool I32x4_all(I32x4 a) { return I32x4_reduce(I32x4_neq(a, I32x4_zero())) == 4; }
static inline Bool I32x4_any(I32x4 a) { return I32x4_reduce(I32x4_neq(a, I32x4_zero())); }

static inline Bool I32x4_eq4(I32x4 a, I32x4 b) { return I32x4_all(I32x4_eq(a, b)); }
static inline Bool I32x4_neq4(I32x4 a, I32x4 b) { return !I32x4_eq4(a, b); }

//a where cond is nonzero and b where it is zero, a bitwise blend like F32x4_select.

static inline I32x4 I32x4_select(I32x4 cond, I32x4 a, I32x4 b) {
	return I32x4_selectMask(I32x4_eqMask(cond, I32x4_zero()), b, a);
}

//Generic helper functions
//Adapted from https://stackoverflow.com/questions/17610696/shift-a-m128i-of-n-bits

static inline I32x4 I32x4_lsh128(I32x4 a, U8 bits) {

	const I32x4 b = a;
	a = I32x4_lshElementsConst(a, 2);

	if (bits >= 64)
		return I32x4_lsh64(a, bits - 64);

	a = I32x4_rsh64(a, 64 - bits);
	return I32x4_or(I32x4_lsh64(b, bits), a);
}

static inline I32x4 I32x4_rsh128(I32x4 a, U8 bits) {

	const I32x4 b = a;
	a = I32x4_rshElementsConst(a, 2);

	if (bits >= 64)
		return I32x4_rsh64(a, bits - 64);

	a = I32x4_lsh64(a, 64 - bits);
	return I32x4_or(I32x4_rsh64(b, bits), a);
}

//Construction

static inline I32x4 I32x4_load1(const void *arr) {
	I32x4 result = I32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(I32)), Buffer_createRefConst(arr, sizeof(I32)));
	return result;
}

static inline I32x4 I32x4_load2(const void *arr) {
	I32x4 result = I32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(I32) * 2), Buffer_createRefConst(arr, sizeof(I32) * 2));
	return result;
}

static inline I32x4 I32x4_load3(const void *arr) {
	I32x4 result = I32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(I32) * 3), Buffer_createRefConst(arr, sizeof(I32) * 3));
	return result;
}

static inline I32x4 I32x4_load4(const void *arr) {
	I32x4 result = I32x4_zero();

	if (arr) Buffer_memcpy(Buffer_createRef(&result, sizeof(I32) * 4), Buffer_createRefConst(arr, sizeof(I32) * 4));
	return result;
}

//Writes the low components to possibly misaligned memory, leaving whatever follows them untouched.
//NULL is a write that does nothing, which mirrors the loads above returning zero for it.

static inline void I32x4_store1(void *arr, I32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(I32)), Buffer_createRefConst(&a, sizeof(I32)));
}

static inline void I32x4_store2(void *arr, I32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(I32) * 2), Buffer_createRefConst(&a, sizeof(I32) * 2));
}

static inline void I32x4_store3(void *arr, I32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(I32) * 3), Buffer_createRefConst(&a, sizeof(I32) * 3));
}

static inline void I32x4_store4(void *arr, I32x4 a) {
	if (arr) Buffer_memcpy(Buffer_createRef(arr, sizeof(I32) * 4), Buffer_createRefConst(&a, sizeof(I32) * 4));
}

#ifdef __cplusplus
	}
#endif
