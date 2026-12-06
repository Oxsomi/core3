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

//types/base/test/test_types_base_string_read_count_cut.cpp

#include "types/container/string.hpp"

//The C test framework is declared inside oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//The count and cut functions (countAll, countAllString, cutBefore/cutAfter/cutBeforeString/cutAfterString) called with struct
// literals; explicit sections below add the NULL, untouched-result, ref-kind and termination rules.

namespace {

	typedef struct CountCutRow {
		const C8 *name;
		const C8 *hay;
		const C8 *needle;
		EStringCase stringCase;
		U64 off;
		U64 expected;
	} CountCutRow;

	typedef struct CountAllRow {
		const C8 *name;
		const C8 *hay;
		C8 c;
		EStringCase stringCase;
		U64 off;
		U64 expected;
	} CountAllRow;

	typedef struct CutRow {
		const C8 *name;
		const C8 *hay;
		const C8 *needle;
		Bool isFirst;
		Bool cutBefore;      //false: cutAfterString, true: cutBeforeString
		EStringCase stringCase;
		Bool expectedOk;
		const C8 *expectedOut;
	} CutRow;

	static const CountCutRow countAllString_rows[] = {
		{ "countAllString sensitive whole", "abcabcabc", "abc", EStringCase_Sensitive, 0, 3 },
		{ "countAllString sensitive off after first", "abcabcabc", "abc", EStringCase_Sensitive, 3, 2 },
		{ "countAllString sensitive off into match", "abcabcabc", "abc", EStringCase_Sensitive, 1, 2 },
		{ "countAllString sensitive off at end", "abcabcabc", "abc", EStringCase_Sensitive, 9, 0 },
		{ "countAllString sensitive off past end", "abcabcabc", "abc", EStringCase_Sensitive, 10, 0 },
		{ "countAllString sensitive non overlap", "aaa", "aa", EStringCase_Sensitive, 0, 1 },
		{ "countAllString sensitive non overlap twice", "aaaa", "aa", EStringCase_Sensitive, 0, 2 },
		{ "countAllString sensitive needle longer", "aa", "aaa", EStringCase_Sensitive, 0, 0 },
		{ "countAllString sensitive empty string", "", "a", EStringCase_Sensitive, 0, 0 },
		{ "countAllString sensitive needle at end", "foo::bar::baz", "baz", EStringCase_Sensitive, 0, 1 },
		{ "countAllString sensitive multi byte needle", "a.b.c.a.b", "a.b", EStringCase_Sensitive, 0, 2 },
		{ "countAllString insensitiveAscii fold", "aAbBaA", "a", EStringCase_InsensitiveAscii, 0, 4 },
		{ "countAllString insensitive non overlap", "\xE2\x84\xAA\xE2\x84\xAA\xE2\x84\xAA", "kk", EStringCase_Insensitive, 0,
			1 },
		{ "countAllString insensitive fold mixed", "\xE2\x84\xAAk", "kk", EStringCase_Insensitive, 0, 1 },
		{ "countAllString insensitiveAscii kelvin no fold", "\xE2\x84\xAAk", "kk", EStringCase_InsensitiveAscii, 0, 0 },
	};

	static const CountAllRow countAll_rows[] = {
		{ "countAll sensitive", "banana", 'a', EStringCase_Sensitive, 0, 3 },
		{ "countAll insensitiveAscii fold", "aAbB", 'b', EStringCase_InsensitiveAscii, 0, 2 },
		{ "countAll insensitive folds A-Z only", "aAbB", 'b', EStringCase_Insensitive, 0, 2 },
		{ "countAll off window", "abcabcabc", 'a', EStringCase_Sensitive, 3, 2 },
		{ "countAll off at end", "abcabcabc", 'a', EStringCase_Sensitive, 9, 0 },
		{ "countAll off past end", "abcabcabc", 'a', EStringCase_Sensitive, 10, 0 },
		{ "countAll empty string", "", 'a', EStringCase_Sensitive, 0, 0 },
		{ "countAll char does not fold past ascii", "x\xE2\x84\xAAy", 'k', EStringCase_Insensitive, 0, 0 },
	};

	static const CutRow cutString_rows[] = {
		{ "cutAfterString first", "alpha,beta,gamma", ",", true, false, EStringCase_Sensitive, true, "alpha" },
		{ "cutAfterString last", "alpha,beta,gamma", ",", false, false, EStringCase_Sensitive, true, "alpha,beta" },
		{ "cutBeforeString first", "alpha,beta,gamma", ",", true, true, EStringCase_Sensitive, true, "beta,gamma" },
		{ "cutBeforeString last", "alpha,beta,gamma", ",", false, true, EStringCase_Sensitive, true, "gamma" },
		{ "cutAfterString at start", "::path::like", "::", true, false, EStringCase_Sensitive, true, "" },
		{ "cutBeforeString at start", "::path::like", "::", true, true, EStringCase_Sensitive, true, "path::like" },
		{ "cutAfterString at end", "foo::bar::baz", "baz", false, false, EStringCase_Sensitive, true, "foo::bar::" },
		{ "cutAfterString whole string", "exact", "exact", true, false, EStringCase_Sensitive, true, "" },
		{ "cutAfterString absent", "alpha", "zeta", true, false, EStringCase_Sensitive, false, "" },
		{ "cutAfterString absent last", "alpha", "zeta", false, false, EStringCase_Sensitive, false, "" },
		{ "cutBeforeString absent", "alpha", "zeta", true, true, EStringCase_Sensitive, false, "" },
		{ "cutBeforeString absent last", "alpha", "zeta", false, true, EStringCase_Sensitive, false, "" },
		{ "cutBeforeString insensitive kelvin", "a\xE2\x84\xAA" "b", "K", true, true, EStringCase_Insensitive, true, "b" },
		{ "cutAfterString insensitive kelvin", "a\xE2\x84\xAA" "b", "K", true, false, EStringCase_Insensitive, true, "a" },
		{ "cutBeforeString insensAscii kelvin", "a\xE2\x84\xAA" "b", "K", true, true, EStringCase_InsensitiveAscii, false,
			"" },
		{ "cutAfterString insensAscii kelvin", "a\xE2\x84\xAA" "b", "K", true, false, EStringCase_InsensitiveAscii, false,
			"" },
	};

	//A string over a stack buffer that the cut functions accept as owned; nothing frees it.
	//The pattern mirrors the owned string helper in test_types_base_unicode.c.

	static CharString Test_countCutOwned(LongString buf, const C8 *str) {

		const CharString ref = CharString_createRefCStrConst(str);
		const U64 len = CharString_length(ref);

		Buffer_memcpy(Buffer_createRef(buf, sizeof(LongString)), CharString_bufferConst(ref));
		buf[len] = '\0';

		//C++ has no compound literals, so the returned string goes through a named local
		const CharString out = {
			.ptr = buf,
			.lenAndNullTerminated = len | ((U64) 1 << 63),
			.capacityAndRefInfo = sizeof(LongString) - 1
		};

		return out;
	}

}

extern "C" void Test_stringReadCountCut(Test *test) {

	Test_setModule(test, "String read count cut");

	//countAllString table rows

	for (U64 i = 0; i < sizeof(countAllString_rows) / sizeof(countAllString_rows[0]); ++i) {

		const CountCutRow *row = &countAllString_rows[i];
		const CharString hay = CharString_createRefCStrConst(row->hay);
		const CharString needle = CharString_createRefCStrConst(row->needle);
		const CharStringSensOff strSensOff = { &hay, row->stringCase, row->off };

		Test_assert(test, row->name, CharString_countAllString(&strSensOff, &needle) == row->expected);
	}

	//countAll table rows

	for (U64 i = 0; i < sizeof(countAll_rows) / sizeof(countAll_rows[0]); ++i) {

		const CountAllRow *row = &countAll_rows[i];
		const CharString hay = CharString_createRefCStrConst(row->hay);
		const CharStringSensOff strSensOff = { &hay, row->stringCase, row->off };

		Test_assert(test, row->name, CharString_countAll(&strSensOff, row->c) == row->expected);
	}

	//countAll and countAllString reject NULL arguments with 0

	{
		const CharString hay = CharString_createRefCStrConst("abcabcabc");
		const CharString needle = CharString_createRefCStrConst("abc");
		const CharStringSensOff nullStr = { NULL, EStringCase_Sensitive, 0 };
		const CharStringSensOff valid = { &hay, EStringCase_Sensitive, 0 };

		Test_assert(test, "countAll NULL struct", CharString_countAll(NULL, 'a') == 0);
		Test_assert(test, "countAll NULL str", CharString_countAll(&nullStr, 'a') == 0);
		Test_assert(test, "countAllString NULL struct", CharString_countAllString(NULL, &needle) == 0);
		Test_assert(test, "countAllString NULL str", CharString_countAllString(&nullStr, &needle) == 0);
		Test_assert(test, "countAllString NULL needle", CharString_countAllString(&valid, NULL) == 0);
	}

	//An empty needle matches nothing, in every case mode

	{
		const CharString hay = CharString_createRefCStrConst("abcabcabc");
		const CharString empty = CharString_createRefCStrConst("");
		const CharStringSensOff sensitive = { &hay, EStringCase_Sensitive, 0 };
		const CharStringSensOff insensitive = { &hay, EStringCase_Insensitive, 0 };

		Test_assert(test, "countAllString empty needle sensitive", CharString_countAllString(&sensitive, &empty) == 0);
		Test_assert(test, "countAllString empty needle insensitive", CharString_countAllString(&insensitive, &empty) == 0);
	}

	//cutAfterString and cutBeforeString table rows

	for (U64 i = 0; i < sizeof(cutString_rows) / sizeof(cutString_rows[0]); ++i) {

		const CutRow *row = &cutString_rows[i];
		const CharString hay = CharString_createRefCStrConst(row->hay);
		const CharString needle = CharString_createRefCStrConst(row->needle);
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;
		const CharStringCut cut = { &hay, row->stringCase, &result };

		Bool ok;

		if (row->cutBefore)
			ok = CharString_cutBeforeString(&cut, &needle, row->isFirst);
		else
			ok = CharString_cutAfterString(&cut, &needle, row->isFirst);

		Test_assert(test, row->name, ok == row->expectedOk);

		if (row->expectedOk && !CharString_isEmpty(result)) {
			const CharString expected = CharString_createRefCStrConst(row->expectedOut);
			Test_assert(test, row->name, CharString_compareSensitive(&result, &expected) == ECompareResult_Eq);
		} else if (row->expectedOk) {
			Test_assert(test, row->name, row->expectedOut[0] == '\0');
		} else {
			Test_assert(test, row->name, CharString_compareSensitive(&result, &keep) == ECompareResult_Eq);
		}
	}

	//cut rejects a NULL string, a NULL result and an owned result

	{
		const CharString src = CharString_createRefCStrConst("Hello, World!");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;
		LongString ownedBuf;

		Test_assert(test, "cut NULL s", !CharString_cut(NULL, 0, 0, &result));
		Test_assert(test, "cut NULL result", !CharString_cut(&src, 0, 0, NULL));

		result = Test_countCutOwned(ownedBuf, "KEEP");

		Test_assert(test, "cut owned result", !CharString_cut(&src, 7, 0, &result));
		Test_assert(test, "cut owned result untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq);
	}

	//cut of the empty string: 0 0 gives a null result, anything else fails

	{
		const CharString empty = CharString_createRefCStrConst("");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;

		Test_assert(test, "cut empty 0 0", CharString_cut(&empty, 0, 0, &result));
		Test_assert(test, "cut empty 0 0 null result", CharString_isEmpty(result) && result.ptr == NULL);

		result = keep;
		Test_assert(test, "cut empty with length", !CharString_cut(&empty, 0, 5, &result));
		Test_assert(
			test, "cut empty with length untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		result = keep;
		Test_assert(test, "cut empty with offset", !CharString_cut(&empty, 1, 0, &result));
		Test_assert(
			test, "cut empty with offset untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);
	}

	//cut rejects an offset past the size and a length that only fits after a wrap

	{
		const CharString src = CharString_createRefCStrConst("Hello, World!");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;

		Test_assert(test, "cut offset past size", !CharString_cut(&src, 14, 0, &result));
		Test_assert(
			test, "cut offset past size untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		//The bound is checked as length > size - offset, before any wrap can matter

		result = keep;
		Test_assert(test, "cut wrapping length", !CharString_cut(&src, 2, U64_MAX, &result));
		Test_assert(
			test, "cut wrapping length untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		result = keep;
		Test_assert(test, "cut wrapping length at last offset", !CharString_cut(&src, 12, U64_MAX, &result));
		Test_assert(
			test, "cut wrapping last untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);
	}

	//The result of cut is a ref into the source: pointer equality and the null term flag

	{
		const CharString src = CharString_createRefCStrConst("Hello, World!");
		const CharString world = CharString_createRefCStrConst("World!");
		const CharString hello = CharString_createRefCStrConst("Hello");
		CharString result = CharString_createRefCStrConst("KEEP");

		Test_assert(test, "cut suffix", CharString_cut(&src, 7, 0, &result));
		Test_assert(test, "cut suffix content", CharString_compareSensitive(&result, &world) == ECompareResult_Eq);
		Test_assert(test, "cut suffix is a ref", CharString_isRef(result));
		Test_assert(test, "cut suffix pointer equality", result.ptr == src.ptr + 7);
		Test_assert(test, "cut to end carries the null terminator", CharString_isNullTerminated(result));

		Test_assert(test, "cut prefix", CharString_cut(&src, 0, 5, &result));
		Test_assert(test, "cut prefix content", CharString_compareSensitive(&result, &hello) == ECompareResult_Eq);
		Test_assert(test, "cut prefix pointer equality", result.ptr == src.ptr);
		Test_assert(test, "cut short of end has no null terminator", !CharString_isNullTerminated(result));
	}

	//A const ref source yields a const ref result, a mutable ref source yields a ref result

	{
		const CharString constSrc = CharString_createRefCStrConst("Hello, World!");
		LongString mutableBuf;
		CharString result = CharString_createRefCStrConst("KEEP");

		Buffer_memcpy(Buffer_createRef(mutableBuf, sizeof(LongString)), CharString_bufferConst(constSrc));
		mutableBuf[13] = '\0';

		const CharString mutableSrc = CharString_createRefSized(mutableBuf, 13, true);

		Test_assert(test, "cut const ref source", CharString_cut(&constSrc, 0, 5, &result));
		Test_assert(test, "cut const ref source result is a const ref", CharString_isConstRef(result));

		Test_assert(test, "cut mutable ref source", CharString_cut(&mutableSrc, 0, 5, &result));
		Test_assert(
			test, "cut mutable ref source result is a ref", CharString_isRef(result) && !CharString_isConstRef(result)
		);
	}

	//A source without a null terminator never sets the flag, even cut to the end

	{
		const C8 bytes[] = "abc";
		const CharString src = CharString_createRefSizedConst(bytes, 3, false);
		CharString result = CharString_createRefCStrConst("KEEP");

		Test_assert(test, "cut sized source to end", CharString_cut(&src, 0, 0, &result));
		Test_assert(test, "cut sized source has length 3", CharString_length(result) == 3);
		Test_assert(test, "cut sized source has no null terminator", !CharString_isNullTerminated(result));
	}

	//The cut family rejects NULL cut, NULL s, NULL result and an owned result

	{
		const CharString src = CharString_createRefCStrConst("a/b/c");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;
		LongString ownedBuf;
		const CharStringCut nullS = { NULL, EStringCase_Sensitive, &result };
		const CharStringCut nullResult = { &src, EStringCase_Sensitive, NULL };
		const CharStringCut ownedResult = { &src, EStringCase_Sensitive, &result };

		Test_assert(test, "cutAfter NULL cut", !CharString_cutAfter(NULL, '/', true));
		Test_assert(test, "cutBefore NULL cut", !CharString_cutBefore(NULL, '/', true));
		Test_assert(test, "cutAfterString NULL cut", !CharString_cutAfterString(NULL, &src, true));
		Test_assert(test, "cutBeforeString NULL cut", !CharString_cutBeforeString(NULL, &src, true));

		Test_assert(test, "cutAfter NULL s", !CharString_cutAfter(&nullS, '/', true));
		Test_assert(test, "cutBefore NULL s", !CharString_cutBefore(&nullS, '/', true));
		Test_assert(test, "cutAfterString NULL s", !CharString_cutAfterString(&nullS, &src, true));
		Test_assert(test, "cutBeforeString NULL s", !CharString_cutBeforeString(&nullS, &src, true));

		Test_assert(test, "cutAfter NULL result", !CharString_cutAfter(&nullResult, '/', true));
		Test_assert(test, "cutBefore NULL result", !CharString_cutBefore(&nullResult, '/', true));
		Test_assert(test, "cutAfterString NULL result", !CharString_cutAfterString(&nullResult, &src, true));
		Test_assert(test, "cutBeforeString NULL result", !CharString_cutBeforeString(&nullResult, &src, true));

		result = Test_countCutOwned(ownedBuf, "KEEP");

		Test_assert(test, "cutAfter owned result", !CharString_cutAfter(&ownedResult, '/', true));
		Test_assert(test, "cutBefore owned result", !CharString_cutBefore(&ownedResult, '/', true));
		Test_assert(test, "cutAfterString owned result", !CharString_cutAfterString(&ownedResult, &src, true));
		Test_assert(test, "cutBeforeString owned result", !CharString_cutBeforeString(&ownedResult, &src, true));
		Test_assert(test, "owned results untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq);
	}

	//An absent char leaves the result untouched, for both isFirst values

	{
		const CharString src = CharString_createRefCStrConst("a/b/c");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;
		const CharStringCut cut = { &src, EStringCase_Sensitive, &result };

		Test_assert(test, "cutAfter absent first", !CharString_cutAfter(&cut, 'z', true));
		Test_assert(
			test, "cutAfter absent first untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		Test_assert(test, "cutAfter absent last", !CharString_cutAfter(&cut, 'z', false));
		Test_assert(
			test, "cutAfter absent last untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		Test_assert(test, "cutBefore absent first", !CharString_cutBefore(&cut, 'z', true));
		Test_assert(
			test, "cutBefore absent first untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		Test_assert(test, "cutBefore absent last", !CharString_cutBefore(&cut, 'z', false));
		Test_assert(
			test, "cutBefore absent last untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);
	}

	//The char at position 0 cuts after to an empty result and cuts before to the rest; the
	// char at the last position cuts after to the rest

	{
		const CharString atStart = CharString_createRefCStrConst("/a/b");
		const CharString atEnd = CharString_createRefCStrConst("a/b/");
		const CharString ab = CharString_createRefCStrConst("a/b");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;

		const CharStringCut startCut = { &atStart, EStringCase_Sensitive, &result };
		const CharStringCut endCut = { &atEnd, EStringCase_Sensitive, &result };

		Test_assert(test, "cutAfter char at 0", CharString_cutAfter(&startCut, '/', true));
		Test_assert(test, "cutAfter char at 0 empty", CharString_isEmpty(result));
		Test_assert(test, "cutAfter char at 0 null result", result.ptr == NULL);

		Test_assert(test, "cutBefore char at 0", CharString_cutBefore(&startCut, '/', true));
		Test_assert(test, "cutBefore char at 0 content", CharString_compareSensitive(&result, &ab) == ECompareResult_Eq);

		Test_assert(test, "cutAfter char at last", CharString_cutAfter(&endCut, '/', false));
		Test_assert(
			test, "cutAfter char at last content", CharString_compareSensitive(&result, &ab) == ECompareResult_Eq
		);
	}

	//cutBefore with isFirst true cuts after the first occurrence, not the last

	{
		const CharString src = CharString_createRefCStrConst("a/b/c");
		const CharString bc = CharString_createRefCStrConst("b/c");
		CharString result = CharString_createRefCStrConst("KEEP");
		const CharStringCut cut = { &src, EStringCase_Sensitive, &result };

		Test_assert(test, "cutBefore first", CharString_cutBefore(&cut, '/', true));
		Test_assert(test, "cutBefore first content", CharString_compareSensitive(&result, &bc) == ECompareResult_Eq);
	}

	//Insensitive and insensitiveAscii char rows: A-Z folds, nothing past it

	{
		const CharString src = CharString_createRefCStrConst("aXbXc");
		const CharString a = CharString_createRefCStrConst("a");
		const CharString c = CharString_createRefCStrConst("c");
		const CharString bXc = CharString_createRefCStrConst("bXc");
		CharString result = CharString_createRefCStrConst("KEEP");
		const CharStringCut insensCut = { &src, EStringCase_Insensitive, &result };
		const CharStringCut asciiCut = { &src, EStringCase_InsensitiveAscii, &result };

		Test_assert(test, "cutAfter insensitive", CharString_cutAfter(&insensCut, 'x', true));
		Test_assert(test, "cutAfter insensitive content", CharString_compareSensitive(&result, &a) == ECompareResult_Eq);

		Test_assert(test, "cutAfter insensitiveAscii", CharString_cutAfter(&asciiCut, 'x', true));
		Test_assert(
			test, "cutAfter insensitiveAscii content", CharString_compareSensitive(&result, &a) == ECompareResult_Eq
		);

		Test_assert(test, "cutBefore insensitive", CharString_cutBefore(&insensCut, 'x', false));
		Test_assert(test, "cutBefore insensitive content", CharString_compareSensitive(&result, &c) == ECompareResult_Eq);

		Test_assert(test, "cutBefore insensitiveAscii", CharString_cutBefore(&asciiCut, 'x', false));
		Test_assert(
			test, "cutBefore insensitiveAscii content", CharString_compareSensitive(&result, &c) == ECompareResult_Eq
		);

		Test_assert(test, "cutBefore insensitive first", CharString_cutBefore(&insensCut, 'x', true));
		Test_assert(
			test, "cutBefore insensitive first content", CharString_compareSensitive(&result, &bXc) == ECompareResult_Eq
		);

		Test_assert(test, "cutBefore insensitiveAscii first", CharString_cutBefore(&asciiCut, 'x', true));
		Test_assert(
			test, "cutBefore insensitiveAscii first content",
			CharString_compareSensitive(&result, &bXc) == ECompareResult_Eq
		);
	}

	//A char does not fold past ASCII: the Kelvin sign is not a k at the byte level

	{
		const CharString src = CharString_createRefCStrConst("a\xE2\x84\xAA" "b");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;
		const CharStringCut insensCut = { &src, EStringCase_Insensitive, &result };

		Test_assert(test, "cutAfter char does not fold past ascii", !CharString_cutAfter(&insensCut, 'k', true));
		Test_assert(test, "cutAfter no fold untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq);
	}

	//An empty needle makes the string cut functions fail without touching the result

	{
		const CharString src = CharString_createRefCStrConst("a/b/c");
		const CharString empty = CharString_createRefCStrConst("");
		const CharString keep = CharString_createRefCStrConst("KEEP");
		CharString result = keep;
		const CharStringCut cut = { &src, EStringCase_Sensitive, &result };

		Test_assert(test, "cutAfterString empty needle", !CharString_cutAfterString(&cut, &empty, true));
		Test_assert(
			test, "cutAfterString empty untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);

		Test_assert(test, "cutBeforeString empty needle", !CharString_cutBeforeString(&cut, &empty, true));
		Test_assert(
			test, "cutBeforeString empty untouched", CharString_compareSensitive(&result, &keep) == ECompareResult_Eq
		);
	}
}
