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
//
//The expected join results are Python str.join outputs over the same inputs.

#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c (after the wrapper,
// which already pulled its C-header deps into oxc::c).
namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;

//Shorthand: a const ref to a literal, which is what most of these compare against
#define S(x) c::CharString_createRefCStrConst(x)

static c::Bool Test_strEq(c::CharString a, const c::C8 *b) {
	const c::CharString bs = S(b);
	return c::CharString_equalsStringSensitive(&a, &bs);
}

#define concatCaseItemsMax 8

typedef struct ListConcatCase {
	const c::C8 *name;
	c::U64 count;
	const c::C8 *items[concatCaseItemsMax];
	const c::C8 *between; //NULL passes a NULL between pointer, which only concatString and combine allow
	const c::C8 *expected;
} ListConcatCase;

//Expected results: Python str.join over the same items and separator.

static const ListConcatCase concatCases[] = {
	{ "concat zero items", 0, { NULL }, ",", "" },
	{ "concat one item", 1, { "solo" }, ",", "solo" },
	{ "concat two items comma", 2, { "alpha", "beta" }, ",", "alpha,beta" },
	{ "concat two items pipe", 2, { "alpha", "beta" }, "|", "alpha|beta" },
	{ "concat two items space", 2, { "hello", "world" }, " ", "hello world" },
	{ "concat two items tab", 2, { "x", "y" }, "\011", "x\011y" },
	{ "concat eight items comma", 8, { "a", "b", "c", "d", "e", "f", "g", "h" }, ",", "a,b,c,d,e,f,g,h" },
	{ "concat leading empty item", 2, { "", "x" }, ",", ",x" },
	{ "concat trailing empty item", 2, { "x", "" }, ",", "x," },
	{ "concat empty items middle and ends", 5, { "", "", "a", "", "" }, ",", ",,a,," },
	{ "concat all items empty", 3, { "", "", "" }, ",", ",," },
	{ "concat utf8 items space", 2, { "na\303\257ve", "caf\303\251" }, " ", "na\303\257ve caf\303\251" },
	{ "concat utf8 items comma", 3, { "\316\261", "\316\262", "\316\263" }, ",", "\316\261,\316\262,\316\263" },
};

static const ListConcatCase concatStringCases[] = {
	{ "concatString zero items", 0, { NULL }, "--", "" },
	{ "concatString one item", 1, { "solo" }, "--", "solo" },
	{ "concatString two items dashdash", 2, { "a", "b" }, "--", "a--b" },
	{ "concatString three items dashdash", 3, { "a", "b", "c" }, "--", "a--b--c" },
	{ "concatString empty between", 2, { "x", "y" }, "", "xy" },
	{ "concatString NULL between", 2, { "x", "y" }, NULL, "xy" },
	{ "concatString comma space with empty items", 4, { "one", "", "two", "" }, ", ", "one, , two, " },
	{ "concatString empty item middle", 3, { "a", "", "b" }, ",", "a,,b" },
	{ "concatString utf8 between", 2, { "x", "y" }, "\342\206\222", "x\342\206\222y" },
	{ "concatString utf8 items",
		3,
		{ "na\303\257ve", "caf\303\251", "\346\227\245\346\234\254" },
		", ",
		"na\303\257ve, caf\303\251, \346\227\245\346\234\254" },
};

static const ListConcatCase combineCases[] = {
	{ "combine zero items", 0, { NULL }, NULL, "" },
	{ "combine one item", 1, { "solo" }, NULL, "solo" },
	{ "combine three items", 3, { "a", "b", "c" }, NULL, "abc" },
	{ "combine empty items middle and ends", 3, { "", "a", "" }, NULL, "a" },
	{ "combine all items empty", 3, { "", "", "" }, NULL, "" },
	{ "combine utf8 items", 2, { "na\303\257ve", "caf\303\251" }, NULL, "na\303\257vecaf\303\251" },
};

typedef struct ConcatFailAllocator {
	const c::Allocator *alloc;
	c::U64 failAt, calls, live;
} ConcatFailAllocator;

//The Allocator stores these pointers and the C code calls them through them, so they are defined with C
// linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function type,
// the same reason test_platforms_hpp.cpp defines its File_foreach callback here.
extern "C" {

	static c::Bool ConcatFail_alloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		c::Bool s_uccess = true;
		ConcatFailAllocator *state = (ConcatFailAllocator*) allocator;

		if(++state->calls == state->failAt)
			retError(clean, c::Error_outOfMemory(0, "ConcatFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void ConcatFail_free(void *allocator, c::Buffer buffer) {

		ConcatFailAllocator *state = (ConcatFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

//Builds the list a row describes: count slots, every item a ref to the literal
static c::Bool Test_concatBuildList(c::Test *t, const ListConcatCase *row, c::ListCharString *list) {

	if(!c::ListCharString_create(row->count, t->alloc, list, &t->err))
		return false;

	for(c::U64 i = 0; i < row->count; ++i)
		list->ptrNonConst[i] = S(row->items[i]);

	return true;
}

static void Test_concatRows(c::Test *t, const ListConcatCase *cases, c::U64 caseCount) {

	c::Test_setModule(t, "ListCharString_concat");

	for(c::U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		c::ListCharString list = {};
		c::CharString result = c::CharString_createNull();

		c::Bool built = Test_concatBuildList(t, row, &list);
		const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		c::Bool ok = built && c::ListCharString_concat(&conc, row->between[0], &t->err);

		Test_assert(t, row->name, ok && Test_strEq(result, row->expected));
		Test_assert(t, row->name, !result.ptr || c::CharString_isNullTerminated(result));
		Test_assert(t, row->name, list.length == row->count);

		c::CharString_free(&result, t->alloc);
		c::ListCharString_freeUnderlying(&list, t->alloc);
	}
}

static void Test_concatStringRows(c::Test *t, const ListConcatCase *cases, c::U64 caseCount) {

	c::Test_setModule(t, "ListCharString_concatString");

	for(c::U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		c::ListCharString list = {};
		c::CharString result = c::CharString_createNull();
		const c::CharString between = row->between ? S(row->between) : c::CharString_createNull();

		c::Bool built = Test_concatBuildList(t, row, &list);
		const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		c::Bool ok = built && c::ListCharString_concatString(&conc, row->between ? &between : NULL, &t->err);

		Test_assert(t, row->name, ok && Test_strEq(result, row->expected));
		Test_assert(t, row->name, !result.ptr || c::CharString_isNullTerminated(result));
		Test_assert(t, row->name, list.length == row->count);

		c::CharString_free(&result, t->alloc);
		c::ListCharString_freeUnderlying(&list, t->alloc);
	}
}

static void Test_combineRows(c::Test *t, const ListConcatCase *cases, c::U64 caseCount) {

	c::Test_setModule(t, "ListCharString_combine");

	for(c::U64 ci = 0; ci < caseCount; ++ci) {

		const ListConcatCase *row = &cases[ci];
		c::ListCharString list = {};
		c::CharString result = c::CharString_createNull();

		c::Bool built = Test_concatBuildList(t, row, &list);
		const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
		c::Bool ok = built && c::ListCharString_combine(&conc, &t->err);

		Test_assert(t, row->name, ok && Test_strEq(result, row->expected));
		Test_assert(t, row->name, !result.ptr || c::CharString_isNullTerminated(result));
		Test_assert(t, row->name, list.length == row->count);

		c::CharString_free(&result, t->alloc);
		c::ListCharString_freeUnderlying(&list, t->alloc);
	}
}

static void Test_concatErrors(c::Test *t) {

	c::Test_setModule(t, "ListCharString_concat errors");

	c::Error err = c::Error_none();

	//A NULL conc is refused, with and without an Error to fill in
	Test_assert(t, "NULL conc refused", !c::ListCharString_concat(NULL, ',', &err));
	Test_assert(t, "NULL conc reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL conc refused without Error", !c::ListCharString_concat(NULL, ',', NULL));

	//The remaining paths need a built list
	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(1, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");

	const c::ListCharStringConcat noArr = { .arr = NULL, .alloc = t->alloc, .result = &result };

	err = c::Error_none();
	Test_assert(t, "NULL arr refused", !c::ListCharString_concat(&noArr, ',', &err));
	Test_assert(t, "NULL arr reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL arr refused without Error", !c::ListCharString_concat(&noArr, ',', NULL));
	Test_assert(t, "NULL arr leaves result untouched", !result.ptr);

	const c::ListCharStringConcat noAlloc = { .arr = &list, .alloc = NULL, .result = &result };

	err = c::Error_none();
	Test_assert(t, "NULL alloc refused", !c::ListCharString_concat(&noAlloc, ',', &err));
	Test_assert(t, "NULL alloc reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL alloc refused without Error", !c::ListCharString_concat(&noAlloc, ',', NULL));
	Test_assert(t, "NULL alloc leaves result untouched", !result.ptr);

	//A result that already holds data is refused instead of overwritten
	result = S("kept");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };

	err = c::Error_none();
	Test_assert(t, "nonempty result refused", !c::ListCharString_concat(&conc, ',', &err));
	Test_assert(t, "nonempty result reports invalid operation", err.genericError == c::EGenericError_InvalidOperation);
	Test_assert(t, "nonempty result refused without Error", !c::ListCharString_concat(&conc, ',', NULL));
	Test_assert(t, "nonempty result untouched", Test_strEq(result, "kept"));

	c::ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_concatStringErrors(c::Test *t) {

	c::Test_setModule(t, "ListCharString_concatString errors");

	const c::CharString between = S(",");
	c::Error err = c::Error_none();

	Test_assert(t, "NULL conc refused", !c::ListCharString_concatString(NULL, &between, &err));
	Test_assert(t, "NULL conc reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL conc refused without Error", !c::ListCharString_concatString(NULL, &between, NULL));

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(1, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");

	const c::ListCharStringConcat noArr = { .arr = NULL, .alloc = t->alloc, .result = &result };

	err = c::Error_none();
	Test_assert(t, "NULL arr refused", !c::ListCharString_concatString(&noArr, &between, &err));
	Test_assert(t, "NULL arr reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL arr refused without Error", !c::ListCharString_concatString(&noArr, &between, NULL));
	Test_assert(t, "NULL arr leaves result untouched", !result.ptr);

	const c::ListCharStringConcat noAlloc = { .arr = &list, .alloc = NULL, .result = &result };

	err = c::Error_none();
	Test_assert(t, "NULL alloc refused", !c::ListCharString_concatString(&noAlloc, &between, &err));
	Test_assert(t, "NULL alloc reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL alloc refused without Error", !c::ListCharString_concatString(&noAlloc, &between, NULL));
	Test_assert(t, "NULL alloc leaves result untouched", !result.ptr);

	result = S("kept");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };

	err = c::Error_none();
	Test_assert(t, "nonempty result refused", !c::ListCharString_concatString(&conc, &between, &err));
	Test_assert(t, "nonempty result reports invalid operation", err.genericError == c::EGenericError_InvalidOperation);
	Test_assert(t, "nonempty result refused without Error", !c::ListCharString_concatString(&conc, &between, NULL));
	Test_assert(t, "nonempty result untouched", Test_strEq(result, "kept"));

	c::ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_combineErrors(c::Test *t) {

	c::Test_setModule(t, "ListCharString_combine errors");

	c::Error err = c::Error_none();

	Test_assert(t, "NULL conc refused", !c::ListCharString_combine(NULL, &err));
	Test_assert(t, "NULL conc reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL conc refused without Error", !c::ListCharString_combine(NULL, NULL));

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(1, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");

	const c::ListCharStringConcat noArr = { .arr = NULL, .alloc = t->alloc, .result = &result };

	err = c::Error_none();
	Test_assert(t, "NULL arr refused", !c::ListCharString_combine(&noArr, &err));
	Test_assert(t, "NULL arr reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL arr refused without Error", !c::ListCharString_combine(&noArr, NULL));
	Test_assert(t, "NULL arr leaves result untouched", !result.ptr);

	const c::ListCharStringConcat noAlloc = { .arr = &list, .alloc = NULL, .result = &result };

	err = c::Error_none();
	Test_assert(t, "NULL alloc refused", !c::ListCharString_combine(&noAlloc, &err));
	Test_assert(t, "NULL alloc reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL alloc refused without Error", !c::ListCharString_combine(&noAlloc, NULL));
	Test_assert(t, "NULL alloc leaves result untouched", !result.ptr);

	result = S("kept");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };

	err = c::Error_none();
	Test_assert(t, "nonempty result refused", !c::ListCharString_combine(&conc, &err));
	Test_assert(t, "nonempty result reports invalid operation", err.genericError == c::EGenericError_InvalidOperation);
	Test_assert(t, "nonempty result refused without Error", !c::ListCharString_combine(&conc, NULL));
	Test_assert(t, "nonempty result untouched", Test_strEq(result, "kept"));

	c::ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_concatFailingAlloc(c::Test *t) {

	c::Test_setModule(t, "ListCharString_concat allocation failure");

	ConcatFailAllocator state = { .alloc = t->alloc, .failAt = 1 };
	const c::Allocator alloc = { .ptr = &state, .alloc = ConcatFail_alloc, .free = ConcatFail_free };

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = &alloc, .result = &result };
	c::Error err = c::Error_none();

	Test_assert(t, "concat fails when the result allocation fails", !c::ListCharString_concat(&conc, ',', &err));
	Test_assert(t, "concat failure reports out of memory", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "concat failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "concat failure leaves nothing allocated", !state.live);
	Test_assert(t, "concat failure clears the result", !result.ptr && !c::CharString_length(result));

	//The failing allocator never handed out memory, so the list is still ours to free
	c::ListCharString_freeUnderlying(&list, t->alloc);

	Test_assert(t, "concat failure cleanup is safe", !state.live);
}

static void Test_concatStringFailingAlloc(c::Test *t) {

	c::Test_setModule(t, "ListCharString_concatString allocation failure");

	ConcatFailAllocator state = { .alloc = t->alloc, .failAt = 1 };
	const c::Allocator alloc = { .ptr = &state, .alloc = ConcatFail_alloc, .free = ConcatFail_free };

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = &alloc, .result = &result };
	const c::CharString between = S("--");
	c::Error err = c::Error_none();

	Test_assert(t, "concatString fails when the result allocation fails",
		!c::ListCharString_concatString(&conc, &between, &err)
	);

	Test_assert(t, "concatString failure reports out of memory", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "concatString failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "concatString failure leaves nothing allocated", !state.live);
	Test_assert(t, "concatString failure clears the result", !result.ptr && !c::CharString_length(result));

	c::ListCharString_freeUnderlying(&list, t->alloc);

	Test_assert(t, "concatString failure cleanup is safe", !state.live);
}

static void Test_combineFailingAlloc(c::Test *t) {

	c::Test_setModule(t, "ListCharString_combine allocation failure");

	ConcatFailAllocator state = { .alloc = t->alloc, .failAt = 1 };
	const c::Allocator alloc = { .ptr = &state, .alloc = ConcatFail_alloc, .free = ConcatFail_free };

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = &alloc, .result = &result };
	c::Error err = c::Error_none();

	Test_assert(t, "combine fails when the result allocation fails", !c::ListCharString_combine(&conc, &err));
	Test_assert(t, "combine failure reports out of memory", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "combine failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "combine failure leaves nothing allocated", !state.live);
	Test_assert(t, "combine failure clears the result", !result.ptr && !c::CharString_length(result));

	c::ListCharString_freeUnderlying(&list, t->alloc);

	Test_assert(t, "combine failure cleanup is safe", !state.live);
}

static void Test_moveOwned(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move");

	//A managed list of owned strings can hand its whole array over without allocating
	c::ListCharString refs = {};
	c::ListCharString owned = {};
	c::ListCharString dst = {};

	if(!c::ListCharString_create(2, t->alloc, &refs, &t->err))
		return;

	refs.ptrNonConst[0] = S("alpha");
	refs.ptrNonConst[1] = S("beta");

	if(!c::ListCharString_createCopyUnderlying(&refs, t->alloc, &owned, &t->err))
		return;

	const void *oldArray = owned.ptr;
	const c::C8 *oldItem0 = owned.ptrNonConst[0].ptr;
	const c::C8 *oldItem1 = owned.ptrNonConst[1].ptr;

	c::Bool ok = c::ListCharString_move(&owned, t->alloc, &dst, &t->err);

	Test_assert(t, "move of owned list succeeds", ok && dst.length == 2);
	Test_assert(t, "move of owned list keeps item0", Test_strEq(dst.ptrNonConst[0], "alpha"));
	Test_assert(t, "move of owned list keeps item1", Test_strEq(dst.ptrNonConst[1], "beta"));
	Test_assert(t, "move of owned list moves the array", dst.ptr == oldArray);
	Test_assert(t, "move of owned list moves item0", dst.ptrNonConst[0].ptr == oldItem0);
	Test_assert(t, "move of owned list moves item1", dst.ptrNonConst[1].ptr == oldItem1);
	Test_assert(t, "move of owned list empties src", !owned.ptr && !owned.length && !owned.capacityAndRefInfo);

	c::ListCharString_freeUnderlying(&dst, t->alloc);
	c::ListCharString_freeUnderlying(&refs, t->alloc);
}

static void Test_moveRefItems(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move");

	//A managed list of ref strings cannot move its items, so move copies them and frees the old array
	c::ListCharString src = {};
	c::ListCharString dst = {};

	if(!c::ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = S("alpha");
	src.ptrNonConst[1] = S("beta");

	c::Bool ok = c::ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of ref items succeeds", ok && dst.length == 2);
	Test_assert(t, "move of ref items keeps item0", Test_strEq(dst.ptrNonConst[0], "alpha"));
	Test_assert(t, "move of ref items keeps item1", Test_strEq(dst.ptrNonConst[1], "beta"));
	Test_assert(t, "move of ref items copies item0 into owned memory", !c::CharString_isRef(dst.ptrNonConst[0]));
	Test_assert(t, "move of ref items copies item1 into owned memory", !c::CharString_isRef(dst.ptrNonConst[1]));
	Test_assert(t, "move of ref items empties src", !src.ptr && !src.length);

	c::ListCharString_freeUnderlying(&dst, t->alloc);
}

static void Test_moveConstRefList(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move");

	//A const ref list only hands out copies; the array behind it is not owned and stays untouched
	const c::CharString items[] = { S("alpha"), S("beta") };
	c::ListCharString src = {};
	c::ListCharString dst = {};

	if(!c::ListCharString_createRefConst(items, 2, &src, &t->err))
		return;

	c::Bool ok = c::ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of const ref list succeeds", ok && dst.length == 2);
	Test_assert(t, "move of const ref list keeps item0", Test_strEq(dst.ptrNonConst[0], "alpha"));
	Test_assert(t, "move of const ref list keeps item1", Test_strEq(dst.ptrNonConst[1], "beta"));
	Test_assert(t, "move of const ref list copies item0 into owned memory", !c::CharString_isRef(dst.ptrNonConst[0]));
	Test_assert(t, "move of const ref list copies item1 into owned memory", !c::CharString_isRef(dst.ptrNonConst[1]));
	Test_assert(t, "move of const ref list empties src", !src.ptr && !src.length);
	Test_assert(t, "move of const ref list leaves item0 a ref", c::CharString_isRef(items[0]));
	Test_assert(t, "move of const ref list leaves item0 intact", Test_strEq(items[0], "alpha"));
	Test_assert(t, "move of const ref list leaves item1 intact", Test_strEq(items[1], "beta"));

	c::ListCharString_freeUnderlying(&dst, t->alloc);
}

static void Test_moveMixedItems(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move");

	//A managed list can mix ref and owned items: owned items move over, ref items get copied
	c::ListCharString src = {};
	c::ListCharString dst = {};
	c::CharString ownedItem = c::CharString_createNull();

	if(!c::ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	if(!c::CharString_createCopy(S("owned"), t->alloc, &ownedItem, &t->err))
		return;

	src.ptrNonConst[0] = S("ref");
	src.ptrNonConst[1] = ownedItem;

	const c::C8 *ownedPtr = ownedItem.ptr;

	c::Bool ok = c::ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of mixed items succeeds", ok && dst.length == 2);
	Test_assert(t, "move of mixed items keeps item0", Test_strEq(dst.ptrNonConst[0], "ref"));
	Test_assert(t, "move of mixed items keeps item1", Test_strEq(dst.ptrNonConst[1], "owned"));
	Test_assert(t, "move of mixed items makes item0 owned", !c::CharString_isRef(dst.ptrNonConst[0]));
	Test_assert(t, "move of mixed items makes item1 owned", !c::CharString_isRef(dst.ptrNonConst[1]));
	Test_assert(t, "move of mixed items moves the owned string", dst.ptrNonConst[1].ptr == ownedPtr);
	Test_assert(t, "move of mixed items empties src", !src.ptr && !src.length);

	c::ListCharString_freeUnderlying(&dst, t->alloc);
}

static void Test_moveEmpty(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move");

	//An empty list has nothing to move and must not allocate
	c::ListCharString src = {};
	c::ListCharString dst = {};

	if(!c::ListCharString_create(0, t->alloc, &src, &t->err))
		return;

	Test_assert(t, "empty src list has no buffer", !src.ptr);

	c::Bool ok = c::ListCharString_move(&src, t->alloc, &dst, &t->err);

	Test_assert(t, "move of empty list succeeds", ok && !dst.ptr && !dst.length && !src.ptr && !src.length);

	//A managed list shrunk to zero keeps its buffer; that buffer moves over
	c::ListCharString managed = {};

	if(!c::ListCharString_create(2, t->alloc, &managed, &t->err))
		return;

	managed.ptrNonConst[0] = S("x");
	managed.ptrNonConst[1] = S("y");

	if(!c::ListCharString_resize(&managed, 0, t->alloc, &t->err))
		return;

	Test_assert(t, "shrunk list keeps its buffer", managed.ptr && !managed.length);

	const void *oldArray = managed.ptr;
	c::ListCharString dst2 = {};

	c::Bool ok2 = c::ListCharString_move(&managed, t->alloc, &dst2, &t->err);

	Test_assert(t, "move of shrunk list succeeds", ok2 && dst2.ptr == oldArray && !dst2.length);
	Test_assert(t, "move of shrunk list empties src", !managed.ptr && !managed.length);

	c::ListCharString_freeUnderlying(&dst2, t->alloc);
}

static void Test_moveErrors(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move errors");

	c::Error err = c::Error_none();
	c::ListCharString dst = {};

	Test_assert(t, "NULL src refused", !c::ListCharString_move(NULL, t->alloc, &dst, &err));
	Test_assert(t, "NULL src reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL src refused without Error", !c::ListCharString_move(NULL, t->alloc, &dst, NULL));
	Test_assert(t, "NULL src leaves dst untouched", !dst.ptr && !dst.length);

	c::ListCharString src = {};

	if(!c::ListCharString_create(1, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = S("alpha");

	err = c::Error_none();
	Test_assert(t, "NULL dst refused", !c::ListCharString_move(&src, t->alloc, NULL, &err));
	Test_assert(t, "NULL dst reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "NULL dst refused without Error", !c::ListCharString_move(&src, t->alloc, NULL, NULL));
	Test_assert(t, "NULL dst leaves src untouched", src.length == 1 && Test_strEq(src.ptrNonConst[0], "alpha"));

	//A dst that already holds data is refused instead of overwritten
	c::ListCharString filled = {};

	if(!c::ListCharString_create(1, t->alloc, &filled, &t->err))
		return;

	filled.ptrNonConst[0] = S("kept");

	err = c::Error_none();
	Test_assert(t, "nonempty dst refused", !c::ListCharString_move(&src, t->alloc, &filled, &err));
	Test_assert(t, "nonempty dst reports invalid parameter", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "nonempty dst refused without Error", !c::ListCharString_move(&src, t->alloc, &filled, NULL));
	Test_assert(t, "nonempty dst untouched", filled.length == 1 && Test_strEq(filled.ptrNonConst[0], "kept"));
	Test_assert(t, "nonempty dst refusal leaves src untouched", src.length == 1 && Test_strEq(src.ptrNonConst[0], "alpha"));

	c::ListCharString_freeUnderlying(&src, t->alloc);
	c::ListCharString_freeUnderlying(&filled, t->alloc);
}

static void Test_moveFailingAlloc(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move allocation failure");

	//The src list is built with the real allocator; only the move itself sees the failing one
	c::ListCharString src = {};

	if(!c::ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = S("alpha");
	src.ptrNonConst[1] = S("beta");

	ConcatFailAllocator state = { .alloc = t->alloc, .failAt = 1 };
	const c::Allocator alloc = { .ptr = &state, .alloc = ConcatFail_alloc, .free = ConcatFail_free };

	c::ListCharString dst = {};
	c::Error err = c::Error_none();

	Test_assert(t, "move fails when the first allocation fails", !c::ListCharString_move(&src, &alloc, &dst, &err));
	Test_assert(t, "move failure reports out of memory", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "move failure tries exactly one allocation", state.calls == 1);
	Test_assert(t, "move failure leaves nothing allocated", !state.live);
	Test_assert(t, "move failure leaves dst empty", !dst.ptr && !dst.length);
	Test_assert(t, "move failure leaves src length", src.length == 2);
	Test_assert(t, "move failure leaves src item0", Test_strEq(src.ptrNonConst[0], "alpha"));
	Test_assert(t, "move failure leaves src item1", Test_strEq(src.ptrNonConst[1], "beta"));

	c::ListCharString_freeUnderlying(&src, t->alloc);

	Test_assert(t, "move failure cleanup is safe", !state.live);
}

//A successful call must not touch a NULL Error, so each join and the move get a
// success row that passes NULL as the Error out-parameter

static void Test_concatNullERrSuccess(c::Test *t) {

	c::Test_setModule(t, "ListCharString_concat");

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
	c::Bool ok = c::ListCharString_concat(&conc, ',', NULL);

	Test_assert(t, "concat succeeds with a NULL Error", ok && Test_strEq(result, "alpha,beta"));

	c::CharString_free(&result, t->alloc);
	c::ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_concatStringNullERrSuccess(c::Test *t) {

	c::Test_setModule(t, "ListCharString_concatString");

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();
	const c::CharString between = S("--");

	if(!c::ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
	c::Bool ok = c::ListCharString_concatString(&conc, &between, NULL);

	Test_assert(t, "concatString succeeds with a NULL Error", ok && Test_strEq(result, "alpha--beta"));

	c::CharString_free(&result, t->alloc);
	c::ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_combineNullERrSuccess(c::Test *t) {

	c::Test_setModule(t, "ListCharString_combine");

	c::ListCharString list = {};
	c::CharString result = c::CharString_createNull();

	if(!c::ListCharString_create(2, t->alloc, &list, &t->err))
		return;

	list.ptrNonConst[0] = S("alpha");
	list.ptrNonConst[1] = S("beta");

	const c::ListCharStringConcat conc = { .arr = &list, .alloc = t->alloc, .result = &result };
	c::Bool ok = c::ListCharString_combine(&conc, NULL);

	Test_assert(t, "combine succeeds with a NULL Error", ok && Test_strEq(result, "alphabeta"));

	c::CharString_free(&result, t->alloc);
	c::ListCharString_freeUnderlying(&list, t->alloc);
}

static void Test_moveNullERrSuccess(c::Test *t) {

	c::Test_setModule(t, "ListCharString_move");

	c::ListCharString src = {};
	c::ListCharString dst = {};

	if(!c::ListCharString_create(2, t->alloc, &src, &t->err))
		return;

	src.ptrNonConst[0] = S("alpha");
	src.ptrNonConst[1] = S("beta");

	c::Bool ok = c::ListCharString_move(&src, t->alloc, &dst, NULL);

	Test_assert(t, "move succeeds with a NULL Error",
		ok && dst.length == 2 && Test_strEq(dst.ptrNonConst[0], "alpha") && Test_strEq(dst.ptrNonConst[1], "beta")
	);

	c::ListCharString_freeUnderlying(&dst, t->alloc);
}

extern "C" void Test_listCharStringConcat(c::Test *t) {

	Test_concatRows(t, concatCases, sizeof(concatCases) / sizeof(concatCases[0]));
	Test_concatStringRows(t, concatStringCases, sizeof(concatStringCases) / sizeof(concatStringCases[0]));
	Test_combineRows(t, combineCases, sizeof(combineCases) / sizeof(combineCases[0]));
	Test_concatNullERrSuccess(t);
	Test_concatStringNullERrSuccess(t);
	Test_combineNullERrSuccess(t);
	Test_concatErrors(t);
	Test_concatStringErrors(t);
	Test_combineErrors(t);
	Test_concatFailingAlloc(t);
	Test_concatStringFailingAlloc(t);
	Test_combineFailingAlloc(t);
	Test_moveOwned(t);
	Test_moveRefItems(t);
	Test_moveConstRefList(t);
	Test_moveMixedItems(t);
	Test_moveEmpty(t);
	Test_moveNullERrSuccess(t);
	Test_moveErrors(t);
	Test_moveFailingAlloc(t);
}
