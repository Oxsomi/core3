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

//platforms/test/interface/test_platforms_env_parse.cpp
//Tests the four typed readers Platform_parseEnvBool/U64/I64/F64: which spellings each accepts and refuses.

//vec4f.hpp must lead when _SIMD is on: platform.hpp's chain ends in <cstdlib>, a C++ header that may not
// first appear inside a namespace, so vec4f.hpp puts the SSE intrinsics at global scope first.
#include "types/math/vec4f.hpp"

#include "platforms/platform.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
}}

//The grammar under test is documented in include/platforms/platform.h; the tables pin the acceptances the
// grammar comment does not spell out and the ASCII-only Bool compare.

//The four parse helpers live in an anonymous namespace: internal linkage keeps the names from colliding
// with any other TU; the extern "C" entry below is the only exported symbol.
namespace {

using namespace oxc::c;

void Test_platformEnvParseBool(Test *test) {

	Test_setModule(test, "Platform env parse Bool");

	//Accepted spellings; "case insensitive" is ASCII case (the code compares with the Ascii twins).

	const struct { const C8 *text; Bool value; } s_bool[] = {
		{ "1", true },
		{ "0", false },
		{ "true", true },
		{ "TRUE", true },
		{ "True", true },
		{ "tRuE", true },
		{ "TrUe", true },
		{ "false", false },
		{ "FALSE", false },
		{ "False", false },
		{ "fAlSe", false },
	};

	//Refused spellings. "fal\xc5\xbfe" folds into "false" under Unicode case folding, but the grammar is
	// ASCII case insensitive and an ASCII-only compare must refuse it.

	const C8 *s_boolReject[] = {
		"",
		"2",
		" 1",
		"1 ",
		"\t1",
		"yes",
		"no",
		"01",
		"00",
		"-1",
		"+1",
		"1.0",
		"fal\xc5\xbf\x65",    //"fal", a long s (U+017F) and "e": not "false"
		"TRuE ",
		"TRUE\t",
	};

	for(U64 i = 0; i < sizeof(s_bool) / sizeof(s_bool[0]); ++i) {
		Bool result = !s_bool[i].value;
		const CharString value = CharString_createRefCStrConst(s_bool[i].text);
		Test_assert(test, s_bool[i].text, Platform_parseEnvBool(value, &result) && result == s_bool[i].value);
	}

	for(U64 i = 0; i < sizeof(s_boolReject) / sizeof(s_boolReject[0]); ++i) {

		const CharString value = CharString_createRefCStrConst(s_boolReject[i]);
		const C8 *name = s_boolReject[i][0] ? s_boolReject[i] : "empty";

		//Bool has one bit, so both sentinel directions are tried: untouched must hold either way.
		Bool keptSentinel = true;

		for(U64 pass = 0; pass < 2; ++pass) {
			Bool result = (Bool) pass;
			keptSentinel = keptSentinel && !Platform_parseEnvBool(value, &result) && result == (Bool) pass;
		}

		Test_assert(test, name, keptSentinel);
	}

	//The functions check their result pointer first; a null CharString is what an unset variable returns.

	const CharString nullValue = CharString_createNull();
	Bool nullResult = true;

	Test_assert(test, "NULL result", !Platform_parseEnvBool(CharString_createRefCStrConst("true"), NULL));
	Test_assert(test, "null CharString", !Platform_parseEnvBool(nullValue, &nullResult) && nullResult);
}

void Test_platformEnvParseU64(Test *test) {

	Test_setModule(test, "Platform env parse U64");

	const U64 sentinel = 0xDEADBEEFDEADBEEF;    //Not among the expected values, so a no-write fails

	//Accepted values: 0 and 1, leading zeros (a leading 0 is NOT octal), 2^63, U64_MAX - 1 and
	// U64_MAX (exact fit), hex behind 0x in either prefix case and either digit case, 0x0, U64_MAX in hex.

	const struct { const C8 *text; U64 value; } s_u64[] = {
		{ "0", 0 },
		{ "1", 1 },
		{ "7", 7 },
		{ "007", 7 },
		{ "000", 0 },
		{ "9223372036854775808", 9223372036854775808ULL },
		{ "18446744073709551614", 18446744073709551614ULL },
		{ "18446744073709551615", U64_MAX },
		{ "0x1F", 31 },
		{ "0X1F", 31 },
		{ "0x1f", 31 },
		{ "0x0", 0 },
		{ "0xFF", 255 },
		{ "0xffffffffffffffff", U64_MAX },
		{ "0XDeAdBeEf", 3735928559 },
	};

	//Refused values: U64_MAX + 1 and 2^64 (one past the type), leading +/-, the bare 0x/0X prefix,
	// garbage in or after the digits, empty, whitespace, underscores, other bases, 23 digits.

	const C8 *s_u64Reject[] = {
		"18446744073709551616",
		"0x10000000000000000",
		"+5",
		"-5",
		"0x",
		"0X",
		"0xg",
		"0x1Fg",
		"12abc",
		"",
		" 1",
		"1 ",
		"1_000",
		"0b101",
		"0o7",
		"99999999999999999999999",
	};

	for(U64 i = 0; i < sizeof(s_u64) / sizeof(s_u64[0]); ++i) {
		U64 result = sentinel;
		const CharString value = CharString_createRefCStrConst(s_u64[i].text);
		Test_assert(test, s_u64[i].text, Platform_parseEnvU64(value, &result) && result == s_u64[i].value);
	}

	for(U64 i = 0; i < sizeof(s_u64Reject) / sizeof(s_u64Reject[0]); ++i) {
		U64 result = sentinel;
		const CharString value = CharString_createRefCStrConst(s_u64Reject[i]);
		const C8 *name = s_u64Reject[i][0] ? s_u64Reject[i] : "empty";
		Test_assert(test, name, !Platform_parseEnvU64(value, &result) && result == sentinel);
	}

	const CharString nullValue = CharString_createNull();
	U64 nullResult = sentinel;

	Test_assert(test, "NULL result", !Platform_parseEnvU64(CharString_createRefCStrConst("1"), NULL));
	Test_assert(test, "null CharString", !Platform_parseEnvU64(nullValue, &nullResult) && nullResult == sentinel);
}

void Test_platformEnvParseI64(Test *test) {

	Test_setModule(test, "Platform env parse I64");

	const I64 sentinel = 12345678;    //Not among the expected values, so a no-write fails

	//Accepted values: 0, 1, -1, +5 (a leading plus is allowed), leading zeros, -0 (zero), I64_MAX and
	// I64_MIN (both exact fits).

	const struct { const C8 *text; I64 value; } s_i64[] = {
		{ "0", 0 },
		{ "1", 1 },
		{ "-1", -1 },
		{ "+5", 5 },
		{ "5", 5 },
		{ "007", 7 },
		{ "-0", 0 },
		{ "9223372036854775807", I64_MAX },
		{ "-9223372036854775808", I64_MIN },
	};

	//Refused values: I64_MAX + 1 and I64_MIN - 1 (one past the type), doubled signs, a bare sign,
	// a fraction, hex, whitespace, empty, garbage.

	const C8 *s_i64Reject[] = {
		"9223372036854775808",
		"-9223372036854775809",
		"--1",
		"++1",
		"-",
		"1.5",
		"0x10",
		"1 ",
		" 1",
		"",
		"12abc",
	};

	for(U64 i = 0; i < sizeof(s_i64) / sizeof(s_i64[0]); ++i) {
		I64 result = sentinel;
		const CharString value = CharString_createRefCStrConst(s_i64[i].text);
		Test_assert(test, s_i64[i].text, Platform_parseEnvI64(value, &result) && result == s_i64[i].value);
	}

	for(U64 i = 0; i < sizeof(s_i64Reject) / sizeof(s_i64Reject[0]); ++i) {
		I64 result = sentinel;
		const CharString value = CharString_createRefCStrConst(s_i64Reject[i]);
		const C8 *name = s_i64Reject[i][0] ? s_i64Reject[i] : "empty";
		Test_assert(test, name, !Platform_parseEnvI64(value, &result) && result == sentinel);
	}

	const CharString nullValue = CharString_createNull();
	I64 nullResult = sentinel;

	Test_assert(test, "NULL result", !Platform_parseEnvI64(CharString_createRefCStrConst("1"), NULL));
	Test_assert(test, "null CharString", !Platform_parseEnvI64(nullValue, &nullResult) && nullResult == sentinel);
}

void Test_platformEnvParseF64(Test *test) {

	Test_setModule(test, "Platform env parse F64");

	const F64 sentinel = 12345.0;    //Not among the expected values, so a no-write fails

	//Accepted values: integers, fractions, exponents in either case and sign, a trailing f/F suffix
	// (ignored), and 1e-999 (documented underflow: rounds to zero).

	const struct { const C8 *text; F64 value; } s_f64[] = {
		{ "1", 1.0 },
		{ "-1.5", -1.5 },
		{ "+1.5", 1.5 },
		{ "1.5f", 1.5 },
		{ "1e3", 1000.0 },
		{ "1e+3", 1000.0 },
		{ "1E-3", 0.001 },
		{ ".5", 0.5 },
		{ "5.", 5.0 },
		{ "0", 0.0 },
		{ "2.5", 2.5 },
		{ "-0.5", -0.5 },
		{ "1e0", 1.0 },
		{ "1E3", 1000.0 },
		{ "1e-999", 0.0 },
	};

	//Refused values: inf/nan in any case, 1e999 (documented overflow), dangling exponent markers or
	// signs, bare points, fractions in the exponent, whitespace, empty, underscores, hex.

	const C8 *s_f64Reject[] = {
		"inf",
		"INF",
		"nan",
		"NaN",
		"1e999",
		"1e",
		"e1",
		".",
		"-.",
		"1.5e",
		"1e1.5",
		" 1",
		"1 ",
		"",
		"1_0.5",
		"0x10",
	};

	for(U64 i = 0; i < sizeof(s_f64) / sizeof(s_f64[0]); ++i) {
		F64 result = sentinel;
		const CharString value = CharString_createRefCStrConst(s_f64[i].text);
		Test_assert(test, s_f64[i].text, Platform_parseEnvF64(value, &result) && result == s_f64[i].value);
	}

	for(U64 i = 0; i < sizeof(s_f64Reject) / sizeof(s_f64Reject[0]); ++i) {
		F64 result = sentinel;
		const CharString value = CharString_createRefCStrConst(s_f64Reject[i]);
		const C8 *name = s_f64Reject[i][0] ? s_f64Reject[i] : "empty";
		Test_assert(test, name, !Platform_parseEnvF64(value, &result) && result == sentinel);
	}

	const CharString nullValue = CharString_createNull();
	F64 nullResult = sentinel;

	Test_assert(test, "NULL result", !Platform_parseEnvF64(CharString_createRefCStrConst("1.5"), NULL));
	Test_assert(test, "null CharString", !Platform_parseEnvF64(nullValue, &nullResult) && nullResult == sentinel);
}

} // namespace

extern "C" void Test_platformEnvParse(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_platformEnvParseBool(test);
	Test_platformEnvParseU64(test);
	Test_platformEnvParseI64(test);
	Test_platformEnvParseF64(test);
}
