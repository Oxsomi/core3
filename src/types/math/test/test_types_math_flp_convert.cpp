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

//types/math/test/test_types_math_flp_convert.cpp
//Direct tests for EFloatType_convert: self, special, rounding and edge rows, plus an all-pattern F16 round trip.

//flp.hpp is the C++ wrapper for flp.h; it goes first at global scope so the system headers
// it needs land outside any namespace. test.h is the suite header the C registration uses.
#include "types/math/flp.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

//Tables, row struct and helpers live in an anonymous namespace: internal linkage keeps the
// names from colliding with any other TU; the extern "C" entry below is the only exported symbol.
namespace {

using namespace oxc::c;

typedef struct FlpConvertRow {
	EFloatType srcType;
	U64 srcBits;
	EFloatType dstType;
	U64 dstBits;
	const C8 *name;
} FlpConvertRow;

static const FlpConvertRow flpConvertSpecialRows[] = {
	{ EFloatType_F8, 0x00000000, EFloatType_F16, 0x00000000, "F8>F16 zero+" },
	{ EFloatType_F8, 0x00000080, EFloatType_F16, 0x00008000, "F8>F16 zero-" },
	{ EFloatType_F8, 0x00000038, EFloatType_F16, 0x00003C00, "F8>F16 one" },
	{ EFloatType_F8, 0x00000077, EFloatType_F16, 0x00005B80, "F8>F16 max" },
	{ EFloatType_F8, 0x00000008, EFloatType_F16, 0x00002400, "F8>F16 minNorm" },
	{ EFloatType_F8, 0x00000001, EFloatType_F16, 0x00001800, "F8>F16 minSub" },
	{ EFloatType_F8, 0x00000078, EFloatType_F16, 0x00007C00, "F8>F16 inf+" },
	{ EFloatType_F8, 0x000000F8, EFloatType_F16, 0x0000FC00, "F8>F16 inf-" },
	{ EFloatType_F8, 0x0000007C, EFloatType_F16, 0x00007E00, "F8>F16 qNaN" },
	{ EFloatType_F8, 0x00000079, EFloatType_F16, 0x00007E80, "F8>F16 sNaN" },
	{ EFloatType_BF16, 0x00008000, EFloatType_F32, 0x80000000, "BF16>F32 zero-" },
	{ EFloatType_BF16, 0x00003F80, EFloatType_F32, 0x3F800000, "BF16>F32 one" },
	{ EFloatType_BF16, 0x00000001, EFloatType_F32, 0x00010000, "BF16>F32 minSub" },
	{ EFloatType_BF16, 0x00007F80, EFloatType_F32, 0x7F800000, "BF16>F32 inf+" },
	{ EFloatType_BF16, 0x00007F81, EFloatType_F32, 0x7FC10000, "BF16>F32 sNaN" },
	{ EFloatType_TF19, 0x00040000, EFloatType_F32, 0x80000000, "TF19>F32 zero-" },
	{ EFloatType_TF19, 0x0001FC00, EFloatType_F32, 0x3F800000, "TF19>F32 one" },
	{ EFloatType_TF19, 0x00000001, EFloatType_F32, 0x00002000, "TF19>F32 minSub" },
	{ EFloatType_TF19, 0x0003FC00, EFloatType_F32, 0x7F800000, "TF19>F32 inf+" },
	{ EFloatType_TF19, 0x0003FC01, EFloatType_F32, 0x7FC02000, "TF19>F32 sNaN" },
	{ EFloatType_PXR24, 0x00800000, EFloatType_F32, 0x80000000, "PXR24>F32 zero-" },
	{ EFloatType_PXR24, 0x003F8000, EFloatType_F32, 0x3F800000, "PXR24>F32 one" },
	{ EFloatType_PXR24, 0x00000001, EFloatType_F32, 0x00000100, "PXR24>F32 minSub" },
	{ EFloatType_PXR24, 0x007F8000, EFloatType_F32, 0x7F800000, "PXR24>F32 inf+" },
	{ EFloatType_PXR24, 0x007F8001, EFloatType_F32, 0x7FC00100, "PXR24>F32 sNaN" },
	{ EFloatType_FP24, 0x00800000, EFloatType_F32, 0x80000000, "FP24>F32 zero-" },
	{ EFloatType_FP24, 0x003F0000, EFloatType_F32, 0x3F800000, "FP24>F32 one" },
	{ EFloatType_FP24, 0x00000001, EFloatType_F32, 0x18800000, "FP24>F32 minSub" },
	{ EFloatType_FP24, 0x007F0000, EFloatType_F32, 0x7F800000, "FP24>F32 inf+" },
	{ EFloatType_FP24, 0x007F0001, EFloatType_F32, 0x7FC00080, "FP24>F32 sNaN" },
};

static const FlpConvertRow flpConvertSelfRows[] = {
	{ EFloatType_F8, 0x00000079, EFloatType_F8, 0x0000007D, "F8 self sNaN" },
	{ EFloatType_F16, 0x00007C01, EFloatType_F16, 0x00007E01, "F16 self sNaN" },
	{ EFloatType_F32, 0x7F800001, EFloatType_F32, 0x7FC00001, "F32 self sNaN" },
	{ EFloatType_F64, 0x7FF0000000000001, EFloatType_F64, 0x7FF8000000000001, "F64 self sNaN" },
	{ EFloatType_BF16, 0x00007F81, EFloatType_BF16, 0x00007FC1, "BF16 self sNaN" },
	{ EFloatType_TF19, 0x0003FC01, EFloatType_TF19, 0x0003FE01, "TF19 self sNaN" },
	{ EFloatType_PXR24, 0x007F8001, EFloatType_PXR24, 0x007FC001, "PXR24 self sNaN" },
	{ EFloatType_FP24, 0x007F0001, EFloatType_FP24, 0x007F8001, "FP24 self sNaN" },
	{ EFloatType_UF21, 0x001F8001, EFloatType_UF21, 0x001FC001, "UF21 self sNaN" },
};

static const FlpConvertRow flpConvertRoundingRows[] = {
	{ EFloatType_F32, 0x3F801000, EFloatType_F16, 0x00003C00, "F32>F16 tie 1+2^-11 down" },
	{ EFloatType_F32, 0x3F803000, EFloatType_F16, 0x00003C02, "F32>F16 tie 1+3*2^-11 up" },
	{ EFloatType_F32, 0xBF801000, EFloatType_F16, 0x0000BC00, "F32>F16 tie -1-2^-11" },
	{ EFloatType_F32, 0x3F800800, EFloatType_F16, 0x00003C00, "F32>F16 1+2^-12 rounds to 1" },
	{ EFloatType_F32, 0x3F802000, EFloatType_F16, 0x00003C01, "F32>F16 1+2^-10 exact" },
	{ EFloatType_F32, 0x33800000, EFloatType_F16, 0x00000001, "F32>F16 2^-24 minSub" },
	{ EFloatType_F32, 0x33000000, EFloatType_F16, 0x00000000, "F32>F16 tie 2^-25 to zero" },
	{ EFloatType_F32, 0x33C00000, EFloatType_F16, 0x00000002, "F32>F16 tie 3*2^-25 up" },
	{ EFloatType_F32, 0x33400000, EFloatType_F16, 0x00000001, "F32>F16 1.5*2^-25 up" },
	{ EFloatType_F32, 0x477FE000, EFloatType_F16, 0x00007BFF, "F32>F16 65504 max" },
	{ EFloatType_F32, 0x477FE800, EFloatType_F16, 0x00007BFF, "F32>F16 65512 below tie" },
	{ EFloatType_F32, 0x477FF000, EFloatType_F16, 0x00007C00, "F32>F16 tie 65520 to inf" },
	{ EFloatType_F32, 0x47800000, EFloatType_F16, 0x00007C00, "F32>F16 65536 inf" },
	{ EFloatType_F32, 0x47C00000, EFloatType_F16, 0x00007C00, "F32>F16 98304 mantissa overflow" },
	{ EFloatType_F32, 0xC7C00000, EFloatType_F16, 0x0000FC00, "F32>F16 -98304 mantissa overflow" },
	{ EFloatType_F64, 0x40F8000000000000, EFloatType_F16, 0x00007C00, "F64>F16 98304 mantissa overflow" },
	{ EFloatType_F32, 0x7F7FFFFF, EFloatType_F16, 0x00007C00, "F32>F16 max overflow" },
	{ EFloatType_F32, 0x7F7FFFFF, EFloatType_BF16, 0x00007F80, "F32>BF16 max overflow" },
	{ EFloatType_F32, 0x43C00000, EFloatType_F8, 0x00000078, "F32>F8 384 mantissa overflow" },
	{ EFloatType_F64, 0x47F8000000000000, EFloatType_TF19, 0x0003FC00, "F64>TF19 1.5*2^128 mantissa overflow" },
	{ EFloatType_F64, 0x47F8000000000000, EFloatType_PXR24, 0x007F8000, "F64>PXR24 1.5*2^128 mantissa overflow" },
	{ EFloatType_F64, 0x43F8000000000000, EFloatType_FP24, 0x007F0000, "F64>FP24 1.5*2^64 mantissa overflow" },
	{ EFloatType_F32, 0xC77FF000, EFloatType_F16, 0x0000FC00, "F32>F16 -65520 to -inf" },
	{ EFloatType_F64, 0x3FF0020000040000, EFloatType_F16, 0x00003C01, "F64>F16 single-round 1+2^-11+2^-34" },
	{ EFloatType_F64, 0x40EFFE0000000000, EFloatType_F16, 0x00007C00, "F64>F16 65520 tie to inf" },
	{ EFloatType_F64, 0x40EFFDF000000000, EFloatType_F16, 0x00007BFF, "F64>F16 65519.5 below tie" },
	{ EFloatType_F64, 0x3E60000000000000, EFloatType_F16, 0x00000000, "F64>F16 tie 2^-25 to zero" },
	{ EFloatType_F64, 0x3E78000000000000, EFloatType_F16, 0x00000002, "F64>F16 tie 3*2^-25 up" },
	{ EFloatType_F64, 0x3E84000000000000, EFloatType_F16, 0x00000002, "F64>F16 tie 5*2^-25 down-to-even" },
	{ EFloatType_F64, 0xBE78000000000000, EFloatType_F16, 0x00008002, "F64>F16 -3*2^-25 tie up" },
	{ EFloatType_F64, 0x3FF0000010000000, EFloatType_F32, 0x3F800000, "F64>F32 tie 1+2^-24 down" },
	{ EFloatType_F64, 0x3FF0000030000000, EFloatType_F32, 0x3F800002, "F64>F32 tie 1+3*2^-24 up" },
	{ EFloatType_F64, 0xBFF0000010000000, EFloatType_F32, 0xBF800000, "F64>F32 tie -1-2^-24" },
	{ EFloatType_F64, 0x3690000000000000, EFloatType_F32, 0x00000000, "F64>F32 2^-150 tie to zero" },
	{ EFloatType_F64, 0x36A8000000000000, EFloatType_F32, 0x00000002, "F64>F32 3*2^-150 up" },
	{ EFloatType_F64, 0x36A0000000000000, EFloatType_F32, 0x00000001, "F64>F32 2^-149 minSub" },
	{ EFloatType_F64, 0x7FEFFFFFFFFFFFFF, EFloatType_F32, 0x7F800000, "F64>F32 max overflow" },
	{ EFloatType_F64, 0x47F0000000000000, EFloatType_F32, 0x7F800000, "F64>F32 2^128 overflow" },
	{ EFloatType_F64, 0xB690000000000000, EFloatType_F32, 0x80000000, "F64>F32 -2^-150 to -0" },
	{ EFloatType_F32, 0x7F7FFFFF, EFloatType_F64, 0x47EFFFFFE0000000, "F32>F64 max exact" },
	{ EFloatType_F32, 0x00000001, EFloatType_F64, 0x36A0000000000000, "F32>F64 minSub exact" },
	{ EFloatType_F32, 0x3F800001, EFloatType_F64, 0x3FF0000020000000, "F32>F64 1+2^-23 exact" },
	{ EFloatType_F16, 0x00007BFF, EFloatType_F32, 0x477FE000, "F16>F32 max exact" },
	{ EFloatType_F16, 0x00000001, EFloatType_F32, 0x33800000, "F16>F32 minSub exact" },
	{ EFloatType_F16, 0x00007C00, EFloatType_F64, 0x7FF0000000000000, "F16>F64 inf exact" },
	{ EFloatType_F32, 0xBF800000, EFloatType_F16, 0x0000BC00, "F32>F16 -1 exact" },
	{ EFloatType_F64, 0xC008000000000000, EFloatType_F32, 0xC0400000, "F64>F32 -3 exact" },
	{ EFloatType_F32, 0xBF800000, EFloatType_BF16, 0x0000BF80, "F32>BF16 -1 exact" },
	{ EFloatType_F32, 0xBF800000, EFloatType_UF21, 0x00000000, "F32>UF21 -1 clamp" },
	{ EFloatType_F64, 0xC00C000000000000, EFloatType_UF21, 0x00000000, "F64>UF21 -3.5 clamp" },
	{ EFloatType_F16, 0x0000BC00, EFloatType_UF21, 0x00000000, "F16>UF21 -1 clamp" },
	{ EFloatType_F64, 0xFFF0000000000000, EFloatType_UF21, 0x00000000, "F64>UF21 -inf clamp" },
	{ EFloatType_F32, 0xFF800000, EFloatType_UF21, 0x00000000, "F32>UF21 -inf clamp" },
	{ EFloatType_F32, 0x3F800000, EFloatType_UF21, 0x000F8000, "F32>UF21 one" },
	{ EFloatType_F64, 0x4008000000000000, EFloatType_UF21, 0x00104000, "F64>UF21 3" },
	{ EFloatType_F16, 0x00004900, EFloatType_UF21, 0x00112000, "F16>UF21 10" },
};

static const FlpConvertRow flpConvertEdgeRows[] = {
	{ EFloatType_F16, 0x00000000, EFloatType_F32, 0x00000000, "F16 input 0" },
	{ EFloatType_F16, 0x00000001, EFloatType_F64, 0x3E70000000000000, "F16 input 1 minSub" },
	{ EFloatType_F16, 0xFFFFFFFFFFFFFFFF, EFloatType_F32, 0xFFFFE000, "F16 input U64_MAX ignores high bits" },
	{ EFloatType_F16, 0xFFFFFFFFFFFFFFFE, EFloatType_BF16, 0x0000FFFF, "F16 input U64_MAX-1 ignores high bits" },
	{ EFloatType_F32, 0x00000000, EFloatType_F16, 0x00000000, "F32 input 0" },
	{ EFloatType_F32, 0x00000001, EFloatType_F64, 0x36A0000000000000, "F32 input 1 minSub" },
	{ EFloatType_F32, 0xFFFFFFFFFFFFFFFF, EFloatType_F64, 0xFFFFFFFFE0000000, "F32 input U64_MAX ignores high bits" },
	{ EFloatType_F32, 0xFFFFFFFFFFFFFFFF, EFloatType_F16, 0x0000FFFF, "F32 input U64_MAX ignores high bits" },
	{ EFloatType_F64, 0xFFFFFFFFFFFFFFFF, EFloatType_F32, 0xFFFFFFFF, "F64 input U64_MAX all-ones NaN" },
	{ EFloatType_F64, 0xFFFFFFFFFFFFFFFF, EFloatType_F16, 0x0000FFFF, "F64 input U64_MAX all-ones NaN" },
	{ EFloatType_F64, 0xFFFFFFFFFFFFFFFE, EFloatType_F32, 0xFFFFFFFF, "F64 input U64_MAX-1 NaN" },
	{ EFloatType_F64, 0xFFFFFFFFFFFFFFFE, EFloatType_F16, 0x0000FFFF, "F64 input U64_MAX-1 NaN" },
	{ EFloatType_F64, 0x00000000, EFloatType_UF21, 0x00000000, "F64 input 0" },
	{ EFloatType_F64, 0x00000001, EFloatType_F8, 0x00000000, "F64 input 1 to F8" },
};

//Runs one row table; each row names its own case.
static void Test_flpConvertRunRows(Test *test, const FlpConvertRow *rows, const U64 count) {

	for(U64 i = 0; i < count; i++) {

		const FlpConvertRow *row = &rows[i];
		const U64 got = EFloatType_convert(row->srcType, row->srcBits, row->dstType);

		Test_assert(test, row->name, got == row->dstBits);
	}
}

//Reports the first F16 pattern that did not survive an F16 > F32 > F16 round trip as fixed-width 4-digit hex.
static void Test_flpConvertReportBadPattern(Test *test, const U64 pattern) {

	static const C8 digits[] = "0123456789abcdef";
	static const C8 prefix[] = "F16 round-trip first bad pattern 0x";
	C8 message[sizeof(prefix) + 4];
	U64 i = 0;

	while(prefix[i] != '\0') {
		message[i] = prefix[i];
		i++;
	}

	for(I32 shift = 12; shift >= 0; shift -= 4)
		message[i++] = digits[(pattern >> shift) & 0xF];
	message[i] = '\0';

	Test_print(test, message);
}

} // namespace

extern "C" void Test_flpConvert(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_setModule(test, "EFloatType_convert");

	//Self-conversion: sNaN quiets; one row per format.
	Test_flpConvertRunRows(test, flpConvertSelfRows, sizeof(flpConvertSelfRows) / sizeof(flpConvertSelfRows[0]));

	//Special values of the formats the other suites do not convert.
	Test_flpConvertRunRows(test, flpConvertSpecialRows, sizeof(flpConvertSpecialRows) / sizeof(flpConvertSpecialRows[0]));

	//Ties-to-even, overflow-to-inf, subnormal underflow and the single-rounding guard.
	Test_flpConvertRunRows(test, flpConvertRoundingRows, sizeof(flpConvertRoundingRows) / sizeof(flpConvertRoundingRows[0]));

	//Edge input widths (0, 1, U64_MAX, U64_MAX-1) and min-subnormal inputs.
	Test_flpConvertRunRows(test, flpConvertEdgeRows, sizeof(flpConvertEdgeRows) / sizeof(flpConvertEdgeRows[0]));

	//Every F16 pattern through F32 and back is bit-identical; NaN keeps only its class and sign (signaling NaNs are quieted).
	U64 roundTripMismatches = 0;
	U64 firstBadPattern = 0;
	Bool firstBadRecorded = false;

	for(U32 pattern = 0; pattern < 65536; pattern++) {

		const U64 f16 = pattern;
		const U64 f32 = EFloatType_convert(EFloatType_F16, f16, EFloatType_F32);
		const U64 back = EFloatType_convert(EFloatType_F32, f32, EFloatType_F16);
		Bool matches;

		if(EFloatType_isNaN(EFloatType_F16, f16))
			matches = EFloatType_isNaN(EFloatType_F16, back)
				&& EFloatType_sign(EFloatType_F16, f16) == EFloatType_sign(EFloatType_F16, back);
		else
			matches = back == f16;

		if(!matches) {
			++roundTripMismatches;
			if(!firstBadRecorded) {
				firstBadPattern = f16;
				firstBadRecorded = true;
			}
		}
	}

	Test_assert(test, "F16 round-trip F16>F32>F16 all 65536 patterns (NaN class+sign only)", roundTripMismatches == 0);

	if(roundTripMismatches != 0)
		Test_flpConvertReportBadPattern(test, firstBadPattern);
}
