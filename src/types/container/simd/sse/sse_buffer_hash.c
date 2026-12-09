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

//types/container/simd/sse/sse_buffer_hash.c

#include "types/base/platform_types.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/buffer.h"
#include "../../buffer_sha512_internal.h"
#include "types/math/vec4i_swizzle.h"
#include "types/base/constants.h"

#include "types/base/mathi.h"

#include <nmmintrin.h>
#include <immintrin.h>

#define SIMD_CRC32C_U64 _mm_crc32_u64
#define SIMD_CRC32C_U32 _mm_crc32_u32
#define SIMD_CRC32C_U16 _mm_crc32_u16
#define SIMD_CRC32C_U8 _mm_crc32_u8

#include "types/container/simd/buffer_simd_crc32c.inc.h"

U32 Buffer_crc32cChained(const Buffer buf, U32 prevCrc) {
	return Buffer_crc32cSimd(buf, prevCrc);
}

//The two helpers below compose the I32x4_sha256* wrappers into the SHA-NI round steps the loop needs.

static inline void Buffer_sha256Rnds4(I32x4 msgOriginal, I32x4 round, I32x4 *state0, I32x4 *state1) {
	I32x4 msg = I32x4_add(msgOriginal, round);
	*state1 = I32x4_sha256rnds2(*state1, *state0, msg);
	msg = I32x4_zwxx(msg);
	*state0 = I32x4_sha256rnds2(*state0, *state1, msg);
}

static inline I32x4 Buffer_sha256Msg2(I32x4 i0, I32x4 i2, I32x4 i3) {
	return I32x4_sha256msg2(I32x4_add(i0, I32x4_combineRightShift(i3, i2, 1)), i3);
}

extern const U32 SHA256_K[64];

//SHA-NI compression. The state stays in the ABEF/CDGH vector layout across every block of one
// call, converted once on load and once on store; the round constants load straight from SHA256_K.

static inline void Buffer_sha256CompressSimd(U32 *state, const U8 *blocks, U64 blockCount) {

	//Byte swap pattern for the big endian message words, one lane per message word

	const I32x4 MASK = I32x4_createFromU64x2(0x0405060700010203, 0x0C0D0E0F08090A0B);

	//Initialize state into the ABEF/CDGH layout

	I32x4 tmp = I32x4_yxwz(I32x4_load4((const I32*) state));
	I32x4 state1 = I32x4_wzyx(I32x4_load4((const I32*) state + 4));
	I32x4 state0 = I32x4_combineRightShift(tmp, state1, 2);
	state1 = I32x4_blend(state1, tmp, 0b1100);

	for(U64 blk = 0; blk < blockCount; ++blk) {

		const U8 *p = blocks + (blk << 6);

		const I32x4 chainState0 = state0;
		const I32x4 chainState1 = state1;

		I32x4 msgs[4];

		for(U64 i = 0; i < 4; ++i)
			msgs[i] = I32x4_shuffleBytes(I32x4_load4((const I32*) (void*) (p + (i << 4))), MASK);

		//3 iterations: Rounds 0-11 (two different iterations; 0-3, 4-7, 8-11)

		for(U64 i = 0; i < 3; ++i) {

			Buffer_sha256Rnds4(msgs[i], I32x4_load4(SHA256_K + (i << 2)), &state0, &state1);

			if(i)
				msgs[i - 1] = I32x4_sha256msg1(msgs[i - 1], msgs[i]);
		}

		//12 iterations; Rounds 12-59

		for(U64 i = 0; i < 12; ++i) {

			Buffer_sha256Rnds4(msgs[(i + 3) & 3], I32x4_load4(SHA256_K + ((i + 3) << 2)), &state0, &state1);
			msgs[i & 3] = Buffer_sha256Msg2(msgs[i & 3], msgs[(i + 2) & 3], msgs[(i + 3) & 3]);
			msgs[(i + 2) & 3] = I32x4_sha256msg1(msgs[(i + 2) & 3], msgs[(i + 3) & 3]);
		}

		//1 iteration; Rounds 60-63

		Buffer_sha256Rnds4(msgs[3], I32x4_load4(SHA256_K + 60), &state0, &state1);

		//FIPS 180-4 step 4: add the chaining value this block started from

		state0 = I32x4_add(state0, chainState0);
		state1 = I32x4_add(state1, chainState1);
	}

	//Combine state back into FIPS 180-4 order

	tmp = I32x4_wzyx(state0);
	state1 = I32x4_yxwz(state1);
	state0 = I32x4_blend(tmp, state1, 0b1100);
	state1 = I32x4_combineRightShift(state1, tmp, 2);

	I32x4_store4(state, state0);
	I32x4_store4(state + 4, state1);
}

#define SIMD_SHA256_COMPRESS Buffer_sha256CompressSimd
#define SIMD_SHA256_SUFFIX(x) x##Simd
#include "types/container/simd/buffer_simd_sha.inc.h"

static I8 hasSHA256 = -1;

void Buffer_sha256(const Buffer buf, U32 output[8]) {

	if(!output)
		return;

	//Fallback if the hardware doesn't support SHA extension

	if(hasSHA256 < 0)        //Cached after first use; detection is centralized in Platform_detectCPUFeatures
		hasSHA256 = (Platform_detectCPUFeatures() & ECPUFeatures_HwSHA256) != 0;

	if(!hasSHA256) {
		Buffer_sha256Fallback(buf, output);
		return;
	}

	Buffer_sha256Simd(buf, output);
}

EHashImplFlags Buffer_sha512CPUImpls() {
	return EHashImplFlags_None;
}
