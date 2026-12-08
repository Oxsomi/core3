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

//types/math/vec8i_neon.h

#pragma once
#include "types/math/vec4i.h"
#include "types/math/u128_base.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A pair of I32x4 stands in for AVX2's 256 bit register, so a kernel written for I32x8 keeps twice the blocks in flight
// rather than using wider instructions. Each operation is its I32x4 one on both halves.

typedef struct I32x8 { I32x4 lo, hi; } I32x8;

static __forceinline__ I32x8 I32x8_create4_4(I32x4 lo, I32x4 hi) { I32x8 r; r.lo = lo; r.hi = hi; return r; }
static __forceinline__ I32x8 I32x8_zero() { return I32x8_create4_4(I32x4_zero(), I32x4_zero()); }
static __forceinline__ I32x8 I32x8_xx4(I32x4 a) { return I32x8_create4_4(a, a); }

static __forceinline__ I32x8 I32x8_load(const void *addr) {
	return I32x8_create4_4(vld1q_s32((const I32*) addr), vld1q_s32((const I32*) addr + 4));
}

static __forceinline__ void I32x8_store(void *addr, I32x8 v) {
	vst1q_s32((I32*) addr, v.lo);
	vst1q_s32((I32*) addr + 4, v.hi);
}

static __forceinline__ I32x4 I32x8_lo(I32x8 v) { return v.lo; }
static __forceinline__ I32x4 I32x8_hi(I32x8 v) { return v.hi; }

static __forceinline__ I32x8 I32x8_xor(I32x8 a, I32x8 b) {
	return I32x8_create4_4(I32x4_xor(a.lo, b.lo), I32x4_xor(a.hi, b.hi));
}

static __forceinline__ I32x8 I32x8_or(I32x8 a, I32x8 b) {
	return I32x8_create4_4(I32x4_or(a.lo, b.lo), I32x4_or(a.hi, b.hi));
}

static __forceinline__ I32x8 I32x8_add(I32x8 a, I32x8 b) {
	return I32x8_create4_4(I32x4_add(a.lo, b.lo), I32x4_add(a.hi, b.hi));
}

static __forceinline__ I32x8 I32x8_swapEndianness32(I32x8 v) {
	return I32x8_create4_4(I32x4_swapEndianness32(v.lo), I32x4_swapEndianness32(v.hi));
}

static __forceinline__ I32x8 I32x8_aesWhiten(I32x8 a, I32x8 k0) {
	(void) k0;
	return a;
}

static __forceinline__ I32x8 I32x8_aesRound(I32x8 a, I32x8 kBefore, I32x8 kAfter) {
	(void) kAfter;
	return I32x8_create4_4(
		vreinterpretq_s32_u8(vaesmcq_u8(vaeseq_u8(vreinterpretq_u8_s32(a.lo), vreinterpretq_u8_s32(kBefore.lo)))),
		vreinterpretq_s32_u8(vaesmcq_u8(vaeseq_u8(vreinterpretq_u8_s32(a.hi), vreinterpretq_u8_s32(kBefore.hi))))
	);
}

static __forceinline__ I32x8 I32x8_aesRoundLast(I32x8 a, I32x8 kBefore, I32x8 kAfter) {
	return I32x8_create4_4(
		veorq_s32(vreinterpretq_s32_u8(vaeseq_u8(vreinterpretq_u8_s32(a.lo), vreinterpretq_u8_s32(kBefore.lo))), kAfter.lo),
		veorq_s32(vreinterpretq_s32_u8(vaeseq_u8(vreinterpretq_u8_s32(a.hi), vreinterpretq_u8_s32(kBefore.hi))), kAfter.hi)
	);
}

//Both swaps reverse the 16 bytes of each half, as AVX2's per lane byte shuffle does.

static __forceinline__ I32x8 I32x8_swapEndianness(I32x8 v) {
	return I32x8_create4_4(I32x4_swapEndianness(v.lo), I32x4_swapEndianness(v.hi));
}

static __forceinline__ I32x8 I32x8_swapEndiannessI32x4(I32x8 v) { return I32x8_swapEndianness(v); }
static __forceinline__ I32x8 I32x8_yxI32x4(I32x8 v) { return I32x8_create4_4(v.hi, v.lo); }

#define I32x8_lshElementsConst(a, n) I32x8_create4_4(I32x4_lshElementsConst((a).lo, n), I32x4_lshElementsConst((a).hi, n))
#define I32x8_rshElementsConst(a, n) I32x8_create4_4(I32x4_rshElementsConst((a).lo, n), I32x4_rshElementsConst((a).hi, n))
#define I32x8_lsh32Const(a, n) I32x8_create4_4(I32x4_lsh32Const((a).lo, n), I32x4_lsh32Const((a).hi, n))
#define I32x8_rsh32Const(a, n) I32x8_create4_4(I32x4_rsh32Const((a).lo, n), I32x4_rsh32Const((a).hi, n))

#define I32x8_clmul64Const(a, b, imm) \
	I32x8_create4_4(I32x4_clmul64Const((a).lo, (b).lo, imm), I32x4_clmul64Const((a).hi, (b).hi, imm))

#define HAS_CLMUL64x2
#define HAS_AESx2

#ifdef __cplusplus
	}
#endif
