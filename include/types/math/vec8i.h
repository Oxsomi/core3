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
//I32x8 on every target: one AVX2 register in a source built for AVX2 (vec8i_sse.h), two I32x4 halves everywhere else
// (vec8i_fallback.h), x64 without AVX2 included.

#pragma once
#include "types/math/vec4i.h"

#if _SIMD == SIMD_SSE && defined(__AVX2__)
	#include "types/math/vec8i_sse.h"
#else
	#include "types/math/vec8i_fallback.h"
#endif

#ifdef __cplusplus
	extern "C" {
#endif

//Rotate each U64 lane left (<<<); I32x8_ror64 rotates right.

__forceinline__ static I32x8 I32x8_rol64(I32x8 a, U8 bits) { return I32x8_ror64(a, (64 - (bits & 63)) & 63); }

#ifdef __cplusplus
	}
#endif
