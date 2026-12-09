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

//types/container/simd/neon/neon_buffer_hash.c

#include "types/base/platform_types.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/buffer.h"
#include "../../buffer_sha512_internal.h"
#include "types/math/vec4i_swizzle.h"
#include "types/math/vec_cvt.h"
#include "types/base/constants.h"

#include "types/base/mathi.h"

#if _PLATFORM_TYPE == PLATFORM_WINDOWS
	#define UNICODE
	#define WIN32_LEAN_AND_MEAN
	#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
	#define NOMINMAX
	#include <Windows.h>
#elif _PLATFORM_TYPE == PLATFORM_IOS ||  _PLATFORM_TYPE == PLATFORM_OSX
	#include <sys/sysctl.h>
#elif _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID
	#include <asm/hwcap.h>
	#include <sys/auxv.h>
#else
	#error Unsupported platform!
#endif

#include <arm_neon.h>
//clang-cl's intrin.h doesn't declare the arm64 __crc32c* set; it does ship arm_acle.h,
// whose wrappers appear once __ARM_FEATURE_CRC32 is set (the +crc in -march provides that).
//Only MSVC takes the intrin.h path.

#if _COMPILER == COMPILER_MSVC
	#include <intrin.h>        //MSVC ARM64 declares __crc32c* here and ships no arm_acle.h
#else
	#include <arm_acle.h>      //__crc32c* wrappers; gcc and clang (clang-cl included) ship this header
#endif

#define SIMD_CRC32C_U64 __crc32cd
#define SIMD_CRC32C_U32 __crc32cw
#define SIMD_CRC32C_U16 __crc32ch
#define SIMD_CRC32C_U8 __crc32cb
#define DISABLE_CRC32C_TRIPLET //TODO:

#include "types/container/simd/buffer_simd_crc32c.inc.h"

static I8 hasCRC32 = -1;

U32 Buffer_crc32cChained(const Buffer buf, U32 prevCrc) {

	//Check if CRC32C is present
	
	if(hasCRC32 < 0)        //Cached after first use; detection centralized in Platform_detectCPUFeatures
		hasCRC32 = (Platform_detectCPUFeatures() & ECPUFeatures_HwCRC32C) != 0;

	if (!hasCRC32)
		return Buffer_crc32cFallbackChained(buf, prevCrc);

	return Buffer_crc32cSimd(buf, prevCrc);
}

extern const U32 SHA256_K[64];

//ARMv8 SHA256 compression. The state stays in abcd/efgh form across every block of one call
// (converted once on load and once on store); each vsha256h/vsha256h2 pair runs four rounds,
// the message schedule rolls through four registers via vsha256su0/vsha256su1, and the
// big endian message words are byte swapped on load. Same pipeline shape as the SHA-NI path.

static inline void Buffer_sha256CompressNeon(U32 *state, const U8 *blocks, U64 blockCount) {

	//Byte swap pattern for the big endian message words, one lane per message word

	const I32x4 MASK = I32x4_createFromU64x2(0x0405060700010203, 0x0C0D0E0F08090A0B);

	I32x4 abcd = I32x4_load4(state);
	I32x4 efgh = I32x4_load4(state + 4);

	for(U64 blk = 0; blk < blockCount; ++blk) {

		const U8 *p = blocks + (blk << 6);

		const I32x4 chainAbcd = abcd;
		const I32x4 chainEfgh = efgh;

		I32x4 m[4];

		for(U64 i = 0; i < 4; ++i)
			m[i] = I32x4_shuffleBytes(I32x4_load4(p + (i << 4)), MASK);

		//Rounds 0..11 consume the raw words; the first three also seed the rolling schedule

		for(U64 i = 0; i < 3; ++i) {

			I32x4 wk = I32x4_add(m[i], I32x4_load4(SHA256_K + (i << 2)));
			I32x4 abcdOld = abcd;

			abcd = I32x4_sha256h(abcd, efgh, wk);
			efgh = I32x4_sha256h2(efgh, abcdOld, wk);

			if(i)
				m[i - 1] = I32x4_sha256su0(m[i - 1], m[i]);
		}

		//Rounds 12..59: each iteration consumes four words and produces the next four

		for(U64 i = 0; i < 12; ++i) {

			I32x4 wk = I32x4_add(m[(i + 3) & 3], I32x4_load4(SHA256_K + ((i + 3) << 2)));
			I32x4 abcdOld = abcd;

			abcd = I32x4_sha256h(abcd, efgh, wk);
			efgh = I32x4_sha256h2(efgh, abcdOld, wk);

			m[i & 3] = I32x4_sha256su1(m[i & 3], m[(i + 2) & 3], m[(i + 3) & 3]);
			m[(i + 2) & 3] = I32x4_sha256su0(m[(i + 2) & 3], m[(i + 3) & 3]);
		}

		//Rounds 60..63

		I32x4 wk = I32x4_add(m[3], I32x4_load4(SHA256_K + 60));
		I32x4 abcdOld = abcd;

		abcd = I32x4_sha256h(abcd, efgh, wk);
		efgh = I32x4_sha256h2(efgh, abcdOld, wk);

		//FIPS 180-4 step 4: add the chaining value this block started from

		abcd = I32x4_add(abcd, chainAbcd);
		efgh = I32x4_add(efgh, chainEfgh);
	}

	I32x4_store4(state, abcd);
	I32x4_store4(state + 4, efgh);
}

#define SIMD_SHA256_COMPRESS Buffer_sha256CompressNeon
#define SIMD_SHA256_SUFFIX(x) x##Simd
#include "types/container/simd/buffer_simd_sha.inc.h"

#ifndef _CRYPTO_ALWAYS
	static I8 hasSHA256 = -1;        //Only used when SHA support isn't statically guaranteed (see below)
#endif

void Buffer_sha256(const Buffer buf, U32 output[8]) {

	if(!output)
		return;
	
	//Check if SHA256 is present
	
	#ifndef _CRYPTO_ALWAYS
		if(hasSHA256 < 0)        //Cached after first use; detection centralized in Platform_detectCPUFeatures
			hasSHA256 = (Platform_detectCPUFeatures() & ECPUFeatures_HwSHA256) != 0;

		if(!hasSHA256) {
			Buffer_sha256Fallback(buf, output);
			return;
		}
	#endif

	Buffer_sha256Simd(buf, output);
}

static I8 sha512CPUImpls = -1;        //Cached after first use, as hasSHA256 above

EHashImplFlags Buffer_sha512CPUImpls() {

	#ifdef HAS_SHA512_HW
		if(sha512CPUImpls < 0)
			sha512CPUImpls = (I8) ((Platform_detectCPUFeatures() & ECPUFeatures_HwSHA512) ? EHashImplFlags_HW : 0);
	#else
		sha512CPUImpls = 0;
	#endif

	return (EHashImplFlags) sha512CPUImpls;
}
