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

//types/base/test/test_types_base_string_read_compare_equals.cpp

#include "types/container/string.hpp"

//The C test framework is declared inside oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_stringReadCompareEquals(Test *test) {

	Test_setModule(test, "String read compare equals");

	CharString abc = CharString_createRefCStrConst("abc");
	CharString abcd = CharString_createRefCStrConst("abcd");
	CharString bcc = CharString_createRefCStrConst("bcc");
	CharString xyz = CharString_createRefCStrConst("xyz");
	CharString xyy = CharString_createRefCStrConst("xyy");
	CharString nine = CharString_createRefCStrConst("9");
	CharString ten = CharString_createRefCStrConst("10");
	CharString upperABC = CharString_createRefCStrConst("ABC");
	CharString empty = CharString_createNull();

	//compare (sensitive): unsigned byte order with a length tiebreak
	// The header documents unsigned bytes, so a byte >= 0x80 sorts above every ASCII byte.

	Test_assert(
		test, "compare sensitive equal", CharString_compare(&abc, &abc, EStringCase_Sensitive) == ECompareResult_Eq
	);

	Test_assert(
		test, "compare first byte", CharString_compare(&abc, &bcc, EStringCase_Sensitive) == ECompareResult_Lt
	);

	Test_assert(test, "compare last byte", CharString_compare(&xyz, &xyy, EStringCase_Sensitive) == ECompareResult_Gt);
	Test_assert(
		test, "compare prefix short", CharString_compare(&abc, &abcd, EStringCase_Sensitive) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare prefix long", CharString_compare(&abcd, &abc, EStringCase_Sensitive) == ECompareResult_Gt
	);

	Test_assert(
		test, "compare empty equal", CharString_compare(&empty, &empty, EStringCase_Sensitive) == ECompareResult_Eq
	);

	Test_assert(
		test, "compare empty first", CharString_compare(&empty, &abc, EStringCase_Sensitive) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare empty second", CharString_compare(&abc, &empty, EStringCase_Sensitive) == ECompareResult_Gt
	);

	Test_assert(test, "compare digits", CharString_compare(&nine, &ten, EStringCase_Sensitive) == ECompareResult_Gt);

	//compare (sensitive): the high byte stays unsigned, it does not go negative

	const CharString high80 = CharString_createRefCStrConst("\x80");
	const CharString z = CharString_createRefCStrConst("z");

	Test_assert(
		test, "compare high byte", CharString_compare(&high80, &z, EStringCase_Sensitive) == ECompareResult_Gt
	);

	//compare (NULL): the header does not describe NULL, the code treats it as an empty string
	// These rows pin that guard so a refactor cannot turn it into a crash or a different answer.

	Test_assert(
		test, "compare null equal", CharString_compare(NULL, NULL, EStringCase_Sensitive) == ECompareResult_Eq
	);

	Test_assert(
		test, "compare null first", CharString_compare(NULL, &abc, EStringCase_Sensitive) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare null second", CharString_compare(&abc, NULL, EStringCase_Sensitive) == ECompareResult_Gt
	);

	//compare (InsensitiveAscii): only A-Z fold, so the bytes around the range keep their order

	const CharString upperZ = CharString_createRefCStrConst("Z");
	const CharString openBracket = CharString_createRefCStrConst("[");
	const CharString atSign = CharString_createRefCStrConst("@");
	const CharString backtick = CharString_createRefCStrConst("`");
	const CharString openBrace = CharString_createRefCStrConst("{");
	const CharString digitFive = CharString_createRefCStrConst("5");
	const CharString highPair = CharString_createRefCStrConst("\x80\x81");
	const CharString highSwapped = CharString_createRefCStrConst("\x81\x80");

	//'Z' folds to 'z', which sorts past '[', so the fold range is pinned from below.
	Test_assert(
		test, "compare ascii fold range",
		CharString_compare(&upperZ, &openBracket, EStringCase_InsensitiveAscii) == ECompareResult_Gt
	);

	//'@' and '`' sit outside A-Z and must not fold into each other, a XOR-0x20 fold would say Eq.
	Test_assert(
		test, "compare ascii at sign",
		CharString_compare(&atSign, &backtick, EStringCase_InsensitiveAscii) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii bracket",
		CharString_compare(&openBracket, &openBrace, EStringCase_InsensitiveAscii) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii digit",
		CharString_compare(&digitFive, &upperZ, EStringCase_InsensitiveAscii) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii high byte",
		CharString_compare(&highPair, &highSwapped, EStringCase_InsensitiveAscii) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii length",
		CharString_compare(&abc, &abcd, EStringCase_InsensitiveAscii) == ECompareResult_Lt
	);

	//compare (Insensitive): folded code points order byte-differing strings; a byte that doesn't start valid
	// UTF-8 compares as itself, after every code point (string_read.h)

	const CharString eAcute = CharString_createRefCStrConst("\xC3\xA9");

	Test_assert(
		test, "compare folded equal", CharString_compare(&abc, &abc, EStringCase_Insensitive) == ECompareResult_Eq
	);

	Test_assert(
		test, "compare folded first byte",
		CharString_compare(&abc, &bcc, EStringCase_Insensitive) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare folded last byte", CharString_compare(&xyz, &xyy, EStringCase_Insensitive) == ECompareResult_Gt
	);

	Test_assert(
		test, "compare folded case order",
		CharString_compare(&upperABC, &bcc, EStringCase_Insensitive) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare folded invalid bytes",
		CharString_compare(&highPair, &highPair, EStringCase_Insensitive) == ECompareResult_Eq
	);

	Test_assert(
		test, "compare folded invalid byte vs z",
		CharString_compare(&high80, &z, EStringCase_Insensitive) == ECompareResult_Gt
	);

	Test_assert(
		test, "compare folded invalid byte vs code point",
		CharString_compare(&high80, &eAcute, EStringCase_Insensitive) == ECompareResult_Gt
	);

	Test_assert(
		test, "compare folded length", CharString_compare(&abc, &abcd, EStringCase_Insensitive) == ECompareResult_Lt
	);

	Test_assert(
		test, "compare null folded", CharString_compare(NULL, NULL, EStringCase_Insensitive) == ECompareResult_Eq
	);

	//equals (char): only a string of exactly one byte can match

	CharString singleA = CharString_createRefCStrConst("a");
	CharString singleX = CharString_createRefCStrConst("x");

	Test_assert(test, "equals empty", !CharString_equals(empty, 'a', EStringCase_Sensitive));
	Test_assert(test, "equals single sensitive", CharString_equals(singleA, 'a', EStringCase_Sensitive));
	Test_assert(test, "equals multi char", !CharString_equals(abcd, 'a', EStringCase_InsensitiveAscii));
	Test_assert(test, "equals single ascii", CharString_equals(singleX, 'x', EStringCase_InsensitiveAscii));
	Test_assert(test, "equals single fold", CharString_equals(singleA, 'A', EStringCase_InsensitiveAscii));
	Test_assert(test, "equals bracket brace", !CharString_equals(openBracket, '{', EStringCase_InsensitiveAscii));
	Test_assert(test, "equals at backtick", !CharString_equals(atSign, '`', EStringCase_InsensitiveAscii));
	Test_assert(test, "equals digit insensitive", CharString_equals(digitFive, '5', EStringCase_Insensitive));

	//equalsString: equal length bytes under Sensitive, NULL on either side is false

	const CharString highPairSwapped = CharString_createRefCStrConst("\x81\x80");

	Test_assert(test, "equalsString equal", CharString_equalsString(&abc, &abc, EStringCase_Sensitive));
	Test_assert(test, "equalsString first byte", !CharString_equalsString(&abc, &bcc, EStringCase_Sensitive));
	Test_assert(test, "equalsString last byte", !CharString_equalsString(&xyz, &xyy, EStringCase_Sensitive));
	Test_assert(test, "equalsString prefix", !CharString_equalsString(&abc, &abcd, EStringCase_Sensitive));
	Test_assert(test, "equalsString empty equal", CharString_equalsString(&empty, &empty, EStringCase_Sensitive));
	Test_assert(test, "equalsString empty false", !CharString_equalsString(&empty, &abc, EStringCase_Sensitive));
	Test_assert(test, "equalsString high equal", CharString_equalsString(&highPair, &highPair, EStringCase_Sensitive));
	Test_assert(
		test, "equalsString high false", !CharString_equalsString(&highPair, &highPairSwapped, EStringCase_Sensitive)
	);

	Test_assert(test, "equalsString null first", !CharString_equalsString(NULL, &abc, EStringCase_Sensitive));
	Test_assert(test, "equalsString null second", !CharString_equalsString(&abc, NULL, EStringCase_Sensitive));

	//equalsString (InsensitiveAscii): per byte C8_matches, the fold range rows again

	Test_assert(test, "equalsString ascii fold", CharString_equalsString(&abc, &upperABC, EStringCase_InsensitiveAscii));
	Test_assert(
		test, "equalsString ascii bracket",
		!CharString_equalsString(&openBracket, &openBrace, EStringCase_InsensitiveAscii)
	);

	Test_assert(test, "equalsString ascii empty", CharString_equalsString(&empty, &empty, EStringCase_InsensitiveAscii));

	//equalsString (Insensitive): the same length ASCII fast path and the folded compare fallback

	Test_assert(test, "equalsString folded ascii", CharString_equalsString(&abc, &upperABC, EStringCase_Insensitive));
	Test_assert(test, "equalsString folded prefix", !CharString_equalsString(&abc, &abcd, EStringCase_Insensitive));

	//Same-length pairs that differ in bytes: the ASCII fast path has to reject each one itself

	Test_assert(test, "equalsString folded xyz", !CharString_equalsString(&abc, &xyz, EStringCase_Insensitive));
	Test_assert(test, "equalsString folded last byte", !CharString_equalsString(&xyz, &xyy, EStringCase_Insensitive));
	Test_assert(
		test, "equalsString folded bracket",
		!CharString_equalsString(&openBracket, &openBrace, EStringCase_Insensitive)
	);

	Test_assert(test, "equalsString folded empty", CharString_equalsString(&empty, &empty, EStringCase_Insensitive));
	Test_assert(test, "equalsString folded high", CharString_equalsString(&highPair, &highPair, EStringCase_Insensitive));

	//equalsCString: a NULL literal compares as the empty string, the header does not say so
	// These rows pin the code path that builds an empty ref for a NULL literal.

	Test_assert(test, "equalsCString longer literal", !CharString_equalsCString(&abc, "abcd", EStringCase_Sensitive));
	Test_assert(test, "equalsCString shorter literal", !CharString_equalsCString(&abc, "ab", EStringCase_Sensitive));
	Test_assert(test, "equalsCString empty literal", CharString_equalsCString(&empty, "", EStringCase_Sensitive));
	Test_assert(test, "equalsCString literal on empty", !CharString_equalsCString(&empty, "a", EStringCase_Sensitive));
	Test_assert(test, "equalsCString null literal", !CharString_equalsCString(&abc, NULL, EStringCase_Sensitive));
	Test_assert(test, "equalsCString null literal empty", CharString_equalsCString(&empty, NULL, EStringCase_Sensitive));
	Test_assert(test, "equalsCString null string", !CharString_equalsCString(NULL, "abc", EStringCase_Sensitive));
	Test_assert(
		test, "equalsCString null literal ascii", CharString_equalsCString(&empty, NULL, EStringCase_InsensitiveAscii)
	);

	Test_assert(test, "equalsCString high bytes", CharString_equalsCString(&highPair, "\x80\x81", EStringCase_Sensitive));

	//equalsStringIgnoreEol: a CRLF line ending matches an LF one, a lone CR is an ordinary character

	CharString crlfAB = CharString_createRefCStrConst("a\r\nb");
	CharString lfAB = CharString_createRefCStrConst("a\nb");
	CharString crAB = CharString_createRefCStrConst("a\rb");
	CharString crA = CharString_createRefCStrConst("a\r");
	CharString crlf = CharString_createRefCStrConst("\r\n");
	CharString lf = CharString_createRefCStrConst("\n");
	CharString crlfABTwice = CharString_createRefCStrConst("a\r\nb\r\n");
	CharString lfABTwice = CharString_createRefCStrConst("a\nb\n");
	CharString crlfdoubled = CharString_createRefCStrConst("a\r\n\r\nb");
	CharString lfdoubled = CharString_createRefCStrConst("a\n\nb");
	CharString upperCRLF = CharString_createRefCStrConst("A\r\nB");
	CharString lfAX = CharString_createRefCStrConst("A\nX");
	CharString aCRLF = CharString_createRefCStrConst("a\r\n");
	CharString lfAc = CharString_createRefCStrConst("a\nc");

	Test_assert(
		test, "ignoreEol CRLF equals LF", CharString_equalsStringIgnoreEol(&crlfAB, &lfAB, EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol LF equals CRLF", CharString_equalsStringIgnoreEol(&lfAB, &crlfAB, EStringCase_Sensitive)
	);

	Test_assert(test, "ignoreEol lone CR not LF", !CharString_equalsStringIgnoreEol(&crAB, &lfAB, EStringCase_Sensitive));
	Test_assert(
		test, "ignoreEol lone CR not CRLF", !CharString_equalsStringIgnoreEol(&crAB, &crlfAB, EStringCase_Sensitive)
	);

	Test_assert(test, "ignoreEol trailing CR", !CharString_equalsStringIgnoreEol(&crA, &singleA, EStringCase_Sensitive));
	Test_assert(
		test, "ignoreEol trailing CR other", !CharString_equalsStringIgnoreEol(&singleA, &crA, EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol trailing CRLF vs CR", !CharString_equalsStringIgnoreEol(&aCRLF, &crA, EStringCase_Sensitive)
	);

	Test_assert(test, "ignoreEol bare CRLF", CharString_equalsStringIgnoreEol(&crlf, &lf, EStringCase_Sensitive));
	Test_assert(test, "ignoreEol CRLF vs empty", !CharString_equalsStringIgnoreEol(&crlf, &empty, EStringCase_Sensitive));
	Test_assert(test, "ignoreEol empty vs LF", !CharString_equalsStringIgnoreEol(&empty, &lf, EStringCase_Sensitive));
	Test_assert(test, "ignoreEol empty equal", CharString_equalsStringIgnoreEol(&empty, &empty, EStringCase_Sensitive));
	Test_assert(
		test, "ignoreEol two CRLF", CharString_equalsStringIgnoreEol(&crlfABTwice, &lfABTwice, EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol doubled CRLF",
		CharString_equalsStringIgnoreEol(&crlfdoubled, &lfdoubled, EStringCase_Sensitive)
	);

	//The skip runs but hides nothing: the strings are equal up to the CRLF, then differ (B vs X)

	Test_assert(
		test, "ignoreEol skip hides nothing",
		!CharString_equalsStringIgnoreEol(&upperCRLF, &lfAX, EStringCase_Sensitive)
	);

	//equalsStringIgnoreEol (case modes): the CRLF skip happens before the case fold

	Test_assert(
		test, "ignoreEol ascii fold CRLF",
		CharString_equalsStringIgnoreEol(&upperCRLF, &lfAB, EStringCase_InsensitiveAscii)
	);

	Test_assert(
		test, "ignoreEol folded CRLF", CharString_equalsStringIgnoreEol(&upperCRLF, &lfAB, EStringCase_Insensitive)
	);

	//The skip does not hide a real mismatch: after CRLF aligns with LF the last byte differs (B vs c)

	Test_assert(
		test, "ignoreEol folded last char",
		!CharString_equalsStringIgnoreEol(&upperCRLF, &lfAc, EStringCase_Insensitive)
	);

	Test_assert(
		test, "ignoreEol ascii last char",
		!CharString_equalsStringIgnoreEol(&upperCRLF, &lfAc, EStringCase_InsensitiveAscii)
	);

	Test_assert(test, "ignoreEol null first", !CharString_equalsStringIgnoreEol(NULL, &lfAB, EStringCase_Sensitive));
	Test_assert(test, "ignoreEol null second", !CharString_equalsStringIgnoreEol(&lfAB, NULL, EStringCase_Sensitive));

	//startsWithString: the offset bounds a window, a needle longer than the string never fits

	const CharString abcdef = CharString_createRefCStrConst("abcdef");
	const CharString def = CharString_createRefCStrConst("def");
	const CharString cd = CharString_createRefCStrConst("cd");
	const CharStringSensOff noStr = { NULL, EStringCase_Sensitive, 0 };

	CharStringSensOff abcAtZero = { &abc, EStringCase_Sensitive, 0 };
	CharStringSensOff abcAtEnd = { &abc, EStringCase_Sensitive, 3 };
	CharStringSensOff abcdefAtTwo = { &abcdef, EStringCase_Sensitive, 2 };
	CharStringSensOff abcdefAtThree = { &abcdef, EStringCase_Sensitive, 3 };
	CharStringSensOff abcdefAtSix = { &abcdef, EStringCase_Sensitive, 6 };
	CharStringSensOff abcdefAtSeven = { &abcdef, EStringCase_Sensitive, 7 };
	CharStringSensOff highPairAtZero = { &highPair, EStringCase_Sensitive, 0 };

	Test_assert(test, "startsWith needle longer", !CharString_startsWithString(&abcAtZero, &abcd));
	Test_assert(test, "startsWith equal", CharString_startsWithString(&abcAtZero, &abc));
	Test_assert(test, "startsWith empty needle", CharString_startsWithString(&abcAtZero, &empty));
	Test_assert(test, "startsWith empty at end", CharString_startsWithString(&abcAtEnd, &empty));
	Test_assert(test, "startsWith window at off", CharString_startsWithString(&abcdefAtThree, &def));
	Test_assert(test, "startsWith window mismatch", !CharString_startsWithString(&abcdefAtThree, &abc));
	Test_assert(test, "startsWith window exact", CharString_startsWithString(&abcdefAtTwo, &cd));
	Test_assert(test, "startsWith off at end", !CharString_startsWithString(&abcdefAtSix, &abc));
	Test_assert(test, "startsWith off past end", !CharString_startsWithString(&abcdefAtSeven, &empty));
	Test_assert(test, "startsWith off past needle", !CharString_startsWithString(&abcdefAtSeven, &abc));
	Test_assert(test, "startsWith high bytes", CharString_startsWithString(&highPairAtZero, &high80));
	Test_assert(test, "startsWith null struct", !CharString_startsWithString(NULL, &abc));
	Test_assert(test, "startsWith null other", !CharString_startsWithString(&abcAtZero, NULL));
	Test_assert(test, "startsWith null str", !CharString_startsWithString(&noStr, &abc));

	//startsWithString (case modes and the fold range rows once more, through the window)

	const CharString ABCdef = CharString_createRefCStrConst("ABCdef");
	const CharString bracketBrace = CharString_createRefCStrConst("[{");
	const CharStringSensOff ABCdefAtZero = { &ABCdef, EStringCase_InsensitiveAscii, 0 };
	const CharStringSensOff bracketBraceAtZero = { &bracketBrace, EStringCase_InsensitiveAscii, 0 };

	Test_assert(test, "startsWith ascii fold", CharString_startsWithString(&ABCdefAtZero, &abc));
	Test_assert(test, "startsWith ascii bracket", !CharString_startsWithString(&bracketBraceAtZero, &openBrace));

	//endsWithString: the offset bounds the window from the end, same NULL and offset rules

	const CharString ab = CharString_createRefCStrConst("ab");
	const CharString de = CharString_createRefCStrConst("de");
	const CharString high81 = CharString_createRefCStrConst("\x81");
	const CharString abcDEF = CharString_createRefCStrConst("abcDEF");
	const CharString braceBracket = CharString_createRefCStrConst("{[");

	CharStringSensOff abcdefAtFour = { &abcdef, EStringCase_Sensitive, 4 };
	CharStringSensOff abcDEFAtZero = { &abcDEF, EStringCase_Insensitive, 0 };
	CharStringSensOff braceBracketAtZero = { &braceBracket, EStringCase_InsensitiveAscii, 0 };

	Test_assert(test, "endsWith needle longer", !CharString_endsWithString(&abcAtZero, &abcd));
	Test_assert(test, "endsWith equal", CharString_endsWithString(&abcAtZero, &abc));
	Test_assert(test, "endsWith empty needle", CharString_endsWithString(&abcAtZero, &empty));
	Test_assert(test, "endsWith empty at end", CharString_endsWithString(&abcAtEnd, &empty));
	Test_assert(test, "endsWith window at off", CharString_endsWithString(&abcdefAtTwo, &cd));
	Test_assert(test, "endsWith window front", CharString_endsWithString(&abcdefAtFour, &ab));
	Test_assert(test, "endsWith window mismatch", !CharString_endsWithString(&abcdefAtFour, &de));
	Test_assert(test, "endsWith off at end", !CharString_endsWithString(&abcdefAtSix, &abc));
	Test_assert(test, "endsWith off past end", !CharString_endsWithString(&abcdefAtSeven, &empty));
	Test_assert(test, "endsWith off past needle", !CharString_endsWithString(&abcdefAtSeven, &abc));
	Test_assert(test, "endsWith high bytes", CharString_endsWithString(&highPairAtZero, &high81));
	Test_assert(test, "endsWith null struct", !CharString_endsWithString(NULL, &abc));
	Test_assert(test, "endsWith null other", !CharString_endsWithString(&abcAtZero, NULL));
	Test_assert(test, "endsWith null str", !CharString_endsWithString(&noStr, &abc));

	//endsWithString (case modes): the bracket row needs a string that ENDS in '[', the window is the
	// last bytes; the folded needle "def" matches the "DEF" tail through the fold, a byte compare rejects it.

	Test_assert(test, "endsWith folded", CharString_endsWithString(&abcDEFAtZero, &def));
	Test_assert(test, "endsWith ascii bracket", !CharString_endsWithString(&braceBracketAtZero, &openBrace));
}
