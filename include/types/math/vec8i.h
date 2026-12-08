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

#pragma once
#include "types/base/platform_types.h"

//I32x8, for the 8 block AES-GCM kernel: one AVX2 register on x64 and a pair of NEON registers on ARM, with the same
// operations. The Const ones take their count or selector as a constant, as the I32x4 Const forms do.
//I32x8_aesWhiten, I32x8_aesRound and I32x8_aesRoundLast take the round keys as AES_whiten, AES_round and AES_roundLast do.

#if _SIMD == SIMD_SSE
	#include "types/math/vec8i_sse.h"
#elif _SIMD == SIMD_NEON
	#include "types/math/vec8i_neon.h"
#endif
