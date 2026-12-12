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

extern "C" void Test_sha256Impl(Test *t) {

	Test_setModule(t, "SHA256Impl");

	//One deterministic pattern feeds every row

	U8 pattern[512];

	for(U64 i = 0; i < sizeof(pattern); ++i)
		pattern[i] = (U8) ((i * 7 + 3) % 256);

	//Which implementations exist: SWFallback everywhere, HW where the CPU has the SHA-256 instructions, and no SWSimd.

	const EHashImplFlags supported = Buffer_sha256Supported();

	Test_assert(t, "SHA256: SWFallback is always supported", !!(supported & EHashImplFlags_SWFallback));
	Test_assert(t, "SHA256: Supported reports known bits only", !(supported & ~EHashImplFlags_All));
	Test_assert(t, "SHA256: no SWSimd implementation", !(supported & EHashImplFlags_SWSimd));

	const Bool hasSHA256 = !!(Platform_detectCPUFeatures() & ECPUFeatures_HwSHA256);
	const Bool hasHW = !!(supported & EHashImplFlags_HW);
	const Bool hwBuild = (_SIMD == SIMD_SSE || _SIMD == SIMD_NEON);

	Test_assert(t, "SHA256: HW on SSE/NEON builds with SHA-256", hasHW == (hwBuild && hasSHA256));

	//1 MiB through the test allocator; a failed create leaves the buffer null and the rows short-circuit around it

	Buffer big = Buffer_createNull();
	const Bool bigAllocOk = Buffer_createUninitializedBytes(MEGA, t->alloc, &big, NULL);

	for(U64 i = 0; i < Buffer_length(big); ++i)
		big.ptrNonConst[i] = (U8) ((i * 7 + 3) % 256);

	//Every implementation this CPU and build support digests the same bytes as SWFallback; one assert per
	// implementation, so a broken one fails its own row.

	static const C8 *const implRows[EHashImpl_Count] = {
		"SHA256: HW matches SWFallback", "SHA256: SWSimd matches SWFallback", "SHA256: SWFallback matches itself"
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

	//Refusals leave the output untouched: an empty set, only unsupported bits, an unknown bit, a null output.

	const Buffer abc = Buffer_createRefConst("abc", 3);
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
