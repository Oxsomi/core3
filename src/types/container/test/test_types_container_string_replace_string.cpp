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

//types/container/test/test_types_container_string_replace_string.cpp
//CharString_replaceString / CharString_replaceAllString: one row per distinct path, refusals and allocation failure.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/string_helper.h"
}}

using namespace oxc::c;

//UTF-8 is spelled out as bytes; U+212A Kelvin sign is 3 of them and folds to the 1 byte k.
#define KELVIN "\xE2\x84\xAA"

static Bool Test_strEq(CharString a, const C8 *b) {
	const CharString bs = CharString_createRefCStrConst(b);
	return CharString_equalsStringSensitive(&a, &bs);
}

typedef struct ReplaceRow {
	const C8 *name;
	const C8 *hay;
	const C8 *needle;
	const C8 *repl;
	Bool isFirst;      //for replaceString; true = first, false = last
	Bool isAll;        //true = replaceAllString, false = replaceString
	EStringCase mode;  //Sensitive, InsensitiveAscii or Insensitive
	U64 off;           //window start in bytes; 0 = from the start
	U64 len;           //window length in bytes; 0 = to the end of the string
	const C8 *expected;
} ReplaceRow;

static const ReplaceRow rows[] = {
	//replaceString: no match leaves the haystack untouched
	{ "replaceString_first_absent", "abc", "z", "Q", true, false, EStringCase_Sensitive, 0, 0, "abc" },
	//replaceString first match: the replacement is shorter, equal and longer than the needle
	{ "replaceString_first_shorter", "hello world hello", "hello", "H", true, false,
		EStringCase_Sensitive, 0, 0, "H world hello" },
	{ "replaceString_first_equal", "abc", "b", "X", true, false, EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_first_longer", "abc", "b", "XYZ", true, false, EStringCase_Sensitive, 0, 0, "aXYZc" },
	//replaceString last match: the final occurrence is the one replaced
	{ "replaceString_last_shorter", "hello world hello", "hello", "H", false, false,
		EStringCase_Sensitive, 0, 0, "hello world H" },
	//replaceAllString: no match, then a same-size, a shrinking and a growing replacement over several matches
	{ "replaceAll_absent", "abc", "z", "Q", false, true, EStringCase_Sensitive, 0, 0, "abc" },
	{ "replaceAll_equal_multi", "aXbXc", "X", "Y", false, true, EStringCase_Sensitive, 0, 0, "aYbYc" },
	{ "replaceAll_multi_shrink", "aXXXbXXXc", "XXX", "X", false, true, EStringCase_Sensitive, 0, 0, "aXbXc" },
	{ "replaceAll_multi_grow", "aXbXc", "X", "ZZ", false, true, EStringCase_Sensitive, 0, 0, "aZZbZZc" },
	//A replacement that contains the needle is not re-scanned
	{ "replaceAll_selfneed", "ab", "ab", "abab", false, true, EStringCase_Sensitive, 0, 0, "abab" },
	//Case: Sensitive leaves case alone, InsensitiveAscii folds ASCII
	{ "replaceAll_sensitive_case", "Hello hello HELLO", "hello", "X", false, true,
		EStringCase_Sensitive, 0, 0, "Hello X HELLO" },
	{ "replaceAll_insensitive_ascii", "Hello hello HELLO", "hello", "X", false, true,
		EStringCase_InsensitiveAscii, 0, 0, "X X X" },
	//Window: only a match fully inside [off, off + len) is replaced
	{ "replaceString_window_first", "aXbXcX", "X", "Y", true, false, EStringCase_Sensitive, 3, 3, "aXbYcX" },
	{ "replaceAll_window_partial", "aXbXcX", "X", "Y", false, true, EStringCase_Sensitive, 2, 2, "aXbYcX" },
	//Insensitive inside [1, 7): KELVIN@1 and k@4 are replaced, KELVIN@5 ends past the window's edge
	{ "replaceAll_insensitive_window_off", "x" KELVIN "k" KELVIN, "k", "z", false, true,
		EStringCase_Insensitive, 1, 6, "xzz" KELVIN },
};

static void Test_replaceString_rows(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString rows");

	const U64 nRows = sizeof(rows) / sizeof(rows[0]);

	for (U64 i = 0; i < nRows; ++i) {

		const ReplaceRow *r = &rows[i];

		CharString s = CharString_createNull();
		const CharString needle = CharString_createRefCStrConst(r->needle);

		const CharString repl = CharString_createRefCStrConst(r->repl);

		const Bool ok = CharString_createCopy(CharString_createRefCStrConst(r->hay), t->alloc, &s, &t->err);

		if (!ok) {
			Test_assert(t, r->name, false);
			continue;
		}

		const CharStringReplace2 replace = { &s, &needle, &repl, t->alloc, r->off, r->len };

		Bool result;

		if (r->isAll)
			result = CharString_replaceAllString(&replace, r->mode, &t->err);
		else
			result = CharString_replaceString(&replace, r->isFirst, r->mode, &t->err);

		Test_assert(t, r->name, result && Test_strEq(s, r->expected) && CharString_isNullTerminated(s));

		CharString_free(&s, t->alloc);

	}
}

static void Test_replaceString_constRef(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString const ref");

	//A const ref destination must be refused with a ConstData error, for both functions. The error is captured
	// and reset right after the call, since the framework counts an assert while an error is set as a failure.

	const CharString needle = CharString_createRefCStrConst("world");
	const CharString repl = CharString_createRefCStrConst("there");

	CharString s = CharString_createRefCStrConst("hello world");
	const CharStringReplace2 replace = { &s, &needle, &repl, t->alloc, 0, 0 };

	const Bool refused = !CharString_replaceString(&replace, true, EStringCase_Sensitive, &t->err);
	const Bool constData = t->err.genericError == EGenericError_ConstData;

	t->err = Error_none();

	Test_assert(t, "replaceString const ref rejected with ConstData", refused && constData);
	Test_assert(t, "const ref unchanged", Test_strEq(s, "hello world"));

	const Bool refusedAll = !CharString_replaceAllString(&replace, EStringCase_Sensitive, &t->err);
	const Bool constDataAll = t->err.genericError == EGenericError_ConstData;

	t->err = Error_none();

	Test_assert(t, "replaceAllString const ref rejected with ConstData", refusedAll && constDataAll);
	Test_assert(t, "const ref still unchanged", Test_strEq(s, "hello world"));

	//With e_rr NULL the call must still refuse, without dereferencing it
	Test_assert(t, "replaceString const ref e_rr NULL",
		!CharString_replaceString(&replace, true, EStringCase_Sensitive, NULL)
	);
}

//One NULL argument shape, for both functions: the call must be refused with a NullPointer error. The error is
// captured and reset right after the call, since the framework counts an assert while an error is set as a failure.

static void Test_replaceString_nullArgs(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString NULL arguments");

	CharString s = CharString_createNull();

	Test_assert(t, "haystack created",
		CharString_createCopy(CharString_createRefCStrConst("aXbXc"), t->alloc, &s, &t->err)
	);

	const CharString repl = CharString_createRefCStrConst("Y");
	const CharStringReplace2 nullSearch = { &s, NULL, &repl, t->alloc, 0, 0 };

	const Bool refusedFirst = !CharString_replaceString(&nullSearch, true, EStringCase_Sensitive, &t->err);
	const Bool nullPointerFirst = t->err.genericError == EGenericError_NullPointer;

	t->err = Error_none();

	Test_assert(t, "replaceString NULL search refused with NullPointer", refusedFirst && nullPointerFirst);

	const Bool refusedAll = !CharString_replaceAllString(&nullSearch, EStringCase_Sensitive, &t->err);
	const Bool nullPointerAll = t->err.genericError == EGenericError_NullPointer;

	t->err = Error_none();

	Test_assert(t, "replaceAllString NULL search refused with NullPointer", refusedAll && nullPointerAll);

	Test_assert(t, "haystack unchanged", Test_strEq(s, "aXbXc"));

	CharString_free(&s, t->alloc);
}

//Same pattern as the failing allocator in test_types_container_string.c; each test file is its own translation
// unit, so the static helper there cannot be linked from here

typedef struct StringFailAllocator {
	const Allocator *alloc;
	U64 failAt, calls, live;
} StringFailAllocator;

//C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function type
extern "C" {
	static Bool StringFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

		Bool s_uccess = true;
		StringFailAllocator *state = (StringFailAllocator*) allocator;

		if(++state->calls == state->failAt)
			retError(clean, Error_outOfMemory(0, "StringFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void StringFail_free(void *allocator, Buffer buffer) {

		StringFailAllocator *state = (StringFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

//One failing-allocation row: the haystack is made through the normal allocator, then the replace call runs
// through the failing one, which fails the allocation numbered failAt.
static void Test_replaceFail(
	Test *t, const C8 *name, const C8 *hay, const C8 *search, const C8 *repl,
	Bool isFirst, Bool isAll, EStringCase mode, U64 failAt
) {

	StringFailAllocator state = { .alloc = t->alloc, .failAt = failAt };
	const Allocator alloc = { .ptr = &state, .alloc = StringFail_alloc, .free = StringFail_free };

	CharString s = CharString_createNull();

	Test_assert(t, "fail-alloc haystack created",
		CharString_createCopy(CharString_createRefCStrConst(hay), t->alloc, &s, &t->err)
	);

	const CharString searchS = CharString_createRefCStrConst(search);
	const CharString replS = CharString_createRefCStrConst(repl);
	const CharStringReplace2 replace = { &s, &searchS, &replS, &alloc, 0, 0 };

	Bool result;

	if (isAll)
		result = CharString_replaceAllString(&replace, mode, &t->err);
	else
		result = CharString_replaceString(&replace, isFirst, mode, &t->err);

	const Bool oom = t->err.genericError == EGenericError_OutOfMemory;

	t->err = Error_none();

	Test_assert(t, name, !result && oom);
	Test_assert(t, name, state.calls == failAt);
	Test_assert(t, name, Test_strEq(s, hay));
	Test_assert(t, name, !state.live);

	CharString_free(&s, t->alloc);
}

static void Test_replaceString_failAlloc(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString allocation failure");

	//Growing replaceString: the grow resize is the first allocation, so it is the one that fails.
	Test_replaceFail(t, "grow replaceString fails", "ab", "b", "YY", true, false, EStringCase_Sensitive, 1);

	//Growing replaceAllString: the find list is allocation 1, the grow resize is allocation 2.
	Test_replaceFail(t, "grow replaceAllString fails", "ab", "b", "YY", false, true, EStringCase_Sensitive, 2);

	//Rebuild path: the Insensitive fold makes the matches differ in length (U+212A is 3 bytes, k is 1), so the
	// result is built anew; the find list is allocation 1 and the reserve of the rebuilt string is allocation 2.
	Test_replaceFail(t, "rebuild fails", "a" KELVIN "bkc", "k", "--", false, true, EStringCase_Insensitive, 2);
}

extern "C" void Test_stringReplaceString(Test *t) {
	Test_replaceString_rows(t);
	Test_replaceString_constRef(t);
	Test_replaceString_nullArgs(t);
	Test_replaceString_failAlloc(t);
}
