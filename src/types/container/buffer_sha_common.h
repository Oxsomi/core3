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
//
//Ch and Maj are the same logic in SHA-256 and SHA-512/384, just at another width; sigma and Sigma are not
// (the rotate amounts differ per FIPS 180-4), so those stay per algorithm. Internal, so it lives beside
// its users rather than in include/.

#pragma once
#include "types/base/types.h"

static inline U32 U32_shaCh(U32 x, U32 y, U32 z) {
	return (x & y) ^ (~x & z);
}

static inline U32 U32_shaMaj(U32 x, U32 y, U32 z) {
	return (x & y) ^ (x & z) ^ (y & z);
}

static inline U64 U64_shaCh(U64 x, U64 y, U64 z) {
	return (x & y) ^ (~x & z);
}

static inline U64 U64_shaMaj(U64 x, U64 y, U64 z) {
	return (x & y) ^ (x & z) ^ (y & z);
}
