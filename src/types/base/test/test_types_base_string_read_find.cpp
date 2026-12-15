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

//The C test framework is declared inside oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//CharString_findFirst/findLast, the string and Match variants: window and offset guards, overlapping
// matches, case modes, match lengths, embedded NULs and unicode folds.

namespace {

	typedef struct {
		const C8 *hay;
		C8 c;
		U64 off;
		U64 len;
		EStringCase stringCase;
		U64 first;
		U64 last;
		const C8 *label;
	} CharFindRow;

	static const CharFindRow charFindRows[] = {
		{ "abcdefabcdef", 'a', 0, 7, EStringCase_Sensitive, 0, 6, "find 'a' 0,7 Sens" },
		{ "abcdefabcdef", 'a', 3, 4, EStringCase_Sensitive, 6, 6, "find 'a' 3,4 Sens" },
		{ "abcdefabcdef", 'f', 1, 5, EStringCase_Sensitive, 5, 5, "find 'f' 1,5 Sens" },
		{ "abcdefabcdef", 'a', 12, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "find 'a' 12,0 Sens" },
		{ "abcdefabcdef", 'a', 13, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "find 'a' 13,0 Sens" },
		{ "", 'a', 0, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "find 'a' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '@', 0, 0, EStringCase_Sensitive, 0, 0, "find '@' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '`', 0, 0, EStringCase_Sensitive, 3, 3, "find '`' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '[', 0, 0, EStringCase_Sensitive, 1, 1, "find '[' 0,0 Sens" },
		{ "@[\\`{XYZxyz", '{', 0, 0, EStringCase_Sensitive, 4, 4, "find '{' 0,0 Sens" },
		{ "abcdefabcdef", 'A', 0, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "find 'A' 0,0 Sens" },
		{ "abcdefabcdef", 'f', 6, 6, EStringCase_Sensitive, 11, 11, "find 'f' 6,6 Sens" },
		{ "abcdefabcdef", 'a', 0, 13, EStringCase_Sensitive, U64_MAX, U64_MAX, "find 'a' 0,13 Sens" },
		{ "abcdefabcdef", 'f', 11, 1, EStringCase_Sensitive, 11, 11, "find 'f' 11,1 Sens" },
		{ "abcdefabcdef", 'a', U64_MAX, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "find 'a' U64_MAX,0 Sens" },
		{ "abcdefabcdef", 'A', 0, 0, EStringCase_Insensitive, 0, 6, "find 'A' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '@', 0, 0, EStringCase_Insensitive, 0, 0, "find '@' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '`', 0, 0, EStringCase_Insensitive, 3, 3, "find '`' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '[', 0, 0, EStringCase_Insensitive, 1, 1, "find '[' 0,0 Ins" },
		{ "@[\\`{XYZxyz", '{', 0, 0, EStringCase_Insensitive, 4, 4, "find '{' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'Z', 0, 0, EStringCase_Insensitive, 7, 10, "find 'Z' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'x', 0, 0, EStringCase_Insensitive, 5, 8, "find 'x' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'z', 0, 0, EStringCase_Insensitive, 7, 10, "find 'z' 0,0 Ins" },
		{ "@[\\`{XYZxyz", 'z', 0, 9, EStringCase_Insensitive, 7, 7, "find 'z' 0,9 Ins" },
		{ "@[\\`{XYZxyz", 'z', 0, 10, EStringCase_Insensitive, 7, 7, "find 'z' 0,10 Ins" },
	};

	typedef struct {
		const C8 *hay;
		const C8 *needle;
		U64 off;
		U64 len;
		EStringCase stringCase;
		U64 first;
		U64 last;
		const C8 *label;
	} StringFindRow;

	static const StringFindRow stringFindRows[] = {
		{ "xAbCy", "abc", 0, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"abc\" 0,0 Sens" },
		{ "xAbCy", "AbC", 0, 0, EStringCase_Sensitive, 1, 1, "findString \"AbC\" 0,0 Sens" },
		{ "aaa", "aa", 0, 0, EStringCase_Sensitive, 0, 1, "findString \"aa\" 0,0 Sens" },
		{ "aaaa", "aa", 0, 0, EStringCase_Sensitive, 0, 2, "findString \"aa\" 0,0 Sens" },
		{ "aaaa", "aa", 0, 3, EStringCase_Sensitive, 0, 1, "findString \"aa\" 0,3 Sens" },
		{ "abc", "abcd", 0, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"abcd\" 0,0 Sens" },
		{ "abc", "abc", 0, 0, EStringCase_Sensitive, 0, 0, "findString \"abc\" 0,0 Sens" },
		{ "abcdef", "def", 0, 4, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"def\" 0,4 Sens" },
		{ "abcdef", "def", 0, 5, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"def\" 0,5 Sens" },
		{ "abcdef", "def", 0, 6, EStringCase_Sensitive, 3, 3, "findString \"def\" 0,6 Sens" },
		{ "abcdefabcdef", "abc", 12, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"abc\" 12,0 Sens" },
		{ "abcdefabcdef", "abc", 13, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"abc\" 13,0 Sens" },
		{ "", "a", 0, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"a\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "@", 0, 0, EStringCase_Sensitive, 0, 0, "findString \"@\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "`", 0, 0, EStringCase_Sensitive, 3, 3, "findString \"`\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "[", 0, 0, EStringCase_Sensitive, 1, 1, "findString \"[\" 0,0 Sens" },
		{ "@[\\`{XYZxyz", "{", 0, 0, EStringCase_Sensitive, 4, 4, "findString \"{\" 0,0 Sens" },
		{ "xAbCy", "ABC", 0, 0, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"ABC\" 0,0 Sens" },
		{ "abcdef", "def", 0, 7, EStringCase_Sensitive, U64_MAX, U64_MAX, "findString \"def\" 0,7 Sens" },
		{ "abcdef", "f", 5, 1, EStringCase_Sensitive, 5, 5, "findString \"f\" 5,1 Sens" },
		{ "abcdef", "def", U64_MAX, 0, EStringCase_Sensitive, U64_MAX, U64_MAX,
			"findString \"def\" U64_MAX,0 Sens"
		},
		{ "xAbCy", "abc", 0, 0, EStringCase_Insensitive, 1, 1, "findString \"abc\" 0,0 Ins" },
		{ "xAbCy", "ABC", 0, 0, EStringCase_Insensitive, 1, 1, "findString \"ABC\" 0,0 Ins" },
		{ "aaa", "AA", 0, 0, EStringCase_Insensitive, 0, 1, "findString \"AA\" 0,0 Ins" },
		{ "abcdef", "DEF", 0, 4, EStringCase_Insensitive, U64_MAX, U64_MAX, "findString \"DEF\" 0,4 Ins" },
		{ "abcdef", "DEF", 0, 6, EStringCase_Insensitive, 3, 3, "findString \"DEF\" 0,6 Ins" },
		{ "abcdefabcdef", "ABC", 1, 0, EStringCase_Insensitive, 6, 6, "findString \"ABC\" 1,0 Ins" },
		{ "@[\\`{XYZxyz", "@", 0, 0, EStringCase_Insensitive, 0, 0, "findString \"@\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "`", 0, 0, EStringCase_Insensitive, 3, 3, "findString \"`\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "[", 0, 0, EStringCase_Insensitive, 1, 1, "findString \"[\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "{", 0, 0, EStringCase_Insensitive, 4, 4, "findString \"{\" 0,0 Ins" },
		{ "@[\\`{XYZxyz", "Z", 0, 0, EStringCase_Insensitive, 7, 10, "findString \"Z\" 0,0 Ins" },
		{ "xAbCy", "abc", 0, 0, EStringCase_InsensitiveAscii, 1, 1, "findString \"abc\" 0,0 Ascii" },
		{ "xAbCy", "ABC", 0, 0, EStringCase_InsensitiveAscii, 1, 1, "findString \"ABC\" 0,0 Ascii" },
		{ "@[\\`{XYZxyz", "@", 0, 0, EStringCase_InsensitiveAscii, 0, 0, "findString \"@\" 0,0 Ascii" },
		{ "@[\\`{XYZxyz", "Z", 0, 0, EStringCase_InsensitiveAscii, 7, 10, "findString \"Z\" 0,0 Ascii" },
	};

	static const StringFindRow unicodeFindRows[] = {
		{ "x\xE2\x84\xAAy", "k", 0, 2, EStringCase_Insensitive, U64_MAX, U64_MAX, "R1a 0,2 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 3, EStringCase_Insensitive, U64_MAX, U64_MAX, "R1b 0,3 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 4, EStringCase_Insensitive, 1, 1, "R1c 0,4 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 5, EStringCase_Insensitive, 1, 1, "R1d 0,5 Ins" },
		{ "x\xE2\x84\xAAy", "k", 0, 6, EStringCase_Insensitive, U64_MAX, U64_MAX, "R1e 0,6 Ins" },
		{ "x\xC4\xB0y", "i", 0, 0, EStringCase_Insensitive, U64_MAX, U64_MAX, "R2 0,0 Ins" },
		{ "x\xC3\x9Fy", "ss", 0, 0, EStringCase_Insensitive, U64_MAX, U64_MAX, "R3 0,0 Ins" },
		{ "ss", "\xC3\x9F", 0, 0, EStringCase_Insensitive, U64_MAX, U64_MAX, "R4 0,0 Ins" },
		{ "x\xC4\xB1y", "i", 0, 0, EStringCase_Insensitive, 1, 1, "R5 0,0 Ins" },
		{ "i", "\xC4\xB1", 0, 0, EStringCase_Insensitive, 0, 0, "R6 0,0 Ins" },
		{ "x\xCF\x83y", "\xCE\xA3", 0, 0, EStringCase_Insensitive, 1, 1, "R7 0,0 Ins" },
		{ "x\xCE\xA3y", "\xCF\x83", 0, 0, EStringCase_Insensitive, 1, 1, "R8 0,0 Ins" },
		{ "x\xCF\x83y", "\xCE\xA3", 0, 0, EStringCase_InsensitiveAscii, U64_MAX, U64_MAX, "R9 0,0 Ascii" },
		{ "x\xCE\xA3y", "\xCF\x83", 0, 0, EStringCase_InsensitiveAscii, U64_MAX, U64_MAX, "R10 0,0 Ascii" },
		{ "x\xCF\x83y", "\xCF\x83", 0, 0, EStringCase_InsensitiveAscii, 1, 1, "R11 0,0 Ascii" },
		{ "x\xE1\xBA\x9Ey", "\xC3\x9F", 0, 0, EStringCase_Insensitive, 1, 1, "R12 0,0 Ins" },
		{ "x\xC3\x9Fy", "\xE1\xBA\x9E", 0, 0, EStringCase_Insensitive, 1, 1, "R13 0,0 Ins" },
		{ "x\xCF\x82y", "\xCF\x83", 0, 0, EStringCase_Insensitive, 1, 1, "R14 0,0 Ins" },
		{ "a\xFF" "b", "\xFF", 0, 0, EStringCase_Insensitive, 1, 1, "R15 0,0 Ins" },
		{ "a\x80" "b", "\x80", 0, 0, EStringCase_Insensitive, 1, 1, "R16 0,0 Ins" },
		{ "a\xE2\x84\xAAk", "\xE2\x84\xAA", 0, 0, EStringCase_Insensitive, 1, 4, "R18 0,0 Ins" },
		{ "x\xE2\x84\xAAy", "\xE2\x84\xAA", 0, 2, EStringCase_Insensitive, U64_MAX, U64_MAX, "R19a 0,2 Ins" },
		{ "x\xE2\x84\xAAy", "\xE2\x84\xAA", 0, 3, EStringCase_Insensitive, U64_MAX, U64_MAX, "R19b 0,3 Ins" },
		{ "x\xE2\x84\xAAy", "\xE2\x84\xAA", 0, 4, EStringCase_Insensitive, 1, 1, "R19c 0,4 Ins" },
	};

}

extern "C" void Test_stringReadFind(Test *test) {

	Test_setModule(test, "String read find");

	for(U64 i = 0; i < sizeof(charFindRows) / sizeof(charFindRows[0]); ++i) {

		const CharFindRow *r = &charFindRows[i];
		const CharString hay = CharString_createRefCStrConst(r->hay);
		const CharStringSensOffLen sol = { &hay, r->stringCase, r->off, r->len };

		Test_assert(test, r->label, CharString_findFirst(&sol, r->c) == r->first);
		Test_assert(test, r->label, CharString_findLast(&sol, r->c) == r->last);
	}

	for(U64 i = 0; i < sizeof(stringFindRows) / sizeof(stringFindRows[0]); ++i) {

		const StringFindRow *r = &stringFindRows[i];
		const CharString hay = CharString_createRefCStrConst(r->hay);
		const CharString needle = CharString_createRefCStrConst(r->needle);
		const CharStringSensOffLen sol = { &hay, r->stringCase, r->off, r->len };

		Test_assert(test, r->label, CharString_findFirstString(&sol, &needle) == r->first);
		Test_assert(test, r->label, CharString_findLastString(&sol, &needle) == r->last);
	}

	for(U64 i = 0; i < sizeof(unicodeFindRows) / sizeof(unicodeFindRows[0]); ++i) {

		const StringFindRow *r = &unicodeFindRows[i];
		const CharString hay = CharString_createRefCStrConst(r->hay);
		const CharString needle = CharString_createRefCStrConst(r->needle);
		const CharStringSensOffLen sol = { &hay, r->stringCase, r->off, r->len };

		Test_assert(test, r->label, CharString_findFirstString(&sol, &needle) == r->first);
		Test_assert(test, r->label, CharString_findLastString(&sol, &needle) == r->last);
	}

	//A NULL string, a NULL needle and an empty needle are all refused rather than searched.
	//Python's bytes.find returns 0 for an empty needle, the tree returns U64_MAX (guard !otherl).

	const CharString whole = CharString_createRefCStrConst("abcdef");
	const CharString empty = CharString_createRefCStrConst("");
	const CharStringSensOffLen wholeSol = { &whole, EStringCase_Sensitive, 0, 0 };
	const CharStringSensOffLen nullStrSol = { NULL, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "nullArgs", CharString_findFirst(NULL, 'a') == U64_MAX);
	Test_assert(test, "nullArgs", CharString_findLast(NULL, 'a') == U64_MAX);
	Test_assert(test, "nullArgs", CharString_findFirstString(NULL, &whole) == U64_MAX);
	Test_assert(test, "nullArgs", CharString_findLastString(NULL, &whole) == U64_MAX);
	Test_assert(test, "nullStr", CharString_findFirst(&nullStrSol, 'a') == U64_MAX);
	Test_assert(test, "nullStr", CharString_findLast(&nullStrSol, 'a') == U64_MAX);
	Test_assert(test, "nullStr", CharString_findFirstString(&nullStrSol, &whole) == U64_MAX);
	Test_assert(test, "nullStr", CharString_findLastString(&nullStrSol, &whole) == U64_MAX);
	Test_assert(test, "nullNeedle", CharString_findFirstString(&wholeSol, NULL) == U64_MAX);
	Test_assert(test, "nullNeedle", CharString_findLastString(&wholeSol, NULL) == U64_MAX);
	Test_assert(test, "emptyNeedle", CharString_findFirstString(&wholeSol, &empty) == U64_MAX);
	Test_assert(test, "emptyNeedle", CharString_findLastString(&wholeSol, &empty) == U64_MAX);

	//Refusal rows must leave every output untouched: the Match variants get a nonzero sentinel
	// and the guards must not write it when they refuse.
	const U64 matchLenSentinel = 0xDEADBEEF;
	U64 matchLen = matchLenSentinel;

	Test_assert(test, "emptyNeedleMatch", CharString_findFirstStringMatch(&wholeSol, &empty, &matchLen) == U64_MAX);
	Test_assert(test, "emptyNeedleMatch", matchLen == matchLenSentinel);
	Test_assert(test, "emptyNeedleMatch", CharString_findLastStringMatch(&wholeSol, &empty, &matchLen) == U64_MAX);
	Test_assert(test, "emptyNeedleMatch", matchLen == matchLenSentinel);

	//The Match variants report how many bytes the match covered, which for a folded needle differs
	// from the needle's own byte length; matchLen stays untouched on no match, and NULL is allowed.

	const CharString cde = CharString_createRefCStrConst("cde");
	const CharString repeats = CharString_createRefCStrConst("abcdefabcdef");
	const CharStringSensOffLen repeatsSol = { &repeats, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "matchLenFirst", CharString_findFirstStringMatch(&repeatsSol, &cde, &matchLen) == 2 && matchLen == 3);
	Test_assert(test, "matchLenLast", CharString_findLastStringMatch(&repeatsSol, &cde, &matchLen) == 8 && matchLen == 3);
	Test_assert(test, "matchLenNull", CharString_findFirstStringMatch(&repeatsSol, &cde, NULL) == 2);

	//Insensitive matchLen: U+212A (KELVIN SIGN, 3 bytes) folds to k (CaseFolding C).
	//The match may be longer or shorter than the needle's own byte count.

	const CharString kh = CharString_createRefCStrConst("x\xE2\x84\xAAy");
	const CharString kn = CharString_createRefCStrConst("k");
	const CharString knv = CharString_createRefCStrConst("\xE2\x84\xAA");
	const CharString xky = CharString_createRefCStrConst("xky");
	const CharStringSensOffLen is1 = { &kh, EStringCase_Insensitive, 0, 0 };
	const CharStringSensOffLen is2 = { &xky, EStringCase_Insensitive, 0, 0 };

	Test_assert(test, "matchLenInsFirst", CharString_findFirstStringMatch(&is1, &kn, &matchLen) == 1 && matchLen == 3);
	Test_assert(test, "matchLenInsLast", CharString_findLastStringMatch(&is1, &kn, &matchLen) == 1 && matchLen == 3);
	Test_assert(test, "matchLenInsRevFirst", CharString_findFirstStringMatch(&is2, &knv, &matchLen) == 1 && matchLen == 1);
	Test_assert(test, "matchLenInsRevLast", CharString_findLastStringMatch(&is2, &knv, &matchLen) == 1 && matchLen == 1);

	//Real miss: matchLen keeps its sentinel value.

	matchLen = matchLenSentinel;
	const CharString zz = CharString_createRefCStrConst("zz");

	Test_assert(test, "matchLenMissFirst", CharString_findFirstStringMatch(&wholeSol, &zz, &matchLen) == U64_MAX);
	Test_assert(test, "matchLenMissFirst", matchLen == matchLenSentinel);
	Test_assert(test, "matchLenMissLast", CharString_findLastStringMatch(&wholeSol, &zz, &matchLen) == U64_MAX);
	Test_assert(test, "matchLenMissLast", matchLen == matchLenSentinel);

	//Embedded NULs are ordinary bytes. A trailing NUL only survives when the string was made
	// with createRefSizedConst and isNullTerminated true.

	const CharString embedded = CharString_createRefSizedConst("a\0bc", 4, false);
	const CharString nulNeedle = CharString_createRefSizedConst("\0b", 2, false);
	const CharString trailingNul = CharString_createRefSizedConst("a\0", 2, true);
	const CharStringSensOffLen embeddedSol = { &embedded, EStringCase_Sensitive, 0, 0 };

	Test_assert(test, "nulNeedleFirst", CharString_findFirstString(&embeddedSol, &nulNeedle) == 1);
	Test_assert(test, "nulNeedleLast", CharString_findLastString(&embeddedSol, &nulNeedle) == 1);
	Test_assert(test, "nulCharFirst", CharString_findFirst(&embeddedSol, 'b') == 2);
	Test_assert(test, "nulCharLast", CharString_findLast(&embeddedSol, 'b') == 2);
	Test_assert(test, "trailingNul", CharString_findFirstString(&embeddedSol, &trailingNul) == 0);
}
