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

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
}}

using namespace oxc::c;

enum { LIST_CONCAT_ITEMS_MAX = 8 };

typedef struct ListConcatCase {
	const C8 *name;
	U64 count;
	const C8 *items[LIST_CONCAT_ITEMS_MAX];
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

static Bool Test_concatBuildList(Test *t, const ListConcatCase *row, ListCharString *list) {

	if(!ListCharString_create(row->count, t->alloc, list, &t->err))
		return false;

	for(U64 i = 0; i < row->count; ++i)
		list->ptrNonConst[i] = CharString_createRefCStrConst(row->items[i]);

	return true;
}

typedef Bool (*Test_concatFn)(Test *t, const ListConcatCase *row, const ListCharStringConcat *conc);

static Bool Test_concatRun(Test *t, const ListConcatCase *row, const ListCharStringConcat *conc) {
	return ListCharString_concat(conc, row->between[0], &t->err);
}

static Bool Test_concatStringRun(Test *t, const ListConcatCase *row, const ListCharStringConcat *conc) {
	const CharString between = row->between ? CharString_createRefCStrConst(row->between) : CharString_createNull();
	return ListCharString_concatString(conc, row->between ? &between : NULL, &t->err);
}

static Bool Test_combineRun(Test *t, const ListConcatCase *, const ListCharStringConcat *conc) {
	return ListCharString_combine(conc, &t->err);
}

static void Test_concatRows(Test *t, const ListConcatCase *cases, U64 caseCount, const C8 *module, Test_concatFn run) {

	Test_setModule(t, module);

	for(U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		ListCharString list = {};
		CharString result = CharString_createNull();
		const ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		const Bool ok = Test_concatBuildList(t, row, &list) && run(t, row, &conc);

		Test_assert(t, row->name, ok && CharString_equalsCStringSensitive(&result, row->expected) &&
			(!result.ptr || CharString_isNullTerminated(result))
		);

		CharString_free(&result, t->alloc);
		ListCharString_freeUnderlying(&list, t->alloc);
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

	ListCharString list = {};
	CharString result = CharString_createNull();

	if(!ListCharString_create(1, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = CharString_createRefCStrConst("alpha");

	const ListCharStringConcat noArr = { .arr = NULL, .alloc = t->alloc, .result = &result };

	err = Error_none();
	ok = ListCharString_concat(&noArr, ',', &err);
	Test_assertRefused(t, "concat NULL arr refused", ok, err, EGenericError_NullPointer, 0, 0);

	err = Error_none();
	ok = ListCharString_concatString(&noArr, NULL, &err);
	Test_assertRefused(t, "concatString NULL arr refused", ok, err, EGenericError_NullPointer, 0, 0);

	const ListCharStringConcat noAlloc = { .arr = &list, .alloc = NULL, .result = &result };

	err = Error_none();
	ok = ListCharString_concatString(&noAlloc, NULL, &err);
	Test_assertRefused(t, "NULL alloc refused", ok, err, EGenericError_NullPointer, 2, 0);

	result = CharString_createRefCStrConst("kept");

	const ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };

	err = Error_none();
	ok = ListCharString_concatString(&conc, NULL, &err);
	Test_assertRefused(t, "nonempty result refused", ok, err, EGenericError_InvalidOperation, 0, 0);
	Test_assert(t, "nonempty result untouched", CharString_equalsCStringSensitive(&result, "kept"));

	result = CharString_createNull();
	Test_assert(t, "concat NULL Error accepted", ListCharString_concat(&conc, ',', NULL));
	CharString_free(&result, t->alloc);

	ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_concatFailingAlloc(Test *t) {

	Test_setModule(t, "ListCharString_concat allocation failure");

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);

	ListCharString list = {};
	CharString result = CharString_createNull();

	if(!ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = CharString_createRefCStrConst("alpha");
	list.ptrNonConst[1] = CharString_createRefCStrConst("beta");

	const ListCharStringConcat conc = { .arr = &list, .alloc = &alloc, .result = &result };
	Error err = Error_none();

	Bool ok = ListCharString_concat(&conc, ',', &err);
	Test_assertOomRefused(
		t,
		"concat fails when the result allocation fails",
		ok,
		err,
		&state,
		1,
		!result.ptr && !CharString_length(result)
	);

	state.calls = 0;
	err = Error_none();

	const CharString between = CharString_createRefCStrConst("--");

	ok = ListCharString_concatString(&conc, &between, &err);
	Test_assertOomRefused(
		t,
		"concatString fails when the result allocation fails",
		ok,
		err,
		&state,
		1,
		!result.ptr && !CharString_length(result)
	);

	ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_moveRows(Test *t) {

	Test_setModule(t, "ListCharString_move");

	CharString ownedItem = CharString_createNull();

	if(!CharString_createCopy(CharString_createRefCStrConst("owned"), t->alloc, &ownedItem, &t->err))
		return;

	ListCharString src = {};
	ListCharString dst = {};

	if(!ListCharString_create(2, t->alloc, &src, &t->err)) {
		CharString_free(&ownedItem, t->alloc);
		return;
	}

	src.ptrNonConst[0] = CharString_createRefCStrConst("ref");
	src.ptrNonConst[1] = ownedItem;

	const C8 *ownedPtr = ownedItem.ptr;

	Bool ok = ListCharString_move(&src, t->alloc, &dst, &t->err);

	if(!Test_assert(t, "move succeeds with the expected items", ok && dst.length == 2 &&
		CharString_equalsCStringSensitive(&dst.ptrNonConst[0], "ref") &&
		CharString_equalsCStringSensitive(&dst.ptrNonConst[1], "owned")
	)) {
		ListCharString_freeUnderlying(&src, t->alloc);
		ListCharString_freeUnderlying(&dst, t->alloc);
		return;
	}

	Test_assert(t, "move copies the ref item into owned memory", !CharString_isRef(dst.ptrNonConst[0]));
	Test_assert(t, "move moves the owned item pointer", dst.ptrNonConst[1].ptr == ownedPtr);
	Test_assert(t, "move empties src", !src.ptr && !src.length);

	ListCharString_freeUnderlying(&dst, t->alloc);
}

static void Test_moveErrors(Test *t) {

	Test_setModule(t, "ListCharString_move errors");

	Error err = Error_none();
	Bool ok = false;
	ListCharString dst = {};

	ok = ListCharString_move(NULL, t->alloc, &dst, &err);
	Test_assertRefused(t, "NULL src refused", ok, err, EGenericError_NullPointer, 0, 0);

	Test_assert(t, "NULL src refused without Error", !ListCharString_move(NULL, t->alloc, &dst, NULL));

	ListCharString src = {};

	if(!ListCharString_create(1, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = CharString_createRefCStrConst("alpha");

	err = Error_none();
	ok = ListCharString_move(&src, t->alloc, NULL, &err);
	Test_assertRefused(t, "NULL dst refused", ok, err, EGenericError_NullPointer, 2, 0);

	ListCharString filled = {};

	if(!ListCharString_create(1, t->alloc, &filled, &t->err)) {
		ListCharString_freeUnderlying(&src, t->alloc);
		return;
	}

	filled.ptrNonConst[0] = CharString_createRefCStrConst("kept");

	err = Error_none();
	ok = ListCharString_move(&src, t->alloc, &filled, &err);
	Test_assertRefused(t, "nonempty dst refused", ok, err, EGenericError_InvalidParameter, 2, 0);
	Test_assert(t, "nonempty dst untouched",
		filled.length == 1 && CharString_equalsCStringSensitive(&filled.ptrNonConst[0], "kept")
	);

	ListCharString_freeUnderlying(&src, t->alloc);
	ListCharString_freeUnderlying(&filled, t->alloc);
}

static void Test_moveFailingAlloc(Test *t) {

	Test_setModule(t, "ListCharString_move allocation failure");

	ListCharString src = {};

	if(!ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = CharString_createRefCStrConst("alpha");
	src.ptrNonConst[1] = CharString_createRefCStrConst("beta");

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);

	ListCharString dst = {};
	Error err = Error_none();

	Bool ok = ListCharString_move(&src, &alloc, &dst, &err);
	Test_assertOomRefused(
		t,
		"move fails when the first allocation fails",
		ok,
		err,
		&state,
		1,
		!dst.ptr && !dst.length && src.length == 2 &&
			CharString_equalsCStringSensitive(&src.ptrNonConst[0], "alpha") &&
			CharString_equalsCStringSensitive(&src.ptrNonConst[1], "beta")
	);

	ListCharString_freeUnderlying(&src, t->alloc);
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
