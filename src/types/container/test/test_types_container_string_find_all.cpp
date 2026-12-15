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

//types/container/test/test_types_container_string_find_all.cpp
//CharString_findAll and CharString_findAllString: hit positions, search windows, case folding and the error paths.

#include "types/container/string.hpp"
#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
	#include "types/container/string_helper.h"
	#include "types/container/list_basic_types.h"
}}

OXC_BIND_LIST(ListU64)

using namespace oxc;
using namespace oxc::c;

#define KELVIN "\xE2\x84\xAA"
#define DOTLESS_I "\xC4\xB1"

typedef struct FindAllCase {
	const C8 *name;
	const C8 *str;
	const C8 *other;
	C8 c;
	EStringCase stringCase;
	U64 off, len;
	U64 expected[6];
	U64 expectedLength;
	Bool (*fn)(const CharStringFind *, C8, EStringCase, Error *);
	Bool (*fnStr)(const CharStringFind *, const CharString *, EStringCase, Error *);
} FindAllCase;

static const FindAllCase findAllCases[] = {
	{ "window offset", "Hello World Hello", NULL, 'l', EStringCase_Sensitive, 4, 0, { 9, 14, 15 }, 3,
		CharString_findAll, NULL
	},
	{ "window offset and length", "Hello World Hello", NULL, 'l', EStringCase_Sensitive, 4, 7, { 9 }, 1,
		CharString_findAll, NULL
	},
	{ "no hit", "Hello World Hello", NULL, 'q', EStringCase_Sensitive, 0, 0, {}, 0, CharString_findAll, NULL },
	{ "off at strlen", "Hello World Hello", NULL, 'l', EStringCase_Sensitive, 17, 0, {}, 0, CharString_findAll, NULL },
	{ "exact fit", "Hello World Hello", NULL, 'l', EStringCase_Sensitive, 2, 15, { 2, 3, 9, 14, 15 }, 5,
		CharString_findAll, NULL
	},
	{ "insensitive K", "aKbk", NULL, 'k', EStringCase_Insensitive, 0, 0, { 1, 3 }, 2, CharString_findAll, NULL },
	{ "insensitive Kelvin", "a" KELVIN "k", NULL, 'k', EStringCase_Insensitive, 0, 0, { 4 }, 1, CharString_findAll, NULL },
};

static const FindAllCase findAllStringCases[] = {
	{ "hello", "Hello World Hello", "Hello", 0, EStringCase_Sensitive, 0, 0, { 0, 12 }, 2, NULL, CharString_findAllString },
	{ "hello in window", "Hello World Hello", "Hello", 0, EStringCase_Sensitive, 4, 0, { 12 }, 1, NULL,
		CharString_findAllString
	},
	{ "exact fit", "Hello World Hello", "Hello", 0, EStringCase_Sensitive, 2, 15, { 12 }, 1, NULL, CharString_findAllString },
	{ "overlapping needle", "aaaa", "aa", 0, EStringCase_Sensitive, 0, 0, { 0, 2 }, 2, NULL, CharString_findAllString },
	{ "no hit", "abc", "zzz", 0, EStringCase_Sensitive, 0, 0, {}, 0, NULL, CharString_findAllString },
	{ "needle longer than string", "abc", "abcdef", 0, EStringCase_Sensitive, 0, 0, {}, 0, NULL, CharString_findAllString },
	{ "needle longer than window", "abab", "ab", 0, EStringCase_Sensitive, 0, 1, {}, 0, NULL, CharString_findAllString },
	{ "ascii insensitive kelvin", "a" KELVIN "bkc", "k", 0, EStringCase_InsensitiveAscii, 0, 0, { 5 }, 1,
		NULL, CharString_findAllString
	},
	{ "insensitive dotless i", "a" DOTLESS_I "b", "i", 0, EStringCase_Insensitive, 0, 0, { 1 }, 1,
		NULL, CharString_findAllString
	},
	{ "ascii insensitive dotless i", "a" DOTLESS_I "b", "i", 0, EStringCase_InsensitiveAscii, 0, 0, {}, 0,
		NULL, CharString_findAllString
	},
	{ "kelvin needle", KELVIN "x" KELVIN, KELVIN, 0, EStringCase_Insensitive, 0, 0, { 0, 4 }, 2, NULL,
		CharString_findAllString
	},
	{ "match longer than needle", KELVIN KELVIN "k", "kk", 0, EStringCase_Insensitive, 0, 0, { 0 }, 1,
		NULL, CharString_findAllString
	},
};

static Bool Test_findAllPositionsEq(const ListU64 *l, const U64 *expected, U64 length) {
	return l->length == length &&
		Buffer_eq(
			Buffer_createRefConst(l->ptr, length * sizeof(U64)),
			Buffer_createRefConst(expected, length * sizeof(U64))
		);
}

static void Test_findAllRow(Test *t, const FindAllCase *row) {

	const CharString s = StringView(row->str).handle();
	const CharString other = row->other ? StringView(row->other).handle() : CharString{};
	List<ListU64> finds(*t->alloc);

	const CharStringFind find = {
		.s = &s, .alloc = t->alloc, .off = row->off, .len = row->len, .result = &finds.handle()
	};

	Bool found = false;

	if(row->fn)
		found = row->fn(&find, row->c, row->stringCase, &t->err);

	else found = row->fnStr(&find, &other, row->stringCase, &t->err);

	Test_assert(t, row->name, found && Test_findAllPositionsEq(&finds.handle(), row->expected, row->expectedLength));
}

static void Test_findAllPositions(Test *t) {
	Test_setModule(t, "CharString findAll positions");
	for(U64 i = 0; i < sizeof(findAllCases) / sizeof(findAllCases[0]); ++i)
		Test_findAllRow(t, &findAllCases[i]);
	Test_setModule(t, "CharString findAllString positions");
	for(U64 i = 0; i < sizeof(findAllStringCases) / sizeof(findAllStringCases[0]); ++i)
		Test_findAllRow(t, &findAllStringCases[i]);
}

static void Test_findAllWrappers(Test *t) {

	Test_setModule(t, "CharString findAll wrappers");

	struct FindWrapper {
		const C8 *label;
		decltype(&CharString_findAllSensitive) byChar;
		decltype(&CharString_findAllStringSensitive) byString;
		U64 expected[2];
		U64 count;
	};

	const FindWrapper rows[] = {
		{ "findAllSensitive", CharString_findAllSensitive, nullptr, { 3 }, 1 },
		{ "findAllInsensitiveAscii", CharString_findAllInsensitiveAscii, nullptr, { 1, 3 }, 2 },
		{ "findAllStringSensitive", nullptr, CharString_findAllStringSensitive, { 6 }, 1 },
		{ "findAllStringInsensitive", nullptr, CharString_findAllStringInsensitive, { 0, 6 }, 2 },
		{ "findAllStringInsensitiveAscii", nullptr, CharString_findAllStringInsensitiveAscii, { 0, 6 }, 2 }
	};

	for(const auto &row : rows) {

		const StringView s(row.byChar ? "aKbk" : "Hello hello"), needle("hello");
		List<ListU64> results(*t->alloc);
		const CharStringFind find = { .s = &s.handle(), .alloc = t->alloc, .result = &results.handle() };

		const Bool ok = row.byChar ? row.byChar(&find, 'k', &t->err) : row.byString(&find, &needle.handle(), &t->err);

		Test_assert(t, row.label, ok && Test_findAllPositionsEq(&results.handle(), row.expected, row.count));
	}
}

typedef Bool (*Test_findAllErrFn)(const CharStringFind *, C8, const CharString *, Error *);

static Bool Test_findAllErrChar(const CharStringFind *find, C8 c, const CharString *, Error *err) {
	return CharString_findAll(find, c, EStringCase_Sensitive, err);
}

static Bool Test_findAllErrString(const CharStringFind *find, C8, const CharString *other, Error *err) {
	return CharString_findAllString(find, other, EStringCase_Sensitive, err);
}

static void Test_findAllErrorsCommon(Test *t, const C8 *module, Test_findAllErrFn run) {

	Test_setModule(t, module);

	const CharString s = StringView("Hello World Hello").handle();
	const CharString empty = StringView("").handle();
	const CharString needle = StringView("Hello").handle();
	List<ListU64> finds(*t->alloc);
	Error error = Error_none();
	Bool ok = false;
	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds.handle() };

	ok = run(NULL, 'l', &empty, &error);
	Test_assertRefused(t, "null find", ok, error, EGenericError_NullPointer, 0, 0);
	Test_assert(t, "null find without error pointer", !run(NULL, 'l', &empty, NULL));

	const CharStringFind noResult = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = NULL };
	error = Error_none();
	ok = run(&noResult, 'l', &empty, &error);
	Test_assertRefused(t, "null result", ok, error, EGenericError_NullPointer, 0, 0);

	if(!Test_assert(t, "busy result setup", finds.pushBack(7, &t->err)))
		return;

	error = Error_none();
	ok = run(&find, 'l', &empty, &error);
	Test_assertRefused(t, "busy result", ok, error, EGenericError_InvalidParameter, 6, 0);
	Test_assert(t, "busy result untouched", finds.size() == 1 && finds[0] == 7);
	finds = List<ListU64>(*t->alloc);

	const CharStringFind pastEnd = { .s = &s, .alloc = t->alloc, .off = 18, .len = 0, .result = &finds.handle() };
	error = Error_none();
	ok = run(&pastEnd, 'l', &needle, &error);
	Test_assertRefused(t, "off past end", ok, error, EGenericError_InvalidParameter, 4, 0);

	const CharStringFind lenOneTooMany = { .s = &s, .alloc = t->alloc, .off = 2, .len = 16, .result = &finds.handle() };
	error = Error_none();
	ok = run(&lenOneTooMany, 'l', &needle, &error);
	Test_assertRefused(t, "len limit plus one", ok, error, EGenericError_InvalidParameter, 4, 0);
}

static void Test_findAllErrors(Test *t) {
	Test_findAllErrorsCommon(t, "CharString findAll errors", Test_findAllErrChar);
}

static void Test_findAllStringErrors(Test *t) {

	Test_findAllErrorsCommon(t, "CharString findAllString errors", Test_findAllErrString);

	const CharString s = StringView("Hello World Hello").handle();
	const CharString empty = StringView("").handle();
	List<ListU64> finds(*t->alloc);
	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds.handle() };
	Error error = Error_none();
	Bool ok = false;

	ok = CharString_findAllString(&find, &empty, EStringCase_Sensitive, &error);
	Test_assertRefused(t, "empty other", ok, error, EGenericError_InvalidParameter, 1, 0);
	error = Error_none();
	ok = CharString_findAllString(&find, NULL, EStringCase_Sensitive, &error);
	Test_assertRefused(t, "null other", ok, error, EGenericError_InvalidParameter, 1, 0);
}

static void Test_findAllFailures(Test *t) {

	Test_setModule(t, "CharString findAll allocation failure");

	const CharString s = StringView("Hello World Hello").handle();
	const CharString other = StringView("Hello").handle();
	const CharString many = StringView("llllllllllllllllllllllllllllllllllllllll").handle();
	const CharString pairs = StringView(
		"abababababababababababababababababababababababababababababababababababababababab"
	).handle();

	const CharString needle = StringView("ab").handle();
	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);
	List<ListU64> finds(alloc);
	Error error = Error_none();
	const CharStringFind find = { .s = &s, .alloc = &alloc, .off = 0, .len = 0, .result = &finds.handle() };

	Bool ok = CharString_findAll(&find, 'l', EStringCase_Sensitive, &error);
	Test_assertOomRefused(t, "findAll reserve fails", ok, error, &state, 1, !finds.handle().ptr && !finds.size());

	state.calls = 0;
	error = Error_none();
	ok = CharString_findAllString(&find, &other, EStringCase_Sensitive, &error);
	Test_assertOomRefused(t, "findAllString reserve fails", ok, error, &state, 1, !finds.handle().ptr && !finds.size());

	const CharStringFind manyFind = { .s = &many, .alloc = &alloc, .off = 0, .len = 0, .result = &finds.handle() };
	state.calls = 0;
	state.failAt = 2;
	error = Error_none();
	ok = CharString_findAll(&manyFind, 'l', EStringCase_Sensitive, &error);
	Test_assertOomRefused(t, "findAll growth fails", ok, error, &state, 2, !finds.handle().ptr && !finds.size());

	const CharStringFind pairsFind = { .s = &pairs, .alloc = &alloc, .off = 0, .len = 0, .result = &finds.handle() };
	state.calls = 0;
	state.failAt = 2;
	error = Error_none();
	ok = CharString_findAllString(&pairsFind, &needle, EStringCase_Sensitive, &error);
	Test_assertOomRefused(t, "findAllString growth fails", ok, error, &state, 2, !finds.handle().ptr && !finds.size());
}

extern "C" void Test_stringFindAll(Test *t) {

	Test_findAllPositions(t);
	Test_findAllWrappers(t);
	Test_findAllErrors(t);
	Test_findAllStringErrors(t);
	Test_findAllFailures(t);
}
