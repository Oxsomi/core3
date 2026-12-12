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

//types/container/test/test_types_container_sha256.cpp

#include "types/container/buffer.hpp"

//test.h has an extern "C" guard, so it is included inside oxc::c
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/platform_types.h"
}}

using namespace oxc::c;

static void sha256_fillPattern(U8 *dst, U64 len) {
	for(U64 i = 0; i < len; ++i)
		dst[i] = (U8) ((i * 7 + 3) % 256);
}

extern "C" void Test_sha256Impl(Test *t) {

	Test_setModule(t, "SHA256Impl");

	U8 pattern[512];

	sha256_fillPattern(pattern, sizeof(pattern));

	//Which implementations exist: SWFallback everywhere, HW where the CPU has the SHA-256 instructions, and no SWSimd.

	const EHashImplFlags supported = Buffer_sha256Supported();

	Test_assert(t, "SHA256: SWFallback is always supported", !!(supported & EHashImplFlags_SWFallback));
	Test_assert(t, "SHA256: Supported reports known bits only", !(supported & ~EHashImplFlags_All));
	Test_assert(t, "SHA256: no SWSimd implementation", !(supported & EHashImplFlags_SWSimd));

	const Bool hasSHA256 = !!(Platform_detectCPUFeatures() & ECPUFeatures_HwSHA256);
	const Bool hasHW = !!(supported & EHashImplFlags_HW);
	const Bool hwBuild = (_SIMD == SIMD_SSE || _SIMD == SIMD_NEON);

	Test_assert(t, "SHA256: HW on SSE/NEON builds with SHA-256", hasHW == (hwBuild && hasSHA256));

	Buffer big = Buffer_createNull();
	const Bool bigAllocOk = Buffer_createUninitializedBytes(MEGA, t->alloc, &big, NULL);

	sha256_fillPattern(big.ptrNonConst, Buffer_length(big));

	//The NIST messages (empty, abc, the 56-byte 448-bit message) and the padding boundaries at 55, 63, 64 and 65
	// bytes: the inputs and digests of Test_sha256 in test_types_container_sha256.c.

	static const U32 nistHashes[][8] = {
		{ 0xE3B0C442, 0x98FC1C14, 0x9AFBF4C8, 0x996FB924, 0x27AE41E4, 0x649B934C, 0xA495991B, 0x7852B855 },
		{ 0xBA7816BF, 0x8F01CFEA, 0x414140DE, 0x5DAE2223, 0xB00361A3, 0x96177A9C, 0xB410FF61, 0xF20015AD },
		{ 0x038051E9, 0xC324393B, 0xD1CA1978, 0xDD0952C2, 0xAA3742CA, 0x4F1BD5CD, 0x4611CEA8, 0x3892D382 },
		{ 0x248D6A61, 0xD20638B8, 0xE5C02693, 0x0C3E6039, 0xA33CE459, 0x64FF2167, 0xF6ECEDD4, 0x19DB06C1 },
		{ 0x057EE79E, 0xCE0B9A84, 0x9552AB8D, 0x3C335FE9, 0xA5F1C46E, 0xF5F1D9B1, 0x90C29572, 0x8628299C },
		{ 0xA8AE6E6E, 0xE929ABEA, 0x3AFCFC52, 0x58C8CCD6, 0xF85273E0, 0xD4626D26, 0xC7279F32, 0x50F77C8E },
		{ 0x2A6AD82F, 0x3620D3EB, 0xE9D678C8, 0x12AE1231, 0x2699D673, 0x240D5BE8, 0xFAC0910A, 0x70000D93 }
	};

	static const C8 *const nistRows[EHashImpl_Count][7] = {
		{ "SHA256: HW empty", "SHA256: HW abc", "SHA256: HW 55 bytes", "SHA256: HW 56 bytes",
			"SHA256: HW 63 bytes", "SHA256: HW 64 bytes", "SHA256: HW 65 bytes"
		},
		{ "SHA256: SWSimd empty", "SHA256: SWSimd abc", "SHA256: SWSimd 55 bytes", "SHA256: SWSimd 56 bytes",
			"SHA256: SWSimd 63 bytes", "SHA256: SWSimd 64 bytes", "SHA256: SWSimd 65 bytes"
		},
		{ "SHA256: SWFallback empty", "SHA256: SWFallback abc", "SHA256: SWFallback 55 bytes", "SHA256: SWFallback 56 bytes",
			"SHA256: SWFallback 63 bytes", "SHA256: SWFallback 64 bytes", "SHA256: SWFallback 65 bytes"
		}
	};

	static const U8 nist55[] = {
		0xDE, 0x18, 0x89, 0x41, 0xA3, 0x37, 0x5D, 0x3A, 0x8A, 0x06, 0x1E, 0x67, 0x57, 0x6E, 0x92, 0x6D,
		0xC7, 0x1A, 0x7F, 0xA3, 0xF0, 0xCC, 0xEB, 0x97, 0x45, 0x2B, 0x4D, 0x32, 0x27, 0x96, 0x5F, 0x9E,
		0xA8, 0xCC, 0x75, 0x07, 0x6D, 0x9F, 0xB9, 0xC5, 0x41, 0x7A, 0xA5, 0xCB, 0x30, 0xFC, 0x22, 0x19,
		0x8B, 0x34, 0x98, 0x2D, 0xBB, 0x62, 0x9E
	};

	const Buffer nistInputs[] = {
		Buffer_createRefConst("", 0),
		Buffer_createRefConst("abc", 3),
		Buffer_createRefConst(nist55, sizeof(nist55)),
		Buffer_createRefConst("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56),
		Buffer_createRefConst("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde", 63),
		Buffer_createRefConst("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", 64),
		Buffer_createRefConst("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0", 65)
	};

	static const C8 *const implRows[] = {
		"SHA256: HW matches SWFallback", "SHA256: SWSimd matches SWFallback"
	};

	static const C8 *const implSkipped[EHashImpl_Count] = {
		"HW: skipped, this CPU or build has none",
		"SWSimd: skipped, SHA-256 has none",
		"SWFallback: skipped"
	};

	static const U8 offsets[] = { 0, 1, 3, 7 };

	for(U8 i = 0; i < EHashImpl_Count; ++i) {

		const EHashImplFlags only = (EHashImplFlags) (1 << i);

		if(!(supported & only)) {
			Test_print(t, implSkipped[i]);
			continue;
		}

		for(U64 j = 0; j < sizeof(nistInputs) / sizeof(nistInputs[0]); ++j) {

			U32 got[8];

			const Bool ok = Buffer_sha256Impl(nistInputs[j], only, got, NULL);

			Test_assert(t, nistRows[i][j], ok && Buffer_eq(
				Buffer_createRefConst(got, 32),
				Buffer_createRefConst(nistHashes[j], 32)
			));
		}

		if(i == EHashImpl_SWFallback)
			continue;

		Bool match = true;

		for(U64 len = 0; len <= 300; ++len)
			for(U64 o = 0; o < sizeof(offsets); ++o) {

				const Buffer src = Buffer_createRefConst(pattern + offsets[o], len);
				U32 got[8], want[8];

				match &= Buffer_sha256Impl(src, only, got, NULL);
				match &= Buffer_sha256Impl(src, EHashImplFlags_SWFallback, want, NULL);
				match &= Buffer_eq(Buffer_createRefConst(got, 32), Buffer_createRefConst(want, 32));
			}

		if(bigAllocOk) {

			U32 got[8], want[8];

			match &= Buffer_sha256Impl(big, only, got, NULL);
			match &= Buffer_sha256Impl(big, EHashImplFlags_SWFallback, want, NULL);
			match &= Buffer_eq(Buffer_createRefConst(got, 32), Buffer_createRefConst(want, 32));
		}

		Test_assert(t, implRows[i], match);
	}

	Buffer_free(&big, t->alloc);

	const Buffer abc = Buffer_createRefConst("abc", 3);
	const EHashImplFlags hwOrFallback = (EHashImplFlags) (EHashImplFlags_HW | EHashImplFlags_SWFallback);
	U32 mixed[8];

	const Bool mixedRuns = Buffer_sha256Impl(abc, hwOrFallback, mixed, NULL);

	Test_assert(t, "SHA256: Mixed allowed set runs", mixedRuns && Buffer_eq(
		Buffer_createRefConst(mixed, 32),
		Buffer_createRefConst(nistHashes[1], 32)
	));

	//Refusals leave the output untouched: an empty set, only unsupported bits, an unknown bit, a null output.

	U32 untouched[8] = { 0 };
	const U32 zeros[8] = { 0 };
	Error err = Error_none();

	Bool refused = !Buffer_sha256Impl(abc, EHashImplFlags_None, untouched, &err);
	refused &= err.genericError == EGenericError_UnsupportedOperation;
	Test_assert(t, "SHA256: Empty allowed set is refused", refused && Buffer_eq(
		Buffer_createRefConst(untouched, 32),
		Buffer_createRefConst(zeros, 32)
	));

	const EHashImplFlags missing = (EHashImplFlags) (EHashImplFlags_All & ~supported);

	if(missing) {

		err = Error_none();
		refused = !Buffer_sha256Impl(abc, missing, untouched, &err);
		refused &= err.genericError == EGenericError_UnsupportedOperation;

		Test_assert(t, "SHA256: Unsupported allowed set is refused", refused && Buffer_eq(
			Buffer_createRefConst(untouched, 32),
			Buffer_createRefConst(zeros, 32)
		));
	}

	err = Error_none();
	refused = !Buffer_sha256Impl(abc, (EHashImplFlags) (1 << EHashImpl_Count), untouched, &err);
	refused &= err.genericError == EGenericError_InvalidEnum && err.paramId == 1;
	Test_assert(t, "SHA256: Unknown allowed bit is refused", refused && Buffer_eq(
		Buffer_createRefConst(untouched, 32),
		Buffer_createRefConst(zeros, 32)
	));

	err = Error_none();
	refused = !Buffer_sha256Impl(abc, EHashImplFlags_All, NULL, &err);
	Test_assert(
		t, "SHA256: Null output is refused", refused && err.genericError == EGenericError_NullPointer && err.paramId == 2
	);

	Test_assert(t, "SHA256: 1 MiB alloc success", bigAllocOk);
}
