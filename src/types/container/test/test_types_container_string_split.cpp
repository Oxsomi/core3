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

//types/container/test/test_types_container_string_split.cpp
//CharString_split and CharString_splitString: piece tables for all three EStringCase modes, ref semantics, failure paths.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
}}

using namespace oxc::c;

typedef struct SplitCase {
	const C8 *section;
	const C8 *in;
	const C8 *sep;
	const C8 *expected[4];
	U64 expectedCount;
	EStringCase casing;
} SplitCase;

static void Test_splitCheck(Test *t, const C8 *name, Bool ok, ListCharString parts, const C8 *const *expected, U64 count) {

	Bool allMatch = ok && parts.length == count;

	for(U64 p = 0; allMatch && p < parts.length; ++p)
		allMatch = CharString_equalsCStringSensitive(&parts.ptr[p], expected[p]);

	Test_assert(t, name, allMatch);

	ListCharString_free(&parts, t->alloc);
}

static void Test_splitTables(Test *t) {

	Test_setModule(t, "CharString split tables");

	static const SplitCase rows[] = {
		{ "separator at start", ",a", ",", { "", "a" }, 2, EStringCase_Sensitive },
		{ "separator at end", "a,", ",", { "a", "" }, 2, EStringCase_Sensitive },
		{ "consecutive separators", "a,,b", ",", { "a", "", "b" }, 3, EStringCase_Sensitive },
		{ "empty string", "", ",", { "" }, 1, EStringCase_Sensitive },
		{ "all separators", ",,", ",", { "", "", "" }, 3, EStringCase_Sensitive },
		{ "X and x both match", "aXbxc", "x", { "a", "b", "c" }, 3, EStringCase_Insensitive },
		{ "folded separator at start and end", "AXa", "a", { "", "X", "" }, 3, EStringCase_Insensitive },
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitCase *row = &rows[i];
		const CharString s = CharString_createRefCStrConst(row->in);
		ListCharString parts = {};
		const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };
		const Bool ok = CharString_split(&split, row->sep[0], row->casing, &t->err);

		Test_splitCheck(t, row->section, ok, parts, row->expected, row->expectedCount);
	}

	Test_setModule(t, "CharString splitString tables");

	static const SplitCase stringRows[] = {
		{ "overlap never repeats", "aaaa", "aa", { "", "", "" }, 3, EStringCase_Sensitive },
		{ "separator longer than string", "ab", "abc", { "ab" }, 1, EStringCase_Sensitive },
		{ "separator equals string", "abc", "abc", { "", "" }, 2, EStringCase_Sensitive },
		{ "empty string", "", "ab", { "" }, 1, EStringCase_Sensitive },
		{ "separator at start and end", ",a,", ",", { "", "a", "" }, 3, EStringCase_Sensitive },
		{ "separator with space", "a, b, c", ", ", { "a", "b", "c" }, 3, EStringCase_Sensitive },
		{ "X and x both match", "AXaXB", "x", { "A", "a", "B" }, 3, EStringCase_Insensitive },
		{ "multibyte separator folds", "x\xC3\x84y", "\xC3\xA4", { "x", "y" }, 2, EStringCase_Insensitive },
		{ "ascii fold", "aKb", "k", { "a", "b" }, 2, EStringCase_InsensitiveAscii },
		{ "multibyte separator not folded", "x\xC3\x84y", "\xC3\xA4", { "x\xC3\x84y" }, 1, EStringCase_InsensitiveAscii },
	};

	for(U64 i = 0; i < sizeof(stringRows) / sizeof(stringRows[0]); ++i) {

		const SplitCase *row = &stringRows[i];
		const CharString s = CharString_createRefCStrConst(row->in);
		const CharString sep = CharString_createRefCStrConst(row->sep);
		ListCharString parts = {};
		const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };
		const Bool ok = CharString_splitString(&split, &sep, row->casing, &t->err);

		Test_splitCheck(t, row->section, ok, parts, row->expected, row->expectedCount);
	}
}

typedef Bool (*Test_splitRun)(const CharStringSplit *, const CharString *, EStringCase, Error *);

static Bool Test_splitCharRun(const CharStringSplit *split, const CharString *sep, EStringCase casing, Error *err) {
	return CharString_split(split, sep->ptr[0], casing, err);
}

static Bool Test_splitStringRun(const CharStringSplit *split, const CharString *sep, EStringCase casing, Error *err) {
	return CharString_splitString(split, sep, casing, err);
}

static void Test_splitRefsCase(
	Test *t,
	const C8 *name,
	const CharString *source,
	const CharString *sep,
	Test_splitRun run,
	U64 secondOff,
	Bool isOwned
) {

	ListCharString parts = {};
	const CharStringSplit split = { .s = source, .allocator = t->alloc, .result = &parts };

	const Bool ok = run(&split, sep, EStringCase_Sensitive, &t->err);

	const Bool pointers = parts.length == 2 && parts.ptr[0].ptr == source->ptr &&
		parts.ptr[1].ptr == source->ptr + secondOff;

	const Bool flags = isOwned ?
		parts.length == 2 && CharString_isRef(parts.ptr[0]) && !CharString_isConstRef(parts.ptr[0]) &&
			CharString_isRef(parts.ptr[1]) && !CharString_isConstRef(parts.ptr[1]) :
		parts.length == 2 && CharString_isConstRef(parts.ptr[0]) && CharString_isConstRef(parts.ptr[1]) &&
			!CharString_isNullTerminated(parts.ptr[0]) && CharString_isNullTerminated(parts.ptr[1]);

	Test_assert(t, name, ok && pointers && flags);

	ListCharString_free(&parts, t->alloc);
}

static void Test_splitRefs(Test *t) {

	Test_setModule(t, "CharString split refs");

	const CharString comma = CharString_createRefCStrConst(",");
	const CharString colon = CharString_createRefCStrConst("::");

	{
		const CharString s = CharString_createRefCStrConst("a,b");
		Test_splitRefsCase(t, "split const", &s, &comma, Test_splitCharRun, 2, false);
	}

	{
		CharString copy = CharString_createNull();
		Test_assert(t, "split refs copy",
			CharString_createCopy(CharString_createRefCStrConst("x,y"), t->alloc, &copy, &t->err)
		);

		Test_splitRefsCase(t, "split owned", &copy, &comma, Test_splitCharRun, 2, true);
		CharString_free(&copy, t->alloc);
	}

	{
		const CharString s = CharString_createRefCStrConst("a::b");
		Test_splitRefsCase(t, "splitString const", &s, &colon, Test_splitStringRun, 3, false);
	}

	{
		CharString copy = CharString_createNull();
		Test_assert(t, "splitString refs copy",
			CharString_createCopy(CharString_createRefCStrConst("x::y"), t->alloc, &copy, &t->err)
		);

		Test_splitRefsCase(t, "splitString owned", &copy, &colon, Test_splitStringRun, 3, true);
		CharString_free(&copy, t->alloc);
	}
}

static void Test_splitErrors(Test *t) {

	Test_setModule(t, "CharString split errors");

	const CharString s = CharString_createRefCStrConst("a,b");
	const CharString other = CharString_createRefCStrConst(",");
	ListCharString parts = {};
	Error err = Error_none();
	Bool ok = false;

	ok = CharString_split(NULL, ',', EStringCase_Sensitive, &err);
	Test_assertRefused(t, "split NULL split", ok, err, EGenericError_NullPointer, 0, 0);
	Test_assert(t, "split NULL split without Error*", !CharString_split(NULL, ',', EStringCase_Sensitive, NULL));

	const CharStringSplit noS = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	ok = CharString_split(&noS, ',', EStringCase_Sensitive, &err);
	Test_assertRefused(t, "split NULL s", ok, err, EGenericError_NullPointer, 1, 0);

	const CharStringSplit noAlloc = { .s = &s, .allocator = NULL, .result = &parts };

	err = Error_none();
	ok = CharString_split(&noAlloc, ',', EStringCase_Sensitive, &err);
	Test_assertRefused(t, "split NULL allocator", ok, err, EGenericError_NullPointer, 1, 0);

	err = Error_none();
	ok = CharString_splitString(NULL, &other, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "splitString NULL split", ok, err, EGenericError_NullPointer, 0, 0);

	err = Error_none();
	ok = CharString_splitString(&noS, &other, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "splitString NULL s", ok, err, EGenericError_NullPointer, 0, 0);

	const CharStringSplit noOther = { .s = &s, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	ok = CharString_splitString(&noOther, NULL, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "splitString NULL other", ok, err, EGenericError_NullPointer, 1, 0);
}

static void Test_splitAllocFailure(Test *t) {

	Test_setModule(t, "CharString split allocation failure");

	const CharString s = CharString_createRefCStrConst("a,b");
	const CharString sep = CharString_createRefCStrConst(",");

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);
	ListCharString parts = {};
	const CharStringSplit split = { .s = &s, .allocator = &alloc, .result = &parts };
	Error err = Error_none();

	const Bool ok = CharString_split(&split, ',', EStringCase_Sensitive, &err);
	Test_assertOomRefused(t, "split allocation fails", ok, err, &state, 1, !parts.ptr && !parts.length);

	FailingAllocator stringState;
	const Allocator stringAlloc = FailingAllocator_create(&stringState, t->alloc, 1);
	ListCharString stringParts = {};
	const CharStringSplit stringSplit = { .s = &s, .allocator = &stringAlloc, .result = &stringParts };
	Error stringErr = Error_none();

	const Bool stringOk = CharString_splitString(&stringSplit, &sep, EStringCase_Sensitive, &stringErr);
	Test_assertOomRefused(
		t, "splitString allocation fails", stringOk, stringErr, &stringState, 1, !stringParts.ptr && !stringParts.length
	);
}

extern "C" void Test_stringSplitAll(Test *t) {

	Test_splitTables(t);
	Test_splitRefs(t);
	Test_splitErrors(t);
	Test_splitAllocFailure(t);
}
