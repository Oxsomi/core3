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

//The C test framework carries an extern "C" guard, so include it inside oxc::c (the wrapper above
//already pulled the C string headers, string_read.h among them, into oxc::c). Its declarations
//then live in oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_stringReadCompareEquals(oxc::c::Test *test) {

	using namespace oxc;

	Test_setModule(test, "String read compare equals");

	c::CharString abc = c::CharString_createRefCStrConst("abc");
	c::CharString abcd = c::CharString_createRefCStrConst("abcd");
	c::CharString bcc = c::CharString_createRefCStrConst("bcc");
	c::CharString xyz = c::CharString_createRefCStrConst("xyz");
	c::CharString xyy = c::CharString_createRefCStrConst("xyy");
	c::CharString nine = c::CharString_createRefCStrConst("9");
	c::CharString ten = c::CharString_createRefCStrConst("10");
	c::CharString upperABC = c::CharString_createRefCStrConst("ABC");
	c::CharString empty = c::CharString_createNull();

	//compare (sensitive): unsigned byte order with a length tiebreak
	//The header documents unsigned bytes, so a byte >= 0x80 sorts above every ASCII byte.

	Test_assert(
		test, "compare sensitive equal", c::CharString_compare(&abc, &abc, c::EStringCase_Sensitive) == c::ECompareResult_Eq
	);

	Test_assert(
		test, "compare first byte", c::CharString_compare(&abc, &bcc, c::EStringCase_Sensitive) == c::ECompareResult_Lt
	);

	Test_assert(test, "compare last byte", c::CharString_compare(&xyz, &xyy, c::EStringCase_Sensitive) == c::ECompareResult_Gt);
	Test_assert(
		test, "compare prefix short", c::CharString_compare(&abc, &abcd, c::EStringCase_Sensitive) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare prefix long", c::CharString_compare(&abcd, &abc, c::EStringCase_Sensitive) == c::ECompareResult_Gt
	);

	Test_assert(
		test, "compare empty equal", c::CharString_compare(&empty, &empty, c::EStringCase_Sensitive) == c::ECompareResult_Eq
	);

	Test_assert(
		test, "compare empty first", c::CharString_compare(&empty, &abc, c::EStringCase_Sensitive) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare empty second", c::CharString_compare(&abc, &empty, c::EStringCase_Sensitive) == c::ECompareResult_Gt
	);

	Test_assert(test, "compare digits", c::CharString_compare(&nine, &ten, c::EStringCase_Sensitive) == c::ECompareResult_Gt);

	//compare (sensitive): the high byte stays unsigned, it does not go negative

	const c::CharString high80 = c::CharString_createRefCStrConst("\x80");
	const c::CharString z = c::CharString_createRefCStrConst("z");

	Test_assert(
		test, "compare high byte", c::CharString_compare(&high80, &z, c::EStringCase_Sensitive) == c::ECompareResult_Gt
	);

	//compare (NULL): the header does not describe NULL, the code treats it as an empty string
	//These rows pin that guard so a refactor cannot turn it into a crash or a different answer.

	Test_assert(
		test, "compare null equal", c::CharString_compare(NULL, NULL, c::EStringCase_Sensitive) == c::ECompareResult_Eq
	);

	Test_assert(
		test, "compare null first", c::CharString_compare(NULL, &abc, c::EStringCase_Sensitive) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare null second", c::CharString_compare(&abc, NULL, c::EStringCase_Sensitive) == c::ECompareResult_Gt
	);

	//compare (InsensitiveAscii): only A-Z fold, so the bytes around the range keep their order

	const c::CharString upperZ = c::CharString_createRefCStrConst("Z");
	const c::CharString openBracket = c::CharString_createRefCStrConst("[");
	const c::CharString atSign = c::CharString_createRefCStrConst("@");
	const c::CharString backtick = c::CharString_createRefCStrConst("`");
	const c::CharString openBrace = c::CharString_createRefCStrConst("{");
	const c::CharString digitFive = c::CharString_createRefCStrConst("5");
	const c::CharString highPair = c::CharString_createRefCStrConst("\x80\x81");
	const c::CharString highSwapped = c::CharString_createRefCStrConst("\x81\x80");

	//'Z' folds to 'z', which sorts past '[', so the fold range is pinned from below.
	Test_assert(
		test, "compare ascii fold range",
		c::CharString_compare(&upperZ, &openBracket, c::EStringCase_InsensitiveAscii) == c::ECompareResult_Gt
	);

	//'@' and '`' sit outside A-Z and must not fold into each other, a XOR-0x20 fold would say Eq.
	Test_assert(
		test, "compare ascii at sign",
		c::CharString_compare(&atSign, &backtick, c::EStringCase_InsensitiveAscii) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii bracket",
		c::CharString_compare(&openBracket, &openBrace, c::EStringCase_InsensitiveAscii) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii digit",
		c::CharString_compare(&digitFive, &upperZ, c::EStringCase_InsensitiveAscii) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii high byte",
		c::CharString_compare(&highPair, &highSwapped, c::EStringCase_InsensitiveAscii) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare ascii length",
		c::CharString_compare(&abc, &abcd, c::EStringCase_InsensitiveAscii) == c::ECompareResult_Lt
	);

	//compare (Insensitive): folded code points order byte-differing strings; a byte that doesn't start valid
	//UTF-8 compares as itself, after every code point (string_read.h)

	const c::CharString eAcute = c::CharString_createRefCStrConst("\xC3\xA9");

	Test_assert(
		test, "compare folded equal", c::CharString_compare(&abc, &abc, c::EStringCase_Insensitive) == c::ECompareResult_Eq
	);

	Test_assert(
		test, "compare folded first byte",
		c::CharString_compare(&abc, &bcc, c::EStringCase_Insensitive) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare folded last byte", c::CharString_compare(&xyz, &xyy, c::EStringCase_Insensitive) == c::ECompareResult_Gt
	);

	Test_assert(
		test, "compare folded case order",
		c::CharString_compare(&upperABC, &bcc, c::EStringCase_Insensitive) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare folded invalid bytes",
		c::CharString_compare(&highPair, &highPair, c::EStringCase_Insensitive) == c::ECompareResult_Eq
	);

	Test_assert(
		test, "compare folded invalid byte vs z",
		c::CharString_compare(&high80, &z, c::EStringCase_Insensitive) == c::ECompareResult_Gt
	);

	Test_assert(
		test, "compare folded invalid byte vs code point",
		c::CharString_compare(&high80, &eAcute, c::EStringCase_Insensitive) == c::ECompareResult_Gt
	);

	Test_assert(
		test, "compare folded length", c::CharString_compare(&abc, &abcd, c::EStringCase_Insensitive) == c::ECompareResult_Lt
	);

	Test_assert(
		test, "compare null folded", c::CharString_compare(NULL, NULL, c::EStringCase_Insensitive) == c::ECompareResult_Eq
	);

	//equals (char): only a string of exactly one byte can match

	c::CharString singleA = c::CharString_createRefCStrConst("a");
	c::CharString singleX = c::CharString_createRefCStrConst("x");

	Test_assert(test, "equals empty", !c::CharString_equals(empty, 'a', c::EStringCase_Sensitive));
	Test_assert(test, "equals single sensitive", c::CharString_equals(singleA, 'a', c::EStringCase_Sensitive));
	Test_assert(test, "equals multi char", !c::CharString_equals(abcd, 'a', c::EStringCase_InsensitiveAscii));
	Test_assert(test, "equals single ascii", c::CharString_equals(singleX, 'x', c::EStringCase_InsensitiveAscii));
	Test_assert(test, "equals single fold", c::CharString_equals(singleA, 'A', c::EStringCase_InsensitiveAscii));
	Test_assert(test, "equals bracket brace", !c::CharString_equals(openBracket, '{', c::EStringCase_InsensitiveAscii));
	Test_assert(test, "equals at backtick", !c::CharString_equals(atSign, '`', c::EStringCase_InsensitiveAscii));
	Test_assert(test, "equals digit insensitive", c::CharString_equals(digitFive, '5', c::EStringCase_Insensitive));

	//equalsString: equal length bytes under Sensitive, NULL on either side is false

	const c::CharString highPairSwapped = c::CharString_createRefCStrConst("\x81\x80");

	Test_assert(test, "equalsString equal", c::CharString_equalsString(&abc, &abc, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString first byte", !c::CharString_equalsString(&abc, &bcc, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString last byte", !c::CharString_equalsString(&xyz, &xyy, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString prefix", !c::CharString_equalsString(&abc, &abcd, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString empty equal", c::CharString_equalsString(&empty, &empty, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString empty false", !c::CharString_equalsString(&empty, &abc, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString high equal", c::CharString_equalsString(&highPair, &highPair, c::EStringCase_Sensitive));
	Test_assert(
		test, "equalsString high false", !c::CharString_equalsString(&highPair, &highPairSwapped, c::EStringCase_Sensitive)
	);

	Test_assert(test, "equalsString null first", !c::CharString_equalsString(NULL, &abc, c::EStringCase_Sensitive));
	Test_assert(test, "equalsString null second", !c::CharString_equalsString(&abc, NULL, c::EStringCase_Sensitive));

	//equalsString (InsensitiveAscii): per byte C8_matches, the fold range rows again

	Test_assert(test, "equalsString ascii fold", c::CharString_equalsString(&abc, &upperABC, c::EStringCase_InsensitiveAscii));
	Test_assert(
		test, "equalsString ascii bracket",
		!c::CharString_equalsString(&openBracket, &openBrace, c::EStringCase_InsensitiveAscii)
	);

	Test_assert(test, "equalsString ascii empty", c::CharString_equalsString(&empty, &empty, c::EStringCase_InsensitiveAscii));

	//equalsString (Insensitive): the same length ASCII fast path and the folded compare fallback

	Test_assert(test, "equalsString folded ascii", c::CharString_equalsString(&abc, &upperABC, c::EStringCase_Insensitive));
	Test_assert(test, "equalsString folded prefix", !c::CharString_equalsString(&abc, &abcd, c::EStringCase_Insensitive));

	//Same-length pairs that differ in bytes: the ASCII fast path has to reject each one itself

	Test_assert(test, "equalsString folded xyz", !c::CharString_equalsString(&abc, &xyz, c::EStringCase_Insensitive));
	Test_assert(test, "equalsString folded last byte", !c::CharString_equalsString(&xyz, &xyy, c::EStringCase_Insensitive));
	Test_assert(
		test, "equalsString folded bracket",
		!c::CharString_equalsString(&openBracket, &openBrace, c::EStringCase_Insensitive)
	);

	Test_assert(test, "equalsString folded empty", c::CharString_equalsString(&empty, &empty, c::EStringCase_Insensitive));
	Test_assert(test, "equalsString folded high", c::CharString_equalsString(&highPair, &highPair, c::EStringCase_Insensitive));

	//equalsCString: a NULL literal compares as the empty string, the header does not say so
	//These rows pin the code path that builds an empty ref for a NULL literal.

	Test_assert(test, "equalsCString longer literal", !c::CharString_equalsCString(&abc, "abcd", c::EStringCase_Sensitive));
	Test_assert(test, "equalsCString shorter literal", !c::CharString_equalsCString(&abc, "ab", c::EStringCase_Sensitive));
	Test_assert(test, "equalsCString empty literal", c::CharString_equalsCString(&empty, "", c::EStringCase_Sensitive));
	Test_assert(test, "equalsCString literal on empty", !c::CharString_equalsCString(&empty, "a", c::EStringCase_Sensitive));
	Test_assert(test, "equalsCString null literal", !c::CharString_equalsCString(&abc, NULL, c::EStringCase_Sensitive));
	Test_assert(test, "equalsCString null literal empty", c::CharString_equalsCString(&empty, NULL, c::EStringCase_Sensitive));
	Test_assert(test, "equalsCString null string", !c::CharString_equalsCString(NULL, "abc", c::EStringCase_Sensitive));
	Test_assert(
		test, "equalsCString null literal ascii", c::CharString_equalsCString(&empty, NULL, c::EStringCase_InsensitiveAscii)
	);

	Test_assert(test, "equalsCString high bytes", c::CharString_equalsCString(&highPair, "\x80\x81", c::EStringCase_Sensitive));

	//equalsStringIgnoreEol: a CRLF line ending matches an LF one, a lone CR is an ordinary character

	c::CharString crlfAB = c::CharString_createRefCStrConst("a\r\nb");
	c::CharString lfAB = c::CharString_createRefCStrConst("a\nb");
	c::CharString crAB = c::CharString_createRefCStrConst("a\rb");
	c::CharString crA = c::CharString_createRefCStrConst("a\r");
	c::CharString crlf = c::CharString_createRefCStrConst("\r\n");
	c::CharString lf = c::CharString_createRefCStrConst("\n");
	c::CharString crlfABTwice = c::CharString_createRefCStrConst("a\r\nb\r\n");
	c::CharString lfABTwice = c::CharString_createRefCStrConst("a\nb\n");
	c::CharString crlfdoubled = c::CharString_createRefCStrConst("a\r\n\r\nb");
	c::CharString lfdoubled = c::CharString_createRefCStrConst("a\n\nb");
	c::CharString upperCRLF = c::CharString_createRefCStrConst("A\r\nB");
	c::CharString aXb = c::CharString_createRefCStrConst("aXb");
	c::CharString aCRLF = c::CharString_createRefCStrConst("a\r\n");
	c::CharString lfAc = c::CharString_createRefCStrConst("a\nc");

	Test_assert(
		test, "ignoreEol CRLF equals LF", c::CharString_equalsStringIgnoreEol(&crlfAB, &lfAB, c::EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol LF equals CRLF", c::CharString_equalsStringIgnoreEol(&lfAB, &crlfAB, c::EStringCase_Sensitive)
	);

	Test_assert(test, "ignoreEol lone CR not LF", !c::CharString_equalsStringIgnoreEol(&crAB, &lfAB, c::EStringCase_Sensitive));
	Test_assert(
		test, "ignoreEol lone CR not CRLF", !c::CharString_equalsStringIgnoreEol(&crAB, &crlfAB, c::EStringCase_Sensitive)
	);

	Test_assert(test, "ignoreEol trailing CR", !c::CharString_equalsStringIgnoreEol(&crA, &singleA, c::EStringCase_Sensitive));
	Test_assert(
		test, "ignoreEol trailing CR other", !c::CharString_equalsStringIgnoreEol(&singleA, &crA, c::EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol trailing CRLF vs CR", !c::CharString_equalsStringIgnoreEol(&aCRLF, &crA, c::EStringCase_Sensitive)
	);

	Test_assert(test, "ignoreEol bare CRLF", c::CharString_equalsStringIgnoreEol(&crlf, &lf, c::EStringCase_Sensitive));
	Test_assert(test, "ignoreEol CRLF vs empty", !c::CharString_equalsStringIgnoreEol(&crlf, &empty, c::EStringCase_Sensitive));
	Test_assert(test, "ignoreEol empty vs LF", !c::CharString_equalsStringIgnoreEol(&empty, &lf, c::EStringCase_Sensitive));
	Test_assert(test, "ignoreEol empty equal", c::CharString_equalsStringIgnoreEol(&empty, &empty, c::EStringCase_Sensitive));
	Test_assert(
		test, "ignoreEol two CRLF", c::CharString_equalsStringIgnoreEol(&crlfABTwice, &lfABTwice, c::EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol doubled CRLF",
		c::CharString_equalsStringIgnoreEol(&crlfdoubled, &lfdoubled, c::EStringCase_Sensitive)
	);

	Test_assert(
		test, "ignoreEol skip hides nothing",
		!c::CharString_equalsStringIgnoreEol(&upperCRLF, &aXb, c::EStringCase_Sensitive)
	);

	//equalsStringIgnoreEol (case modes): the CRLF skip happens before the case fold

	Test_assert(
		test, "ignoreEol ascii fold CRLF",
		c::CharString_equalsStringIgnoreEol(&upperCRLF, &lfAB, c::EStringCase_InsensitiveAscii)
	);

	Test_assert(
		test, "ignoreEol folded CRLF", c::CharString_equalsStringIgnoreEol(&upperCRLF, &lfAB, c::EStringCase_Insensitive)
	);

	//The skip does not hide a real mismatch: after CRLF aligns with LF the last byte differs (B vs c)

	Test_assert(
		test, "ignoreEol folded last char",
		!c::CharString_equalsStringIgnoreEol(&upperCRLF, &lfAc, c::EStringCase_Insensitive)
	);

	Test_assert(
		test, "ignoreEol ascii last char",
		!c::CharString_equalsStringIgnoreEol(&upperCRLF, &lfAc, c::EStringCase_InsensitiveAscii)
	);

	Test_assert(test, "ignoreEol null first", !c::CharString_equalsStringIgnoreEol(NULL, &lfAB, c::EStringCase_Sensitive));
	Test_assert(test, "ignoreEol null second", !c::CharString_equalsStringIgnoreEol(&lfAB, NULL, c::EStringCase_Sensitive));

	//startsWithString: the offset bounds a window, a needle longer than the string never fits

	const c::CharString abcdef = c::CharString_createRefCStrConst("abcdef");
	const c::CharString def = c::CharString_createRefCStrConst("def");
	const c::CharString cd = c::CharString_createRefCStrConst("cd");
	const c::CharStringSensOff noStr = { NULL, c::EStringCase_Sensitive, 0 };

	c::CharStringSensOff abcAtZero = { &abc, c::EStringCase_Sensitive, 0 };
	c::CharStringSensOff abcAtEnd = { &abc, c::EStringCase_Sensitive, 3 };
	c::CharStringSensOff abcdefAtTwo = { &abcdef, c::EStringCase_Sensitive, 2 };
	c::CharStringSensOff abcdefAtThree = { &abcdef, c::EStringCase_Sensitive, 3 };
	c::CharStringSensOff abcdefAtSix = { &abcdef, c::EStringCase_Sensitive, 6 };
	c::CharStringSensOff abcdefAtSeven = { &abcdef, c::EStringCase_Sensitive, 7 };
	c::CharStringSensOff highPairAtZero = { &highPair, c::EStringCase_Sensitive, 0 };

	Test_assert(test, "startsWith needle longer", !c::CharString_startsWithString(&abcAtZero, &abcd));
	Test_assert(test, "startsWith equal", c::CharString_startsWithString(&abcAtZero, &abc));
	Test_assert(test, "startsWith empty needle", c::CharString_startsWithString(&abcAtZero, &empty));
	Test_assert(test, "startsWith empty at end", c::CharString_startsWithString(&abcAtEnd, &empty));
	Test_assert(test, "startsWith window at off", c::CharString_startsWithString(&abcdefAtThree, &def));
	Test_assert(test, "startsWith window mismatch", !c::CharString_startsWithString(&abcdefAtThree, &abc));
	Test_assert(test, "startsWith window exact", c::CharString_startsWithString(&abcdefAtTwo, &cd));
	Test_assert(test, "startsWith off at end", !c::CharString_startsWithString(&abcdefAtSix, &abc));
	Test_assert(test, "startsWith off past end", !c::CharString_startsWithString(&abcdefAtSeven, &empty));
	Test_assert(test, "startsWith off past needle", !c::CharString_startsWithString(&abcdefAtSeven, &abc));
	Test_assert(test, "startsWith high bytes", c::CharString_startsWithString(&highPairAtZero, &high80));
	Test_assert(test, "startsWith null struct", !c::CharString_startsWithString(NULL, &abc));
	Test_assert(test, "startsWith null other", !c::CharString_startsWithString(&abcAtZero, NULL));
	Test_assert(test, "startsWith null str", !c::CharString_startsWithString(&noStr, &abc));

	//startsWithString (case modes and the fold range rows once more, through the window)

	const c::CharString ABCdef = c::CharString_createRefCStrConst("ABCdef");
	const c::CharString bracketBrace = c::CharString_createRefCStrConst("[{");
	const c::CharStringSensOff ABCdefAtZero = { &ABCdef, c::EStringCase_InsensitiveAscii, 0 };
	const c::CharStringSensOff bracketBraceAtZero = { &bracketBrace, c::EStringCase_InsensitiveAscii, 0 };

	Test_assert(test, "startsWith ascii fold", c::CharString_startsWithString(&ABCdefAtZero, &abc));
	Test_assert(test, "startsWith ascii bracket", !c::CharString_startsWithString(&bracketBraceAtZero, &openBrace));

	//endsWithString: the offset bounds the window from the end, same NULL and offset rules

	const c::CharString ab = c::CharString_createRefCStrConst("ab");
	const c::CharString de = c::CharString_createRefCStrConst("de");
	const c::CharString high81 = c::CharString_createRefCStrConst("\x81");
	const c::CharString abcDEF = c::CharString_createRefCStrConst("abcDEF");
	const c::CharString DEF = c::CharString_createRefCStrConst("DEF");
	const c::CharString braceBracket = c::CharString_createRefCStrConst("{[");

	c::CharStringSensOff abcdefAtFour = { &abcdef, c::EStringCase_Sensitive, 4 };
	c::CharStringSensOff abcDEFAtZero = { &abcDEF, c::EStringCase_Insensitive, 0 };
	c::CharStringSensOff braceBracketAtZero = { &braceBracket, c::EStringCase_InsensitiveAscii, 0 };

	Test_assert(test, "endsWith needle longer", !c::CharString_endsWithString(&abcAtZero, &abcd));
	Test_assert(test, "endsWith equal", c::CharString_endsWithString(&abcAtZero, &abc));
	Test_assert(test, "endsWith empty needle", c::CharString_endsWithString(&abcAtZero, &empty));
	Test_assert(test, "endsWith empty at end", c::CharString_endsWithString(&abcAtEnd, &empty));
	Test_assert(test, "endsWith window at off", c::CharString_endsWithString(&abcdefAtTwo, &cd));
	Test_assert(test, "endsWith window front", c::CharString_endsWithString(&abcdefAtFour, &ab));
	Test_assert(test, "endsWith window mismatch", !c::CharString_endsWithString(&abcdefAtFour, &de));
	Test_assert(test, "endsWith off at end", !c::CharString_endsWithString(&abcdefAtSix, &abc));
	Test_assert(test, "endsWith off past end", !c::CharString_endsWithString(&abcdefAtSeven, &empty));
	Test_assert(test, "endsWith off past needle", !c::CharString_endsWithString(&abcdefAtSeven, &abc));
	Test_assert(test, "endsWith high bytes", c::CharString_endsWithString(&highPairAtZero, &high81));
	Test_assert(test, "endsWith null struct", !c::CharString_endsWithString(NULL, &abc));
	Test_assert(test, "endsWith null other", !c::CharString_endsWithString(&abcAtZero, NULL));
	Test_assert(test, "endsWith null str", !c::CharString_endsWithString(&noStr, &abc));

	//endsWithString (case modes): the folded walk compares code points from both ends
	//The bracket row needs a string that ENDS in '[', the endsWithString window is the last bytes.

	Test_assert(test, "endsWith folded", c::CharString_endsWithString(&abcDEFAtZero, &DEF));
	Test_assert(test, "endsWith ascii bracket", !c::CharString_endsWithString(&braceBracketAtZero, &openBrace));
}
