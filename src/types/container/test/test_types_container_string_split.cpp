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
//
//Direct coverage of CharString_split and CharString_splitString: the piece tables for all three
// EStringCase modes, the ref semantics of the pieces and every failure path. CharString_splitLine
// is covered by test_types_container_string_ops.c and is deliberately not repeated here.
//
//Expected values: Python str.split over the same inputs (casefold for the Insensitive modes);
//this file holds plain constants only.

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

typedef struct SplitCase {

	const c::C8 *section;
	const c::C8 *in;
	c::C8 sep;
	const c::C8 *expected[4];
	c::U64 expectedCount;
	c::EStringCase casing;

} SplitCase;

typedef struct SplitStringCase {

	const c::C8 *section;
	const c::C8 *in;
	const c::C8 *sep;
	const c::C8 *expected[4];
	c::U64 expectedCount;
	c::EStringCase casing;

} SplitStringCase;

static void Test_splitTables(c::Test *t) {

	c::Test_setModule(t, "CharString split tables");

	//Expected values: Python str.split over the same inputs; plain constants only.
	static const SplitCase rows[] = {
	{ "CharString_split Sensitive: separator at start", ",a", ',', { "", "a" }, 2, c::EStringCase_Sensitive },
	{ "CharString_split Sensitive: separator at end", "a,", ',', { "a", "" }, 2, c::EStringCase_Sensitive },
	{ "CharString_split Sensitive: consecutive separators", "a,,b", ',', { "a", "", "b" }, 3, c::EStringCase_Sensitive },
	{ "CharString_split Sensitive: empty string", "", ',', { "" }, 1, c::EStringCase_Sensitive },
	{ "CharString_split Sensitive: all separators", ",,", ',', { "", "", "" }, 3, c::EStringCase_Sensitive },
	{ "CharString_split Sensitive: single separator", ",", ',', { "", "" }, 2, c::EStringCase_Sensitive },
	{ "CharString_split Sensitive: single char equals separator", "a", 'a', { "", "" }, 2, c::EStringCase_Sensitive },
	{ "CharString_split Insensitive: X and x both match", "aXbxc", 'x', { "a", "b", "c" }, 3, c::EStringCase_Insensitive },
	{ "CharString_split Insensitive: upper and lower mixed", "AXaXB", 'x',
		{ "A", "a", "B" }, 3, c::EStringCase_Insensitive },
	{ "CharString_split Insensitive: folded separator at start and end", "AXa", 'a',
		{ "", "X", "" }, 3, c::EStringCase_Insensitive },
	{ "CharString_split InsensitiveAscii: ascii fold", "aXb", 'x', { "a", "b" }, 2, c::EStringCase_InsensitiveAscii },
	};

	for(c::U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitCase *row = &rows[i];
		const c::CharString s = S(row->in);
		c::ListCharString parts = {};
		const c::CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

		Test_assert(t, row->section, c::CharString_split(&split, row->sep, row->casing, &t->err));

		//A fixed number of asserts per row: the whole output is folded into one bool and asserted once
		c::Bool allMatch = parts.length == row->expectedCount;

		for(c::U64 p = 0; allMatch && p < parts.length; ++p)
			allMatch = allMatch && Test_strEq(parts.ptr[p], row->expected[p]);

		Test_assert(t, row->section, allMatch);

		c::ListCharString_free(&parts, t->alloc);
	}
}

static void Test_splitStringTables(c::Test *t) {

	c::Test_setModule(t, "CharString splitString tables");

	//Expected values: Python str.split over the same inputs; plain constants only.
	static const SplitStringCase rows[] = {
	{ "CharString_splitString Sensitive: overlap never repeats", "aaaa", "aa",
		{ "", "", "" }, 3, c::EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator longer than string", "ab", "abc",
		{ "ab" }, 1, c::EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator equals string", "abc", "abc", { "", "" }, 2, c::EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: empty string", "", "ab", { "" }, 1, c::EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator at start and end", ",a,", ",",
		{ "", "a", "" }, 3, c::EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: consecutive overlapping separators", ",,,,", ",,",
		{ "", "", "" }, 3, c::EStringCase_Sensitive },
	{ "CharString_splitString Sensitive: separator with space", "a, b, c", ", ",
		{ "a", "b", "c" }, 3, c::EStringCase_Sensitive },
	{ "CharString_splitString Insensitive: X and x both match", "AXaXB", "x",
		{ "A", "a", "B" }, 3, c::EStringCase_Insensitive },
	{ "CharString_splitString Insensitive: unicode fold, multibyte separator", "x\xC3\x84y", "\xC3\xA4",
		{ "x", "y" }, 2, c::EStringCase_Insensitive },
	{ "CharString_splitString InsensitiveAscii: ascii fold", "aKb", "k",
		{ "a", "b" }, 2, c::EStringCase_InsensitiveAscii },
	{ "CharString_splitString InsensitiveAscii: no unicode fold, kelvin sign", "a\xE2\x84\xAA" "b", "k",
		{ "a\xE2\x84\xAA" "b" }, 1, c::EStringCase_InsensitiveAscii },
	{ "CharString_splitString InsensitiveAscii: no unicode fold, multibyte separator", "x\xC3\x84y", "\xC3\xA4",
		{ "x\xC3\x84y" }, 1, c::EStringCase_InsensitiveAscii },
	};

	for(c::U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitStringCase *row = &rows[i];
		const c::CharString s = S(row->in);
		const c::CharString sep = S(row->sep);
		c::ListCharString parts = {};
		const c::CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

		Test_assert(t, row->section, c::CharString_splitString(&split, &sep, row->casing, &t->err));

		//A fixed number of asserts per row: the whole output is folded into one bool and asserted once
		c::Bool allMatch = parts.length == row->expectedCount;

		for(c::U64 p = 0; allMatch && p < parts.length; ++p)
			allMatch = allMatch && Test_strEq(parts.ptr[p], row->expected[p]);

		Test_assert(t, row->section, allMatch);

		c::ListCharString_free(&parts, t->alloc);
	}
}

//========================= refs =========================

static void Test_splitRefs(c::Test *t) {

	c::Test_setModule(t, "CharString split refs");

	//The pieces are refs into the source: middle pieces are not null terminated (the byte after them
	// is the separator), the last piece carries the source's termination flag

	const c::CharString s = S("a,b");
	c::ListCharString parts = {};
	const c::CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

	Test_assert(t, "split refs succeeds", c::CharString_split(&split, ',', c::EStringCase_Sensitive, &t->err));
	Test_assert(t, "split refs count", parts.length == 2);
	Test_assert(t, "split refs pointers", parts.length == 2 && parts.ptr[0].ptr == s.ptr && parts.ptr[1].ptr == s.ptr + 2);

	//A const-ref source makes the pieces const refs: the only thing the isConstRef branch decides
	Test_assert(t, "split refs isConstRef", (
		parts.length == 2 &&
		c::CharString_isConstRef(parts.ptr[0]) &&
		c::CharString_isConstRef(parts.ptr[1])
	));

	Test_assert(t, "split refs middle not terminated", parts.length == 2 && !c::CharString_isNullTerminated(parts.ptr[0]));
	Test_assert(t, "split refs last terminated", parts.length == 2 && c::CharString_isNullTerminated(parts.ptr[1]));

	//Freeing the list must not free or corrupt the source
	c::ListCharString_free(&parts, t->alloc);
	Test_assert(t, "split refs source intact", Test_strEq(s, "a,b"));

	//An owned source: the pieces still point into it, and the copy outlives the list
	c::CharString copy = c::CharString_createNull();

	Test_assert(t, "split refs copy", c::CharString_createCopy(S("x,y"), t->alloc, &copy, &t->err));
	Test_assert(t, "split refs copy is owned", !c::CharString_isConstRef(copy));

	c::ListCharString parts2 = {};
	const c::CharStringSplit split2 = { .s = &copy, .allocator = t->alloc, .result = &parts2 };

	Test_assert(t, "split refs owned source", c::CharString_split(&split2, ',', c::EStringCase_Sensitive, &t->err));
	Test_assert(t, "split refs owned ptr 0", parts2.length == 2 && parts2.ptr[0].ptr == copy.ptr);
	Test_assert(t, "split refs owned ptr 1", parts2.length == 2 && parts2.ptr[1].ptr == copy.ptr + 2);

	//An owned source makes the pieces mutable refs: refs into the source, but not const refs
	Test_assert(t, "split refs owned pieces not const refs", (
		parts2.length == 2 &&
		c::CharString_isRef(parts2.ptr[0]) && !c::CharString_isConstRef(parts2.ptr[0]) &&
		c::CharString_isRef(parts2.ptr[1]) && !c::CharString_isConstRef(parts2.ptr[1])
	));

	c::ListCharString_free(&parts2, t->alloc);
	Test_assert(t, "split refs copy intact after list free", Test_strEq(copy, "x,y"));

	c::CharString_free(&copy, t->alloc);

	//The same ref semantics for CharString_splitString, with a multi char separator so the pieces
	// and the termination flags come from the separator match, not from a single char position
	const c::CharString sep = S("::");
	const c::CharString s2 = S("a::b");
	c::ListCharString parts3 = {};
	const c::CharStringSplit split3 = { .s = &s2, .allocator = t->alloc, .result = &parts3 };

	Test_assert(t, "splitString refs succeeds", c::CharString_splitString(&split3, &sep, c::EStringCase_Sensitive, &t->err));
	Test_assert(t, "splitString refs count", parts3.length == 2);
	Test_assert(t, "splitString refs pointers", (
		parts3.length == 2 &&
		parts3.ptr[0].ptr == s2.ptr &&
		parts3.ptr[1].ptr == s2.ptr + 3
	));

	//A const-ref source makes the pieces const refs: the only thing the isConstRef branch decides
	Test_assert(t, "splitString refs isConstRef", (
		parts3.length == 2 &&
		c::CharString_isConstRef(parts3.ptr[0]) &&
		c::CharString_isConstRef(parts3.ptr[1])
	));

	Test_assert(t, "splitString refs middle not terminated", (
		parts3.length == 2 &&
		!c::CharString_isNullTerminated(parts3.ptr[0])
	));

	Test_assert(t, "splitString refs last terminated", parts3.length == 2 && c::CharString_isNullTerminated(parts3.ptr[1]));

	c::ListCharString_free(&parts3, t->alloc);
	Test_assert(t, "splitString refs source intact", Test_strEq(s2, "a::b"));

	//An owned source for splitString too: the pieces still point into the copy
	c::CharString copy2 = c::CharString_createNull();

	Test_assert(t, "splitString refs copy", c::CharString_createCopy(S("x::y"), t->alloc, &copy2, &t->err));
	Test_assert(t, "splitString refs copy is owned", !c::CharString_isConstRef(copy2));

	c::ListCharString parts4 = {};
	const c::CharStringSplit split4 = { .s = &copy2, .allocator = t->alloc, .result = &parts4 };

	Test_assert(t, "splitString refs owned source",
		c::CharString_splitString(&split4, &sep, c::EStringCase_Sensitive, &t->err)
	);

	Test_assert(t, "splitString refs owned ptr 0", parts4.length == 2 && parts4.ptr[0].ptr == copy2.ptr);
	Test_assert(t, "splitString refs owned ptr 1", parts4.length == 2 && parts4.ptr[1].ptr == copy2.ptr + 3);

	//An owned source makes the pieces mutable refs: refs into the source, but not const refs
	Test_assert(t, "splitString refs owned pieces not const refs", (
		parts4.length == 2 &&
		c::CharString_isRef(parts4.ptr[0]) && !c::CharString_isConstRef(parts4.ptr[0]) &&
		c::CharString_isRef(parts4.ptr[1]) && !c::CharString_isConstRef(parts4.ptr[1])
	));

	c::ListCharString_free(&parts4, t->alloc);
	Test_assert(t, "splitString refs copy intact after list free", Test_strEq(copy2, "x::y"));

	c::CharString_free(&copy2, t->alloc);
}

//========================= errors =========================

static void Test_splitErrors(c::Test *t) {

	c::Test_setModule(t, "CharString split errors");

	const c::CharString s = S("a,b");
	const c::CharString other = S(",");
	c::ListCharString parts = {};
	c::Error err = c::Error_none();

	//CharString_split: NULL split is param 0, NULL split->s is param 1, both NullPointer.
	//Every refusal runs once with a real Error and once with e_rr NULL, and leaves parts untouched.
	err = c::Error_none();
	Test_assert(t, "split NULL split fails", !c::CharString_split(NULL, ',', c::EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL split error", err.genericError == c::EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "split NULL split without Error*", !c::CharString_split(NULL, ',', c::EStringCase_Sensitive, NULL));

	const c::CharStringSplit noS = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = c::Error_none();
	Test_assert(t, "split NULL s fails", !c::CharString_split(&noS, ',', c::EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL s error", err.genericError == c::EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "split NULL s without Error*", !c::CharString_split(&noS, ',', c::EStringCase_Sensitive, NULL));
	Test_assert(t, "split NULL s output untouched", !parts.ptr && !parts.length);

	//A NULL allocator reaches Buffer_allocBitsInternal, which rejects it with NullPointer as well
	const c::CharStringSplit noAlloc = { .s = &s, .allocator = NULL, .result = &parts };

	err = c::Error_none();
	Test_assert(t, "split NULL allocator fails", !c::CharString_split(&noAlloc, ',', c::EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL allocator error", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "split NULL allocator without Error*", !c::CharString_split(&noAlloc, ',', c::EStringCase_Sensitive, NULL));
	Test_assert(t, "split NULL allocator output untouched", !parts.ptr && !parts.length);

	//CharString_splitString: NULL split or NULL s is param 0, NULL other is param 1
	err = c::Error_none();
	Test_assert(t, "splitString NULL split fails", !c::CharString_splitString(NULL, &other, c::EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL split error", err.genericError == c::EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "splitString NULL split without Error*",
		!c::CharString_splitString(NULL, &other, c::EStringCase_Sensitive, NULL)
	);

	const c::CharStringSplit noS2 = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = c::Error_none();
	Test_assert(t, "splitString NULL s fails", !c::CharString_splitString(&noS2, &other, c::EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL s error", err.genericError == c::EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "splitString NULL s without Error*",
		!c::CharString_splitString(&noS2, &other, c::EStringCase_Sensitive, NULL)
	);

	Test_assert(t, "splitString NULL s output untouched", !parts.ptr && !parts.length);

	const c::CharStringSplit noOther = { .s = &s, .allocator = t->alloc, .result = &parts };

	err = c::Error_none();
	Test_assert(t, "splitString NULL other fails", !c::CharString_splitString(&noOther, NULL, c::EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL other error", err.genericError == c::EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "splitString NULL other without Error*",
		!c::CharString_splitString(&noOther, NULL, c::EStringCase_Sensitive, NULL)
	);

	Test_assert(t, "splitString NULL other output untouched", !parts.ptr && !parts.length);
}

//========================= allocation failure =========================

typedef struct SplitFailAllocator {
	const c::Allocator *alloc;
	c::U64 calls, live;
} SplitFailAllocator;

//The Allocator stores these pointers and the C code calls them through them, so they are defined with
// C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function
// type, the same reason test_platforms_hpp.cpp defines its File_foreach callback here.
extern "C" {
	static c::Bool SplitFail_alloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		c::Bool s_uccess = true;
		SplitFailAllocator *state = (SplitFailAllocator*) allocator;

		if(++state->calls == 1)
			retError(clean, c::Error_outOfMemory(0, "SplitFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void SplitFail_free(void *allocator, c::Buffer buffer) {

		SplitFailAllocator *state = (SplitFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

static void Test_splitAllocFailure(c::Test *t) {

	c::Test_setModule(t, "CharString split allocation failure");

	const c::CharString s = S("a,b");
	const c::CharString sep = S(",");

	//CharString_split: the injected failure lands on the list allocation
	SplitFailAllocator state = { .alloc = t->alloc };
	const c::Allocator alloc = { .ptr = &state, .alloc = SplitFail_alloc, .free = SplitFail_free };
	c::ListCharString parts = {};
	const c::CharStringSplit split = { .s = &s, .allocator = &alloc, .result = &parts };
	c::Error err = c::Error_none();

	Test_assert(t, "split allocation fails", !c::CharString_split(&split, ',', c::EStringCase_Sensitive, &err));
	Test_assert(t, "split allocation error", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "split allocation output untouched", !parts.ptr && !parts.length);
	Test_assert(t, "split allocation failed on first allocation", state.calls == 1 && !state.live);

	//The same failure with e_rr NULL; a fresh state so it fires on the first allocation again
	SplitFailAllocator state2 = { .alloc = t->alloc };
	const c::Allocator alloc2 = { .ptr = &state2, .alloc = SplitFail_alloc, .free = SplitFail_free };
	c::ListCharString parts2 = {};
	const c::CharStringSplit split2 = { .s = &s, .allocator = &alloc2, .result = &parts2 };

	Test_assert(t, "split allocation without Error* fails", !c::CharString_split(&split2, ',', c::EStringCase_Sensitive, NULL));
	Test_assert(t, "split allocation without Error* output untouched", !parts2.ptr && !parts2.length);
	Test_assert(t, "split allocation without Error* failed on first allocation", state2.calls == 1 && !state2.live);

	//CharString_splitString allocates its list the same way, so the same failure reaches it
	SplitFailAllocator state3 = { .alloc = t->alloc };
	const c::Allocator alloc3 = { .ptr = &state3, .alloc = SplitFail_alloc, .free = SplitFail_free };
	c::ListCharString parts3 = {};
	const c::CharStringSplit split3 = { .s = &s, .allocator = &alloc3, .result = &parts3 };
	c::Error err3 = c::Error_none();

	Test_assert(t, "splitString allocation fails", !c::CharString_splitString(&split3, &sep, c::EStringCase_Sensitive, &err3));
	Test_assert(t, "splitString allocation error", err3.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "splitString allocation output untouched", !parts3.ptr && !parts3.length);
	Test_assert(t, "splitString allocation failed on first allocation", state3.calls == 1 && !state3.live);

	//And with e_rr NULL, fresh state again
	SplitFailAllocator state4 = { .alloc = t->alloc };
	const c::Allocator alloc4 = { .ptr = &state4, .alloc = SplitFail_alloc, .free = SplitFail_free };
	c::ListCharString parts4 = {};
	const c::CharStringSplit split4 = { .s = &s, .allocator = &alloc4, .result = &parts4 };

	Test_assert(t, "splitString allocation without Error* fails",
		!c::CharString_splitString(&split4, &sep, c::EStringCase_Sensitive, NULL)
	);

	Test_assert(t, "splitString allocation without Error* output untouched", !parts4.ptr && !parts4.length);
	Test_assert(t, "splitString allocation without Error* failed on first allocation", state4.calls == 1 && !state4.live);
}

extern "C" void Test_stringSplitAll(c::Test *t) {

	Test_splitTables(t);
	Test_splitStringTables(t);
	Test_splitRefs(t);
	Test_splitErrors(t);
	Test_splitAllocFailure(t);
}
