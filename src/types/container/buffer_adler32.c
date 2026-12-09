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

//types/container/buffer_adler32.c

#include "types/container/buffer.h"
#include "types/base/error.h"
#include "types/base/mathi.h"
#include "types/math/vec4i.h"

//Adler-32 (RFC 1950): the portable implementation, the I32x4 one and the choice between them.

//Both sums are reduced modulo 65521 at least every 5552 bytes (zlib's NMAX), the most whose sums still fit a U32.

static const U32 ADLER32_MOD = 65521;
static const U64 ADLER32_NMAX = 5552;

static U32 Buffer_adler32SWFallback(const Buffer buf) {

	const U8 *data = buf.ptr;
	U64 len = Buffer_length(buf);
	U32 a0 = 1, a1 = 0;

	while(len > 0) {

		const U64 chunk = U64_min(len, ADLER32_NMAX);

		for(U64 i = 0; i < chunk; ++i) {
			a0 += data[i];
			a1 += a0;
		}

		data += chunk;
		len -= chunk;

		a0 %= ADLER32_MOD;
		a1 %= ADLER32_MOD;
	}

	return (a1 << 16) | a0;
}

#if _SIMD != SIMD_NONE

	//Byte j of a 32 byte step counts 32 - j times in the second sum of that step.

	static const U8 ADLER32_WEIGHTS[32] = {
		32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17,
		16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1
	};

	//Per 32 byte step: sum takes the byte sums, weighted the bytes times their weights and prefix the sum of the steps
	// before, as every byte also counts 32 times for each step after its own. The lanes stay below 2^31 in a block of
	// up to 5552 bytes and are added up once per block.

	static U32 Buffer_adler32SWSimd(const Buffer buf) {

		const U8 *data = buf.ptr;
		U64 len = Buffer_length(buf);
		U64 a0 = 1, a1 = 0;

		const I32x4 weights0 = I32x4_load4(ADLER32_WEIGHTS);
		const I32x4 weights1 = I32x4_load4(ADLER32_WEIGHTS + 16);

		while(len >= 32) {

			const U64 block = U64_min(len, ADLER32_NMAX) & ~(U64) 31;
			I32x4 sum = I32x4_zero(), prefix = I32x4_zero(), weighted = I32x4_zero();

			for(U64 i = 0; i < block; i += 32) {

				const I32x4 v0 = I32x4_load4(data + i);
				const I32x4 v1 = I32x4_load4(data + i + 16);

				//The U64 byte sums stay below 2^32, so their high halves stay zero under the I32 lane add.

				prefix = I32x4_add(prefix, sum);
				sum = I32x4_add(sum, I32x4_add(I32x4_sumU8x8AsU64x2(v0), I32x4_sumU8x8AsU64x2(v1)));

				weighted = I32x4_add(weighted, I32x4_add(
					I32x4_dotU8x4AsU32x4(v0, weights0), I32x4_dotU8x4AsU32x4(v1, weights1)
				));
			}

			a1 += a0 * block + ((U64) I32x4_reduce(prefix) << 5) + (U64) I32x4_reduce(weighted);
			a0 += (U64) I32x4_reduce(sum);

			a0 %= ADLER32_MOD;
			a1 %= ADLER32_MOD;

			data += block;
			len -= block;
		}

		for(U64 i = 0; i < len; ++i) {
			a0 += data[i];
			a1 += a0;
		}

		return (U32) (((a1 % ADLER32_MOD) << 16) | (a0 % ADLER32_MOD));
	}

#endif

//Indexed by EHashImpl; NULL where this build has no such implementation.

typedef U32 (*Buffer_adler32Fn)(const Buffer buf);

static const Buffer_adler32Fn Buffer_adler32Fns[EHashImpl_Count] = {

	NULL,

	#if _SIMD != SIMD_NONE
		Buffer_adler32SWSimd,
	#else
		NULL,
	#endif

	Buffer_adler32SWFallback
};

EHashImplFlags Buffer_adler32Supported() {

	U32 supported = 0;

	for(U8 i = 0; i < EHashImpl_Count; ++i)
		if(Buffer_adler32Fns[i])
			supported |= 1 << i;

	return (EHashImplFlags) supported;
}

Bool Buffer_adler32Impl(const Buffer buf, EHashImplFlags allowed, U32 *output, Error *e_rr) {

	Bool s_uccess = true;
	U8 chosen = U8_MAX;

	if(!output)
		retError(clean, Error_nullPointer(2, "Buffer_adler32Impl()::output is required"));

	if(allowed & ~EHashImplFlags_All)
		retError(clean, Error_invalidEnum(
			1, (U64) allowed, (U64) EHashImplFlags_All, "Buffer_adler32Impl()::allowed only takes EHashImplFlags bits"
		));

	//The fastest allowed implementation is the lowest bit

	chosen = U64_bitScanReverse(allowed & Buffer_adler32Supported());

	if(chosen == U8_MAX)
		retError(clean, Error_unsupportedOperation(
			0, "Buffer_adler32Impl()::allowed needs a bit that Buffer_adler32Supported() reports"
		));

	*output = Buffer_adler32Fns[chosen](buf);

clean:
	return s_uccess;
}

U32 Buffer_adler32(const Buffer buf) {
	U32 hash = 0;
	Buffer_adler32Impl(buf, EHashImplFlags_All, &hash, NULL);
	return hash;
}
