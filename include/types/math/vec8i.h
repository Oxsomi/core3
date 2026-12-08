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

//types/math/vec8i.h
//I32x8 on every target: the AVX2 register on SSE (vec8i_sse.h), two I32x4 halves elsewhere.

#pragma once
#include "types/math/vec4i.h"
#include "types/base/mathi.h"

#if _SIMD == SIMD_SSE
	#include "types/math/vec8i_sse.h"
#else

	#ifdef __cplusplus
		extern "C" {
	#endif

	#define I32X8_AVX2

	typedef struct I32x8 {
		I32x4 v[2];
	} I32x8;

	static inline I32x8 I32x8_zero() {
		I32x8 r;
		r.v[0] = r.v[1] = I32x4_zero();
		return r;
	}

	static inline I32x8 I32x8_load(const void *addr) {
		I32x8 r;
		r.v[0] = I32x4_load4(addr);
		r.v[1] = I32x4_load4((const U8*) addr + sizeof(I32x4));
		return r;
	}

	static inline void I32x8_store(void *addr, I32x8 v) {
		I32x4_store4(addr, v.v[0]);
		I32x4_store4((U8*) addr + sizeof(I32x4), v.v[1]);
	}

	static inline I32x8 I32x8_xor(I32x8 a, I32x8 b) {
		a.v[0] = I32x4_xor(a.v[0], b.v[0]);
		a.v[1] = I32x4_xor(a.v[1], b.v[1]);
		return a;
	}

	static inline I32x8 I32x8_or(I32x8 a, I32x8 b) {
		a.v[0] = I32x4_or(a.v[0], b.v[0]);
		a.v[1] = I32x4_or(a.v[1], b.v[1]);
		return a;
	}

	static inline I32x8 I32x8_addI64x4(I32x8 a, I32x8 b) {
		a.v[0] = I32x4_addI64x2(a.v[0], b.v[0]);
		a.v[1] = I32x4_addI64x2(a.v[1], b.v[1]);
		return a;
	}

	static inline I32x8 I32x8_lsh64(I32x8 a, U8 bits) {
		a.v[0] = I32x4_lsh64(a.v[0], bits);
		a.v[1] = I32x4_lsh64(a.v[1], bits);
		return a;
	}

	static inline I32x8 I32x8_rsh64(I32x8 a, U8 bits) {
		a.v[0] = I32x4_rsh64(a.v[0], bits);
		a.v[1] = I32x4_rsh64(a.v[1], bits);
		return a;
	}

	static inline I32x8 I32x8_swapEndianness64x4(I32x8 a) {
		a.v[0] = I32x4_swapEndianness64x2(a.v[0]);
		a.v[1] = I32x4_swapEndianness64x2(a.v[1]);
		return a;
	}

	static inline I32x8 I32x8_combineRightShift(I32x8 a, I32x8 b, U8 v) {

		I32x8 r = I32x8_zero();

		if (v < 4) {
			r.v[0] = I32x4_combineRightShift(b.v[1], b.v[0], v);
			r.v[1] = I32x4_combineRightShift(a.v[0], b.v[1], v);
		}

		else if (v < 8) {
			r.v[0] = I32x4_combineRightShift(a.v[0], b.v[1], v - 4);
			r.v[1] = I32x4_combineRightShift(a.v[1], a.v[0], v - 4);
		}

		return r;
	}

	#ifdef __cplusplus
		}
	#endif

#endif

#ifdef __cplusplus
	extern "C" {
#endif

//Rotate each U64 lane right (>>>) or left (<<<); a whole number of bytes is one byte shuffle where the target has one.

I32X8_AVX2 static inline I32x8 I32x8_ror64(I32x8 a, U8 bits) {

	bits &= 63;

	#if _SIMD == SIMD_SSE

		if (!(bits & 7)) {
			const U64 lo = U64_ror(0x0706050403020100, bits), hi = lo + 0x0808080808080808;
			return _mm256_shuffle_epi8(a, _mm256_set_epi64x((I64) hi, (I64) lo, (I64) hi, (I64) lo));
		}

	#endif

	return I32x8_or(I32x8_rsh64(a, bits), I32x8_lsh64(a, 64 - bits));
}

I32X8_AVX2 static inline I32x8 I32x8_rol64(I32x8 a, U8 bits) { return I32x8_ror64(a, (64 - (bits & 63)) & 63); }

#ifdef __cplusplus
	}
#endif
