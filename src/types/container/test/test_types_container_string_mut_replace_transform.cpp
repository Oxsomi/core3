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

//types/container/test/test_types_container_string_mut_replace_transform.cpp
//Replace/replaceAll/transform/toLower/toUpper/formatPath rows main suites lack; basic and UTF-8 transform rows live in main.

#include "types/container/string.hpp"

//The C test framework is declared inside oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"

	//A failing allocator that refuses every allocation with OutOfMemory, so CharString_transform reports
	// its allocation failure branch instead of it being assumed; the free side delegates to the tracked allocator.

	struct TransformFailAllocator {
		const Allocator *alloc;
		U64 calls;
	};

	//The Allocator function pointers come from a C header, so the two callbacks get C language linkage:
	//-fsanitize=function reads a C++ function type as a call through an incorrect function type.

	extern "C" {

		static Bool TransformFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

			Bool s_uccess = true;
			TransformFailAllocator *state = (TransformFailAllocator*) allocator;

			(void) length;
			(void) output;

			++state->calls;
			retError(clean, Error_outOfMemory(0, "TransformFail_alloc() injected an allocation failure"));

clean:
			return s_uccess;
		}

		static void TransformFail_free(void *allocator, Buffer buffer) {

			TransformFailAllocator *state = (TransformFailAllocator*) allocator;

			state->alloc->free(state->alloc->ptr, buffer);
		}

	}

	//Creates a managed heap copy of a NUL terminated string through the tracked test allocator, so every
	// mutation lands in memory the allocator tracks and the NUL at ptr[length] is guaranteed.

	static Bool Test_mutableCopy(Test *t, const C8 *str, CharString *out) {
		return CharString_createCopy(CharString_createRefCStrConst(str), t->alloc, out, &t->err);
	}

	//The transform folds ASCII only: every byte 0x80 and up passes through, so the expected map over 0..255
	// is the ASCII case flip; the loop counts the bytes that differ from it and asserts once after the loop.

	static void Test_transformAllBytes(Test *t) {

		U8 buf[257];

		for (U64 i = 0; i < 256; ++i)
			buf[i] = (U8) i;
		buf[256] = '\0';

		CharString source = CharString_createRefSized((C8*) buf, 256, true);
		CharString s = CharString_createNull();
		U64 lowerBad = 0;
		U64 upperBad = 0;

		Test_assert(t, "all bytes copy from a mutable ref", CharString_createCopy(source, t->alloc, &s, &t->err));
		Test_assert(t, "all bytes copy has length 256", CharString_length(s) == 256);

		Test_assert(t, "toLower over all bytes succeeds", CharString_toLower(&s, t->alloc, &t->err));

		for (U64 i = 0; i < 256; ++i) {
			const U8 expected = (buf[i] >= 'A' && buf[i] <= 'Z') ? (U8) (buf[i] + 32) : buf[i];
			lowerBad += ((U8) s.ptr[i] != expected);
		}

		Test_assert(t, "toLower folds only ASCII A-Z over all bytes", !lowerBad);
		Test_assert(t, "toLower leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);

		Test_assert(t, "second all bytes copy from the untouched source", CharString_createCopy(source, t->alloc, &s, &t->err));
		Test_assert(t, "toUpper over all bytes succeeds", CharString_toUpper(&s, t->alloc, &t->err));

		for (U64 i = 0; i < 256; ++i) {
			const U8 expected = (buf[i] >= 'a' && buf[i] <= 'z') ? (U8) (buf[i] - 32) : buf[i];
			upperBad += ((U8) s.ptr[i] != expected);
		}

		Test_assert(t, "toUpper folds only ASCII a-z over all bytes", !upperBad);
		Test_assert(t, "toUpper leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);
	}

	//Empty strings fold to empty, NULL strings are refused with NullPointer, and a successful transform does
	// not need an Error out param. The const ref rows pin the error kind the refusal reports.

	static void Test_transformEmptyAndNull(Test *t) {

		CharString empty = CharString_createNull();
		CharString owned = CharString_createNull();
		CharString constRef = CharString_createRefCStrConst("ABC");
		Error err = Error_none();

		Test_assert(t, "toLower on an empty string succeeds", CharString_toLower(&empty, t->alloc, &err));
		Test_assert(t, "toLower on an empty string keeps length 0", CharString_length(empty) == 0);
		Test_assert(t, "toUpper on an empty string succeeds", CharString_toUpper(&empty, t->alloc, &err));
		Test_assert(t, "toUpper on an empty string keeps length 0", CharString_length(empty) == 0);

		Test_assert(t, "toLower on an empty string succeeds with a NULL Error", CharString_toLower(&empty, t->alloc, NULL));
		Test_assert(t, "toUpper on an empty string succeeds with a NULL Error", CharString_toUpper(&empty, t->alloc, NULL));

		Test_assert(t, "setup copy for the NULL Error success row", Test_mutableCopy(t, "ABC-xyz 0123", &owned));
		Test_assert(t, "toLower with a NULL Error still folds", CharString_toLower(&owned, t->alloc, NULL));
		Test_assert(t, "toLower with a NULL Error produced the folded string",
			CharString_equalsCStringSensitive(&owned, "abc-xyz 0123")
		);

		Test_assert(t, "toLower with a NULL Error leaves a NUL at ptr[length]",
			owned.ptr[CharString_length(owned)] == '\0'
		);

		CharString_free(&owned, t->alloc);

		err = Error_none();
		Test_assert(t, "toLower on a const ref is refused", !CharString_toLower(&constRef, t->alloc, &err));
		Test_assert(t, "toLower on a const ref reports ConstData", err.genericError == EGenericError_ConstData);
		Test_assert(t, "toLower on a const ref is refused with a NULL Error too",
			!CharString_toLower(&constRef, t->alloc, NULL)
		);

		err = Error_none();
		Test_assert(t, "toUpper on a const ref is refused", !CharString_toUpper(&constRef, t->alloc, &err));
		Test_assert(t, "toUpper on a const ref reports ConstData", err.genericError == EGenericError_ConstData);
		Test_assert(t, "toUpper on a const ref is refused with a NULL Error too",
			!CharString_toUpper(&constRef, t->alloc, NULL)
		);

		Test_assert(t, "a refused const ref keeps its content", CharString_equalsCStringSensitive(&constRef, "ABC"));

		err = Error_none();
		Test_assert(t, "toLower on a NULL string is refused", !CharString_toLower(NULL, t->alloc, &err));
		Test_assert(t, "toLower on a NULL string reports NullPointer", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "toLower on a NULL string is refused with a NULL Error too", !CharString_toLower(NULL, t->alloc, NULL));
	}

	//U+023A (0xC8 0xBA) folds to a code point that needs three bytes, so toLower rebuilds through the
	// allocator; with the failing allocator that rebuild must report OutOfMemory and leave the string unchanged.

	static void Test_transformRebuildFailure(Test *t) {

		TransformFailAllocator state = { .alloc = t->alloc };
		const Allocator alloc = { .ptr = &state, .alloc = TransformFail_alloc, .free = TransformFail_free };
		CharString s = CharString_createNull();
		const C8 uh023A[] = "\xC8\xBA";
		Error err = Error_none();

		Test_assert(t, "setup copy of the U+023A pair", Test_mutableCopy(t, uh023A, &s));
		Test_assert(t, "setup copy has length 2", CharString_length(s) == 2);

		Test_assert(t, "toLower rebuild failure is reported", !CharString_toLower(&s, &alloc, &err));
		Test_assert(t, "toLower rebuild failure reports OutOfMemory", err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "the failing allocator was asked for memory", state.calls >= 1);
		Test_assert(t, "the failed rebuild leaves the string untouched", CharString_length(s) == 2
			&& (U8) s.ptr[0] == 0xC8 && (U8) s.ptr[1] == 0xBA
		);

		CharString_free(&s, t->alloc);
	}

	//One ReplaceRow per replace call: source, window, case flag, the two bytes, first or last match, expected outcome.
	//CharString_replace swaps the byte in the window and reports success even with nothing to swap; it never refuses a window.

	struct ReplaceRow {
		const C8 *desc;
		const C8 *source;
		const C8 *expected;
		U64 off;
		U64 len;
		EStringCase caseSensitive;
		C8 from;
		C8 to;
		Bool isFirst;
		Bool expectOk;
	};

	static const ReplaceRow replaceRows[] = {
		{ "replace of an absent byte", "banana", "banana", 0, 0, EStringCase_Sensitive, 'z', 'x', true, true },
		{ "replace inside a window", "banana", "banxna", 3, 0, EStringCase_Sensitive, 'a', 'x', true, true },
		{ "replace inside a short window", "banana", "bxnana", 0, 2, EStringCase_Sensitive, 'a', 'x', false, true },
		{ "replace at the exact limit", "banana", "bananx", 5, 1, EStringCase_Sensitive, 'a', 'x', true, true },
		{ "replace one past the limit", "banana", "banana", 5, 2, EStringCase_Sensitive, 'a', 'x', true, true },
		{ "replace with the same byte", "banana", "banana", 0, 0, EStringCase_Sensitive, 'a', 'a', true, true },
		{ "sensitive replace", "bAnana", "bAnxna", 0, 0, EStringCase_Sensitive, 'a', 'x', true, true },
		{ "insensitive replace", "bAnana", "bxnana", 0, 0, EStringCase_Insensitive, 'a', 'x', true, true },
		{ "insensitive replace of the last match", "bananA", "bananx", 0, 0, EStringCase_Insensitive, 'a', 'x', false, true },
		{ "replace past the end", "banana", "banana", 10, 0, EStringCase_Sensitive, 'a', 'x', true, true },
	};

	static const ReplaceRow replaceAllRows[] = {
		{ "replaceAll exact fit", "aaa", "axx", 1, 2, EStringCase_Sensitive, 'a', 'x', true, true },
		{ "replaceAll offset at end", "aaa", "aaa", 3, 0, EStringCase_Sensitive, 'a', 'x', true, false },
		{ "replaceAll swap in one pass", "ab", "bb", 0, 0, EStringCase_Sensitive, 'a', 'b', true, true },
	};

	//The runner checks the NUL at ptr[length] once for every row instead of every row repeating it: a one-byte
	// write has to leave the NUL in place, not just the length flag.

	static void runReplaceRows(Test *t, const ReplaceRow *rows, U64 count, Bool isAll) {

		for (U64 r = 0; r < count; ++r) {

			const ReplaceRow *row = &rows[r];
			CharString s = CharString_createNull();
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = row->caseSensitive, .off = row->off, .len = row->len };

			Test_assert(t, row->desc, Test_mutableCopy(t, row->source, &s));

			Bool ok;

			if (isAll)
				ok = CharString_replaceAll(&replace, row->from, row->to);
			else
				ok = CharString_replace(&replace, row->from, row->to, row->isFirst);

			Test_assert(t, row->desc, ok == row->expectOk);
			Test_assert(t, row->desc, CharString_equalsCStringSensitive(&s, row->expected));
			Test_assert(t, row->desc, s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}
	}

	static void Test_replace(Test *t) {

		runReplaceRows(t, replaceRows, sizeof(replaceRows) / sizeof(replaceRows[0]), false);

		CharString constRef = CharString_createRefCStrConst("ABC");

		Test_assert(t, "replace with a NULL struct reports failure", !CharString_replace(NULL, 'a', 'x', true));

		{
			CharStringReplaceErase replace = { .s = NULL, .caseSensitive = EStringCase_Sensitive };
			Test_assert(t, "replace with a NULL string reports failure", !CharString_replace(&replace, 'a', 'x', true));
		}

		{
			CharStringReplaceErase replace = { .s = &constRef, .caseSensitive = EStringCase_Sensitive };
			Test_assert(t, "replace on a const ref reports failure", !CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "replace on a const ref leaves the string alone",
				CharString_equalsCStringSensitive(&constRef, "ABC")
			);
		}
	}

	//One ReplaceRow per replaceAll call: window, case flag, the two bytes, expected outcome.
	//CharString_replaceAll swaps every matching byte in the window in one pass; refuses NULL, const ref and past-end windows.

	static void Test_replaceAll(Test *t) {

		runReplaceRows(t, replaceAllRows, sizeof(replaceAllRows) / sizeof(replaceAllRows[0]), true);

		Test_assert(t, "replaceAll with a NULL struct reports failure", !CharString_replaceAll(NULL, 'a', 'x'));

		{
			CharStringReplaceErase replace = { .s = NULL, .caseSensitive = EStringCase_Sensitive };
			Test_assert(t, "replaceAll with a NULL string reports failure", !CharString_replaceAll(&replace, 'a', 'x'));
		}
	}

	//CharString_formatPath turns every backslash into a forward slash through a whole-string replaceAll: it
	// refuses a const ref and leaves a string with no backslash untouched.

	static void Test_formatPath(Test *t) {

		CharString s = CharString_createNull();
		CharString constRef = CharString_createRefCStrConst("ABC");

		Test_assert(t, "setup no backslash copy", Test_mutableCopy(t, "abc", &s));
		Test_assert(t, "formatPath without backslash reports success", CharString_formatPath(&s));
		Test_assert(t, "formatPath without backslash leaves it alone", CharString_equalsCStringSensitive(&s, "abc"));

		CharString_free(&s, t->alloc);

		Test_assert(t, "formatPath on a const ref reports failure", !CharString_formatPath(&constRef));
		Test_assert(t, "formatPath on a const ref leaves it alone", CharString_equalsCStringSensitive(&constRef, "ABC"));
	}

}}

using namespace oxc::c;

//The container suite entry point: sets the module once and runs the six sections in order.

extern "C" void Test_stringMutReplaceTransform(Test *t) {

	Test_setModule(t, "CharString replace transform");

	Test_transformAllBytes(t);
	Test_transformEmptyAndNull(t);
	Test_transformRebuildFailure(t);
	Test_replace(t);
	Test_replaceAll(t);
	Test_formatPath(t);
}
