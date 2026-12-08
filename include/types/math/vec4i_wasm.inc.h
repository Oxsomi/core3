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

//types/math/vec4i_wasm.inc.h

#pragma once
#include <wasm_simd128.h>

#ifndef VEC4I_WASM_GUARD
	#error Vec4i wasm guard was undefined, this likely indicates include of vec4i_wasm.h was attempted instead of vec4i.h
#endif

//Loads

static inline I32x4 I32x4_fromF32x4(F32x4 a) {

	const v128_t valid = wasm_v128_and(
		wasm_f32x4_ge(a, wasm_f32x4_splat(-2147483648.0f)), wasm_f32x4_lt(a, wasm_f32x4_splat(2147483648.0f))
	);

	return wasm_v128_bitselect(wasm_i32x4_trunc_sat_f32x4(a), wasm_i32x4_splat(-2147483647 - 1), valid);
}

static inline I32x4 I32x4_fromF32x4Unsigned(F32x4 a) { return wasm_u32x4_trunc_sat_f32x4(a); }

static inline I32x4 I32x4_createFromU64x2(U64 i0, U64 i1) { return wasm_u64x2_make(i0, i1); }

//Swizzles

static inline I32 I32x4_x(I32x4 a) { return wasm_i32x4_extract_lane(a, 0); }
static inline I32 I32x4_y(I32x4 a) { return wasm_i32x4_extract_lane(a, 1); }
static inline I32 I32x4_z(I32x4 a) { return wasm_i32x4_extract_lane(a, 2); }
static inline I32 I32x4_w(I32x4 a) { return wasm_i32x4_extract_lane(a, 3); }

static inline I32x4 I32x4_setXCopy(I32x4 a, I32 v) { return wasm_i32x4_replace_lane(a, 0, v); }
static inline I32x4 I32x4_setYCopy(I32x4 a, I32 v) { return wasm_i32x4_replace_lane(a, 1, v); }
static inline I32x4 I32x4_setZCopy(I32x4 a, I32 v) { return wasm_i32x4_replace_lane(a, 2, v); }
static inline I32x4 I32x4_setWCopy(I32x4 a, I32 v) { return wasm_i32x4_replace_lane(a, 3, v); }

//Trunc & reduce

static inline I32x4 I32x4_trunc2(I32x4 a) { return wasm_v128_and(a, wasm_i32x4_make(-1, -1, 0, 0)); }
static inline I32x4 I32x4_trunc3(I32x4 a) { return wasm_v128_and(a, wasm_i32x4_make(-1, -1, -1, 0)); }

//SIMD128 has no horizontal add, so this sums lanewise through two shuffles rather than two hadds.

static inline I32 I32x4_reduce(I32x4 a) {
	const I32x4 pairs = wasm_i32x4_add(a, wasm_i32x4_shuffle(a, a, 2, 3, 0, 1));
	return wasm_i32x4_extract_lane(wasm_i32x4_add(pairs, wasm_i32x4_shuffle(pairs, pairs, 1, 0, 3, 2)), 0);
}

//Arithmetic

static inline I32x4 I32x4_add(I32x4 a, I32x4 b) { return wasm_i32x4_add(a, b); }
static inline I32x4 I32x4_sub(I32x4 a, I32x4 b) { return wasm_i32x4_sub(a, b); }
static inline I32x4 I32x4_mul(I32x4 a, I32x4 b) { return wasm_i32x4_mul(a, b); }

static inline I32x4 I32x4_addI64x2(I32x4 a, I32x4 b) { return wasm_i64x2_add(a, b); }

//No widening 32x32->64 multiply of the even lanes, so the two products are formed explicitly.

static inline I32x4 I32x4_mulU32x2AsU64x2(I32x4 a, I32x4 b) {
	const U64 a0 = (U32) wasm_i32x4_extract_lane(a, 0), b0 = (U32) wasm_i32x4_extract_lane(b, 0);
	const U64 a1 = (U32) wasm_i32x4_extract_lane(a, 2), b1 = (U32) wasm_i32x4_extract_lane(b, 2);
	return wasm_u64x2_make(a0 * b0, a1 * b1);
}

static inline I32x4 I32x4_negate(I32x4 a) { return wasm_i32x4_neg(a); }

//Clamps

static inline I32x4 I32x4_min(I32x4 a, I32x4 b) { return wasm_i32x4_min(a, b); }
static inline I32x4 I32x4_max(I32x4 a, I32x4 b) { return wasm_i32x4_max(a, b); }

//Comparison

static inline I32x4 I32x4_one() { return I32x4_xxxx4(1); }

static inline I32x4 I32x4_eqMask(I32x4 a, I32x4 b) { return wasm_i32x4_eq(a, b); }
static inline I32x4 I32x4_neqMask(I32x4 a, I32x4 b) { return wasm_i32x4_ne(a, b); }
static inline I32x4 I32x4_geqMask(I32x4 a, I32x4 b) { return wasm_i32x4_ge(a, b); }
static inline I32x4 I32x4_gtMask(I32x4 a, I32x4 b) { return wasm_i32x4_gt(a, b); }
static inline I32x4 I32x4_leqMask(I32x4 a, I32x4 b) { return wasm_i32x4_le(a, b); }
static inline I32x4 I32x4_ltMask(I32x4 a, I32x4 b) { return wasm_i32x4_lt(a, b); }

static inline I32x4 I32x4_geqUnsignedMask(I32x4 a, I32x4 b) { return wasm_u32x4_ge(a, b); }
static inline I32x4 I32x4_gtUnsignedMask(I32x4 a, I32x4 b) { return wasm_u32x4_gt(a, b); }
static inline I32x4 I32x4_leqUnsignedMask(I32x4 a, I32x4 b) { return wasm_u32x4_le(a, b); }
static inline I32x4 I32x4_ltUnsignedMask(I32x4 a, I32x4 b) { return wasm_u32x4_lt(a, b); }

static inline I32x4 I32x4_selectMask(I32x4 mask, I32x4 a, I32x4 b) { return wasm_v128_bitselect(a, b, mask); }

static inline I32x4 I32x4_maskToOne(I32x4 mask) { return wasm_u32x4_shr(mask, 31); }

static inline I32x4 I32x4_eq(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_eqMask(a, b)); }
static inline I32x4 I32x4_neq(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_neqMask(a, b)); }
static inline I32x4 I32x4_geq(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_geqMask(a, b)); }
static inline I32x4 I32x4_gt(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_gtMask(a, b)); }
static inline I32x4 I32x4_leq(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_leqMask(a, b)); }
static inline I32x4 I32x4_lt(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_ltMask(a, b)); }

static inline I32x4 I32x4_geqUnsigned(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_geqUnsignedMask(a, b)); }
static inline I32x4 I32x4_gtUnsigned(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_gtUnsignedMask(a, b)); }
static inline I32x4 I32x4_leqUnsigned(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_leqUnsignedMask(a, b)); }
static inline I32x4 I32x4_ltUnsigned(I32x4 a, I32x4 b) { return I32x4_maskToOne(I32x4_ltUnsignedMask(a, b)); }

//Bitwise

static inline I32x4 I32x4_or(I32x4 a, I32x4 b) { return wasm_v128_or(a, b); }
static inline I32x4 I32x4_and(I32x4 a, I32x4 b) { return wasm_v128_and(a, b); }
static inline I32x4 I32x4_andnot(I32x4 a, I32x4 b) { return wasm_v128_and(wasm_v128_not(a), b); }
static inline I32x4 I32x4_xor(I32x4 a, I32x4 b) { return wasm_v128_xor(a, b); }
static inline I32x4 I32x4_not(I32x4 a) { return wasm_v128_not(a); }

//Byte-wise element shifts. wasm_i8x16_shuffle indexes 0-15 into its first vector and 16-31 into its second, so shifting
// in zeros selects bytes of a zero vector.

#define I32X4_LSH_BYTE(i, n) ((i) < 4 * (n) ? (i) : 16 + (i) - 4 * (n))

#define I32x4_lshElementsConst(a, n) wasm_i8x16_shuffle(                                                   \
	I32x4_zero(), (a),                                                                                     \
	I32X4_LSH_BYTE(0, n), I32X4_LSH_BYTE(1, n), I32X4_LSH_BYTE(2, n), I32X4_LSH_BYTE(3, n),                \
	I32X4_LSH_BYTE(4, n), I32X4_LSH_BYTE(5, n), I32X4_LSH_BYTE(6, n), I32X4_LSH_BYTE(7, n),                \
	I32X4_LSH_BYTE(8, n), I32X4_LSH_BYTE(9, n), I32X4_LSH_BYTE(10, n), I32X4_LSH_BYTE(11, n),              \
	I32X4_LSH_BYTE(12, n), I32X4_LSH_BYTE(13, n), I32X4_LSH_BYTE(14, n), I32X4_LSH_BYTE(15, n)             \
)

#define I32x4_rshElementsConst(a, n) wasm_i8x16_shuffle(                                                   \
	(a), I32x4_zero(),                                                                                     \
	4 * (n), 1 + 4 * (n), 2 + 4 * (n), 3 + 4 * (n), 4 + 4 * (n), 5 + 4 * (n), 6 + 4 * (n), 7 + 4 * (n),   \
	8 + 4 * (n), 9 + 4 * (n), 10 + 4 * (n), 11 + 4 * (n), 12 + 4 * (n), 13 + 4 * (n), 14 + 4 * (n),       \
	15 + 4 * (n)                                                                                           \
)

#define I32x4_lsh32Const(a, n) wasm_i32x4_shl((a), (n))
#define I32x4_rsh32Const(a, n) wasm_u32x4_shr((a), (n))

//Defined inline rather than out of line as the SSE backend does: SIMD128's shifts take a runtime count,
// so there is no need for the switch over every immediate that sse_vec.c has to spell out.
//SIMD128 masks that count against the lane width though (mod 32 for the 32 bit lanes, mod 64 for the 64
// bit ones), so a count at or past the width wraps to that remainder rather than clearing the vector.
//The scalar reference and the SSE and NEON backends all give zero there, and I32x4_lsh128 / I32x4_rsh128
// rely on it: both shift by 64 - bits, which is the full lane width when bits is 0.
//The count is therefore checked before it reaches the intrinsic.

static inline I32x4 I32x4_lsh32(I32x4 a, U8 bits) { return bits >= 32 ? I32x4_zero() : wasm_i32x4_shl(a, bits); }
static inline I32x4 I32x4_rsh32(I32x4 a, U8 bits) { return bits >= 32 ? I32x4_zero() : wasm_u32x4_shr(a, bits); }
static inline I32x4 I32x4_lsh64(I32x4 a, U8 bits) { return bits >= 64 ? I32x4_zero() : wasm_i64x2_shl(a, bits); }
static inline I32x4 I32x4_rsh64(I32x4 a, U8 bits) { return bits >= 64 ? I32x4_zero() : wasm_u64x2_shr(a, bits); }

//SHA256 helper functions

static inline I32x4 I32x4_shuffleBytes(I32x4 a, I32x4 b) { return wasm_i8x16_swizzle(a, b); }

//wasm_v128_bitselect picks from a where the mask bit is set, so the per element mask is built directly
// instead of enumerating every blend immediate the way _mm_blend_epi16 requires.

static inline I32x4 I32x4_blend(I32x4 a, I32x4 b, U8 xyzw) {
	const I32x4 mask = wasm_i32x4_make(
		(xyzw & 1) ? -1 : 0,
		(xyzw & 2) ? -1 : 0,
		(xyzw & 4) ? -1 : 0,
		(xyzw & 8) ? -1 : 0
	);

	return wasm_v128_bitselect(b, a, mask);
}

static inline I32x4 I32x4_combineRightShift(I32x4 a, I32x4 b, U8 v) {
	switch (v) {
		case 0:     return b;
		case 1:     return wasm_i8x16_shuffle(b, a, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19);
		case 2:     return wasm_i8x16_shuffle(b, a, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23);
		case 3:     return wasm_i8x16_shuffle(b, a, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27);
		default:    return I32x4_zero();
	}
}

//Reverses all 16 bytes, not just the bytes within each lane: the scalar reference swaps the four 32 bit
// lanes to wzyx AND byte swaps inside each, and the SSE mask (_mm_set_epi8 takes its arguments highest
// byte first) is a full reversal too. A per lane swap alone leaves the lane order wrong, which shows up
// as a GHASH tag mismatch in aes128gcm rather than anywhere obvious.

static inline I32x4 I32x4_swapEndianness(I32x4 v) {
	return wasm_i8x16_shuffle(v, v, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0);
}

static inline I32x4 I32x4_swapEndianness32(I32x4 v) {
	return wasm_i8x16_shuffle(v, v, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
}
