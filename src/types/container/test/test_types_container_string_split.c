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

//types/container/test/test_types_container_string_split.c
//
//Direct coverage of CharString_split and CharString_splitString: the piece tables for all three
//EStringCase modes, the ref semantics of the pieces and every failure path. CharString_splitLine
//is covered by test_types_container_string_ops.c and is deliberately not repeated here.
//
//Expected values: Python str.split over the same inputs (casefold for the Insensitive modes);
//this file holds plain constants only.

#include "test_types_container_shared.h"
#include "types/base/string_read_helper.h"
#include "types/base/allocator.h"
#include "types/container/string.h"

//Shorthand: a const ref to a literal, which is what most of these compare against
#define S(x) CharString_createRefCStrConst(x)

static Bool Test_strEq(CharString a, const C8 *b) {

	const CharString bs = S(b);

	return CharString_equalsStringSensitive(&a, &bs);
}

typedef struct SplitCase {

	const C8 *section;
	const C8 *in;
	C8 sep;
	const C8 *expected[4];
	U64 expectedCount;
	EStringCase casing;

} SplitCase;

typedef struct SplitStringCase {

	const C8 *section;
	const C8 *in;
	const C8 *sep;
	const C8 *expected[4];
	U64 expectedCount;
	EStringCase casing;

} SplitStringCase;

static void Test_splitTables(Test *t) {

	Test_setModule(t, "CharString split tables");

	//Expected values: Python str.split over the same inputs; plain constants only.
	static const SplitCase rows[] = {
	{ "CharString_split Sensitive: no separator", "abc", ',', { "abc" }, 1, EStringCase_Sensitive },
	{ "CharString_split Sensitive: keeps empties", "a,b,,c", ',', { "a", "b", "", "c" }, 4, EStringCase_Sensitive },
	{ "CharString_split Sensitive: separator at start", ",a", ',', { "", "a" }, 2, EStringCase_Sensitive },
	{ "CharString_split Sensitive: separator at end", "a,", ',', { "a", "" }, 2, EStringCase_Sensitive },
	{ "CharString_split Sensitive: consecutive separators", "a,,b", ',', { "a", "", "b" }, 3, EStringCase_Sensitive },
	{ "CharString_split Sensitive: empty string", "", ',', { "" }, 1, EStringCase_Sensitive },
	{ "CharString_split Sensitive: all separators", ",,", ',', { "", "", "" }, 3, EStringCase_Sensitive },
	{ "CharString_split Sensitive: single separator", ",", ',', { "", "" }, 2, EStringCase_Sensitive },
	{ "CharString_split Sensitive: single char equals separator", "a", 'a', { "", "" }, 2, EStringCase_Sensitive },
	{ "CharString_split Insensitive: X and x both match", "aXbxc", 'x', { "a", "b", "c" }, 3, EStringCase_Insensitive },
	{ "CharString_split Insensitive: upper and lower mixed", "AXaXB", 'x',
		{ "A", "a", "B" }, 3, EStringCase_Insensitive },
	{ "CharString_split Insensitive: folded separator at start and end", "AXa", 'a',
		{ "", "X", "" }, 3, EStringCase_Insensitive },
	{ "CharString_split InsensitiveAscii: ascii fold", "aXb", 'x', { "a", "b" }, 2, EStringCase_InsensitiveAscii },
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitCase *row = &rows[i];
		const CharString s = S(row->in);
		ListCharString parts = (ListCharString) { 0 };
		const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

		Test_assert(t, row->section, CharString_split(&split, row->sep, row->casing, &t->err));
		Test_assert(t, row->section, parts.length == row->expectedCount);

		for(U64 p = 0; p < parts.length && p < row->expectedCount; ++p) {
			Test_assert(t, row->section, Test_strEq(parts.ptr[p], row->expected[p]));
		}

		ListCharString_free(&parts, t->alloc);
	}
}

static void Test_splitStringTables(Test *t) {

	Test_setModule(t, "CharString splitString tables");

	//Expected values: Python str.split over the same inputs; plain constants only.
	static const SplitStringCase rows[] = {
	{ "CharString_splitString Sensitive: multi char separator", "a::b::c", "::",
		{ "a", "b", "c" }, 3, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: overlap never repeats", "aaaa", "aa",
		{ "", "", "" }, 3, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator longer than string", "ab", "abc",
		{ "ab" }, 1, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator equals string", "abc", "abc", { "", "" }, 2, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: empty string", "", "ab", { "" }, 1, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator at start and end", ",a,", ",",
		{ "", "a", "" }, 3, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: consecutive overlapping separators", ",,,,", ",,",
		{ "", "", "" }, 3, EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator with space", "a, b, c", ", ",
		{ "a", "b", "c" }, 3, EStringCase_Sensitive },
	{ "CharString_splitString Insensitive: X and x both match", "AXaXB", "x",
		{ "A", "a", "B" }, 3, EStringCase_Insensitive },
	{ "CharString_splitString Insensitive: unicode fold, kelvin sign", "a\xE2\x84\xAA" "b", "k",
		{ "a", "b" }, 2, EStringCase_Insensitive },
	{ "CharString_splitString Insensitive: unicode fold, multibyte separator", "x\xC3\x84y", "\xC3\xA4",
		{ "x", "y" }, 2, EStringCase_Insensitive },
	{ "CharString_splitString InsensitiveAscii: ascii fold", "aKb", "k",
		{ "a", "b" }, 2, EStringCase_InsensitiveAscii },
	{ "CharString_splitString InsensitiveAscii: no unicode fold, kelvin sign", "a\xE2\x84\xAA" "b", "k",
		{ "a\xE2\x84\xAA" "b" }, 1, EStringCase_InsensitiveAscii },
	{ "CharString_splitString InsensitiveAscii: no unicode fold, multibyte separator", "x\xC3\x84y", "\xC3\xA4",
		{ "x\xC3\x84y" }, 1, EStringCase_InsensitiveAscii },
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitStringCase *row = &rows[i];
		const CharString s = S(row->in);
		const CharString sep = S(row->sep);
		ListCharString parts = (ListCharString) { 0 };
		const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

		Test_assert(t, row->section, CharString_splitString(&split, &sep, row->casing, &t->err));
		Test_assert(t, row->section, parts.length == row->expectedCount);

		for(U64 p = 0; p < parts.length && p < row->expectedCount; ++p) {
			Test_assert(t, row->section, Test_strEq(parts.ptr[p], row->expected[p]));
		}

		ListCharString_free(&parts, t->alloc);
	}
}

//========================= refs =========================

static void Test_splitRefs(Test *t) {

	Test_setModule(t, "CharString split refs");

	//The pieces are refs into the source: middle pieces are not null terminated (the byte after them
	//is the separator), the last piece carries the source's termination flag

	const CharString s = S("a,b");
	ListCharString parts = (ListCharString) { 0 };
	const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

	Test_assert(t, "split refs succeeds", CharString_split(&split, ',', EStringCase_Sensitive, &t->err));
	Test_assert(t, "split refs count", parts.length == 2);
	Test_assert(t, "split refs pointers", parts.length == 2 && parts.ptr[0].ptr == s.ptr && parts.ptr[1].ptr == s.ptr + 2);
	Test_assert(t, "split refs isRef", parts.length == 2 && CharString_isRef(parts.ptr[0]) && CharString_isRef(parts.ptr[1]));
	Test_assert(t, "split refs middle not terminated", parts.length == 2 && !CharString_isNullTerminated(parts.ptr[0]));
	Test_assert(t, "split refs last terminated", parts.length == 2 && CharString_isNullTerminated(parts.ptr[1]));

	//Freeing the list must not free or corrupt the source
	ListCharString_free(&parts, t->alloc);
	Test_assert(t, "split refs source intact", Test_strEq(s, "a,b"));

	//An owned source: the pieces still point into it, and the copy outlives the list
	CharString copy = CharString_createNull();

	Test_assert(t, "split refs copy", CharString_createCopy(S("x,y"), t->alloc, &copy, &t->err));
	Test_assert(t, "split refs copy is owned", !CharString_isConstRef(copy));

	ListCharString parts2 = (ListCharString) { 0 };
	const CharStringSplit split2 = { .s = &copy, .allocator = t->alloc, .result = &parts2 };

	Test_assert(t, "split refs owned source", CharString_split(&split2, ',', EStringCase_Sensitive, &t->err));
	Test_assert(t, "split refs owned ptr 0", parts2.length == 2 && parts2.ptr[0].ptr == copy.ptr);
	Test_assert(t, "split refs owned ptr 1", parts2.length == 2 && parts2.ptr[1].ptr == copy.ptr + 2);

	ListCharString_free(&parts2, t->alloc);
	Test_assert(t, "split refs copy intact after list free", Test_strEq(copy, "x,y"));

	CharString_free(&copy, t->alloc);

	//The same ref semantics for CharString_splitString, with a multi char separator so the pieces
	//and the termination flags come from the separator match, not from a single char position
	const CharString sep = S("::");
	const CharString s2 = S("a::b");
	ListCharString parts3 = (ListCharString) { 0 };
	const CharStringSplit split3 = { .s = &s2, .allocator = t->alloc, .result = &parts3 };

	Test_assert(t, "splitString refs succeeds", CharString_splitString(&split3, &sep, EStringCase_Sensitive, &t->err));
	Test_assert(t, "splitString refs count", parts3.length == 2);
	Test_assert(t, "splitString refs pointers", (
		parts3.length == 2 &&
		parts3.ptr[0].ptr == s2.ptr &&
		parts3.ptr[1].ptr == s2.ptr + 3
	));

	Test_assert(t, "splitString refs isRef", (
		parts3.length == 2 &&
		CharString_isRef(parts3.ptr[0]) &&
		CharString_isRef(parts3.ptr[1])
	));

	Test_assert(t, "splitString refs middle not terminated", parts3.length == 2 && !CharString_isNullTerminated(parts3.ptr[0]));
	Test_assert(t, "splitString refs last terminated", parts3.length == 2 && CharString_isNullTerminated(parts3.ptr[1]));

	ListCharString_free(&parts3, t->alloc);
	Test_assert(t, "splitString refs source intact", Test_strEq(s2, "a::b"));

	//An owned source for splitString too: the pieces still point into the copy
	CharString copy2 = CharString_createNull();

	Test_assert(t, "splitString refs copy", CharString_createCopy(S("x::y"), t->alloc, &copy2, &t->err));
	Test_assert(t, "splitString refs copy is owned", !CharString_isConstRef(copy2));

	ListCharString parts4 = (ListCharString) { 0 };
	const CharStringSplit split4 = { .s = &copy2, .allocator = t->alloc, .result = &parts4 };

	Test_assert(t, "splitString refs owned source", CharString_splitString(&split4, &sep, EStringCase_Sensitive, &t->err));
	Test_assert(t, "splitString refs owned ptr 0", parts4.length == 2 && parts4.ptr[0].ptr == copy2.ptr);
	Test_assert(t, "splitString refs owned ptr 1", parts4.length == 2 && parts4.ptr[1].ptr == copy2.ptr + 3);

	ListCharString_free(&parts4, t->alloc);
	Test_assert(t, "splitString refs copy intact after list free", Test_strEq(copy2, "x::y"));

	CharString_free(&copy2, t->alloc);
}

//========================= errors =========================

static void Test_splitErrors(Test *t) {

	Test_setModule(t, "CharString split errors");

	const CharString s = S("a,b");
	const CharString other = S(",");
	ListCharString parts = (ListCharString) { 0 };
	Error err = Error_none();

	//CharString_split: NULL split is param 0, NULL split->s is param 1, both NullPointer.
	//Every refusal runs once with a real Error and once with e_rr NULL, and leaves parts untouched.
	err = Error_none();
	Test_assert(t, "split NULL split fails", !CharString_split(NULL, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL split error", err.genericError == EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "split NULL split without Error*", !CharString_split(NULL, ',', EStringCase_Sensitive, NULL));
	Test_assert(t, "split NULL split output untouched", !parts.ptr && !parts.length);

	const CharStringSplit noS = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	Test_assert(t, "split NULL s fails", !CharString_split(&noS, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL s error", err.genericError == EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "split NULL s without Error*", !CharString_split(&noS, ',', EStringCase_Sensitive, NULL));
	Test_assert(t, "split NULL s output untouched", !parts.ptr && !parts.length);

	//A NULL allocator reaches Buffer_allocBitsInternal, which rejects it with NullPointer as well
	const CharStringSplit noAlloc = { .s = &s, .allocator = NULL, .result = &parts };

	err = Error_none();
	Test_assert(t, "split NULL allocator fails", !CharString_split(&noAlloc, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL allocator error", err.genericError == EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "split NULL allocator without Error*", !CharString_split(&noAlloc, ',', EStringCase_Sensitive, NULL));
	Test_assert(t, "split NULL allocator output untouched", !parts.ptr && !parts.length);

	//CharString_splitString: NULL split or NULL s is param 0, NULL other is param 1
	err = Error_none();
	Test_assert(t, "splitString NULL split fails", !CharString_splitString(NULL, &other, EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL split error", err.genericError == EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "splitString NULL split without Error*", !CharString_splitString(NULL, &other, EStringCase_Sensitive, NULL));
	Test_assert(t, "splitString NULL split output untouched", !parts.ptr && !parts.length);

	const CharStringSplit noS2 = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	Test_assert(t, "splitString NULL s fails", !CharString_splitString(&noS2, &other, EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL s error", err.genericError == EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "splitString NULL s without Error*", !CharString_splitString(&noS2, &other, EStringCase_Sensitive, NULL));
	Test_assert(t, "splitString NULL s output untouched", !parts.ptr && !parts.length);

	const CharStringSplit noOther = { .s = &s, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	Test_assert(t, "splitString NULL other fails", !CharString_splitString(&noOther, NULL, EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL other error", err.genericError == EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "splitString NULL other without Error*",
		!CharString_splitString(&noOther, NULL, EStringCase_Sensitive, NULL)
	);

	Test_assert(t, "splitString NULL other output untouched", !parts.ptr && !parts.length);
}

//========================= allocation failure =========================

typedef struct SplitFailAllocator {
	const Allocator *alloc;
	U64 calls, live;
} SplitFailAllocator;

static Bool SplitFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	SplitFailAllocator *state = (SplitFailAllocator*) allocator;

	if(++state->calls == 1)
		retError(clean, Error_outOfMemory(0, "SplitFail_alloc() injected allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void SplitFail_free(void *allocator, Buffer buffer) {

	SplitFailAllocator *state = (SplitFailAllocator*) allocator;

	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

static void Test_splitAllocFailure(Test *t) {

	Test_setModule(t, "CharString split allocation failure");

	const CharString s = S("a,b");
	const CharString sep = S(",");

	//CharString_split: the injected failure lands on the list allocation
	SplitFailAllocator state = { .alloc = t->alloc };
	const Allocator alloc = { .ptr = &state, .alloc = SplitFail_alloc, .free = SplitFail_free };
	ListCharString parts = (ListCharString) { 0 };
	const CharStringSplit split = { .s = &s, .allocator = &alloc, .result = &parts };
	Error err = Error_none();

	Test_assert(t, "split allocation fails", !CharString_split(&split, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split allocation error", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "split allocation output untouched", !parts.ptr && !parts.length);
	Test_assert(t, "split allocation failed on first allocation", state.calls == 1 && !state.live);

	//The same failure with e_rr NULL; a fresh state so it fires on the first allocation again
	SplitFailAllocator state2 = { .alloc = t->alloc };
	const Allocator alloc2 = { .ptr = &state2, .alloc = SplitFail_alloc, .free = SplitFail_free };
	ListCharString parts2 = (ListCharString) { 0 };
	const CharStringSplit split2 = { .s = &s, .allocator = &alloc2, .result = &parts2 };

	Test_assert(t, "split allocation without Error* fails", !CharString_split(&split2, ',', EStringCase_Sensitive, NULL));
	Test_assert(t, "split allocation without Error* output untouched", !parts2.ptr && !parts2.length);
	Test_assert(t, "split allocation without Error* failed on first allocation", state2.calls == 1 && !state2.live);

	//CharString_splitString allocates its list the same way, so the same failure reaches it
	SplitFailAllocator state3 = { .alloc = t->alloc };
	const Allocator alloc3 = { .ptr = &state3, .alloc = SplitFail_alloc, .free = SplitFail_free };
	ListCharString parts3 = (ListCharString) { 0 };
	const CharStringSplit split3 = { .s = &s, .allocator = &alloc3, .result = &parts3 };
	Error err3 = Error_none();

	Test_assert(t, "splitString allocation fails", !CharString_splitString(&split3, &sep, EStringCase_Sensitive, &err3));
	Test_assert(t, "splitString allocation error", err3.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "splitString allocation output untouched", !parts3.ptr && !parts3.length);
	Test_assert(t, "splitString allocation failed on first allocation", state3.calls == 1 && !state3.live);

	//And with e_rr NULL, fresh state again
	SplitFailAllocator state4 = { .alloc = t->alloc };
	const Allocator alloc4 = { .ptr = &state4, .alloc = SplitFail_alloc, .free = SplitFail_free };
	ListCharString parts4 = (ListCharString) { 0 };
	const CharStringSplit split4 = { .s = &s, .allocator = &alloc4, .result = &parts4 };

	Test_assert(t, "splitString allocation without Error* fails",
		!CharString_splitString(&split4, &sep, EStringCase_Sensitive, NULL)
	);

	Test_assert(t, "splitString allocation without Error* output untouched", !parts4.ptr && !parts4.length);
	Test_assert(t, "splitString allocation without Error* failed on first allocation", state4.calls == 1 && !state4.live);
}

void Test_stringSplitAll(Test *t) {

	Test_splitTables(t);
	Test_splitStringTables(t);
	Test_splitRefs(t);
	Test_splitErrors(t);
	Test_splitAllocFailure(t);
}
