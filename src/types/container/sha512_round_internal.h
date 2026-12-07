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

//types/container/sha512_round_internal.h

#pragma once
#include "types/base/mathi.h"

#if _COMPILER == COMPILER_MSVC
	#include <intrin.h>
#endif

#ifdef __cplusplus
	extern "C" {
#endif

//Internal to the SHA-512 block functions (FIPS 180-4): the round constants and one round on scalar words.
//The table lives in buffer_sha512.c; every block function (portable, AVX2, AVX512) uses the same rounds.

extern const U64 SHA512_K[80];

//One round with wk = W[t] + K[t]; the caller rotates the eight names, and ab / bc carry a ^ b into the next round's Maj.

#define SHA512_ROUND(a, b, c, d, e, f, g, h, ab, bc, wk) {                                              \
	h += (wk) + ((e & f) ^ (~e & g)) + (U64_ror(e, 14) ^ U64_ror(e, 18) ^ U64_ror(e, 41));              \
	d += h;                                                                                             \
	ab = a ^ b;                                                                                         \
	h += (U64_ror(a, 28) ^ U64_ror(a, 34) ^ U64_ror(a, 39)) + ((ab & bc) ^ b);                          \
}

//Keeps the W + K ring in memory and orders its stores before the round loads that read it.

#if _COMPILER == COMPILER_MSVC
	#define SHA512_RING_BARRIER(ring) _ReadWriteBarrier()
#else
	#define SHA512_RING_BARRIER(ring) __asm__ volatile("" : : "r"(ring) : "memory")
#endif

//Four rounds; the next group of four starts at e, f, g, h, a, b, c, d with the same carry names.

#define SHA512_ROUNDS4(a, b, c, d, e, f, g, h, ab, bc, wk) {                                                \
	SHA512_ROUND(a, b, c, d, e, f, g, h, ab, bc, (wk)[0]);                                              \
	SHA512_ROUND(h, a, b, c, d, e, f, g, bc, ab, (wk)[1]);                                              \
	SHA512_ROUND(g, h, a, b, c, d, e, f, ab, bc, (wk)[2]);                                              \
	SHA512_ROUND(f, g, h, a, b, c, d, e, bc, ab, (wk)[3]);                                              \
}

#ifdef __cplusplus
	}
#endif
