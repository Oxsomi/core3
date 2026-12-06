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

//types/container/simd/sse/sse_buffer_adler32.c
//
//Adler-32 (the zlib RFC 1950 trailer checksum) with SSE2/SSSE3. The plain byte sum folds with
// _mm_sad_epu8 over the data bytes themselves; the position-weighted sum unpacks to u16 words and
// multiplies with the position weights through _mm_madd_epi16, then folds horizontally. -mssse3
// -msse4.2 are in the x64 baseline flags (cmake/build_options.cmake X64_SIMD_FLAGS), so no
// runtime CPU check is needed; Buffer_adler32Fallback (src/types/container/buffer_hash.c) is the
// scalar reference the tests compare against.

#include "types/base/platform_types.h"
#include "types/container/buffer.h"

#include <emmintrin.h>
#include <tmmintrin.h>

//Sums 16 bytes two ways: the plain byte sum, and sum j * byte[j] over the in-chunk position j.
static inline void adlerChunk16Sse(const __m128i v, U64 *sumOut, U64 *weightedOut) {

	const __m128i zero = _mm_setzero_si128();

	//Plain sum: psadbw over the data bytes themselves; each 64-bit lane covers eight bytes (at
	// most 2040), so adding the two lanes cannot overflow. Folding the maddubs pair words here
	// instead would be wrong: those words reach 510 and psadbw sums their bytes, not their values.
	const __m128i sad = _mm_sad_epu8(v, zero);

	*sumOut = (U64) _mm_cvtsi128_si64(sad)
		+ (U64) _mm_cvtsi128_si64(_mm_shuffle_epi32(sad, _MM_SHUFFLE(1, 0, 3, 2)));

	//Weighted sum: pmaddubsw multiplies each adjacent byte pair against its positions, so word
	// i holds 2i * byte[2i] + (2i + 1) * byte[2i + 1] (at most 7395, inside the signed u16
	// product); pmaddwd then widens the pairs to i32 exactly and the two-step horizontal fold
	// finishes the chunk sum. unpacklo/hi would scramble the byte order here, so they are not
	// used; psadbw over product words would sum their bytes instead of their values.
	const __m128i positions = _mm_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
	const __m128i ones = _mm_set1_epi16(1);

	__m128i t = _mm_madd_epi16(_mm_maddubs_epi16(v, positions), ones);

	t = _mm_add_epi32(t, _mm_shuffle_epi32(t, _MM_SHUFFLE(1, 0, 3, 2)));
	t = _mm_add_epi32(t, _mm_shuffle_epi32(t, _MM_SHUFFLE(2, 3, 0, 1)));

	*weightedOut = (U64) _mm_cvtsi128_si32(t);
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

			__m128i v0 = _mm_loadu_si128((const __m128i *) (data + pos));
			__m128i v1 = _mm_loadu_si128((const __m128i *) (data + pos + 16));
			__m128i v2 = _mm_loadu_si128((const __m128i *) (data + pos + 32));
			__m128i v3 = _mm_loadu_si128((const __m128i *) (data + pos + 48));

			U64 s0, w0, s1, w1, s2, w2, s3, w3;
			const U64 weight = chunk - pos;

			adlerChunk16Sse(v0, &s0, &w0);
			adlerChunk16Sse(v1, &s1, &w1);
			adlerChunk16Sse(v2, &s2, &w2);
			adlerChunk16Sse(v3, &s3, &w3);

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

			__m128i v = _mm_loadu_si128((const __m128i *) (data + pos));

			U64 s, w;
			const U64 weight = chunk - pos;

			adlerChunk16Sse(v, &s, &w);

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
