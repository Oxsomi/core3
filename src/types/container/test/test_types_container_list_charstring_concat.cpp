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
//
//ListCharString_concat, ListCharString_concatString, ListCharString_combine and ListCharString_move.
//
//The join functions combine all strings of a list into one, putting the separator between items only and
// never after the last item. combine is concatString with a NULL separator. move transfers a list to another
// list, moving data wherever possible and allocating only where data cannot be moved.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#define S(x) CharString_createRefCStrConst(x)

static Bool Test_strEq(CharString a, const C8 *b) {
	const CharString bs = S(b);
	return CharString_equalsStringSensitive(&a, &bs);
}

#define concatCaseItemsMax 8

typedef struct ListConcatCase {
	const C8 *name;
	U64 count;
	const C8 *items[concatCaseItemsMax];
	const C8 *between; //NULL passes a NULL between pointer, which only concatString and combine allow
	const C8 *expected;
	Bool nullErr; //true passes NULL as the Error out-parameter on a successful call
} ListConcatCase;

static const ListConcatCase concatCases[] = {
	//Zero, one and two items: the separator goes between items only
	{ "concat zero items", 0, { NULL }, ",", "" },
	{ "concat one item", 1, { "solo" }, ",", "solo" },
	{ "concat two items comma", 2, { "alpha", "beta" }, ",", "alpha,beta" },
	//Eight items, the struct maximum
	{ "concat eight items comma", 8, { "a", "b", "c", "d", "e", "f", "g", "h" }, ",", "a,b,c,d,e,f,g,h" },
	//Empty items at the edges and in the middle keep their separators
	{ "concat leading empty item", 2, { "", "x" }, ",", ",x" },
	{ "concat trailing empty item", 2, { "x", "" }, ",", "x," },
	{ "concat empty items middle and ends", 5, { "", "", "a", "", "" }, ",", ",,a,," },
	//Multi-byte UTF-8 items join byte for byte
	{ "concat utf8 items space", 2, { "na\303\257ve", "caf\303\251" }, " ", "na\303\257ve caf\303\251" },
	//A successful call must accept a NULL Error out-parameter
	{ "concat NULL Error accepted", 2, { "alpha", "beta" }, ",", "alpha,beta", true },
};

static const ListConcatCase concatStringCases[] = {
	//Zero, one and two items: the separator goes between items only
	{ "concatString zero items", 0, { NULL }, "--", "" },
	{ "concatString one item", 1, { "solo" }, "--", "solo" },
	{ "concatString two items dashdash", 2, { "a", "b" }, "--", "a--b" },
	//An empty and a NULL separator join the items directly
	{ "concatString empty between", 2, { "x", "y" }, "", "xy" },
	{ "concatString NULL between", 2, { "x", "y" }, NULL, "xy" },
	//Empty items between keep their surrounding separators
	{ "concatString comma space with empty items", 4, { "one", "", "two", "" }, ", ", "one, , two, " },
	//A multi-byte separator joins byte for byte
	{ "concatString utf8 between", 2, { "x", "y" }, "\342\206\222", "x\342\206\222y" },
};

static const ListConcatCase combineCases[] = {
	//The NULL separator joins the items with nothing between
	{ "combine zero items", 0, { NULL }, NULL, "" },
	{ "combine three items", 3, { "a", "b", "c" }, NULL, "abc" },
};

typedef struct ConcatFailAllocator {
	const Allocator *alloc;
	U64 failAt, calls, live;
} ConcatFailAllocator;

//C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function type
extern "C" {

	static Bool ConcatFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

		Bool s_uccess = true;
		ConcatFailAllocator *state = (ConcatFailAllocator*) allocator;

		if(++state->calls == state->failAt)
			retError(clean, Error_outOfMemory(0, "ConcatFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void ConcatFail_free(void *allocator, Buffer buffer) {

		ConcatFailAllocator *state = (ConcatFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

//Builds the list a row describes: count slots, every item a ref to the literal
static Bool Test_concatBuildList(Test *t, const ListConcatCase *row, ListCharString *list) {

	if(!ListCharString_create(row->count, t->alloc, list, &t->err))
		return false;

	for(U64 i = 0; i < row->count; ++i)
		list->ptrNonConst[i] = S(row->items[i]);

	return true;
}

static void Test_concatRows(Test *t, const ListConcatCase *cases, U64 caseCount) {

	Test_setModule(t, "ListCharString_concat");

	for(U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		ListCharString list = {};
		CharString result = CharString_createNull();

		Bool built = Test_concatBuildList(t, row, &list);
		const ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		Bool ok = built && ListCharString_concat(&conc, row->between[0], row->nullErr ? NULL : &t->err);

		Test_assert(t, row->name, ok && Test_strEq(result, row->expected));
		Test_assert(t, row->name, !result.ptr || CharString_isNullTerminated(result));
		Test_assert(t, row->name, list.length == row->count);

		CharString_free(&result, t->alloc);
		ListCharString_freeUnderlying(&list, t->alloc);
	}
}

static void Test_concatStringRows(Test *t, const ListConcatCase *cases, U64 caseCount) {

	Test_setModule(t, "ListCharString_concatString");

	for(U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		ListCharString list = {};
		CharString result = CharString_createNull();
		const CharString between = row->between ? S(row->between) : CharString_createNull();

		Bool built = Test_concatBuildList(t, row, &list);
		const ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		Bool ok = built && ListCharString_concatString(&conc, row->between ? &between : NULL, &t->err);

		Test_assert(t, row->name, ok && Test_strEq(result, row->expected));
		Test_assert(t, row->name, !result.ptr || CharString_isNullTerminated(result));
		Test_assert(t, row->name, list.length == row->count);

		CharString_free(&result, t->alloc);
		ListCharString_freeUnderlying(&list, t->alloc);
	}
}

static void Test_combineRows(Test *t, const ListConcatCase *cases, U64 caseCount) {

	Test_setModule(t, "ListCharString_combine");

	for(U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		ListCharString list = {};
		CharString result = CharString_createNull();

		Bool built = Test_concatBuildList(t, row, &list);
		const ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		Bool ok = built && ListCharString_combine(&conc, &t->err);

		Test_assert(t, row->name, ok && Test_strEq(result, row->expected));
		Test_assert(t, row->name, !result.ptr || CharString_isNullTerminated(result));
		Test_assert(t, row->name, list.length == row->count);

		CharString_free(&result, t->alloc);
		ListCharString_freeUnderlying(&list, t->alloc);
	}
}

//Error paths shared by CharString_concat, CharString_concatString and ListCharString_combine
static void Test_concatFamilyErrors(Test *t) {

	Test_setModule(t, "ListCharString_concat errors");

	Error err = Error_none();

	//A NULL conc is refused by concat and by concatString, which combine forwards to
	Test_assert(t, "concat NULL conc refused", !ListCharString_concat(NULL, ',', &err));
	Test_assert(t, "concat NULL conc reports null pointer", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "concatString NULL conc refused", !ListCharString_concatString(NULL, NULL, &err));
	Test_assert(t, "concatString NULL conc reports null pointer", err.genericError == EGenericError_NullPointer);

	//The remaining paths need a built list
	ListCharString list = {};
	CharString result = CharString_createNull();

	if(!ListCharString_create(1, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");

	const ListCharStringConcat noArr = { .arr = NULL, .alloc = t->alloc, .result = &result };

	err = Error_none();
	Test_assert(t, "concat NULL arr refused", !ListCharString_concat(&noArr, ',', &err));
	Test_assert(t, "concat NULL arr reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "concat NULL arr leaves result untouched", !result.ptr);

	const ListCharStringConcat noArrString = { .arr = NULL, .alloc = t->alloc, .result = &result };

	err = Error_none();
	Test_assert(t, "concatString NULL arr refused", !ListCharString_concatString(&noArrString, NULL, &err));
	Test_assert(t, "concatString NULL arr reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "concatString NULL arr leaves result untouched", !result.ptr);

	//The NULL alloc refusal comes from CharString_create, which every join calls
	const ListCharStringConcat noAlloc = { .arr = &list, .alloc = NULL, .result = &result };

	err = Error_none();
	Test_assert(t, "NULL alloc refused", !ListCharString_concatString(&noAlloc, NULL, &err));
	Test_assert(t, "NULL alloc reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "NULL alloc leaves result untouched", !result.ptr);

	//A result that already holds data is refused instead of overwritten
	result = S("kept");

	const ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };

	err = Error_none();
	Test_assert(t, "nonempty result refused", !ListCharString_concatString(&conc, NULL, &err));
	Test_assert(t, "nonempty result reports invalid operation", err.genericError == EGenericError_InvalidOperation);
	Test_assert(t, "nonempty result untouched", Test_strEq(result, "kept"));

	ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_concatFailingAlloc(Test *t) {

	Test_setModule(t, "ListCharString_concat allocation failure");

	ConcatFailAllocator state = { .alloc = t->alloc, .failAt = 1 };
	const Allocator alloc = { .ptr = &state, .alloc = ConcatFail_alloc, .free = ConcatFail_free };

	ListCharString list = {};
	CharString result = CharString_createNull();

	if(!ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const ListCharStringConcat conc = { .arr = &list, .alloc = &alloc, .result = &result };
	Error err = Error_none();

	Test_assert(t, "concat fails when the result allocation fails", !ListCharString_concat(&conc, ',', &err));
	Test_assert(t, "concat failure reports out of memory", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "concat failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "concat failure leaves nothing allocated", !state.live);
	Test_assert(t, "concat failure clears the result", !result.ptr && !CharString_length(result));

	//concatString takes a separator; the failure lands the same way
	state.calls = 0;
	err = Error_none();

	const CharString between = S("--");

	Test_assert(t, "concatString fails when the result allocation fails",
		!ListCharString_concatString(&conc, &between, &err)
	);

	Test_assert(t, "concatString failure reports out of memory", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "concatString failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "concatString failure leaves nothing allocated", !state.live);
	Test_assert(t, "concatString failure clears the result", !result.ptr && !CharString_length(result));

	//The failing allocator never handed out memory, so the list is still ours to free
	ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_moveOwned(Test *t) {

	Test_setModule(t, "ListCharString_move");

	//A managed list of owned strings can hand its whole array over without allocating
	ListCharString refs = {};
	ListCharString owned = {};
	ListCharString dst = {};

	if(!ListCharString_create(2, t->alloc, &refs, &t->err))
		return;

	refs.ptrNonConst[0] = S("alpha");
	refs.ptrNonConst[1] = S("beta");

	if(!ListCharString_createCopyUnderlying(&refs, t->alloc, &owned, &t->err))
		return;

	const void *oldArray = owned.ptr;
	const C8 *oldItem0 = owned.ptrNonConst[0].ptr;
	const C8 *oldItem1 = owned.ptrNonConst[1].ptr;

	Bool ok = ListCharString_move(&owned, t->alloc, &dst, &t->err);

	Test_assert(t, "move of owned list succeeds", ok && dst.length == 2);
	Test_assert(t, "move of owned list keeps item0", Test_strEq(dst.ptrNonConst[0], "alpha"));
	Test_assert(t, "move of owned list keeps item1", Test_strEq(dst.ptrNonConst[1], "beta"));
	Test_assert(t, "move of owned list moves the array", dst.ptr == oldArray);
	Test_assert(t, "move of owned list moves item0", dst.ptrNonConst[0].ptr == oldItem0);
	Test_assert(t, "move of owned list moves item1", dst.ptrNonConst[1].ptr == oldItem1);
	Test_assert(t, "move of owned list empties src", !owned.ptr && !owned.length && !owned.capacityAndRefInfo);

	ListCharString_freeUnderlying(&dst, t->alloc);
	ListCharString_freeUnderlying(&refs, t->alloc);
}

static void Test_moveConstRefList(Test *t) {

	Test_setModule(t, "ListCharString_move");

	//A const ref list only hands out copies; the array behind it is not owned and stays untouched
	const CharString items[] = { S("alpha"), S("beta") };
	ListCharString src = {};
	ListCharString dst = {};

	if(!ListCharString_createRefConst(items, 2, &src, &t->err))
		return;

	Bool ok = ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of const ref list succeeds", ok && dst.length == 2);
	Test_assert(t, "move of const ref list keeps item0", Test_strEq(dst.ptrNonConst[0], "alpha"));
	Test_assert(t, "move of const ref list keeps item1", Test_strEq(dst.ptrNonConst[1], "beta"));
	Test_assert(t, "move of const ref list copies item0 into owned memory", !CharString_isRef(dst.ptrNonConst[0]));
	Test_assert(t, "move of const ref list copies item1 into owned memory", !CharString_isRef(dst.ptrNonConst[1]));
	Test_assert(t, "move of const ref list empties src", !src.ptr && !src.length);
	Test_assert(t, "move of const ref list leaves item0 a ref", CharString_isRef(items[0]));
	Test_assert(t, "move of const ref list leaves item0 intact", Test_strEq(items[0], "alpha"));
	Test_assert(t, "move of const ref list leaves item1 intact", Test_strEq(items[1], "beta"));

	ListCharString_freeUnderlying(&dst, t->alloc);
}

static void Test_moveMixedItems(Test *t) {

	Test_setModule(t, "ListCharString_move");

	//A managed list can mix ref and owned items: owned items move over, ref items get copied
	ListCharString src = {};
	ListCharString dst = {};
	CharString ownedItem = CharString_createNull();

	if(!ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	if(!CharString_createCopy(S("owned"), t->alloc, &ownedItem, &t->err))
		return;

	src.ptrNonConst[0] = S("ref");
	src.ptrNonConst[1] = ownedItem;

	const C8 *ownedPtr = ownedItem.ptr;

	Bool ok = ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of mixed items succeeds", ok && dst.length == 2);
	Test_assert(t, "move of mixed items keeps item0", Test_strEq(dst.ptrNonConst[0], "ref"));
	Test_assert(t, "move of mixed items keeps item1", Test_strEq(dst.ptrNonConst[1], "owned"));
	Test_assert(t, "move of mixed items makes item0 owned", !CharString_isRef(dst.ptrNonConst[0]));
	Test_assert(t, "move of mixed items makes item1 owned", !CharString_isRef(dst.ptrNonConst[1]));
	Test_assert(t, "move of mixed items moves the owned string", dst.ptrNonConst[1].ptr == ownedPtr);
	Test_assert(t, "move of mixed items empties src", !src.ptr && !src.length);

	ListCharString_freeUnderlying(&dst, t->alloc);
}

static void Test_moveEmpty(Test *t) {

	Test_setModule(t, "ListCharString_move");

	//An empty list has nothing to move and must not allocate
	ListCharString src = {};
	ListCharString dst = {};

	if(!ListCharString_create(0, t->alloc, &src, &t->err))
		return;

	Test_assert(t, "empty src list has no buffer", !src.ptr);

	Bool ok = ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of empty list succeeds", ok && !dst.ptr && !dst.length && !src.ptr && !src.length);
}

static void Test_moveErrors(Test *t) {

	Test_setModule(t, "ListCharString_move errors");

	Error err = Error_none();
	ListCharString dst = {};

	Test_assert(t, "NULL src refused", !ListCharString_move(NULL, t->alloc, &dst, &err));
	Test_assert(t, "NULL src reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "NULL src refused without Error", !ListCharString_move(NULL, t->alloc, &dst, NULL));
	Test_assert(t, "NULL src leaves dst untouched", !dst.ptr && !dst.length);

	ListCharString src = {};

	if(!ListCharString_create(1, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = S("alpha");

	err = Error_none();
	Test_assert(t, "NULL dst refused", !ListCharString_move(&src, t->alloc, NULL, &err));
	Test_assert(t, "NULL dst reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "NULL dst refused without Error", !ListCharString_move(&src, t->alloc, NULL, NULL));
	Test_assert(t, "NULL dst leaves src untouched", src.length == 1 && Test_strEq(src.ptrNonConst[0], "alpha"));

	//A dst that already holds data is refused instead of overwritten
	ListCharString filled = {};

	if(!ListCharString_create(1, t->alloc, &filled, &t->err))
		return;

	filled.ptrNonConst[0] = S("kept");

	err = Error_none();
	Test_assert(t, "nonempty dst refused", !ListCharString_move(&src, t->alloc, &filled, &err));
	Test_assert(t, "nonempty dst reports invalid parameter", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "nonempty dst refused without Error", !ListCharString_move(&src, t->alloc, &filled, NULL));
	Test_assert(t, "nonempty dst untouched", filled.length == 1 && Test_strEq(filled.ptrNonConst[0], "kept"));
	Test_assert(t, "nonempty dst refusal leaves src untouched", src.length == 1 && Test_strEq(src.ptrNonConst[0], "alpha"));

	ListCharString_freeUnderlying(&src, t->alloc);
	ListCharString_freeUnderlying(&filled, t->alloc);
}

static void Test_moveFailingAlloc(Test *t) {

	Test_setModule(t, "ListCharString_move allocation failure");

	//The src list is built with the real allocator; only the move itself sees the failing one
	ListCharString src = {};

	if(!ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = S("alpha");
	src.ptrNonConst[1] = S("beta");

	ConcatFailAllocator state = { .alloc = t->alloc, .failAt = 1 };
	const Allocator alloc = { .ptr = &state, .alloc = ConcatFail_alloc, .free = ConcatFail_free };

	ListCharString dst = {};
	Error err = Error_none();

	Test_assert(t, "move fails when the first allocation fails", !ListCharString_move(&src, &alloc, &dst, &err));
	Test_assert(t, "move failure reports out of memory", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "move failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "move failure leaves nothing allocated", !state.live);
	Test_assert(t, "move failure leaves dst empty", !dst.ptr && !dst.length);
	Test_assert(t, "move failure leaves src length", src.length == 2);
	Test_assert(t, "move failure leaves src item0", Test_strEq(src.ptrNonConst[0], "alpha"));
	Test_assert(t, "move failure leaves src item1", Test_strEq(src.ptrNonConst[1], "beta"));

	ListCharString_freeUnderlying(&src, t->alloc);
}

extern "C" void Test_listCharStringConcat(Test *t) {

	Test_concatRows(t, concatCases, sizeof(concatCases) / sizeof(concatCases[0]));
	Test_concatStringRows(t, concatStringCases, sizeof(concatStringCases) / sizeof(concatStringCases[0]));
	Test_combineRows(t, combineCases, sizeof(combineCases) / sizeof(combineCases[0]));
	Test_concatFamilyErrors(t);
	Test_concatFailingAlloc(t);
	Test_moveOwned(t);
	Test_moveConstRefList(t);
	Test_moveMixedItems(t);
	Test_moveEmpty(t);
	Test_moveErrors(t);
	Test_moveFailingAlloc(t);
}
