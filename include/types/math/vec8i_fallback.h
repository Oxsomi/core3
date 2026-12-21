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

//types/math/vec8i_fallback.h
//I32x8 as two I32x4 halves (v[0] holds elements 0-3), with the results of the AVX2 ops in vec8i_sse.h.

#pragma once
#include "types/math/vec4i.h"
#include <stdalign.h>

#ifdef __cplusplus
	extern "C" {
#endif

//32 byte aligned like the AVX2 register in vec8i_sse.h, so I32x8 has one layout in every translation unit.

typedef struct I32x8 {
	alignas(32) I32x4 v[2];
} I32x8;

//Every op is forced inline: a call would pass both halves through memory.

__forceinline__ static I32x8 I32x8_create4_4(I32x4 a, I32x4 b) {
	I32x8 r;
	r.v[0] = a;
	r.v[1] = b;
	return r;
}

__forceinline__ static I32x8 I32x8_xx4(I32x4 a) { return I32x8_create4_4(a, a); }
__forceinline__ static I32x8 I32x8_zero() { return I32x8_xx4(I32x4_zero()); }

__forceinline__ static I32x8 I32x8_load(const void *addr) {
	return I32x8_create4_4(I32x4_load4(addr), I32x4_load4((const U8*) addr + sizeof(I32x4)));
}

__forceinline__ static void I32x8_store(void *addr, I32x8 v) {
	I32x4_store4(addr, v.v[0]);
	I32x4_store4((U8*) addr + sizeof(I32x4), v.v[1]);
}

__forceinline__ static I32x8 I32x8_xor(I32x8 a, I32x8 b) {
	return I32x8_create4_4(I32x4_xor(a.v[0], b.v[0]), I32x4_xor(a.v[1], b.v[1]));
}

__forceinline__ static I32x8 I32x8_or(I32x8 a, I32x8 b) {
	return I32x8_create4_4(I32x4_or(a.v[0], b.v[0]), I32x4_or(a.v[1], b.v[1]));
}

//U64 lanes. A shift count of 64 or more gives zero.

__forceinline__ static I32x8 I32x8_addI64x4(I32x8 a, I32x8 b) {
	return I32x8_create4_4(I32x4_addI64x2(a.v[0], b.v[0]), I32x4_addI64x2(a.v[1], b.v[1]));
}

__forceinline__ static I32x8 I32x8_lsh64(I32x8 a, U8 bits) {
	return I32x8_create4_4(I32x4_lsh64(a.v[0], bits), I32x4_lsh64(a.v[1], bits));
}

__forceinline__ static I32x8 I32x8_rsh64(I32x8 a, U8 bits) {
	return I32x8_create4_4(I32x4_rsh64(a.v[0], bits), I32x4_rsh64(a.v[1], bits));
}

__forceinline__ static I32x8 I32x8_ror64(I32x8 a, U8 bits) {
	return I32x8_create4_4(I32x4_ror64(a.v[0], bits), I32x4_ror64(a.v[1], bits));
}

__forceinline__ static I32x8 I32x8_swapEndianness64x4(I32x8 a) {
	return I32x8_create4_4(I32x4_swapEndianness64x2(a.v[0]), I32x4_swapEndianness64x2(a.v[1]));
}

//The eight elements of b followed by the eight of a, shifted down by v elements; v over 7 gives zero.

__forceinline__ static I32x8 I32x8_combineRightShift(I32x8 a, I32x8 b, U8 v) {

	if (v < 4)
		return I32x8_create4_4(
			I32x4_combineRightShift(b.v[1], b.v[0], v), I32x4_combineRightShift(a.v[0], b.v[1], v)
		);

	if (v < 8)
		return I32x8_create4_4(
			I32x4_combineRightShift(a.v[0], b.v[1], v - 4), I32x4_combineRightShift(a.v[1], a.v[0], v - 4)
		);

	return I32x8_zero();
}

//As the AVX2 instructions, these work on each half: elements and bytes stay within their I32x4.

__forceinline__ static I32x8 I32x8_lshElements(I32x8 a, U8 elementCount) {
	return I32x8_create4_4(I32x4_lshElements(a.v[0], elementCount), I32x4_lshElements(a.v[1], elementCount));
}

__forceinline__ static I32x8 I32x8_rshElements(I32x8 a, U8 elementCount) {
	return I32x8_create4_4(I32x4_rshElements(a.v[0], elementCount), I32x4_rshElements(a.v[1], elementCount));
}

__forceinline__ static I32x8 I32x8_lsh32(I32x8 a, U8 bits) {
	return I32x8_create4_4(I32x4_lsh32(a.v[0], bits), I32x4_lsh32(a.v[1], bits));
}

__forceinline__ static I32x8 I32x8_rsh32(I32x8 a, U8 bits) {
	return I32x8_create4_4(I32x4_rsh32(a.v[0], bits), I32x4_rsh32(a.v[1], bits));
}

__forceinline__ static I32x8 I32x8_swapEndianness(I32x8 v) {
	return I32x8_create4_4(I32x4_swapEndianness(v.v[0]), I32x4_swapEndianness(v.v[1]));
}

__forceinline__ static I32x8 I32x8_swapEndiannessI32x4(I32x8 v) { return I32x8_swapEndianness(v); }

__forceinline__ static I32x4 I32x8_getI32x4(I32x8 v, U8 i) { return v.v[i == 1]; }
__forceinline__ static I32x8 I32x8_yxI32x4(I32x8 v) { return I32x8_create4_4(v.v[1], v.v[0]); }

#ifdef __cplusplus
	}
#endif
