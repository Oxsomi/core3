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

//types/container/buffer_sha256_internal.h

#pragma once
#include "types/container/buffer.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A whole SHA-256 implementation: hashes buf into the eight state words of output.

typedef void (*Buffer_sha256Fn)(const Buffer buf, U32 *output);

//The SHA-256 implementation that needs a CPU check: the CPU's SHA-256 instructions (SHA-NI / ARMv8 SHA2).

#if _SIMD == SIMD_SSE || _SIMD == SIMD_NEON
	#define HAS_SHA256_HW
	void Buffer_sha256HW(const Buffer buf, U32 *output);
#endif

//Which of those this CPU runs (simd/<backend>/*_buffer_hash.c), detected once.

EHashImplFlags Buffer_sha256CPUImpls();

#ifdef __cplusplus
	}
#endif
