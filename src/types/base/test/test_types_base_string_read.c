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

//types/base/test/test_types_base_string_read.c

#include "test_types_base_shared.h"
#include "types/base/platform_types.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"
#include "types/base/mathf.h"

void Test_stringRead(Test *test) {

	Test_setModule(test, "String read");

	CharString str = CharString_createRefCStrConst("Hello, World!");
	CharString empty = CharString_createNull();
	CharString s = CharString_createNull();

	//startsWith / endsWith (char, sensitive)

	Test_assert(test, "CharString_startsWithSensitive", CharString_startsWithSensitive(str, 'H', 0));
	Test_assert(test, "CharString_startsWithSensitive", !CharString_startsWithSensitive(str, 'h', 0));
	Test_assert(test, "CharString_startsWithSensitive", CharString_startsWithSensitive(str, 'e', 1));
	Test_assert(test, "CharString_startsWithSensitive", !CharString_startsWithSensitive(empty, 'H', 0));

	Test_assert(test, "CharString_endsWithSensitive", CharString_endsWithSensitive(str, '!', 0));
	Test_assert(test, "CharString_endsWithSensitive", !CharString_endsWithSensitive(str, '?', 0));
	Test_assert(test, "CharString_endsWithSensitive", CharString_endsWithSensitive(str, 'd', 1));
	Test_assert(test, "CharString_endsWithSensitive", !CharString_endsWithSensitive(empty, '!', 0));

	//startsWith / endsWith (char, insensitive)

	Test_assert(test, "CharString_startsWithInsensitive", CharString_startsWithInsensitive(str, 'h', 0));
	Test_assert(test, "CharString_startsWithInsensitive", CharString_startsWithInsensitive(str, 'H', 0));
	Test_assert(test, "CharString_startsWithInsensitive", !CharString_startsWithInsensitive(str, 'x', 0));

	Test_assert(test, "CharString_endsWithInsensitive", CharString_endsWithInsensitive(str, '!', 0));
	Test_assert(test, "CharString_endsWithInsensitive", !CharString_endsWithInsensitive(str, 'x', 0));

	//startsWith / endsWith (string, sensitive)

	CharString hello = CharString_createRefCStrConst("Hello");
	CharString world = CharString_createRefCStrConst("World!");
	CharString helloL = CharString_createRefCStrConst("hello");

	Test_assert(test, "CharString_startsWithStringSensitive", CharString_startsWithStringSensitive(&str, &hello, 0));
	Test_assert(test, "CharString_startsWithStringSensitive", !CharString_startsWithStringSensitive(&str, &helloL, 0));
	Test_assert(test, "CharString_startsWithStringSensitive", CharString_startsWithStringSensitive(&str, &world, 7));

	Test_assert(test, "CharString_endsWithStringSensitive", CharString_endsWithStringSensitive(&str, &world, 0));
	Test_assert(test, "CharString_endsWithStringSensitive", !CharString_endsWithStringSensitive(&str, &hello, 0));

	Test_assert(test, "CharString_endsWithCStringSensitive", CharString_endsWithCStringSensitive(&str, "World!", 0));
	Test_assert(test, "CharString_endsWithCStringSensitive", !CharString_endsWithCStringSensitive(&str, "world!", 0));
	Test_assert(test, "CharString_endsWithCStringSensitive", CharString_endsWithCStringSensitive(&str, "World", 1));

	//startsWith / endsWith (string, insensitive)

	Test_assert(test, "CharString_startsWithStringInsensitive", CharString_startsWithStringInsensitive(&str, &helloL, 0));
	Test_assert(test, "CharString_startsWithStringInsensitive", CharString_startsWithStringInsensitive(&str, &hello, 0));

	Test_assert(test, "CharString_endsWithCStringInsensitive", CharString_endsWithCStringInsensitive(&str, "world!", 0));
	Test_assert(test, "CharString_endsWithCStringInsensitive", !CharString_endsWithCStringInsensitive(&str, "hello", 0));

	//countAll (char, sensitive)

	CharString abcabc = CharString_createRefCStrConst("abcabcabc");

	Test_assert(test, "CharString_countAllSensitive", CharString_countAllSensitive(&abcabc, 'a', 0) == 3);
	Test_assert(test, "CharString_countAllSensitive", CharString_countAllSensitive(&abcabc, 'b', 0) == 3);
	Test_assert(test, "CharString_countAllSensitive", CharString_countAllSensitive(&abcabc, 'z', 0) == 0);
	Test_assert(test, "CharString_countAllSensitive", CharString_countAllSensitive(&abcabc, 'a', 3) == 2);
	Test_assert(test, "CharString_countAllSensitive", CharString_countAllSensitive(&abcabc, 'A', 0) == 0);

	//countAll (char, insensitive)

	CharString mixedCase = CharString_createRefCStrConst("aAbBaA");

	Test_assert(test, "CharString_countAllInsensitive", CharString_countAllInsensitive(&mixedCase, 'a', 0) == 4);
	Test_assert(test, "CharString_countAllInsensitive", CharString_countAllInsensitive(&mixedCase, 'B', 0) == 2);

	//countAll (string, sensitive)

	CharString abc3 = CharString_createRefCStrConst("abcabcabc");
	CharString needle = CharString_createRefCStrConst("abc");
	CharString needleU = CharString_createRefCStrConst("ABC");

	Test_assert(test, "CharString_countAllStringSensitive", CharString_countAllStringSensitive(&abc3, &needle, 0) == 3);
	Test_assert(test, "CharString_countAllStringSensitive", CharString_countAllStringSensitive(&abc3, &needleU, 0) == 0);
	Test_assert(test, "CharString_countAllStringInsensitive", CharString_countAllStringInsensitive(&abc3, &needleU, 0) == 3);

	//findFirst / findLast (char, sensitive)

	str = CharString_createRefCStrConst("abcdefabcdef");

	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'a', 0, 0) == 0);
	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'd', 0, 0) == 3);
	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'a', 1, 0) == 6);
	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'z', 0, 0) == U64_MAX);
	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'A', 0, 0) == U64_MAX);

	Test_assert(test, "CharString_findLastSensitive", CharString_findLastSensitive(&str, 'a', 0, 0) == 6);
	Test_assert(test, "CharString_findLastSensitive", CharString_findLastSensitive(&str, 'f', 0, 0) == 11);
	Test_assert(test, "CharString_findLastSensitive", CharString_findLastSensitive(&str, 'z', 0, 0) == U64_MAX);

	//findFirst / findLast (char, insensitive)

	Test_assert(test, "CharString_findFirstInsensitive", CharString_findFirstInsensitive(&str, 'A', 0, 0) == 0);
	Test_assert(test, "CharString_findLastInsensitive", CharString_findLastInsensitive(&str, 'F', 0, 0) == 11);

	//findFirst / findLast with length limit

	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'f', 0, 5) == U64_MAX);
	Test_assert(test, "CharString_findFirstSensitive", CharString_findFirstSensitive(&str, 'f', 0, 6) == 5);

	//findFirst / findLast (string, sensitive)

	CharString abc = CharString_createRefCStrConst("abc");
	CharString ABC = CharString_createRefCStrConst("ABC");

	Test_assert(test, "CharString_findFirstStringSensitive", CharString_findFirstStringSensitive(&str, &abc, 0, 0) == 0);
	Test_assert(test, "CharString_findFirstStringSensitive", CharString_findFirstStringSensitive(&str, &abc, 1, 0) == 6);
	Test_assert(test, "CharString_findFirstStringSensitive", CharString_findFirstStringSensitive(&str, &ABC, 0, 0) == U64_MAX);
	Test_assert(test, "CharString_findFirstStringInsensitive", CharString_findFirstStringInsensitive(&str, &ABC, 0, 0) == 0);

	Test_assert(test, "CharString_findLastStringSensitive", CharString_findLastStringSensitive(&str, &abc, 0, 0) == 6);
	Test_assert(test, "CharString_findLastStringInsensitive", CharString_findLastStringInsensitive(&str, &ABC, 0, 0) == 6);

	CharString partial = CharString_createRefCStrConst("cxx");

	Test_assert(
		test, "CharString_findLastString partial prefix",
		CharString_findLastStringSensitive(&partial, &abc, 0, 0) == U64_MAX
	);

	Test_assert(
		test, "CharString_findLastString missing in range",
		CharString_findLastStringSensitive(&str, &ABC, 2, 0) == U64_MAX
	);

	Test_assert(
		test, "CharString_findLastString starts before range",
		CharString_findLastStringSensitive(&str, &abc, 1, 2) == U64_MAX
	);

	Test_assert(
		test, "CharString_findLastString exact range",
		CharString_findLastStringSensitive(&str, &abc, 6, 3) == 6
	);

	Test_assert(test, "CharString_findFirst range overflow", CharString_findFirstSensitive(&str, 'b', 1, U64_MAX) == U64_MAX);
	Test_assert(test, "CharString_findLast range overflow", CharString_findLastSensitive(&str, 'b', 1, U64_MAX) == U64_MAX);

	Test_assert(
		test, "CharString_findFirstString range overflow",
		CharString_findFirstStringSensitive(&str, &abc, 1, U64_MAX) == U64_MAX
	);

	Test_assert(
		test, "CharString_findLastString range overflow",
		CharString_findLastStringSensitive(&str, &abc, 1, U64_MAX) == U64_MAX
	);

	//contains (char)

	Test_assert(test, "CharString_containsSensitive", CharString_containsSensitive(&str, 'a', 0, 0));
	Test_assert(test, "CharString_containsSensitive", !CharString_containsSensitive(&str, 'z', 0, 0));
	Test_assert(test, "CharString_containsInsensitive", CharString_containsInsensitive(&str, 'A', 0, 0));

	//contains (string)

	Test_assert(test, "CharString_containsStringSensitive", CharString_containsStringSensitive(&str, &abc, 0, 0));
	Test_assert(test, "CharString_containsStringSensitive", !CharString_containsStringSensitive(&str, &ABC, 0, 0));
	Test_assert(test, "CharString_containsStringInsensitive", CharString_containsStringInsensitive(&str, &ABC, 0, 0));

	Test_assert(test, "CharString_containsStringSensitive", CharString_containsStringSensitive(&str, &abc, 1, 0));
	Test_assert(test, "CharString_containsStringSensitive", !CharString_containsStringSensitive(&str, &abc, 7, 0));

	Test_assert(test, "CharString_containsStringSensitive", CharString_containsStringSensitive(&str, &abc, 0, 6));
	Test_assert(test, "CharString_containsStringSensitive", !CharString_containsStringSensitive(&str, &abc, 0, 2));

	CharString defNeedle = CharString_createRefCStrConst("def");
	Test_assert(test, "CharString_containsStringSensitive", CharString_containsStringSensitive(&str, &defNeedle, 3, 6));
	Test_assert(test, "CharString_containsStringSensitive", !CharString_containsStringSensitive(&str, &abc, 3, 3));

	CharString DEF = CharString_createRefCStrConst("DEF");
	Test_assert(test, "CharString_containsStringInsensitive", CharString_containsStringInsensitive(&str, &DEF, 3, 6));
	Test_assert(test, "CharString_containsStringInsensitive", !CharString_containsStringInsensitive(&str, &ABC, 3, 3));

	//equals (char)

	CharString singleA = CharString_createRefCStrConst("a");

	Test_assert(test, "CharString_equalsSensitive", CharString_equalsSensitive(singleA, 'a'));
	Test_assert(test, "CharString_equalsSensitive", !CharString_equalsSensitive(singleA, 'A'));
	Test_assert(test, "CharString_equalsInsensitive", CharString_equalsInsensitive(singleA, 'A'));
	Test_assert(test, "CharString_equalsSensitive", !CharString_equalsSensitive(str, 'H'));

	//equals (string)

	str = CharString_createRefCStrConst("Hello, World!");

	Test_assert(test, "CharString_equalsStringSensitive", CharString_equalsCStringSensitive(&str, "Hello, World!"));
	Test_assert(test, "CharString_equalsStringSensitive", !CharString_equalsCStringSensitive(&str, "hello, world!"));
	Test_assert(test, "CharString_equalsStringSensitive", !CharString_equalsCStringSensitive(&str, "Hello, World"));
	Test_assert(test, "CharString_equalsStringInsensitive", CharString_equalsCStringInsensitive(&str, "hello, world!"));

	//compare

	CharString aStr = CharString_createRefCStrConst("abc");
	CharString bStr = CharString_createRefCStrConst("abd");
	CharString aStr2 = CharString_createRefCStrConst("abc");

	Test_assert(test, "CharString_compareSensitive", CharString_compareSensitive(&aStr, &bStr) == ECompareResult_Lt);
	Test_assert(test, "CharString_compareSensitive", CharString_compareSensitive(&bStr, &aStr) == ECompareResult_Gt);
	Test_assert(test, "CharString_compareSensitive", CharString_compareSensitive(&aStr, &aStr2) == ECompareResult_Eq);

	CharString upperA = CharString_createRefCStrConst("ABC");
	Test_assert(test, "CharString_compareInsensitive", CharString_compareInsensitive(&aStr, &upperA) == ECompareResult_Eq);

	//parse functions

	U64 u64;
	I64 i64;
	F64 f64;
	F32 f32;

	//parseDec

	Test_assert(test, "CharString_parseDec", CharString_parseDec(CharString_createRefCStrConst("12345"), &u64));
	Test_assert(test, "CharString_parseDec", u64 == 12345);

	Test_assert(test, "CharString_parseDec", CharString_parseDec(CharString_createRefCStrConst("0"), &u64));
	Test_assert(test, "CharString_parseDec", u64 == 0);

	Test_assert(test, "CharString_parseDec", !CharString_parseDec(CharString_createRefCStrConst("123abc"), &u64));
	Test_assert(test, "CharString_parseDec", !CharString_parseDec(empty, &u64));
	Test_assert(test, "CharString_parseDec empty literal", !CharString_parseDec(CharString_createRefCStrConst(""), &u64));

	//parseDecSigned

	Test_assert(test, "CharString_parseDecSigned", CharString_parseDecSigned(CharString_createRefCStrConst("99"), &i64));
	Test_assert(test, "CharString_parseDecSigned", i64 == 99);

	Test_assert(test, "CharString_parseDecSigned", CharString_parseDecSigned(CharString_createRefCStrConst("-9"), &i64));
	Test_assert(test, "CharString_parseDecSigned", i64 == -9);

	Test_assert(test, "CharString_parseDecSigned", CharString_parseDecSigned(CharString_createRefCStrConst("0"), &i64));
	Test_assert(test, "CharString_parseDecSigned", i64 == 0);

	Test_assert(test, "CharString_parseDecSigned", !CharString_parseDecSigned(CharString_createRefCStrConst("--1"), &i64));

	//Integer boundary values must not wrap.

	Test_assert(
		test, "CharString_parseDec U64 max",
		CharString_parseDec(CharString_createRefCStrConst("18446744073709551615"), &u64) && u64 == U64_MAX
	);

	Test_assert(test, "CharString_parseDec overflow", !CharString_parseDec(
		CharString_createRefCStrConst("18446744073709551616"), &u64
	));

	Test_assert(
		test, "CharString_parseOct U64 max",
		CharString_parseOct(CharString_createRefCStrConst("1777777777777777777777"), &u64) && u64 == U64_MAX
	);

	Test_assert(test, "CharString_parseOct overflow", !CharString_parseOct(
		CharString_createRefCStrConst("2000000000000000000000"), &u64
	));

	Test_assert(
		test, "CharString_parseDecSigned I64 max",
		CharString_parseDecSigned(CharString_createRefCStrConst("9223372036854775807"), &i64) && i64 == I64_MAX
	);

	Test_assert(
		test, "CharString_parseDecSigned I64 min",
		CharString_parseDecSigned(CharString_createRefCStrConst("-9223372036854775808"), &i64) && i64 == I64_MIN
	);

	Test_assert(test, "CharString_parseDecSigned positive overflow", !CharString_parseDecSigned(
		CharString_createRefCStrConst("9223372036854775808"), &i64
	));

	Test_assert(test, "CharString_parseDecSigned negative overflow", !CharString_parseDecSigned(
		CharString_createRefCStrConst("-9223372036854775809"), &i64
	));

	//parseHex

	Test_assert(test, "CharString_parseHex", CharString_parseHex(CharString_createRefCStrConst("0xFF"), &u64));
	Test_assert(test, "CharString_parseHex", u64 == 255);

	Test_assert(test, "CharString_parseHex", CharString_parseHex(CharString_createRefCStrConst("FF"), &u64));
	Test_assert(test, "CharString_parseHex", u64 == 255);

	Test_assert(test, "CharString_parseHex", CharString_parseHex(CharString_createRefCStrConst("DEADBEEF"), &u64));
	Test_assert(test, "CharString_parseHex", u64 == 0xDEADBEEF);

	Test_assert(test, "CharString_parseHex", !CharString_parseHex(CharString_createRefCStrConst("0xGG"), &u64));

	//parseBin

	Test_assert(test, "CharString_parseBin", CharString_parseBin(CharString_createRefCStrConst("0b1010"), &u64));
	Test_assert(test, "CharString_parseHex", u64 == 10);

	Test_assert(test, "CharString_parseBin (no prefix)", CharString_parseBin(CharString_createRefCStrConst("1111"), &u64));
	Test_assert(test, "CharString_parseHex", u64 == 15);

	Test_assert(test, "CharString_parseBin (invalid)", !CharString_parseBin(CharString_createRefCStrConst("0b2"), &u64));

	//parseOct

	Test_assert(test, "CharString_parseOct", CharString_parseOct(CharString_createRefCStrConst("0o17"), &u64));
	Test_assert(test, "CharString_parseOct", u64 == 15);

	Test_assert(test, "CharString_parseOct", CharString_parseOct(CharString_createRefCStrConst("17"), &u64));
	Test_assert(test, "CharString_parseOct", u64 == 15);

	Test_assert(test, "CharString_parseOct", !CharString_parseOct(CharString_createRefCStrConst("0o8"), &u64));

	//parseNyto

	Test_assert(test, "CharString_parseNyto", CharString_parseNyto(CharString_createRefCStrConst("0nAB"), &u64));
	Test_assert(test, "CharString_parseNyto", u64 == ((10 << 6) | 11));

	Test_assert(test, "CharString_parseNyto", !CharString_parseNyto(CharString_createRefCStrConst("0n!"), &u64));

	//parseU64 (auto)

	Test_assert(test, "CharString_parseU64", CharString_parseU64(CharString_createRefCStrConst("42"), &u64));
	Test_assert(test, "CharString_parseU64", u64 == 42);

	Test_assert(test, "CharString_parseU64", CharString_parseU64(CharString_createRefCStrConst("0xFF"), &u64));
	Test_assert(test, "CharString_parseU64", u64 == 255);

	Test_assert(test, "CharString_parseU64", CharString_parseU64(CharString_createRefCStrConst("0b101"), &u64));
	Test_assert(test, "CharString_parseU64", u64 == 5);

	Test_assert(test, "CharString_parseU64", CharString_parseU64(CharString_createRefCStrConst("0o10"), &u64));
	Test_assert(test, "CharString_parseU64", u64 == 8);

	//Parsing and classification share decimal syntax and leave outputs unchanged on failure.

	static const C8 *const validDecimals[] = { "0.3", "5e-324", "1f", ".5F", "1.e+2f", "+5" };

	for(U64 i = 0; i < sizeof(validDecimals) / sizeof(validDecimals[0]); ++i)
		Test_assert(test, "decimal grammar", CharString_isFloat(CharString_createRefCStrConst(validDecimals[i])));

	static const C8 *const invalidDecimals[] = { ".", "e5", ".e5", "1e5fx", "1ff", " 1", "1,5" };

	for(U64 i = 0; i < sizeof(invalidDecimals) / sizeof(invalidDecimals[0]); ++i) {

		f64 = 17;

		const CharString input = CharString_createRefCStrConst(invalidDecimals[i]);

		Test_assert(test, "invalid decimal grammar", !CharString_isFloat(input));
		Test_assert(test, "failed decimal parse preserves output", !CharString_parseDouble(input, &f64) && f64 == 17);
	}

	static const struct { const C8 *text; F64 value; } exactDecimals[] = {
		{ "0.3", 0.3 }, { "5e-324", 0x1p-1074 }, { "2.4703282292062327e-324", 0 },
		{ "2.4703282292062328e-324", 0x1p-1074 }, { "1.7976931348623157e308", 0x1.fffffffffffffp1023 },
		{ "1.00000000000000011102230246251565404236316680908203125", 1 },
		{ "1.00000000000000011102230246251565404236316680908203126", 0x1.0000000000001p0 }
	};

	for(U64 i = 0; i < sizeof(exactDecimals) / sizeof(exactDecimals[0]); ++i)
		Test_assert(
			test, "decimal rounding",
			CharString_parseDouble(CharString_createRefCStrConst(exactDecimals[i].text), &f64) && f64 == exactDecimals[i].value
		);

	C8 longDecimal[1700] = "1.00000000000000011102230246251565404236316680908203125";

	for(U64 i = 55; i < sizeof(longDecimal); ++i)
		longDecimal[i] = '0';

	longDecimal[sizeof(longDecimal) - 1] = '1';

	Test_assert(
		test, "decimal sticky tail above halfway",
		CharString_parseDouble(
			CharString_createRefSizedConst(longDecimal, sizeof(longDecimal), false), &f64
		) && f64 == 0x1.0000000000001p0
	);

	static const C8 tinyHalfway[] =
		"222507385850720064199176395546258779936602667813027328296362349540005779643539444484102225369938"
		"322261431279727704724131030539099297686371887094685146802422296858397735918514102854036197547684"
		"430319581327346934820113042116530855453208314936760676083249201067093840472615434740825730172168"
		"377656439210106482391161721588524757602313035270771562002841775343298712758123539074213191978739"
		"083589771549597066404661620550578925994422322342444472859570416955675758542375241712413480599907"
		"313780801813381104948904668664894425583448890100825972149614710420439919855653569753100552319354"
		"486638980954850896040660352681852824502078615102443513620912377597978521535770387775045705684361"
		"475530270683064113556748943345076587312006145811358486831521563686919762403704226016998291015625";

	C8 tinyDecimal[1728];

	for(U64 i = 0; i < 1700; ++i)
		tinyDecimal[i] = i < sizeof(tinyHalfway) - 1 ? tinyHalfway[i] : '0';

	tinyDecimal[1700] = 'e';
	tinyDecimal[1701] = '-';
	tinyDecimal[1702] = '2';
	tinyDecimal[1703] = '0';
	tinyDecimal[1704] = '0';
	tinyDecimal[1705] = '7';

	Test_assert(
		test, "long subnormal halfway ties to even",
		CharString_parseDouble(CharString_createRefSizedConst(tinyDecimal, 1706, false), &f64) && f64 == 0x0.ffffffffffffep-1022
	);

	tinyDecimal[1699] = '1';

	Test_assert(
		test, "long subnormal sticky tail rounds upward",
		CharString_parseDouble(CharString_createRefSizedConst(tinyDecimal, 1706, false), &f64) && f64 == 0x0.fffffffffffffp-1022
	);

	Test_assert(
		test, "signed decimal accepts plus",
		CharString_parseDecSigned(CharString_createRefCStrConst("+5"), &i64) && i64 == 5
	);

	u64 = 42;

	Test_assert(
		test, "failed hex preserves output",
		!CharString_parseHex(CharString_createRefCStrConst("g1"), &u64) && u64 == 42
	);

	Test_assert(
		test, "failed oct preserves output",
		!CharString_parseOct(CharString_createRefCStrConst("81"), &u64) && u64 == 42
	);

	Test_assert(
		test, "failed bin preserves output",
		!CharString_parseBin(CharString_createRefCStrConst("21"), &u64) && u64 == 42
	);

	Test_assert(
		test, "failed nyto preserves output",
		!CharString_parseNyto(CharString_createRefCStrConst("!1"), &u64) && u64 == 42
	);

	//parseDouble / parseFloat

	Test_assert(test, "CharString_parseDouble null input", !CharString_parseDouble(empty, &f64));

	Test_assert(test, "CharString_parseDouble zero length", !CharString_parseDouble(
		CharString_createRefSizedConst("1", 0, false), &f64
	));

	Test_assert(test, "CharString_parseDouble null output", !CharString_parseDouble(str, NULL));
	Test_assert(test, "CharString_parseFloat null output", !CharString_parseFloat(CharString_createRefCStrConst("1"), NULL));

	Test_assert(test, "CharString_parseDouble", CharString_parseDouble(CharString_createRefCStrConst("3.14"), &f64));
	Test_assert(test, "CharString_parseDouble", F64_approxEq(f64, 3.14, 0.001));

	Test_assert(test, "CharString_parseDouble", CharString_parseDouble(CharString_createRefCStrConst("-1.5"), &f64));
	Test_assert(test, "CharString_parseDouble", F64_approxEq(f64, -1.5, 0.001));

	Test_assert(test, "CharString_parseDouble", CharString_parseDouble(CharString_createRefCStrConst("1e3"), &f64));
	Test_assert(test, "CharString_parseDouble", F64_approxEq(f64, 1000, 0.001));

	Test_assert(test, "CharString_parseDouble", !CharString_parseDouble(CharString_createRefCStrConst("abc"), &f64));

	//A number has a digit in its mantissa, and one in its exponent when it has an exponent

	static const C8 *const notNumbers[] = { "e5", ".", "-.", "+.", ".e5", "-e5", "1e", "1e+", "1e-", "1.e", "1ef", ".f" };

	for(U64 i = 0; i < sizeof(notNumbers) / sizeof(notNumbers[0]); ++i) {
		f64 = 7;
		Test_assert(test, notNumbers[i], !CharString_parseDouble(CharString_createRefCStrConst(notNumbers[i]), &f64));
	}

	static const struct { const C8 *text; F64 value; } numbers[] = {
		{ "5.", 5 }, { ".5", 0.5 }, { "-.5", -0.5 }, { "1.e2", 100 }, { "1e+2", 100 }, { "1E-1", 0.1 }, { "0", 0 }, { "-0.", 0 }
	};

	for(U64 i = 0; i < sizeof(numbers) / sizeof(numbers[0]); ++i) {

		f64 = 7;

		Test_assert(
			test, numbers[i].text,
			CharString_parseDouble(CharString_createRefCStrConst(numbers[i].text), &f64) &&
			F64_approxEq(f64, numbers[i].value, 1e-9)
		);
	}

	Test_assert(test, "CharString_parseFloat e5", !CharString_parseFloat(CharString_createRefCStrConst("e5"), &f32));

	Test_assert(test, "CharString_parseFloat", CharString_parseFloat(CharString_createRefCStrConst("1.5"), &f32));
	Test_assert(test, "CharString_parseDouble", F32_approxEq(f32, 1.5f, 0.001f));

	Test_assert(test, "CharString_parseFloat", CharString_parseFloat(CharString_createRefCStrConst("-2.0"), &f32));
	Test_assert(test, "CharString_parseDouble", F32_approxEq(f32, -2, 0.001f));

	Test_assert(test, "CharString_parseFloat", !CharString_parseFloat(CharString_createRefCStrConst("xyz"), &f32));

	//isNyto / isHex / isBin / isOct / isDec / isAlphaNumeric / isSignedNumber / isUnsignedNumber / isFloat

	Test_assert(test, "CharString_isDec", CharString_isDec(CharString_createRefCStrConst("12345")));
	Test_assert(test, "CharString_isDec", !CharString_isDec(CharString_createRefCStrConst("123a")));
	Test_assert(test, "CharString_isDec", !CharString_isDec(empty));

	Test_assert(test, "CharString_isHex", CharString_isHex(CharString_createRefCStrConst("0xDEAD")));
	Test_assert(test, "CharString_isHex", CharString_isHex(CharString_createRefCStrConst("DEAD")));
	Test_assert(test, "CharString_isHex", !CharString_isHex(CharString_createRefCStrConst("0xGG")));

	Test_assert(test, "CharString_isBin", CharString_isBin(CharString_createRefCStrConst("0b1010")));
	Test_assert(test, "CharString_isBin", !CharString_isBin(CharString_createRefCStrConst("0b2")));

	Test_assert(test, "CharString_isOct", CharString_isOct(CharString_createRefCStrConst("0o77")));
	Test_assert(test, "CharString_isOct", !CharString_isOct(CharString_createRefCStrConst("0o8")));

	Test_assert(test, "CharString_isNyto", CharString_isNyto(CharString_createRefCStrConst("0nAZ09_$")));
	Test_assert(test, "CharString_isNyto", !CharString_isNyto(CharString_createRefCStrConst("0n!")));

	Test_assert(test, "CharString_isAlphaNumeric", CharString_isAlphaNumeric(CharString_createRefCStrConst("abc123")));
	Test_assert(test, "CharString_isAlphaNumeric", !CharString_isAlphaNumeric(CharString_createRefCStrConst("abc!")));

	Test_assert(test, "CharString_isSignedNumber", CharString_isSignedNumber(CharString_createRefCStrConst("123")));
	Test_assert(test, "CharString_isSignedNumber", CharString_isSignedNumber(CharString_createRefCStrConst("-123")));
	Test_assert(test, "CharString_isSignedNumber", !CharString_isSignedNumber(CharString_createRefCStrConst("12a")));

	Test_assert(test, "CharString_isUnsignedNumber", CharString_isUnsignedNumber(CharString_createRefCStrConst("123")));
	Test_assert(test, "CharString_isUnsignedNumber", !CharString_isUnsignedNumber(CharString_createRefCStrConst("-123")));

	Test_assert(test, "CharString_isFloat", CharString_isFloat(CharString_createRefCStrConst("3")));
	Test_assert(test, "CharString_isFloat", CharString_isFloat(CharString_createRefCStrConst("3.14")));
	Test_assert(test, "CharString_isFloat", CharString_isFloat(CharString_createRefCStrConst("1e10")));
	Test_assert(test, "CharString_isFloat", CharString_isFloat(CharString_createRefCStrConst("-1.5e-3")));
	Test_assert(test, "CharString_isFloat", !CharString_isFloat(CharString_createRefCStrConst("abc")));

	//cut

	CharString cutSrc = CharString_createRefCStrConst("Hello, World!");

	Test_assert(test, "CharString_cut", CharString_cut(&cutSrc, 7, 5, &s));
	Test_assert(test, "CharString_cut", CharString_equalsCStringSensitive(&s, "World"));
	Test_assert(test, "CharString_cut", CharString_isRef(s));

	Test_assert(test, "CharString_cutEnd", CharString_cutEnd(&cutSrc, 5, &s));
	Test_assert(test, "CharString_cutEnd", CharString_equalsCStringSensitive(&s, "Hello"));

	Test_assert(test, "CharString_cutBegin", CharString_cutBegin(&cutSrc, 7, &s));
	Test_assert(test, "CharString_cutBegin", CharString_equalsCStringSensitive(&s, "World!"));

	Test_assert(test, "CharString_cut", !CharString_cut(&cutSrc, 7, 100, &s));
	Test_assert(test, "CharString_cut overflowing length", !CharString_cut(&cutSrc, 1, U64_MAX, &s));
	Test_assert(test, "CharString_cutBegin", !CharString_cutBegin(&cutSrc, 100, &s));

	const CharString leadingSeparator = CharString_createRefCStrConst("::value");
	const CharString separator = CharString_createRefCStrConst("::");

	Test_assert(
		test, "cutAfter leading separator",
		CharString_cutAfterFirstSensitive(&leadingSeparator, ':', &s) && !CharString_length(s)
	);

	Test_assert(
		test, "cutAfterString leading separator",
		CharString_cutAfterFirstStringSensitive(&leadingSeparator, &separator, &s) && !CharString_length(s)
	);

	const C8 highBytes[] = "\xC3\xA9";
	const CharString unicode = CharString_createRefSizedConst(highBytes, sizeof(highBytes) - 1, false);
	const CharString ascii = CharString_createRefCStrConst("z");

	Test_assert(test, "unsigned byte string ordering", CharString_compareSensitive(&unicode, &ascii) == ECompareResult_Gt);

	//cutAfter / cutBefore (char)

	CharString slashStr = CharString_createRefCStrConst("a/b/c");

	Test_assert(test, "CharString_cutAfterFirstSensitive", CharString_cutAfterFirstSensitive(&slashStr, '/', &s));
	Test_assert(test, "CharString_cutAfterFirstSensitive", CharString_equalsCStringSensitive(&s, "a"));

	Test_assert(test, "CharString_cutAfterLastSensitive", CharString_cutAfterLastSensitive(&slashStr, '/', &s));
	Test_assert(test, "CharString_cutAfterLastSensitive", CharString_equalsCStringSensitive(&s, "a/b"));

	Test_assert(test, "CharString_cutBeforeFirstSensitive", CharString_cutBeforeFirstSensitive(&slashStr, '/', &s));
	Test_assert(test, "CharString_cutBeforeFirstSensitive", CharString_equalsCStringSensitive(&s, "b/c"));

	Test_assert(test, "CharString_cutBeforeLastSensitive", CharString_cutBeforeLastSensitive(&slashStr, '/', &s));
	Test_assert(test, "CharString_cutBeforeLastSensitive", CharString_equalsCStringSensitive(&s, "c"));

	CharString mixStr = CharString_createRefCStrConst("aXbXc");

	Test_assert(test, "CharString_cutAfterFirstInsensitive", CharString_cutAfterFirstInsensitive(&mixStr, 'x', &s));
	Test_assert(test, "CharString_cutAfterFirstInsensitive", CharString_equalsCStringSensitive(&s, "a"));

	//cutAfter / cutBefore (string)

	CharString dSls = CharString_createRefCStrConst("foo::bar::baz");
	CharString sep = CharString_createRefCStrConst("::");

	Test_assert(test, "CharString_cutAfterFirstStringSensitive", CharString_cutAfterFirstStringSensitive(&dSls, &sep, &s));
	Test_assert(test, "CharString_cutAfterFirstStringSensitive", CharString_equalsCStringSensitive(&s, "foo"));

	Test_assert(test, "CharString_cutAfterLastStringSensitive", CharString_cutAfterLastStringSensitive(&dSls, &sep, &s));
	Test_assert(test, "CharString_cutAfterLastStringSensitive", CharString_equalsCStringSensitive(&s, "foo::bar"));

	Test_assert(test, "CharString_cutBeforeFirstStringSensitive", CharString_cutBeforeFirstStringSensitive(&dSls, &sep, &s));
	Test_assert(test, "CharString_cutBeforeFirstStringSensitive", CharString_equalsCStringSensitive(&s, "bar::baz"));

	Test_assert(test, "CharString_cutBeforeLastStringSensitive", CharString_cutBeforeLastStringSensitive(&dSls, &sep, &s));
	Test_assert(test, "CharString_cutBeforeLastStringSensitive", CharString_equalsCStringSensitive(&s, "baz"));

	Test_assert(test, "CharString_cutAfterFirstStringInsensitive", CharString_cutAfterFirstStringInsensitive(&dSls, &sep, &s));
	Test_assert(test, "CharString_cutAfterFirstStringInsensitive", CharString_equalsCStringSensitive(&s, "foo"));

	Test_assert(test, "CharString_cutBeforeLastStringInsensitive", CharString_cutBeforeLastStringInsensitive(&dSls, &sep, &s));
	Test_assert(test, "CharString_cutBeforeLastStringInsensitive", CharString_equalsCStringSensitive(&s, "baz"));

	//cut missing char (should fail)

	Test_assert(test, "CharString_cutAfterFirstSensitive (missing)", !CharString_cutAfterFirstSensitive(&slashStr, 'z', &s));
	Test_assert(test, "CharString_cutBeforeLastSensitive (missing)", !CharString_cutBeforeLastSensitive(&slashStr, 'z', &s));

	//isValidFileName

	static const C8 *validFileNames[] = {
		"file.txt",
		"myfile",
		"my_file_name",
		"file123.txt",
		"My.File.txt",
		"CONtrol",
		"NULlptr.txt",
		"PRNtscreen.pdf",
		"AUXiliary",
		"COM",
		"LPT",
		"COMBO",
		"LPTx",
		"COM1file",
		"LPT1port"
	};

	static const C8 *invalidFileNames[] = {
		"",
		" file.txt",
		"file.txt ",
		"file.",
		".",
		"..",
		"my/file.txt",
		"my\\file.txt",
		"my:file.txt",
		"my*file.txt",
		"my?file.txt",
		"my\"file.txt",
		"my<file.txt",
		"my>file.txt",
		"my|file.txt",
		"CON",
		"con",
		"AUX",
		"NUL",
		"PRN",
		"CON.txt",
		"nul.txt",
		"AUX.log",
		"PRN.pdf",
		"COM1",
		"COM9",
		"LPT1",
		"LPT1.txt",
		"com1",
		"lpt2"
	};

	for (U64 i = 0; i < sizeof(validFileNames) / sizeof(validFileNames[0]); ++i) {
		s = CharString_createRefCStrConst(validFileNames[i]);
		Test_assert(test, validFileNames[i], CharString_isValidFileName(s));
	}

	for (U64 i = 0; i < sizeof(invalidFileNames) / sizeof(invalidFileNames[0]); ++i) {
		s = CharString_createRefCStrConst(invalidFileNames[i]);
		Test_assert(test, invalidFileNames[i][0] ? invalidFileNames[i] : "(empty)", !CharString_isValidFileName(s));
	}

	//isValidFilePath

	static const C8 *validFilePaths[] = {
		"file.txt",
		"folder/file.txt",
		"a/b/c/d.txt",
		"folder\\file.txt",
		"a/b\\c",
		"folder/",
		"folder\\",
		"./file.txt",
		"../file.txt",
		"a/../b",
		"//virtual/file.txt",
		"/C/folder/file.txt"
	};

	static const C8 *invalidFilePaths[] = {
		"",
		"folder//file.txt",
		"folder/\\file.txt",
		"folder/CON.txt",
		"a/NUL/b",
		"folder./file.txt",
		"folder/LPT1.txt",
		"C:",
		"C:folder/file.txt",
		"0:/folder"
	};

	for (U64 i = 0; i < sizeof(validFilePaths) / sizeof(validFilePaths[0]); ++i) {
		s = CharString_createRefCStrConst(validFilePaths[i]);
		Test_assert(test, validFilePaths[i], CharString_isValidFilePath(s));
	}

	for (U64 i = 0; i < sizeof(invalidFilePaths) / sizeof(invalidFilePaths[0]); ++i) {
		s = CharString_createRefCStrConst(invalidFilePaths[i]);
		Test_assert(test, invalidFilePaths[i][0] ? invalidFilePaths[i] : "(empty)", !CharString_isValidFilePath(s));
	}

	//A null string, which is not the same as the "" above: that one still carries a pointer to the literal,
	// while this one has none at all.
	//The trailing segment check used to offset that null pointer, so this is the case the table above cannot
	// reach, and it is the shape every File_* entry point hands over when given a default constructed path.

	s = CharString_createNull();
	Test_assert(test, "(null string)", !CharString_isValidFilePath(s));
	Test_assert(test, "(null string) filename", !CharString_isValidFileName(s));

	//A drive prefix is a path on Windows only

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		static const C8 *validFilePathsWin[] = {
			"C:/", "C:\\",
			"C:/folder/file.txt",
			"C:\\folder\\file.txt"
		};

		for (U64 i = 0; i < sizeof(validFilePathsWin) / sizeof(validFilePathsWin[0]); ++i) {
			s = CharString_createRefCStrConst(validFilePathsWin[i]);
			Test_assert(test, validFilePathsWin[i], CharString_isValidFilePath(s));
		}

	#else
		s = CharString_createRefCStrConst("C:/folder/file.txt");
		Test_assert(test, "C:/folder/file.txt", !CharString_isValidFilePath(s));
	#endif

	//Bool: 1 and true are on, 0 and false are off, true and false in any case, and nothing else parses

	{
		static const struct { const C8 *text; Bool valid, value; } boolCases[] = {
			{ "1", true, true }, { "true", true, true }, { "TRUE", true, true }, { "tRuE", true, true },
			{ "0", true, false }, { "false", true, false }, { "FALSE", true, false }, { "fAlSe", true, false },
			{ "00", false, false }, { "01", false, false }, { "11", false, false }, { "2", false, false },
			{ "off", false, false }, { "on", false, false }, { "yes", false, false }, { "truee", false, false },
			{ "tru", false, false }, { " 1", false, false }, { "1 ", false, false }, { "-1", false, false },
			{ "", false, false }
		};

		for(U64 i = 0; i < sizeof(boolCases) / sizeof(boolCases[0]); ++i) {

			const CharString text = CharString_createRefCStrConst(boolCases[i].text);

			for(U8 sentinel = 0; sentinel < 2; ++sentinel) {

				Bool value = sentinel;
				const Bool parsed = CharString_parseBool(text, &value);

				Test_assert(test, "CharString_parseBool valid", parsed == boolCases[i].valid);
				Test_assert(test, "CharString_parseBool value", value == (parsed ? boolCases[i].value : (Bool) sentinel));
			}
		}

		Bool value = true;
		Test_assert(test, "CharString_parseBool null string", !CharString_parseBool(CharString_createNull(), &value) && value);
		Test_assert(test, "CharString_parseBool null result", !CharString_parseBool(CharString_createRefCStrConst("1"), NULL));
	}
}

//The tokenizer: whitespace of any kind separates, a run of it is one separator, and nothing comes back empty.

//The line reader: each line without its ending, "\r\n" as well as "\n", a last line without one, and nothing after the
//ending of the last line, not even an empty line.

void Test_stringLine(Test *test) {

	Test_setModule(test, "String line");

	const CharString text = CharString_createRefCStrConst("first\r\nsecond\n\nlast");
	U64 pos = 0;
	CharString line = CharString_createNull();

	Test_assert(test, "first", CharString_nextLine(text, &pos, &line) && CharString_equalsCStringSensitive(&line, "first"));
	Test_assert(test, "second", CharString_nextLine(text, &pos, &line) && CharString_equalsCStringSensitive(&line, "second"));
	Test_assert(test, "empty", CharString_nextLine(text, &pos, &line) && CharString_equalsCStringSensitive(&line, ""));
	Test_assert(test, "last", CharString_nextLine(text, &pos, &line) && CharString_equalsCStringSensitive(&line, "last"));
	Test_assert(test, "exhausted", !CharString_nextLine(text, &pos, &line));

	//A text that ends in an ending has no line after it, and an empty one has none at all

	pos = 0;
	const CharString ended = CharString_createRefCStrConst("only\n");
	Test_assert(test, "endedOne", CharString_nextLine(ended, &pos, &line) && CharString_equalsCStringSensitive(&line, "only"));
	Test_assert(test, "endedNone", !CharString_nextLine(ended, &pos, &line));

	pos = 0;
	Test_assert(test, "empty", !CharString_nextLine(CharString_createNull(), &pos, &line));

	//Missing outputs are refused rather than dereferenced

	Test_assert(test, "nullPos", !CharString_nextLine(text, NULL, &line));
	Test_assert(test, "nullLine", !CharString_nextLine(text, &pos, NULL));
}

void Test_stringToken(Test *test) {

	Test_setModule(test, "String token");

	const CharString line = CharString_createRefCStrConst("  v\t 1.5   -2 \t");
	U64 pos = 0;
	CharString token = CharString_createNull();

	Test_assert(test, "first", CharString_nextToken(line, &pos, &token) && CharString_equalsCStringSensitive(&token, "v"));
	Test_assert(test, "second", CharString_nextToken(line, &pos, &token) && CharString_equalsCStringSensitive(&token, "1.5"));
	Test_assert(test, "third", CharString_nextToken(line, &pos, &token) && CharString_equalsCStringSensitive(&token, "-2"));
	Test_assert(test, "exhausted", !CharString_nextToken(line, &pos, &token));

	//A line that is only whitespace has no token at all, and neither has an empty one

	pos = 0;
	Test_assert(test, "blank", !CharString_nextToken(CharString_createRefCStrConst("   \t "), &pos, &token));

	pos = 0;
	Test_assert(test, "empty", !CharString_nextToken(CharString_createNull(), &pos, &token));

	//Missing outputs are refused rather than dereferenced

	Test_assert(test, "nullPos", !CharString_nextToken(line, NULL, &token));
	Test_assert(test, "nullToken", !CharString_nextToken(line, &pos, NULL));
}
