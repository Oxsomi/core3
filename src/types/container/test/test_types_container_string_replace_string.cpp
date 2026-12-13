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
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
	#include "types/container/string_helper.h"
}}

using namespace oxc::c;

#define KELVIN "\xE2\x84\xAA"

typedef struct ReplaceRow {
	const C8 *name;
	const C8 *hay;
	const C8 *needle;
	const C8 *repl;
	Bool isFirst;
	Bool isAll;
	EStringCase mode;
	U64 off;
	U64 len;
	const C8 *expected;
	U64 failAt;
} ReplaceRow;

static const ReplaceRow replaceRows[] = {
	{ "first absent", "abc", "z", "Q", true, false, EStringCase_Sensitive, 0, 0, "abc" },
	{ "first shorter", "hello world hello", "hello", "H", true, false, EStringCase_Sensitive, 0, 0, "H world hello" },
	{ "first equal", "abc", "b", "X", true, false, EStringCase_Sensitive, 0, 0, "aXc" },
	{ "first longer", "abc", "b", "XYZ", true, false, EStringCase_Sensitive, 0, 0, "aXYZc" },
	{ "last shorter", "hello world hello", "hello", "H", false, false, EStringCase_Sensitive, 0, 0, "hello world H" },
	{ "all absent", "abc", "z", "Q", false, true, EStringCase_Sensitive, 0, 0, "abc" },
	{ "all same size", "aXbXc", "X", "Y", false, true, EStringCase_Sensitive, 0, 0, "aYbYc" },
	{ "all shrink", "aXXXbXXXc", "XXX", "X", false, true, EStringCase_Sensitive, 0, 0, "aXbXc" },
	{ "all grow", "aXbXc", "X", "ZZ", false, true, EStringCase_Sensitive, 0, 0, "aZZbZZc" },
	{ "replacement contains needle", "ab", "ab", "abab", false, true, EStringCase_Sensitive, 0, 0, "abab" },
	{ "sensitive case", "Hello hello HELLO", "hello", "X", false, true, EStringCase_Sensitive, 0, 0, "Hello X HELLO" },
	{ "insensitive ascii", "Hello hello HELLO", "hello", "X", false, true, EStringCase_InsensitiveAscii, 0, 0, "X X X" },
	{ "window first", "aXbXcX", "X", "Y", true, false, EStringCase_Sensitive, 3, 3, "aXbYcX" },
	{ "window partial", "aXbXcX", "X", "Y", false, true, EStringCase_Sensitive, 2, 2, "aXbYcX" },
	{ "insensitive window", "x" KELVIN "k" KELVIN, "k", "z", false, true, EStringCase_Insensitive, 1, 6, "xzz" KELVIN },
};

static Bool Test_replaceRun(
	const CharStringReplace2 *replace, Bool isFirst, Bool isAll, EStringCase mode, Error *err
) {

	if(isAll)
		return CharString_replaceAllString(replace, mode, err);

	else return CharString_replaceString(replace, isFirst, mode, err);
}

static void Test_replaceStringRows(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString rows");

	const U64 nRows = sizeof(replaceRows) / sizeof(replaceRows[0]);

	for(U64 i = 0; i < nRows; ++i) {

		const ReplaceRow *r = &replaceRows[i];

		CharString s = CharString_createNull();
		const CharString needle = CharString_createRefCStrConst(r->needle);
		const CharString repl = CharString_createRefCStrConst(r->repl);

		const Bool ok = CharString_createCopy(CharString_createRefCStrConst(r->hay), t->alloc, &s, &t->err);

		if(!ok) {
			Test_assert(t, r->name, false);
			continue;
		}

		const CharStringReplace2 replace = {
			.s = &s, .search = &needle, .replace = &repl, .allocator = t->alloc, .off = r->off, .len = r->len
		};

		const Bool result = Test_replaceRun(&replace, r->isFirst, r->isAll, r->mode, &t->err);

		Test_assert(t, r->name, result && CharString_equalsCStringSensitive(&s, r->expected) && CharString_isNullTerminated(s));

		CharString_free(&s, t->alloc);
	}
}

static void Test_replaceStringConstRef(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString const ref");

	const CharString needle = CharString_createRefCStrConst("world");
	const CharString repl = CharString_createRefCStrConst("there");

	CharString s = CharString_createRefCStrConst("hello world");

	const CharStringReplace2 replace = {
		.s = &s, .search = &needle, .replace = &repl, .allocator = t->alloc, .off = 0, .len = 0
	};

	Error err = Error_none();
	Bool ok = false;

	ok = CharString_replaceString(&replace, true, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "replaceString const ref", ok, err, EGenericError_ConstData, 0, 0);
	Test_assert(t, "const ref unchanged", CharString_equalsCStringSensitive(&s, "hello world"));

	err = Error_none();
	ok = CharString_replaceAllString(&replace, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "replaceAllString const ref", ok, err, EGenericError_ConstData, 0, 0);
	Test_assert(t, "const ref still unchanged", CharString_equalsCStringSensitive(&s, "hello world"));

	Test_assert(t, "replaceString const ref e_rr NULL", !CharString_replaceString(&replace, true, EStringCase_Sensitive, NULL));
}

static void Test_replaceStringNullArgs(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString NULL arguments");

	CharString s = CharString_createNull();

	Test_assert(t, "haystack created", CharString_createCopy(CharString_createRefCStrConst("aXbXc"), t->alloc, &s, &t->err));

	const CharString repl = CharString_createRefCStrConst("Y");

	const CharStringReplace2 nullSearch = {
		.s = &s, .search = NULL, .replace = &repl, .allocator = t->alloc, .off = 0, .len = 0
	};

	Error err = Error_none();
	Bool ok = false;

	ok = CharString_replaceString(&nullSearch, true, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "replaceString NULL search", ok, err, EGenericError_NullPointer, 0, 0);
	err = Error_none();
	ok = CharString_replaceAllString(&nullSearch, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "replaceAllString NULL search", ok, err, EGenericError_NullPointer, 0, 0);
	Test_assert(t, "haystack unchanged", CharString_equalsCStringSensitive(&s, "aXbXc"));

	CharString_free(&s, t->alloc);
}

static const ReplaceRow replaceFailRows[] = {
	{ "grow replaceString fails", "ab", "b", "YY", true, false, EStringCase_Sensitive, 0, 0, NULL, 1 },
	{ "grow replaceAllString fails", "ab", "b", "YY", false, true, EStringCase_Sensitive, 0, 0, NULL, 2 },
	{ "rebuild fails", "a" KELVIN "bkc", "k", "--", false, true, EStringCase_Insensitive, 0, 0, NULL, 2 },
};

static void Test_replaceStringFailAlloc(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString allocation failure");

	for(U64 i = 0; i < sizeof(replaceFailRows) / sizeof(replaceFailRows[0]); ++i) {

		const ReplaceRow *r = &replaceFailRows[i];

		FailingAllocator state;
		const Allocator alloc = FailingAllocator_create(&state, t->alloc, r->failAt);

		CharString s = CharString_createNull();
		const Bool setup = CharString_createCopy(CharString_createRefCStrConst(r->hay), t->alloc, &s, &t->err);
		const CharString searchS = CharString_createRefCStrConst(r->needle);
		const CharString replS = CharString_createRefCStrConst(r->repl);

		const CharStringReplace2 replace = {
			.s = &s, .search = &searchS, .replace = &replS, .allocator = &alloc, .off = 0, .len = 0
		};

		Error err = Error_none();

		const Bool result = Test_replaceRun(&replace, r->isFirst, r->isAll, r->mode, &err);
		const Bool hayUntouched = setup && CharString_equalsCStringSensitive(&s, r->hay);

		Test_assertOomRefused(t, r->name, result, err, &state, r->failAt, hayUntouched);

		CharString_free(&s, t->alloc);
	}
}

extern "C" void Test_stringReplaceString(Test *t) {

	Test_replaceStringRows(t);
	Test_replaceStringConstRef(t);
	Test_replaceStringNullArgs(t);
	Test_replaceStringFailAlloc(t);
}
