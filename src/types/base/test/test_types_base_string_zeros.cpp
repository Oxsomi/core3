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

//types/base/test/test_types_base_string_zeros.cpp
//Leading zeros do not count against the digit limit of the number parsers.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/string_read.h"
}}

extern "C" void Test_stringZeros(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "String zeros");

	U64 value = 0;

	//Padded values parse once the leading zeros are skipped before the length limit.

	Test_assert(t, "parseDec skips twenty leading zeros",
		CharString_parseDec(CharString_createRefCStrConst("000000000000000000001"), &value) && value == 1
	);

	Test_assert(t, "parseU64 skips the leading zero of a full-width octal",
		CharString_parseU64(CharString_createRefCStrConst("01777777777777777777777"), &value) && value == U64_MAX
	);

	Test_assert(t, "parseHex skips zeros after the prefix",
		CharString_parseHex(CharString_createRefCStrConst("0x00000000000000001"), &value) && value == 1
	);

	Test_assert(t, "parseBin skips seventy leading zeros",
		CharString_parseBin(CharString_createRefCStrConst(
			"0b00000000000000000000000000000000000"
			"000000000000000000000000000000000001"
		), &value) && value == 1
	);

	Test_assert(t, "parseNyto skips fourteen leading zeros",
		CharString_parseNyto(CharString_createRefCStrConst("0n000000000000001"), &value) && value == 1
	);

	//All zeros give zero in every parser.

	Test_assert(t, "parseDec of all zeros gives zero",
		CharString_parseDec(CharString_createRefCStrConst("00000000000000000000"), &value) && value == 0
	);

	Test_assert(t, "parseOct of all zeros gives zero",
		CharString_parseOct(CharString_createRefCStrConst("0o0000000000000000000000"), &value) && value == 0
	);

	Test_assert(t, "parseHex of all zeros gives zero",
		CharString_parseHex(CharString_createRefCStrConst("0x00000000000000000"), &value) && value == 0
	);

	Test_assert(t, "parseBin of all zeros gives zero",
		CharString_parseBin(CharString_createRefCStrConst(
			"0b00000000000000000000000000000000"
			"00000000000000000000000000000000"
		), &value) && value == 0
	);

	Test_assert(t, "parseNyto of all zeros gives zero",
		CharString_parseNyto(CharString_createRefCStrConst("0n00000000000000000"), &value) && value == 0
	);

	//Values that really exceed the type stay refused; padding does not excuse them.

	Test_assert(t, "parseDec refuses twenty-one nines",
		!CharString_parseDec(CharString_createRefCStrConst("999999999999999999999"), &value)
	);

	Test_assert(t, "parseOct refuses a high digit above the width",
		!CharString_parseOct(CharString_createRefCStrConst("0o2000000000000000000000"), &value)
	);

	Test_assert(t, "parseNyto refuses a digit above fifteen at the top",
		!CharString_parseNyto(CharString_createRefCStrConst("0n0000G0000000000"), &value)
	);

	Test_assert(t, "parseHex refuses seventeen f",
		!CharString_parseHex(CharString_createRefCStrConst("0xfffffffffffffffff"), &value)
	);

	Test_assert(t, "parseBin refuses sixty-five ones",
		!CharString_parseBin(CharString_createRefCStrConst(
			"0b111111111111111111111111111111111"
			"11111111111111111111111111111111"
		), &value)
	);

	Test_assert(t, "parseDec refuses an empty string",
		!CharString_parseDec(CharString_createRefCStrConst(""), &value)
	);

	Test_assert(t, "parseHex refuses the prefix alone",
		!CharString_parseHex(CharString_createRefCStrConst("0x"), &value)
	);
}
