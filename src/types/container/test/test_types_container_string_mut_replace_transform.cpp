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
//
//Direct tests for CharString_replace, CharString_replaceAll, CharString_transform, CharString_toLower,
//CharString_toUpper and the inline CharString_formatPath normalizer. The all byte row computes its expected
//map in C, the multi-byte rows lay their bytes by hand from the Unicode data.

#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so include it inside oxc::c (after the wrappers,
//which already pulled the C string headers into oxc::c). Its declarations then live in oxc::c with C
//linkage, matching the C-compiled framework, and share the oxc::c::Allocator / Error types, so t->alloc
//is already an oxc::c::Allocator* (no cast, no shim).

namespace oxc { namespace c {
	#include "types/test/test.h"

	//A failing allocator that refuses every allocation with OutOfMemory, so the rebuild path of
	//CharString_transform reports its allocation failure branch instead of it being assumed. The free side
	//delegates to the tracked test allocator, which the Allocator contract requires.

	struct TransformFailAllocator {
		const Allocator *alloc;
		U64 calls;
	};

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

	//Creates a managed heap copy of a NUL terminated string through the tracked test allocator, so every
	//mutation lands in memory the allocator tracks and the NUL at ptr[length] is guaranteed.

	static Bool Test_mutableCopy(Test *t, const C8 *str, CharString *out) {
		return CharString_createCopy(CharString_createRefCStrConst(str), t->alloc, out, &t->err);
	}

	//The transform folds ASCII only: every byte 0x80 and up is a one byte run that is invalid UTF-8 on its
	//own and passes through, so the expected map over 0..255 is the ASCII case flip and nothing else. The
	//loop counts the bytes that differ from that rule and asserts once after it; no generated tables.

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

	//Valid multi-byte UTF-8 through CharString_transform, one row group per path: a same-length mapping in
	//place, a shrinking and a growing mapping that succeed through the tracked allocator, EStringTransform_None
	//as a no-op, a length-changing mapping on a ref, and valid UTF-8 mixed with a stray invalid byte.

	static void Test_transformUtf8(Test *t) {

		CharString s = CharString_createNull();

		//a. Same-length mapping in place: e-acute up to E-acute and back down again, on a heap copy

		Test_assert(t, "utf8 setup same length copy", Test_mutableCopy(t, "\xC3\xA9", &s));
		Test_assert(t, "utf8 toUpper same length succeeds", CharString_toUpper(&s, t->alloc, &t->err));
		Test_assert(t, "utf8 toUpper same length produced E-acute", CharString_equalsCStringSensitive(&s, "\xC3\x89"));
		Test_assert(t, "utf8 toUpper same length keeps length 2", CharString_length(s) == 2);
		Test_assert(t, "utf8 toUpper same length leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		Test_assert(t, "utf8 toLower same length succeeds", CharString_toLower(&s, t->alloc, &t->err));
		Test_assert(t, "utf8 toLower same length produced e-acute", CharString_equalsCStringSensitive(&s, "\xC3\xA9"));
		Test_assert(t, "utf8 toLower same length leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);

		//b. Shrinking mapping through the allocator: U+212A KELVIN SIGN, three bytes, lowers to 'k', one
		//byte, so the string is rebuilt; the suite's end of run leak check is what sees the old buffer freed

		Test_assert(t, "utf8 setup shrink copy", Test_mutableCopy(t, "\xE2\x84\xAA", &s));
		Test_assert(t, "utf8 toLower shrink succeeds", CharString_toLower(&s, t->alloc, &t->err));
		Test_assert(t, "utf8 toLower shrink produced k", CharString_equalsCStringSensitive(&s, "k"));
		Test_assert(t, "utf8 toLower shrink has length 1", CharString_length(s) == 1);
		Test_assert(t, "utf8 toLower shrink leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);

		//c. Growing mapping through the allocator: U+023A, two bytes, lowers to U+2C65, three bytes, the same
		//pair the failing allocator row drives into OutOfMemory, here with the real tracked allocator

		Test_assert(t, "utf8 setup grow copy", Test_mutableCopy(t, "\xC8\xBA", &s));
		Test_assert(t, "utf8 toLower grow succeeds", CharString_toLower(&s, t->alloc, &t->err));
		Test_assert(t, "utf8 toLower grow produced U+2C65", CharString_equalsCStringSensitive(&s, "\xE2\xB1\xA5"));
		Test_assert(t, "utf8 toLower grow has length 3", CharString_length(s) == 3);
		Test_assert(t, "utf8 toLower grow leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);

		//d. EStringTransform_None leaves a mixed ASCII/UTF-8 string alone, and a const ref is refused
		//before the None check runs, so the refusal kind is pinned here too

		Test_assert(t, "utf8 setup none copy", Test_mutableCopy(t, "a\xC3\xA9Z", &s));
		Test_assert(t, "utf8 transform None succeeds", CharString_transform(&s, EStringTransform_None, t->alloc, &t->err));
		Test_assert(t, "utf8 transform None leaves the string alone", CharString_equalsCStringSensitive(&s, "a\xC3\xA9Z"));
		Test_assert(t, "utf8 transform None leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);

		CharString constRef = CharString_createRefCStrConst("a\xC3\xA9");
		Error err = Error_none();

		Test_assert(t, "utf8 None on a const ref is refused",
			!CharString_transform(&constRef, EStringTransform_None, t->alloc, &err)
		);

		Test_assert(t, "utf8 None on a const ref reports ConstData", err.genericError == EGenericError_ConstData);
		Test_assert(t, "utf8 None on a const ref leaves it alone", CharString_equalsCStringSensitive(&constRef, "a\xC3\xA9"));

		//e. A length-changing mapping on a ref is refused: a ref cannot be rebuilt, so the string stays
		//untouched and the error says InvalidOperation

		C8 growBuf[] = "\xC8\xBA";
		CharString growRef = CharString_createRefSized(growBuf, 2, true);
		Error growErr = Error_none();

		Test_assert(t, "utf8 grow on a ref is refused", !CharString_toLower(&growRef, t->alloc, &growErr));
		Test_assert(t, "utf8 grow on a ref reports InvalidOperation",
			growErr.genericError == EGenericError_InvalidOperation
		);

		Test_assert(t, "utf8 grow on a ref leaves the bytes alone", (U8) growBuf[0] == 0xC8 && (U8) growBuf[1] == 0xBA);
		Test_assert(t, "utf8 grow on a ref keeps length 2", CharString_length(growRef) == 2);

		CharString_free(&growRef, t->alloc);

		//f. Valid UTF-8 mixed with a stray invalid byte: the invalid byte passes through untouched

		Test_assert(t, "utf8 setup stray invalid byte copy", Test_mutableCopy(t, "A\xFF" "b\xC3\xA9", &s));
		Test_assert(t, "utf8 toLower with a stray invalid byte succeeds", CharString_toLower(&s, t->alloc, &t->err));
		Test_assert(t, "utf8 stray invalid byte passed through and folded",
			CharString_equalsCStringSensitive(&s, "a\xFF" "b\xC3\xA9")
		);

		Test_assert(t, "utf8 stray invalid byte keeps length 5", CharString_length(s) == 5);
		Test_assert(t, "utf8 stray invalid byte leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);
	}

	//Empty strings fold to empty, NULL strings are refused with NullPointer, and a successful transform does
	//not need an Error out param. The const ref rows pin the error kind the refusal reports.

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

	//U+023A (0xC8 0xBA) folds to a code point that needs three bytes, so toLower has to rebuild the string
	//through the allocator. With the failing allocator that rebuild must report OutOfMemory and leave the
	//string unchanged.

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

	//CharString_replace swaps the first or last matching byte inside the [off, off + len) window and reports
	//success even when there is nothing to swap. Unlike CharString_replaceAll it never refuses an out of range
	//window; the window and the case flag come from the struct. The two insensitive flags fold a single C8
	//identically (C8_caseVariants is ASCII only for both), so one insensitive row covers the family. Each row
	//builds its own replace struct because the fields differ per row.

	static void Test_replace(Test *t) {

		CharString s = CharString_createNull();
		CharString constRef = CharString_createRefCStrConst("ABC");

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup first replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace first reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "replace first produced bxnana", CharString_equalsCStringSensitive(&s, "bxnana"));
			Test_assert(t, "replace first leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup last replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace last reports success", CharString_replace(&replace, 'a', 'x', false));
			Test_assert(t, "replace last produced bananx", CharString_equalsCStringSensitive(&s, "bananx"));
			Test_assert(t, "replace last leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup start replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace at the start reports success", CharString_replace(&replace, 'b', 'x', true));
			Test_assert(t, "replace at the start produced xanana", CharString_equalsCStringSensitive(&s, "xanana"));
			Test_assert(t, "replace at the start leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup unique end replace copy", Test_mutableCopy(t, "bcdefa", &s));
			Test_assert(t, "replace unique at the end reports success", CharString_replace(&replace, 'a', 'x', false));
			Test_assert(t, "replace unique at the end produced bcdefx", CharString_equalsCStringSensitive(&s, "bcdefx"));
			Test_assert(t, "replace unique at the end leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup absent replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace of an absent byte reports success", CharString_replace(&replace, 'z', 'x', true));
			Test_assert(t, "replace of an absent byte leaves the string alone",
				CharString_equalsCStringSensitive(&s, "banana")
			);

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 3 };

			Test_assert(t, "setup window replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace inside a window reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "replace inside a window produced banxna", CharString_equalsCStringSensitive(&s, "banxna"));
			Test_assert(t, "replace inside a window leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .len = 2 };

			Test_assert(t, "setup short window replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace inside a short window reports success", CharString_replace(&replace, 'a', 'x', false));
			Test_assert(t, "replace inside a short window produced bxnana", CharString_equalsCStringSensitive(&s, "bxnana"));
			Test_assert(t, "replace inside a short window leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 5, .len = 1 };

			Test_assert(t, "setup exact limit replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace at the exact limit reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "replace at the exact limit produced bananx", CharString_equalsCStringSensitive(&s, "bananx"));
			Test_assert(t, "replace at the exact limit leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 5, .len = 2 };

			Test_assert(t, "setup past limit replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace one past the limit reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "replace one past the limit leaves the string alone",
				CharString_equalsCStringSensitive(&s, "banana")
			);

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup same byte replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace with the same byte reports success", CharString_replace(&replace, 'a', 'a', true));
			Test_assert(t, "replace with the same byte leaves the string alone",
				CharString_equalsCStringSensitive(&s, "banana")
			);

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup sensitive replace copy", Test_mutableCopy(t, "bAnana", &s));
			Test_assert(t, "sensitive replace reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "sensitive replace produced bAnxna", CharString_equalsCStringSensitive(&s, "bAnxna"));
			Test_assert(t, "sensitive replace leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Insensitive };

			Test_assert(t, "setup insensitive replace copy", Test_mutableCopy(t, "bAnana", &s));
			Test_assert(t, "insensitive replace reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "insensitive replace produced bxnana", CharString_equalsCStringSensitive(&s, "bxnana"));
			Test_assert(t, "insensitive replace leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Insensitive };

			Test_assert(t, "setup insensitive last replace copy", Test_mutableCopy(t, "bananA", &s));
			Test_assert(t, "insensitive replace of the last match reports success",
				CharString_replace(&replace, 'a', 'x', false)
			);

			Test_assert(t, "insensitive replace of the last match produced bananx",
				CharString_equalsCStringSensitive(&s, "bananx")
			);

			Test_assert(t, "insensitive replace of the last match leaves a NUL at ptr[length]",
				s.ptr[CharString_length(s)] == '\0'
			);

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 10 };

			Test_assert(t, "setup past end replace copy", Test_mutableCopy(t, "banana", &s));
			Test_assert(t, "replace past the end reports success", CharString_replace(&replace, 'a', 'x', true));
			Test_assert(t, "replace past the end leaves the string alone", CharString_equalsCStringSensitive(&s, "banana"));

			CharString_free(&s, t->alloc);
		}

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

	//CharString_replaceAll swaps every matching byte inside the [off, off + len) window in a single pass. It
	//refuses a NULL struct, a NULL string, a const ref, an offset at or past the end, and a window that runs
	//past the end; an empty window length means up to the end. The two insensitive flags fold a single C8
	//identically (C8_caseVariants is ASCII only for both), so one insensitive row covers the family.

	static void Test_replaceAll(Test *t) {

		CharString s = CharString_createNull();
		CharString empty = CharString_createNull();
		CharString constRef = CharString_createRefCStrConst("ABC");

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup replaceAll copy", Test_mutableCopy(t, "aaa", &s));
			Test_assert(t, "replaceAll reports success", CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "replaceAll produced xxx", CharString_equalsCStringSensitive(&s, "xxx"));
			Test_assert(t, "replaceAll leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 1, .len = 1 };

			Test_assert(t, "setup window replaceAll copy", Test_mutableCopy(t, "aaa", &s));
			Test_assert(t, "replaceAll inside a window reports success", CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "replaceAll inside a window produced axa", CharString_equalsCStringSensitive(&s, "axa"));
			Test_assert(t, "replaceAll inside a window leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 1, .len = 2 };

			Test_assert(t, "setup exact fit replaceAll copy", Test_mutableCopy(t, "aaa", &s));
			Test_assert(t, "replaceAll exact fit reports success", CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "replaceAll exact fit produced axx", CharString_equalsCStringSensitive(&s, "axx"));
			Test_assert(t, "replaceAll exact fit leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 1, .len = 3 };

			Test_assert(t, "setup limit plus one replaceAll copy", Test_mutableCopy(t, "aaa", &s));
			Test_assert(t, "replaceAll past the end reports failure", !CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "replaceAll past the end leaves it alone", CharString_equalsCStringSensitive(&s, "aaa"));

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive, .off = 3 };

			Test_assert(t, "setup offset at end replaceAll copy", Test_mutableCopy(t, "aaa", &s));
			Test_assert(t, "replaceAll offset at end reports failure", !CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "replaceAll offset at end leaves it alone", CharString_equalsCStringSensitive(&s, "aaa"));

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup swap replaceAll copy", Test_mutableCopy(t, "ab", &s));
			Test_assert(t, "replaceAll swap in one pass reports success", CharString_replaceAll(&replace, 'a', 'b'));
			Test_assert(t, "replaceAll swap in one pass produced bb", CharString_equalsCStringSensitive(&s, "bb"));
			Test_assert(t, "replaceAll swap leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &empty, .caseSensitive = EStringCase_Sensitive };
			Test_assert(t, "replaceAll on an empty string reports failure", !CharString_replaceAll(&replace, 'a', 'x'));
		}

		Test_assert(t, "replaceAll with a NULL struct reports failure", !CharString_replaceAll(NULL, 'a', 'x'));

		{
			CharStringReplaceErase replace = { .s = NULL, .caseSensitive = EStringCase_Sensitive };
			Test_assert(t, "replaceAll with a NULL string reports failure", !CharString_replaceAll(&replace, 'a', 'x'));
		}

		{
			CharStringReplaceErase replace = { .s = &constRef, .caseSensitive = EStringCase_Sensitive };
			Test_assert(t, "replaceAll on a const ref reports failure", !CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "replaceAll on a const ref leaves it alone", CharString_equalsCStringSensitive(&constRef, "ABC"));
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Insensitive };

			Test_assert(t, "setup insensitive replaceAll copy", Test_mutableCopy(t, "aAa", &s));
			Test_assert(t, "insensitive replaceAll reports success", CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "insensitive replaceAll produced xxx", CharString_equalsCStringSensitive(&s, "xxx"));
			Test_assert(t, "insensitive replaceAll leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}

		{
			CharStringReplaceErase replace = { .s = &s, .caseSensitive = EStringCase_Sensitive };

			Test_assert(t, "setup sensitive replaceAll copy", Test_mutableCopy(t, "aAa", &s));
			Test_assert(t, "sensitive replaceAll reports success", CharString_replaceAll(&replace, 'a', 'x'));
			Test_assert(t, "sensitive replaceAll produced xAx", CharString_equalsCStringSensitive(&s, "xAx"));
			Test_assert(t, "sensitive replaceAll leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

			CharString_free(&s, t->alloc);
		}
	}

	//CharString_formatPath is the inline normalizer that turns every backslash into a forward slash. It is a
	//CharString_replaceAll over the whole string, so it refuses a const ref and leaves a string with no
	//backslash untouched.

	static void Test_formatPath(Test *t) {

		CharString s = CharString_createNull();
		CharString constRef = CharString_createRefCStrConst("ABC");

		Test_assert(t, "setup formatPath copy", Test_mutableCopy(t, "a\\b\\c", &s));
		Test_assert(t, "formatPath reports success", CharString_formatPath(&s));
		Test_assert(t, "formatPath produced a/b/c", CharString_equalsCStringSensitive(&s, "a/b/c"));
		Test_assert(t, "formatPath leaves a NUL at ptr[length]", s.ptr[CharString_length(s)] == '\0');

		CharString_free(&s, t->alloc);

		Test_assert(t, "setup no backslash copy", Test_mutableCopy(t, "abc", &s));
		Test_assert(t, "formatPath without backslash reports success", CharString_formatPath(&s));
		Test_assert(t, "formatPath without backslash leaves it alone", CharString_equalsCStringSensitive(&s, "abc"));

		CharString_free(&s, t->alloc);

		Test_assert(t, "formatPath on a const ref reports failure", !CharString_formatPath(&constRef));
		Test_assert(t, "formatPath on a const ref leaves it alone", CharString_equalsCStringSensitive(&constRef, "ABC"));
	}

}}

//The container suite entry point: sets the module once and runs the seven sections in order.

extern "C" void Test_stringMutReplaceTransform(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "CharString replace transform");

	c::Test_transformAllBytes(t);
	c::Test_transformUtf8(t);
	c::Test_transformEmptyAndNull(t);
	c::Test_transformRebuildFailure(t);
	c::Test_replace(t);
	c::Test_replaceAll(t);
	c::Test_formatPath(t);
}
