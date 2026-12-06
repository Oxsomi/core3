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

//types/container/simd/neon/neon_buffer_adler32.c
//
//Adler-32 (the zlib RFC 1950 trailer checksum) with NEON. vpaddlq widens pairwise for the
// chunk sum, vmull_u8 against a static [0..15] weight vector gives the position-weighted sum.
//-march=armv8-a+simd (cmake/build_options.cmake) makes NEON baseline, so no runtime check is
// needed; Buffer_adler32Fallback (src/types/container/buffer_hash.c) is the scalar reference
// the tests compare against.

#include "types/base/platform_types.h"
#include "types/container/buffer.h"

#include <arm_neon.h>

static const U8 s_adlerPositions[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

//Sums 16 bytes two ways: the plain byte sum, and sum j * byte[j] over the in-chunk position j.
static inline void adlerChunk16Neon(const uint8x16_t v, U64 *sumOut, U64 *weightedOut) {

	//vpaddlq widens pairwise: bytes -> u16 (largest pair sum 510) -> u32 -> u64, so the plain
	// sum never truncates at any stage.
	uint16x8_t pairSums = vpaddlq_u8(v);
	uint32x4_t quadSums = vpaddlq_u16(pairSums);
	uint64x2_t sums = vpaddlq_u32(quadSums);

	*sumOut = vgetq_lane_u64(sums, 0) + vgetq_lane_u64(sums, 1);

	//Weighted: multiply each half against its weights 0..7 / 8..15 (largest product 255 * 15 =
	// 3825, fits the u16 vmull_u8 produces), then widen and fold.
	const uint8x16_t position = vld1q_u8(s_adlerPositions);

	uint16x8_t lowProducts = vmull_u8(vget_low_u8(v), vget_low_u8(position));
	uint16x8_t highProducts = vmull_u8(vget_high_u8(v), vget_high_u8(position));

	uint64x2_t lowSums = vpaddlq_u32(vpaddlq_u16(lowProducts));
	uint64x2_t highSums = vpaddlq_u32(vpaddlq_u16(highProducts));

	*weightedOut = vgetq_lane_u64(lowSums, 0) + vgetq_lane_u64(lowSums, 1)
		+ vgetq_lane_u64(highSums, 0) + vgetq_lane_u64(highSums, 1);
}

U32 Buffer_adler32(const Buffer buf) {

	const U8 *data = buf.ptr;
	U64 len = Buffer_length(buf);

	//NMAX is zlib's block size: it keeps the U32 checksum accumulators below an overflow.
	const U64 NMAX = 5552;

	U32 a0 = 1, a1 = 0;

	while(len > 0) {

		const U64 chunk = len < NMAX ? len : NMAX;

		len -= chunk;

		//Within one block the weighted sum stays below 2^33 (255 * n * (n + 1) / 2), so the U64
		// accumulators need no reduction until the block ends, where the fallback's modulo applies.
		U64 blockSum = 0, blockWeighted = 0;
		U64 pos = 0, remaining = chunk;

		while(remaining >= 64) {

			uint8x16_t v0 = vld1q_u8(data + pos);
			uint8x16_t v1 = vld1q_u8(data + pos + 16);
			uint8x16_t v2 = vld1q_u8(data + pos + 32);
			uint8x16_t v3 = vld1q_u8(data + pos + 48);

			U64 s0, w0, s1, w1, s2, w2, s3, w3;
			const U64 weight = chunk - pos;

			adlerChunk16Neon(v0, &s0, &w0);
			adlerChunk16Neon(v1, &s1, &w1);
			adlerChunk16Neon(v2, &s2, &w2);
			adlerChunk16Neon(v3, &s3, &w3);

			//A byte at in-block position j contributes (chunk - j) to the block's weighted sum.
			blockWeighted += weight * s0 - w0;
			blockWeighted += (weight - 16) * s1 - w1;
			blockWeighted += (weight - 32) * s2 - w2;
			blockWeighted += (weight - 48) * s3 - w3;
			blockSum += s0 + s1 + s2 + s3;

			pos += 64;
			remaining -= 64;
		}

		while(remaining >= 16) {

			uint8x16_t v = vld1q_u8(data + pos);

			U64 s, w;
			const U64 weight = chunk - pos;

			adlerChunk16Neon(v, &s, &w);

			blockWeighted += weight * s - w;
			blockSum += s;

			pos += 16;
			remaining -= 16;
		}

		for(U64 i = 0; i < remaining; ++i) {

			const U64 b = data[pos + i];

			blockSum += b;
			blockWeighted += (chunk - pos - i) * b;
		}

		data += chunk;

		a1 += (U32) (chunk * a0 + blockWeighted);
		a0 += (U32) blockSum;

		a0 %= 65521;
		a1 %= 65521;
	}

	return (a1 << 16) | a0;
}
