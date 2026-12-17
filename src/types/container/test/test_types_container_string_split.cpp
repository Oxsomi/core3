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
#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
}}

OXC_BIND_LIST_UNDERLYING(ListCharString, ListCharString_freeUnderlying(&l, &a))

using namespace oxc;
using namespace oxc::c;

typedef struct SplitCase {
	const C8 *section;
	const C8 *in;
	const C8 *sep;
	const C8 *expected[4];
	U64 expectedCount;
	EStringCase casing;
} SplitCase;

static void Test_splitCheck(Test *t, const SplitCase &row, Bool byString) {

	const StringView input(row.in), sep(row.sep);
	List<ListCharString> parts(*t->alloc);
	const CharStringSplit split = { .s = &input.handle(), .allocator = t->alloc, .result = &parts.handle() };

	const Bool ok = byString ?
		CharString_splitString(&split, &sep.handle(), row.casing, &t->err) :
		CharString_split(&split, row.sep[0], row.casing, &t->err);

	Bool match = ok && parts.size() == row.expectedCount;

	for(U64 i = 0; match && i < parts.size(); ++i)
		match = StringView(parts[i]) == row.expected[i];

	Test_assert(t, row.section, match);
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

	for(const auto &row : rows)
		Test_splitCheck(t, row, false);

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

	for(const auto &row : stringRows)
		Test_splitCheck(t, row, true);
}

static void Test_splitRefsCase(
	Test *t,
	const C8 *name,
	const CharString *source,
	const CharString *sep,
	Bool byString,
	U64 secondOff,
	Bool isOwned
) {

	List<ListCharString> parts(*t->alloc);
	const CharStringSplit split = { .s = source, .allocator = t->alloc, .result = &parts.handle() };

	const Bool ok = byString ?
		CharString_splitString(&split, sep, EStringCase_Sensitive, &t->err) :
		CharString_split(&split, sep->ptr[0], EStringCase_Sensitive, &t->err);

	const Bool pointers = parts.size() == 2 && parts[0].ptr == source->ptr &&
		parts[1].ptr == source->ptr + secondOff;

	const Bool flags = pointers && (isOwned ?
		CharString_isRef(parts[0]) && !CharString_isConstRef(parts[0]) &&
			CharString_isRef(parts[1]) && !CharString_isConstRef(parts[1]) :
		CharString_isConstRef(parts[0]) && CharString_isConstRef(parts[1]) &&
			!CharString_isNullTerminated(parts[0]) && CharString_isNullTerminated(parts[1]));

	Test_assert(t, name, ok && pointers && flags);
}

static void Test_splitRefs(Test *t) {

	Test_setModule(t, "CharString split refs");

	const StringView comma(","), colon("::"), text("a,b"), pair("a::b");
	String copy(*t->alloc);

	Test_splitRefsCase(t, "split const", &text.handle(), &comma.handle(), false, 2, false);
	Test_splitRefsCase(t, "splitString const", &pair.handle(), &colon.handle(), true, 3, false);

	if(Test_assert(t, "split refs copy", copy.createCopy("x,y", &t->err)))
		Test_splitRefsCase(t, "split owned", &copy.handle(), &comma.handle(), false, 2, true);

	if(Test_assert(t, "splitString refs copy", copy.createCopy("x::y", &t->err)))
		Test_splitRefsCase(t, "splitString owned", &copy.handle(), &colon.handle(), true, 3, true);
}

static void Test_splitErrors(Test *t) {

	Test_setModule(t, "CharString split errors");

	const CharString s = StringView("a,b").handle();
	const CharString other = StringView(",").handle();
	List<ListCharString> parts(*t->alloc);
	Error err = Error_none();
	Bool ok = false;

	ok = CharString_split(NULL, ',', EStringCase_Sensitive, &err);
	Test_assertRefused(t, "split NULL split", ok, err, EGenericError_NullPointer, 0, 0);
	Test_assert(t, "split NULL split without Error*", !CharString_split(NULL, ',', EStringCase_Sensitive, NULL));

	const CharStringSplit noS = { .s = NULL, .allocator = t->alloc, .result = &parts.handle() };

	err = Error_none();
	ok = CharString_split(&noS, ',', EStringCase_Sensitive, &err);
	Test_assertRefused(t, "split NULL s", ok, err, EGenericError_NullPointer, 1, 0);

	const CharStringSplit noAlloc = { .s = &s, .allocator = NULL, .result = &parts.handle() };

	err = Error_none();
	ok = CharString_split(&noAlloc, ',', EStringCase_Sensitive, &err);
	Test_assertRefused(t, "split NULL allocator", ok, err, EGenericError_NullPointer, 1, 0);

	err = Error_none();
	ok = CharString_splitString(NULL, &other, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "splitString NULL split", ok, err, EGenericError_NullPointer, 0, 0);

	err = Error_none();
	ok = CharString_splitString(&noS, &other, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "splitString NULL s", ok, err, EGenericError_NullPointer, 0, 0);

	const CharStringSplit noOther = { .s = &s, .allocator = t->alloc, .result = &parts.handle() };

	err = Error_none();
	ok = CharString_splitString(&noOther, NULL, EStringCase_Sensitive, &err);
	Test_assertRefused(t, "splitString NULL other", ok, err, EGenericError_NullPointer, 1, 0);
}

static void Test_splitAllocFailure(Test *t) {

	Test_setModule(t, "CharString split allocation failure");

	const StringView s("a,b"), sep(",");
	const Bool modes[] = { false, true };

	for(Bool byString : modes) {

		FailingAllocator state;
		const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);
		List<ListCharString> parts(alloc);
		const CharStringSplit split = { .s = &s.handle(), .allocator = &alloc, .result = &parts.handle() };
		Error err = Error_none();

		const Bool ok = byString ?
			CharString_splitString(&split, &sep.handle(), EStringCase_Sensitive, &err) :
			CharString_split(&split, ',', EStringCase_Sensitive, &err);

		Test_assertOomRefused(
			t, byString ? "splitString allocation" : "split allocation", ok, err, &state, 1,
			!parts.handle().ptr && !parts.size()
		);
	}
}

extern "C" void Test_stringSplitAll(Test *t) {

	Test_splitTables(t);
	Test_splitRefs(t);
	Test_splitErrors(t);
	Test_splitAllocFailure(t);
}
