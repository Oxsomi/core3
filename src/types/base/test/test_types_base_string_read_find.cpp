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

//types/base/test/test_types_base_string_read_find.cpp

#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so include it inside oxc::c (the wrapper above
//already pulled the C string headers, string_read.h among them, into oxc::c). Its declarations
//then live in oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

//CharString_findFirst/findLast/findFirstString/findLastString and the Match variants: window and
//offset guards, overlapping matches, case modes, match lengths, embedded NULs and unicode folds.
//Expected values: Python str.find/rfind over the same inputs (unicode folds from CaseFolding.txt
//statuses C and S plus the tree's documented U+0131 to i addition).
//Rows skip what test_types_base_unicode.c already covers.

namespace {

	using namespace oxc;

	typedef struct {
		const c::C8 *hay;
		c::C8 c;
		c::U64 off, len;
		c::EStringCase stringCase;
		c::U64 first, last;
		const c::C8 *label;
	} CharFindRow;

	static const CharFindRow charFindRows[] = {
		{ "abcdefabcdef", 'f', 0, 5, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'f' 0,5 Sens" },
		{ "abcdefabcdef", 'a', 0, 7, c::EStringCase_Sensitive, 0, 6, "find 'a' 0,7 Sens" },
		{ "abcdefabcdef", 'a', 3, 4, c::EStringCase_Sensitive, 6, 6, "find 'a' 3,4 Sens" },
		{ "abcdefabcdef", 'f', 1, 5, c::EStringCase_Sensitive, 5, 5, "find 'f' 1,5 Sens" },
		{ "abcdefabcdef", 'a', 12, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'a' 12,0 Sens" },
		{ "abcdefabcdef", 'a', 13, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'a' 13,0 Sens" },
		{ "", 'a', 0, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'a' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '@', 0, 0, c::EStringCase_Sensitive, 0, 0, "find '@' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '`', 0, 0, c::EStringCase_Sensitive, 3, 3, "find '`' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '[', 0, 0, c::EStringCase_Sensitive, 1, 1, "find '[' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '{', 0, 0, c::EStringCase_Sensitive, 4, 4, "find '{' 0,0 Sens" },
		{ "abcdefabcdef", 'A', 0, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'A' 0,0 Sens" },
		{ "abcdefabcdef", 'f', 6, 6, c::EStringCase_Sensitive, 11, 11, "find 'f' 6,6 Sens" },
		{ "abcdefabcdef", 'a', 0, 13, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'a' 0,13 Sens" },
		{ "abcdefabcdef", 'f', 11, 1, c::EStringCase_Sensitive, 11, 11, "find 'f' 11,1 Sens" },
		{ "abcdefabcdef", 'a', 0, c::U64_MAX, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'a' 0,U64_MAX Sens" },
		{ "abcdefabcdef", 'a', 0, c::U64_MAX - 1, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX,
			"find 'a' 0,U64_MAX-1 Sens" },
		{ "abcdefabcdef", 'a', 0, UINT64_C(0x8000000000000000), c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX,
			"find 'a' 0,2^63 Sens" },
		{ "abcdefabcdef", 'a', c::U64_MAX, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "find 'a' U64_MAX,0 Sens" },
		{ "abcdefabcdef", 'A', 0, 0, c::EStringCase_Insensitive, 0, 6, "find 'A' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '@', 0, 0, c::EStringCase_Insensitive, 0, 0, "find '@' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '`', 0, 0, c::EStringCase_Insensitive, 3, 3, "find '`' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '[', 0, 0, c::EStringCase_Insensitive, 1, 1, "find '[' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '{', 0, 0, c::EStringCase_Insensitive, 4, 4, "find '{' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'Z', 0, 0, c::EStringCase_Insensitive, 7, 10, "find 'Z' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'x', 0, 0, c::EStringCase_Insensitive, 5, 8, "find 'x' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'z', 0, 0, c::EStringCase_Insensitive, 7, 10, "find 'z' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'z', 0, 9, c::EStringCase_Insensitive, 7, 7, "find 'z' 0,9 Ins" },
		{ "@[\\`{XYZxyz", 'z', 0, 10, c::EStringCase_Insensitive, 7, 7, "find 'z' 0,10 Ins" },
		{ "abcdefabcdef", 'A', 0, 0, c::EStringCase_InsensitiveAscii, 0, 6, "find 'A' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", '@', 0, 0, c::EStringCase_InsensitiveAscii, 0, 0, "find '@' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", '`', 0, 0, c::EStringCase_InsensitiveAscii, 3, 3, "find '`' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", '[', 0, 0, c::EStringCase_InsensitiveAscii, 1, 1, "find '[' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", '{', 0, 0, c::EStringCase_InsensitiveAscii, 4, 4, "find '{' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", 'Z', 0, 0, c::EStringCase_InsensitiveAscii, 7, 10, "find 'Z' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", 'x', 0, 0, c::EStringCase_InsensitiveAscii, 5, 8, "find 'x' 0,0 Ascii" },
		{ "@[\\`{XYZxyz", 'z', 0, 9, c::EStringCase_InsensitiveAscii, 7, 7, "find 'z' 0,9 Ascii" },
	};

	typedef struct {
		const c::C8 *hay;
		const c::C8 *needle;
		c::U64 off, len;
		c::EStringCase stringCase;
		c::U64 first, last;
		const c::C8 *label;
	} StringFindRow;

	static const StringFindRow stringFindRows[] = {
		{ "xAbCy", "abc", 0, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"abc\" 0,0 Sens" },
		{ "xAbCy", "AbC", 0, 0, c::EStringCase_Sensitive, 1, 1, "findString \"AbC\" 0,0 Sens" },
		{ "aaa", "aa", 0, 0, c::EStringCase_Sensitive, 0, 1, "findString \"aa\" 0,0 Sens" },
		{ "aaaa", "aa", 0, 0, c::EStringCase_Sensitive, 0, 2, "findString \"aa\" 0,0 Sens" },
		{ "aaaa", "aa", 0, 3, c::EStringCase_Sensitive, 0, 1, "findString \"aa\" 0,3 Sens" },
		{ "abc", "abcd", 0, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"abcd\" 0,0 Sens" },
		{ "abc", "abc", 0, 0, c::EStringCase_Sensitive, 0, 0, "findString \"abc\" 0,0 Sens" },
		{ "abcdef", "def", 0, 4, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"def\" 0,4 Sens" },
		{ "abcdef", "def", 0, 5, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"def\" 0,5 Sens" },
		{ "abcdef", "def", 0, 6, c::EStringCase_Sensitive, 3, 3, "findString \"def\" 0,6 Sens" },
		{ "abcdefabcdef", "abc", 12, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"abc\" 12,0 Sens" },
		{ "abcdefabcdef", "abc", 13, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"abc\" 13,0 Sens" },
		{ "", "a", 0, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"a\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "@", 0, 0, c::EStringCase_Sensitive, 0, 0, "findString \"@\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "`", 0, 0, c::EStringCase_Sensitive, 3, 3, "findString \"`\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "[", 0, 0, c::EStringCase_Sensitive, 1, 1, "findString \"[\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "{", 0, 0, c::EStringCase_Sensitive, 4, 4, "findString \"{\" 0,0 Sens" },
		{ "xAbCy", "ABC", 0, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"ABC\" 0,0 Sens" },
		{ "abcdef", "def", 0, 7, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX, "findString \"def\" 0,7 Sens" },
		{ "abcdef", "f", 5, 1, c::EStringCase_Sensitive, 5, 5, "findString \"f\" 5,1 Sens" },
		{ "abcdef", "def", 0, c::U64_MAX, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX,
			"findString \"def\" 0,U64_MAX Sens" },
		{ "abcdef", "def", 0, c::U64_MAX - 1, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX,
			"findString \"def\" 0,U64_MAX-1 Sens" },
		{ "ab", "a", 0, UINT64_C(0x8000000000000000), c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX,
			"findString \"a\" 0,2^63 Sens" },
		{ "abcdef", "def", c::U64_MAX, 0, c::EStringCase_Sensitive, c::U64_MAX, c::U64_MAX,
			"findString \"def\" U64_MAX,0 Sens" },
		{ "xAbCy", "abc", 0, 0, c::EStringCase_Insensitive, 1, 1, "findString \"abc\" 0,0 Ins" },
		{ "xAbCy", "ABC", 0, 0, c::EStringCase_Insensitive, 1, 1, "findString \"ABC\" 0,0 Ins" },
		{ "aaa", "AA", 0, 0, c::EStringCase_Insensitive, 0, 1, "findString \"AA\" 0,0 Ins" },
		{ "abcdef", "DEF", 0, 4, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "findString \"DEF\" 0,4 Ins" },
		{ "abcdef", "DEF", 0, 6, c::EStringCase_Insensitive, 3, 3, "findString \"DEF\" 0,6 Ins" },
		{ "abcdefabcdef", "ABC", 1, 0, c::EStringCase_Insensitive, 6, 6, "findString \"ABC\" 1,0 Ins" },
		{ "@[\\`{XYZxyz", "@", 0, 0, c::EStringCase_Insensitive, 0, 0, "findString \"@\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "`", 0, 0, c::EStringCase_Insensitive, 3, 3, "findString \"`\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "[", 0, 0, c::EStringCase_Insensitive, 1, 1, "findString \"[\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "{", 0, 0, c::EStringCase_Insensitive, 4, 4, "findString \"{\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "Z", 0, 0, c::EStringCase_Insensitive, 7, 10, "findString \"Z\" 0,0 Ins" },
		{ "xAbCy", "abc", 0, 0, c::EStringCase_InsensitiveAscii, 1, 1, "findString \"abc\" 0,0 Ascii" },
		{ "xAbCy", "ABC", 0, 0, c::EStringCase_InsensitiveAscii, 1, 1, "findString \"ABC\" 0,0 Ascii" },
		{ "@[\\`{XYZxyz", "@", 0, 0, c::EStringCase_InsensitiveAscii, 0, 0, "findString \"@\" 0,0 Ascii" },
		{ "@[\\`{XYZxyz", "Z", 0, 0, c::EStringCase_InsensitiveAscii, 7, 10, "findString \"Z\" 0,0 Ascii" },
	};

	static const StringFindRow unicodeFindRows[] = {
		{ "x\xE2\x84\xAAy", "k", 0, 2, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R1a 0,2 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 3, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R1b 0,3 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 4, c::EStringCase_Insensitive, 1, 1, "R1c 0,4 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 5, c::EStringCase_Insensitive, 1, 1, "R1d 0,5 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 6, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R1e 0,6 Ins" },
		{ "x\xC4\xB0y", "i", 0, 0, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R2 0,0 Ins" },
		{ "x\xC3\x9Fy", "ss", 0, 0, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R3 0,0 Ins" },
		{ "ss", "\xC3\x9F", 0, 0, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R4 0,0 Ins" },
		{ "x\xC4\xB1y", "i", 0, 0, c::EStringCase_Insensitive, 1, 1, "R5 0,0 Ins" },
		{ "i", "\xC4\xB1", 0, 0, c::EStringCase_Insensitive, 0, 0, "R6 0,0 Ins" },
		{ "x\xCF\x83y", "\xCE\xA3", 0, 0, c::EStringCase_Insensitive, 1, 1, "R7 0,0 Ins" },
		{ "x\xCE\xA3y", "\xCF\x83", 0, 0, c::EStringCase_Insensitive, 1, 1, "R8 0,0 Ins" },
		{ "x\xCF\x83y", "\xCE\xA3", 0, 0, c::EStringCase_InsensitiveAscii, c::U64_MAX, c::U64_MAX, "R9 0,0 Ascii" },
		{ "x\xCE\xA3y", "\xCF\x83", 0, 0, c::EStringCase_InsensitiveAscii, c::U64_MAX, c::U64_MAX, "R10 0,0 Ascii" },
		{ "x\xCF\x83y", "\xCF\x83", 0, 0, c::EStringCase_InsensitiveAscii, 1, 1, "R11 0,0 Ascii" },
		{ "x\xE1\xBA\x9Ey", "\xC3\x9F", 0, 0, c::EStringCase_Insensitive, 1, 1, "R12 0,0 Ins" },
		{ "x\xC3\x9Fy", "\xE1\xBA\x9E", 0, 0, c::EStringCase_Insensitive, 1, 1, "R13 0,0 Ins" },
		{ "x\xCF\x82y", "\xCF\x83", 0, 0, c::EStringCase_Insensitive, 1, 1, "R14 0,0 Ins" },
		{ "a\xFF" "b", "\xFF", 0, 0, c::EStringCase_Insensitive, 1, 1, "R15 0,0 Ins" },
		{ "a\x80" "b", "\x80", 0, 0, c::EStringCase_Insensitive, 1, 1, "R16 0,0 Ins" },
		{ "a\xE2\x84\xAAk", "\xE2\x84\xAA", 0, 0, c::EStringCase_Insensitive, 1, 4, "R18 0,0 Ins" },
		{ "x\xE2\x84\xAAy", "\xE2\x84\xAA", 0, 2, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R19a 0,2 Ins" },
		{ "x\xE2\x84\xAAy", "\xE2\x84\xAA", 0, 3, c::EStringCase_Insensitive, c::U64_MAX, c::U64_MAX, "R19b 0,3 Ins" },
		{ "x\xE2\x84\xAAy", "\xE2\x84\xAA", 0, 4, c::EStringCase_Insensitive, 1, 1, "R19c 0,4 Ins" },
	};

}

extern "C" void Test_stringReadFind(oxc::c::Test *test) {

	using namespace oxc;

	Test_setModule(test, "String read find");

	for (c::U64 i = 0; i < sizeof(charFindRows) / sizeof(charFindRows[0]); ++i) {

		const CharFindRow *r = &charFindRows[i];
		const c::CharString hay = c::CharString_createRefCStrConst(r->hay);
		const c::CharStringSensOffLen sol = { &hay, r->stringCase, r->off, r->len };

		Test_assert(test, r->label, c::CharString_findFirst(&sol, r->c) == r->first);
		Test_assert(test, r->label, c::CharString_findLast(&sol, r->c) == r->last);
	}

	for (c::U64 i = 0; i < sizeof(stringFindRows) / sizeof(stringFindRows[0]); ++i) {

		const StringFindRow *r = &stringFindRows[i];
		const c::CharString hay = c::CharString_createRefCStrConst(r->hay);
		const c::CharString needle = c::CharString_createRefCStrConst(r->needle);
		const c::CharStringSensOffLen sol = { &hay, r->stringCase, r->off, r->len };

		Test_assert(test, r->label, c::CharString_findFirstString(&sol, &needle) == r->first);
		Test_assert(test, r->label, c::CharString_findLastString(&sol, &needle) == r->last);
	}

	for (c::U64 i = 0; i < sizeof(unicodeFindRows) / sizeof(unicodeFindRows[0]); ++i) {

		const StringFindRow *r = &unicodeFindRows[i];
		const c::CharString hay = c::CharString_createRefCStrConst(r->hay);
		const c::CharString needle = c::CharString_createRefCStrConst(r->needle);
		const c::CharStringSensOffLen sol = { &hay, r->stringCase, r->off, r->len };

		Test_assert(test, r->label, c::CharString_findFirstString(&sol, &needle) == r->first);
		Test_assert(test, r->label, c::CharString_findLastString(&sol, &needle) == r->last);
	}

	//A NULL string, a NULL needle and an empty needle are all refused rather than searched.
	//Python's bytes.find returns 0 for an empty needle, the tree returns U64_MAX (guard !otherl).

	const c::CharString whole = c::CharString_createRefCStrConst("abcdef");
	const c::CharString empty = c::CharString_createRefCStrConst("");
	const c::CharStringSensOffLen wholeSol = { &whole, c::EStringCase_Sensitive, 0, 0 };
	const c::CharStringSensOffLen nullStrSol = { NULL, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "nullArgs", c::CharString_findFirst(NULL, 'a') == c::U64_MAX);
	Test_assert(test, "nullArgs", c::CharString_findLast(NULL, 'a') == c::U64_MAX);
	Test_assert(test, "nullArgs", c::CharString_findFirstString(NULL, &whole) == c::U64_MAX);
	Test_assert(test, "nullArgs", c::CharString_findLastString(NULL, &whole) == c::U64_MAX);
	Test_assert(test, "nullStr", c::CharString_findFirst(&nullStrSol, 'a') == c::U64_MAX);
	Test_assert(test, "nullStr", c::CharString_findLast(&nullStrSol, 'a') == c::U64_MAX);
	Test_assert(test, "nullStr", c::CharString_findFirstString(&nullStrSol, &whole) == c::U64_MAX);
	Test_assert(test, "nullStr", c::CharString_findLastString(&nullStrSol, &whole) == c::U64_MAX);
	Test_assert(test, "nullNeedle", c::CharString_findFirstString(&wholeSol, NULL) == c::U64_MAX);
	Test_assert(test, "nullNeedle", c::CharString_findLastString(&wholeSol, NULL) == c::U64_MAX);
	Test_assert(test, "emptyNeedle", c::CharString_findFirstString(&wholeSol, &empty) == c::U64_MAX);
	Test_assert(test, "emptyNeedle", c::CharString_findLastString(&wholeSol, &empty) == c::U64_MAX);

	//Refusal rows must leave every output untouched: the Match variants get a nonzero sentinel
	//and the guards must not write it when they refuse.
	const c::U64 matchLenSentinel = 0xDEADBEEF;
	c::U64 matchLen = matchLenSentinel;

	Test_assert(test, "emptyNeedleMatch", c::CharString_findFirstStringMatch(&wholeSol, &empty, &matchLen) == c::U64_MAX);
	Test_assert(test, "emptyNeedleMatch", matchLen == matchLenSentinel);
	Test_assert(test, "emptyNeedleMatch", c::CharString_findLastStringMatch(&wholeSol, &empty, &matchLen) == c::U64_MAX);
	Test_assert(test, "emptyNeedleMatch", matchLen == matchLenSentinel);

	//The Match variants report how many bytes the match covered, which for a folded needle can
	//differ from the needle's own byte length. matchLen stays untouched when there is no match,
	//and passing NULL for it is allowed.

	const c::CharString cde = c::CharString_createRefCStrConst("cde");
	const c::CharString repeats = c::CharString_createRefCStrConst("abcdefabcdef");
	const c::CharStringSensOffLen repeatsSol = { &repeats, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "matchLenFirst", c::CharString_findFirstStringMatch(&repeatsSol, &cde, &matchLen) == 2 && matchLen == 3);
	Test_assert(test, "matchLenLast", c::CharString_findLastStringMatch(&repeatsSol, &cde, &matchLen) == 8 && matchLen == 3);
	Test_assert(test, "matchLenNull", c::CharString_findFirstStringMatch(&repeatsSol, &cde, NULL) == 2);

	//Insensitive matchLen: U+212A (KELVIN SIGN, 3 bytes) folds to k (CaseFolding C).
	//The match may be longer or shorter than the needle's own byte count.

	const c::CharString kh = c::CharString_createRefCStrConst("x\xE2\x84\xAAy");
	const c::CharString kn = c::CharString_createRefCStrConst("k");
	const c::CharString knv = c::CharString_createRefCStrConst("\xE2\x84\xAA");
	const c::CharString xky = c::CharString_createRefCStrConst("xky");
	const c::CharStringSensOffLen is1 = { &kh, c::EStringCase_Insensitive, 0, 0 };
	const c::CharStringSensOffLen is2 = { &xky, c::EStringCase_Insensitive, 0, 0 };

	Test_assert(test, "matchLenInsFirst", c::CharString_findFirstStringMatch(&is1, &kn, &matchLen) == 1 && matchLen == 3);
	Test_assert(test, "matchLenInsLast", c::CharString_findLastStringMatch(&is1, &kn, &matchLen) == 1 && matchLen == 3);
	Test_assert(test, "matchLenInsRevFirst", c::CharString_findFirstStringMatch(&is2, &knv, &matchLen) == 1 && matchLen == 1);
	Test_assert(test, "matchLenInsRevLast", c::CharString_findLastStringMatch(&is2, &knv, &matchLen) == 1 && matchLen == 1);

	//Real miss: matchLen keeps its sentinel value.

	matchLen = matchLenSentinel;
	const c::CharString zz = c::CharString_createRefCStrConst("zz");

	Test_assert(test, "matchLenMissFirst", c::CharString_findFirstStringMatch(&wholeSol, &zz, &matchLen) == c::U64_MAX);
	Test_assert(test, "matchLenMissFirst", matchLen == matchLenSentinel);
	Test_assert(test, "matchLenMissLast", c::CharString_findLastStringMatch(&wholeSol, &zz, &matchLen) == c::U64_MAX);
	Test_assert(test, "matchLenMissLast", matchLen == matchLenSentinel);

	//Embedded NULs are ordinary bytes. A trailing NUL only survives when the string was made
	//with createRefSizedConst and isNullTerminated true.

	const c::CharString embedded = c::CharString_createRefSizedConst("a\0bc", 4, false);
	const c::CharString nulNeedle = c::CharString_createRefSizedConst("\0b", 2, false);
	const c::CharString trailingNul = c::CharString_createRefSizedConst("a\0", 2, true);
	const c::CharStringSensOffLen embeddedSol = { &embedded, c::EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "nulNeedleFirst", c::CharString_findFirstString(&embeddedSol, &nulNeedle) == 1);
	Test_assert(test, "nulNeedleLast", c::CharString_findLastString(&embeddedSol, &nulNeedle) == 1);
	Test_assert(test, "nulCharFirst", c::CharString_findFirst(&embeddedSol, 'b') == 2);
	Test_assert(test, "nulCharLast", c::CharString_findLast(&embeddedSol, 'b') == 2);
	Test_assert(test, "trailingNul", c::CharString_findFirstString(&embeddedSol, &trailingNul) == 0);
}
