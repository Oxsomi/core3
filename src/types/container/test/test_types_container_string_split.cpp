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

	static const SplitCase rows[] = {
		{ "CharString_split Sensitive: separator at start", ",a", ',', { "", "a" }, 2, EStringCase_Sensitive },
		{ "CharString_split Sensitive: separator at end", "a,", ',', { "a", "" }, 2, EStringCase_Sensitive },
		{ "CharString_split Sensitive: consecutive separators", "a,,b", ',', { "a", "", "b" }, 3, EStringCase_Sensitive },
		{ "CharString_split Sensitive: empty string", "", ',', { "" }, 1, EStringCase_Sensitive },
		{ "CharString_split Sensitive: all separators", ",,", ',', { "", "", "" }, 3, EStringCase_Sensitive },
		{ "CharString_split Insensitive: X and x both match", "aXbxc", 'x', { "a", "b", "c" }, 3, EStringCase_Insensitive },
		{ "CharString_split Insensitive: folded separator at start and end", "AXa", 'a',
			{ "", "X", "" }, 3, EStringCase_Insensitive
		},
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitCase *row = &rows[i];
		const CharString s = S(row->in);
		ListCharString parts = {};
		const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

		Test_assert(t, row->section, CharString_split(&split, row->sep, row->casing, &t->err));

		//A fixed number of asserts per row: the whole output is folded into one bool and asserted once
		Bool allMatch = parts.length == row->expectedCount;

		for(U64 p = 0; allMatch && p < parts.length; ++p)
			allMatch = allMatch && Test_strEq(parts.ptr[p], row->expected[p]);

		Test_assert(t, row->section, allMatch);

		ListCharString_free(&parts, t->alloc);
	}
}

static void Test_splitStringTables(Test *t) {

	Test_setModule(t, "CharString splitString tables");

	static const SplitStringCase rows[] = {
		{ "CharString_splitString Sensitive: overlap never repeats", "aaaa", "aa",
			{ "", "", "" }, 3, EStringCase_Sensitive
		},
		{ "CharString_splitString Sensitive: separator longer than string", "ab", "abc",
			{ "ab" }, 1, EStringCase_Sensitive
		},
		{ "CharString_splitString Sensitive: separator equals string", "abc", "abc", { "", "" }, 2, EStringCase_Sensitive },
		{ "CharString_splitString Sensitive: empty string", "", "ab", { "" }, 1, EStringCase_Sensitive },
		{ "CharString_splitString Sensitive: separator at start and end", ",a,", ",",
			{ "", "a", "" }, 3, EStringCase_Sensitive
		},
		{ "CharString_splitString Sensitive: separator with space", "a, b, c", ", ",
			{ "a", "b", "c" }, 3, EStringCase_Sensitive
		},
		{ "CharString_splitString Insensitive: X and x both match", "AXaXB", "x",
			{ "A", "a", "B" }, 3, EStringCase_Insensitive
		},
		{ "CharString_splitString Insensitive: unicode fold, multibyte separator", "x\xC3\x84y", "\xC3\xA4",
			{ "x", "y" }, 2, EStringCase_Insensitive
		},
		{ "CharString_splitString InsensitiveAscii: ascii fold", "aKb", "k",
			{ "a", "b" }, 2, EStringCase_InsensitiveAscii
		},
		{ "CharString_splitString InsensitiveAscii: no unicode fold, multibyte separator", "x\xC3\x84y", "\xC3\xA4",
			{ "x\xC3\x84y" }, 1, EStringCase_InsensitiveAscii
		},
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const SplitStringCase *row = &rows[i];
		const CharString s = S(row->in);
		const CharString sep = S(row->sep);
		ListCharString parts = {};
		const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

		Test_assert(t, row->section, CharString_splitString(&split, &sep, row->casing, &t->err));

		//A fixed number of asserts per row: the whole output is folded into one bool and asserted once
		Bool allMatch = parts.length == row->expectedCount;

		for(U64 p = 0; allMatch && p < parts.length; ++p)
			allMatch = allMatch && Test_strEq(parts.ptr[p], row->expected[p]);

		Test_assert(t, row->section, allMatch);

		ListCharString_free(&parts, t->alloc);
	}
}

//========================= refs =========================

static void Test_splitRefs(Test *t) {

	Test_setModule(t, "CharString split refs");

	//The pieces are refs into the source: middle pieces are not null terminated (the byte after them
	// is the separator), the last piece carries the source's termination flag

	const CharString s = S("a,b");
	ListCharString parts = {};
	const CharStringSplit split = { .s = &s, .allocator = t->alloc, .result = &parts };

	Test_assert(t, "split refs succeeds", CharString_split(&split, ',', EStringCase_Sensitive, &t->err));
	Test_assert(t, "split refs pointers", parts.length == 2 && parts.ptr[0].ptr == s.ptr && parts.ptr[1].ptr == s.ptr + 2);

	//A const-ref source makes the pieces const refs: the only thing the isConstRef branch decides
	Test_assert(t, "split refs isConstRef", (
		parts.length == 2 &&
		CharString_isConstRef(parts.ptr[0]) &&
		CharString_isConstRef(parts.ptr[1])
	));

	Test_assert(t, "split refs termination flags", parts.length == 2 &&
		!CharString_isNullTerminated(parts.ptr[0]) && CharString_isNullTerminated(parts.ptr[1])
	);

	ListCharString_free(&parts, t->alloc);

	//An owned source: the pieces still point into it
	CharString copy = CharString_createNull();

	Test_assert(t, "split refs copy", CharString_createCopy(S("x,y"), t->alloc, &copy, &t->err));

	ListCharString parts2 = {};
	const CharStringSplit split2 = { .s = &copy, .allocator = t->alloc, .result = &parts2 };

	Test_assert(t, "split refs owned source", CharString_split(&split2, ',', EStringCase_Sensitive, &t->err));
	Test_assert(t, "split refs owned ptr 0", parts2.length == 2 && parts2.ptr[0].ptr == copy.ptr);
	Test_assert(t, "split refs owned ptr 1", parts2.length == 2 && parts2.ptr[1].ptr == copy.ptr + 2);

	//An owned source makes the pieces mutable refs: refs into the source, but not const refs
	Test_assert(t, "split refs owned pieces not const refs", (
		parts2.length == 2 &&
		CharString_isRef(parts2.ptr[0]) && !CharString_isConstRef(parts2.ptr[0]) &&
		CharString_isRef(parts2.ptr[1]) && !CharString_isConstRef(parts2.ptr[1])
	));

	ListCharString_free(&parts2, t->alloc);
	CharString_free(&copy, t->alloc);

	//The same ref semantics for CharString_splitString, with a multi char separator so the pieces
	// and the termination flags come from the separator match, not from a single char position
	const CharString sep = S("::");
	const CharString s2 = S("a::b");
	ListCharString parts3 = {};
	const CharStringSplit split3 = { .s = &s2, .allocator = t->alloc, .result = &parts3 };

	Test_assert(t, "splitString refs succeeds", CharString_splitString(&split3, &sep, EStringCase_Sensitive, &t->err));
	Test_assert(t, "splitString refs pointers", (
		parts3.length == 2 &&
		parts3.ptr[0].ptr == s2.ptr &&
		parts3.ptr[1].ptr == s2.ptr + 3
	));

	//A const-ref source makes the pieces const refs: the only thing the isConstRef branch decides
	Test_assert(t, "splitString refs isConstRef", (
		parts3.length == 2 &&
		CharString_isConstRef(parts3.ptr[0]) &&
		CharString_isConstRef(parts3.ptr[1])
	));

	Test_assert(t, "splitString refs middle not terminated", (
		parts3.length == 2 &&
		!CharString_isNullTerminated(parts3.ptr[0])
	));

	Test_assert(t, "splitString refs last terminated", parts3.length == 2 && CharString_isNullTerminated(parts3.ptr[1]));

	ListCharString_free(&parts3, t->alloc);

	//An owned source for splitString too: the pieces still point into the copy
	CharString copy2 = CharString_createNull();

	Test_assert(t, "splitString refs copy", CharString_createCopy(S("x::y"), t->alloc, &copy2, &t->err));

	ListCharString parts4 = {};
	const CharStringSplit split4 = { .s = &copy2, .allocator = t->alloc, .result = &parts4 };

	Test_assert(t, "splitString refs owned source",
		CharString_splitString(&split4, &sep, EStringCase_Sensitive, &t->err)
	);

	Test_assert(t, "splitString refs owned ptr 0", parts4.length == 2 && parts4.ptr[0].ptr == copy2.ptr);
	Test_assert(t, "splitString refs owned ptr 1", parts4.length == 2 && parts4.ptr[1].ptr == copy2.ptr + 3);

	//An owned source makes the pieces mutable refs: refs into the source, but not const refs
	Test_assert(t, "splitString refs owned pieces not const refs", (
		parts4.length == 2 &&
		CharString_isRef(parts4.ptr[0]) && !CharString_isConstRef(parts4.ptr[0]) &&
		CharString_isRef(parts4.ptr[1]) && !CharString_isConstRef(parts4.ptr[1])
	));

	ListCharString_free(&parts4, t->alloc);
	CharString_free(&copy2, t->alloc);
}

//========================= errors =========================

static void Test_splitErrors(Test *t) {

	Test_setModule(t, "CharString split errors");

	const CharString s = S("a,b");
	const CharString other = S(",");
	ListCharString parts = {};
	Error err = Error_none();

	//CharString_split: NULL split is param 0, NULL split->s is param 1, both NullPointer.
	//Every refusal runs with a real Error and leaves parts untouched; one per function also runs with e_rr NULL.
	err = Error_none();
	Test_assert(t, "split NULL split fails", !CharString_split(NULL, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL split error", err.genericError == EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "split NULL split without Error*", !CharString_split(NULL, ',', EStringCase_Sensitive, NULL));

	const CharStringSplit noS = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	Test_assert(t, "split NULL s fails", !CharString_split(&noS, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL s error", err.genericError == EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "split NULL s output untouched", !parts.ptr && !parts.length);

	//A NULL allocator reaches Buffer_allocBitsInternal, which rejects it with NullPointer as well
	const CharStringSplit noAlloc = { .s = &s, .allocator = NULL, .result = &parts };

	err = Error_none();
	Test_assert(t, "split NULL allocator fails", !CharString_split(&noAlloc, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split NULL allocator error", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "split NULL allocator output untouched", !parts.ptr && !parts.length);

	//CharString_splitString: NULL split or NULL s is param 0, NULL other is param 1
	err = Error_none();
	Test_assert(t, "splitString NULL split fails", !CharString_splitString(NULL, &other, EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL split error", err.genericError == EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "splitString NULL split without Error*",
		!CharString_splitString(NULL, &other, EStringCase_Sensitive, NULL)
	);

	const CharStringSplit noS2 = { .s = NULL, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	Test_assert(t, "splitString NULL s fails", !CharString_splitString(&noS2, &other, EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL s error", err.genericError == EGenericError_NullPointer && err.paramId == 0);

	Test_assert(t, "splitString NULL s output untouched", !parts.ptr && !parts.length);

	const CharStringSplit noOther = { .s = &s, .allocator = t->alloc, .result = &parts };

	err = Error_none();
	Test_assert(t, "splitString NULL other fails", !CharString_splitString(&noOther, NULL, EStringCase_Sensitive, &err));
	Test_assert(t, "splitString NULL other error", err.genericError == EGenericError_NullPointer && err.paramId == 1);

	Test_assert(t, "splitString NULL other output untouched", !parts.ptr && !parts.length);
}

//========================= allocation failure =========================

typedef struct SplitFailAllocator {
	const Allocator *alloc;
	U64 calls, live;
} SplitFailAllocator;

//C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function type
extern "C" {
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
}

static void Test_splitAllocFailure(Test *t) {

	Test_setModule(t, "CharString split allocation failure");

	const CharString s = S("a,b");
	const CharString sep = S(",");

	//CharString_split: the injected failure lands on the list allocation
	SplitFailAllocator state = { .alloc = t->alloc };
	const Allocator alloc = { .ptr = &state, .alloc = SplitFail_alloc, .free = SplitFail_free };
	ListCharString parts = {};
	const CharStringSplit split = { .s = &s, .allocator = &alloc, .result = &parts };
	Error err = Error_none();

	Test_assert(t, "split allocation fails", !CharString_split(&split, ',', EStringCase_Sensitive, &err));
	Test_assert(t, "split allocation error", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "split allocation output untouched", !parts.ptr && !parts.length);
	Test_assert(t, "split allocation failed on first allocation", state.calls == 1 && !state.live);

	//CharString_splitString allocates its list the same way, so the same failure reaches it
	SplitFailAllocator state3 = { .alloc = t->alloc };
	const Allocator alloc3 = { .ptr = &state3, .alloc = SplitFail_alloc, .free = SplitFail_free };
	ListCharString parts3 = {};
	const CharStringSplit split3 = { .s = &s, .allocator = &alloc3, .result = &parts3 };
	Error err3 = Error_none();

	Test_assert(t, "splitString allocation fails", !CharString_splitString(&split3, &sep, EStringCase_Sensitive, &err3));
	Test_assert(t, "splitString allocation error", err3.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "splitString allocation output untouched", !parts3.ptr && !parts3.length);
	Test_assert(t, "splitString allocation failed on first allocation", state3.calls == 1 && !state3.live);
}

extern "C" void Test_stringSplitAll(Test *t) {

	Test_splitTables(t);
	Test_splitStringTables(t);
	Test_splitRefs(t);
	Test_splitErrors(t);
	Test_splitAllocFailure(t);
}
