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

//types/container/buffer_sha_common.h

#pragma once
#include "types/base/types.h"

//Ch and Maj of SHA-256 (U32) and SHA-512 (U64), FIPS 180-4 4.1.2 and 4.1.3, in forms with three operations and no
// NOT. Maj's y ^ z is the round before's x ^ y, which the compiler reuses.

static inline U32 U32_shaCh(U32 x, U32 y, U32 z) { return ((y ^ z) & x) ^ z; }
static inline U32 U32_shaMaj(U32 x, U32 y, U32 z) { return ((x ^ y) & (y ^ z)) ^ y; }

static inline U64 U64_shaCh(U64 x, U64 y, U64 z) { return ((y ^ z) & x) ^ z; }

//SHA256 initial state and the 64 round constants, defined once in buffer_hash.c and shared by every SHA256 path.

extern const U32 SHA256_STATE[8];
extern const U32 SHA256_K[64];
