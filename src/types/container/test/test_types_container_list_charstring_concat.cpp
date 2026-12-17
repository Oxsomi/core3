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

//types/container/test/test_types_container_list_charstring_concat.cpp
//ListCharString_concat/concatString/combine/move: joined results, separators between items only, failure paths.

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

static constexpr U64 listConcatItemsMax = 8;

typedef struct ListConcatCase {
	const C8 *name;
	U64 count;
	const C8 *items[listConcatItemsMax];
	const C8 *between;
	const C8 *expected;
} ListConcatCase;

static const ListConcatCase concatCases[] = {
	{ "concat zero items", 0, { NULL }, ",", "" },
	{ "concat one item", 1, { "solo" }, ",", "solo" },
	{ "concat two items comma", 2, { "alpha", "beta" }, ",", "alpha,beta" },
	{ "concat eight items comma", 8, { "a", "b", "c", "d", "e", "f", "g", "h" }, ",", "a,b,c,d,e,f,g,h" },
	{ "concat leading empty item", 2, { "", "x" }, ",", ",x" },
	{ "concat trailing empty item", 2, { "x", "" }, ",", "x," },
	{ "concat empty items middle and ends", 5, { "", "", "a", "", "" }, ",", ",,a,," },
	{ "concat utf8 items space", 2, { "na\303\257ve", "caf\303\251" }, " ", "na\303\257ve caf\303\251" },
};

static const ListConcatCase concatStringCases[] = {
	{ "concatString zero items", 0, { NULL }, "--", "" },
	{ "concatString one item", 1, { "solo" }, "--", "solo" },
	{ "concatString two items dashdash", 2, { "a", "b" }, "--", "a--b" },
	{ "concatString empty between", 2, { "x", "y" }, "", "xy" },
	{ "concatString NULL between", 2, { "x", "y" }, NULL, "xy" },
	{ "concatString comma space with empty items", 4, { "one", "", "two", "" }, ", ", "one, , two, " },
	{ "concatString utf8 between", 2, { "x", "y" }, "\342\206\222", "x\342\206\222y" },
};

static const ListConcatCase combineCases[] = {
	{ "combine zero items", 0, { NULL }, NULL, "" },
	{ "combine three items", 3, { "a", "b", "c" }, NULL, "abc" },
};

typedef Bool (*Test_concatFn)(Test *t, const ListConcatCase *row, const ListCharStringConcat *conc);

static Bool Test_concatRun(Test *t, const ListConcatCase *row, const ListCharStringConcat *conc) {
	return ListCharString_concat(conc, row->between[0], &t->err);
}

static Bool Test_concatStringRun(Test *t, const ListConcatCase *row, const ListCharStringConcat *conc) {
	const CharString between = row->between ? StringView(row->between).handle() : CharString_createNull();
	return ListCharString_concatString(conc, row->between ? &between : NULL, &t->err);
}

static Bool Test_combineRun(Test *t, const ListConcatCase *, const ListCharStringConcat *conc) {
	return ListCharString_combine(conc, &t->err);
}

static void Test_concatRows(Test *t, const ListConcatCase *cases, U64 caseCount, const C8 *module, Test_concatFn run) {

	Test_setModule(t, module);

	for(U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		List<ListCharString> list(*t->alloc);
		String result(*t->alloc);
		const ListCharStringConcat conc = { .arr = &list.handle(), .alloc = t->alloc, .result = &result.handle() };

		if(!Test_assert(t, row->name, list.resize(row->count, &t->err)))
			continue;

		for(U64 i = 0; i < row->count; ++i)
			list[i] = StringView(row->items[i]).handle();

		const Bool ok = run(t, row, &conc);

		Test_assert(t, row->name, ok && result == row->expected &&
			(!result.data() || (result.view().nullTerminated() && result.data()[result.length()] == '\0'))
		);
	}
}

static void Test_concatFamilyErrors(Test *t) {

	Test_setModule(t, "ListCharString_concat errors");

	Error err = Error_none();
	Bool ok = false;

	ok = ListCharString_concat(NULL, ',', &err);
	Test_assertRefused(t, "concat NULL conc refused", ok, err, EGenericError_NullPointer, 0, 0);

	err = Error_none();
	ok = ListCharString_concatString(NULL, NULL, &err);
	Test_assertRefused(t, "concatString NULL conc refused", ok, err, EGenericError_NullPointer, 0, 0);

	List<ListCharString> list(*t->alloc);
	String result(*t->alloc);

	if(!Test_assert(t, "concat list", list.resize(1, &t->err)))
		return;

	list[0] = StringView("alpha").handle();

	const ListCharStringConcat noArr = { .arr = NULL, .alloc = t->alloc, .result = &result.handle() };

	err = Error_none();
	ok = ListCharString_concat(&noArr, ',', &err);
	Test_assertRefused(t, "concat NULL arr refused", ok, err, EGenericError_NullPointer, 0, 0);

	err = Error_none();
	ok = ListCharString_concatString(&noArr, NULL, &err);
	Test_assertRefused(t, "concatString NULL arr refused", ok, err, EGenericError_NullPointer, 0, 0);

	const ListCharStringConcat noAlloc = { .arr = &list.handle(), .alloc = NULL, .result = &result.handle() };

	err = Error_none();
	ok = ListCharString_concatString(&noAlloc, NULL, &err);
	Test_assertRefused(t, "NULL alloc refused", ok, err, EGenericError_NullPointer, 2, 0);

	if(!Test_assert(t, "concat filled result", result.createCopy("kept", &t->err)))
		return;

	const ListCharStringConcat conc = { .arr = &list.handle(), .alloc = t->alloc, .result = &result.handle() };

	err = Error_none();
	ok = ListCharString_concatString(&conc, NULL, &err);
	Test_assertRefused(t, "nonempty result refused", ok, err, EGenericError_InvalidOperation, 0, 0);
	Test_assert(t, "nonempty result untouched", result == "kept");

	result = String(*t->alloc);
	Test_assert(t, "concat NULL Error accepted", ListCharString_concat(&conc, ',', NULL));
}

static void Test_concatFailingAlloc(Test *t) {

	Test_setModule(t, "ListCharString_concat allocation failure");

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);

	List<ListCharString> list(*t->alloc);
	String result(alloc);

	if(!Test_assert(t, "concat allocation test list", list.resize(2, &t->err)))
		return;

	list[0] = StringView("alpha").handle();
	list[1] = StringView("beta").handle();

	const ListCharStringConcat conc = { .arr = &list.handle(), .alloc = &alloc, .result = &result.handle() };
	Error err = Error_none();

	Bool ok = ListCharString_concat(&conc, ',', &err);
	Test_assertOomRefused(
		t,
		"concat fails when the result allocation fails",
		ok,
		err,
		&state,
		1,
		!result.data() && !result.length()
	);

	state.calls = 0;
	err = Error_none();

	const CharString between = StringView("--").handle();

	ok = ListCharString_concatString(&conc, &between, &err);
	Test_assertOomRefused(
		t,
		"concatString fails when the result allocation fails",
		ok,
		err,
		&state,
		1,
		!result.data() && !result.length()
	);
}

static void Test_moveRows(Test *t) {

	Test_setModule(t, "ListCharString_move");

	String ownedItem(*t->alloc);

	if(!Test_assert(t, "move source", ownedItem.createCopy("owned", &t->err)))
		return;

	List<ListCharString> src(*t->alloc);
	List<ListCharString> dst(*t->alloc);

	if(!Test_assert(t, "move source list", src.resize(2, &t->err)))
		return;

	src[0] = StringView("ref").handle();
	const C8 *ownedPtr = ownedItem.data();
	src[1] = ownedItem.steal();

	Bool ok = ListCharString_move(&src.handle(), t->alloc, &dst.handle(), &t->err);

	if(!Test_assert(t, "move succeeds with the expected items", ok && dst.size() == 2 &&
		CharString_equalsCStringSensitive(&dst[0], "ref") &&
		CharString_equalsCStringSensitive(&dst[1], "owned")
	))
		return;

	Test_assert(t, "move copies the ref item into owned memory", !CharString_isRef(dst[0]));
	Test_assert(t, "move moves the owned item pointer", dst[1].ptr == ownedPtr);
	Test_assert(t, "move empties src", !src.handle().ptr && !src.size());
}

static void Test_moveErrors(Test *t) {

	Test_setModule(t, "ListCharString_move errors");

	Error err = Error_none();
	Bool ok = false;
	List<ListCharString> dst(*t->alloc);

	ok = ListCharString_move(NULL, t->alloc, &dst.handle(), &err);
	Test_assertRefused(t, "NULL src refused", ok, err, EGenericError_NullPointer, 0, 0);

	Test_assert(t, "NULL src refused without Error", !ListCharString_move(NULL, t->alloc, &dst.handle(), NULL));

	List<ListCharString> src(*t->alloc);

	if(!Test_assert(t, "move refusal list", src.resize(1, &t->err)))
		return;

	src[0] = StringView("alpha").handle();

	err = Error_none();
	ok = ListCharString_move(&src.handle(), t->alloc, NULL, &err);
	Test_assertRefused(t, "NULL dst refused", ok, err, EGenericError_NullPointer, 2, 0);

	List<ListCharString> filled(*t->alloc);

	if(!Test_assert(t, "move destination list", filled.resize(1, &t->err)))
		return;

	filled[0] = StringView("kept").handle();

	err = Error_none();
	ok = ListCharString_move(&src.handle(), t->alloc, &filled.handle(), &err);
	Test_assertRefused(t, "nonempty dst refused", ok, err, EGenericError_InvalidParameter, 2, 0);
	Test_assert(t, "nonempty dst untouched",
		filled.size() == 1 && CharString_equalsCStringSensitive(&filled[0], "kept")
	);
}

static void Test_moveFailingAlloc(Test *t) {

	Test_setModule(t, "ListCharString_move allocation failure");

	List<ListCharString> src(*t->alloc);

	if(!Test_assert(t, "move allocation test list", src.resize(2, &t->err)))
		return;

	src[0] = StringView("alpha").handle();
	src[1] = StringView("beta").handle();

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);

	List<ListCharString> dst(alloc);
	Error err = Error_none();

	Bool ok = ListCharString_move(&src.handle(), &alloc, &dst.handle(), &err);
	Test_assertOomRefused(
		t,
		"move fails when the first allocation fails",
		ok,
		err,
		&state,
		1,
		!dst.handle().ptr && !dst.size() && src.size() == 2 &&
			CharString_equalsCStringSensitive(&src[0], "alpha") &&
			CharString_equalsCStringSensitive(&src[1], "beta")
	);
}

extern "C" void Test_listCharStringConcat(Test *t) {

	Test_concatRows(t, concatCases, sizeof(concatCases) / sizeof(concatCases[0]), "ListCharString_concat", Test_concatRun);
	Test_concatRows(
		t, concatStringCases, sizeof(concatStringCases) / sizeof(concatStringCases[0]),
		"ListCharString_concatString", Test_concatStringRun
	);

	Test_concatRows(t, combineCases, sizeof(combineCases) / sizeof(combineCases[0]), "ListCharString_combine", Test_combineRun);

	Test_concatFamilyErrors(t);
	Test_concatFailingAlloc(t);
	Test_moveRows(t);
	Test_moveErrors(t);
	Test_moveFailingAlloc(t);
}
