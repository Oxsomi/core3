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

//types/container/buffer_sha512_internal.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"

#ifdef __cplusplus
	extern "C" {
#endif

//SHA-512 block functions: hash whole 128 byte blocks into the state (H0..H7), no padding and no CPU check.
//The build defines _OXC3_SHA512_HW / _AVX2 / _AVX512 for the kernels it compiled; others don't exist.

typedef void (*Buffer_sha512BlockFn)(U64 state[8], const U8 *blocks, U64 blockCount);

//Portable C, defined in buffer_sha512.c; every other kernel has to match it
void Buffer_sha512BlocksFallback(U64 state[8], const U8 *blocks, U64 blockCount);

//Vector message schedule with scalar rounds, defined in simd/sse; needs AVX2 + BMI (Vec8i) or AVX512F + VL + BMI (Vec16i)
impl void Buffer_sha512BlocksAvx2(U64 state[8], const U8 *blocks, U64 blockCount);
impl void Buffer_sha512BlocksAvx512(U64 state[8], const U8 *blocks, U64 blockCount);

//Hardware SHA-512 (ECPUFeatures_HwSHA512); defined in simd/sse and simd/neon
impl void Buffer_sha512BlocksHwX64(U64 state[8], const U8 *blocks, U64 blockCount);
impl void Buffer_sha512BlocksHwArm(U64 state[8], const U8 *blocks, U64 blockCount);

//Full hash (padding included) with the given block function; the dispatch in simd/ passes the kernel it picked
void Buffer_sha512Run(const Buffer buf, Buffer_sha512BlockFn blockFn, U64 output[8]);
void Buffer_sha384Run(const Buffer buf, Buffer_sha512BlockFn blockFn, U64 output[6]);

//Portable hash without the dispatch
void Buffer_sha512Fallback(const Buffer buf, U64 output[8]);
void Buffer_sha384Fallback(const Buffer buf, U64 output[6]);

#ifdef __cplusplus
	}
#endif
