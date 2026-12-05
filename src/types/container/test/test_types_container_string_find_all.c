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

//types/container/test/test_types_container_string_find_all.c
//
//CharString_findAll and CharString_findAllString: hit positions, search windows, case folding and the error paths.
//
//The expected positions are pasted from findall_oracle.py as plain constants. That model is independent of the
//implementation: Sensitive compares bytes, InsensitiveAscii folds A-Z only, Insensitive is Unicode simple case
//folding plus the documented U+0131 to i rule.
//
//findAllString is non-overlapping: after a hit the scan resumes past the bytes the match covers, which under
//Insensitive can be more than the needle's own length (U+212A Kelvin sign is 3 bytes and folds to k), so
//"aaaa" searched for "aa" is [0, 2] rather than [0, 1, 2].

#include "test_types_container_shared.h"
#include "types/base/allocator.h"
#include "types/container/string.h"
#include "types/container/string_helper.h"
#include "types/container/list_basic_types.h"

//Shorthand: a const ref to a literal, which is what the search targets are
#define S(x) CharString_createRefCStrConst(x)

#define KELVIN "\xE2\x84\xAA"     //U+212A KELVIN SIGN: 3 bytes, folds to k under Insensitive
#define DOTLESS_I "\xC4\xB1"      //U+0131 DOTLESS I: 2 bytes, folds to i under Insensitive only

//Oracle tables from findall_oracle.py, the findAll rows. NO_POSITIONS stands for every row the oracle
//reports as empty; its single element is never read because expectedLength is 0.
static const U64 FA_sensitive_all[] = { 2, 3, 9, 14, 15 };
static const U64 FA_window_off[] = { 9, 14, 15 };
static const U64 FA_window_offlen[] = { 9 };
static const U64 FA_insensitive_K[] = { 1, 3 };
static const U64 FA_insensitiveAscii_K[] = { 1, 3 };
static const U64 FA_insensitive_kelvin[] = { 4 };
static const U64 FA_insensitiveAscii_kelvin[] = { 4 };
static const U64 FA_exact_fit[] = { 2, 3, 9, 14, 15 };
static const U64 FA_H_all[] = { 0, 12 };
static const U64 NO_POSITIONS[] = { 0 };

//Oracle tables from findall_oracle.py, the findAllString rows
static const U64 FS_hello[] = { 0, 12 };
static const U64 FS_hello_window[] = { 12 };
static const U64 FS_hello_ins[] = { 0, 12 };
static const U64 FS_aaaa[] = { 0, 2 };
static const U64 FS_aaaa_ins[] = { 0, 2 };
static const U64 FS_ababab[] = { 0, 2, 4 };
static const U64 FS_kelvin_k_ins[] = { 1, 5 };
static const U64 FS_kelvin_k_ascii[] = { 5 };
static const U64 FS_kk_ins[] = { 0 };
static const U64 FS_dotless_ins[] = { 1 };
static const U64 FS_kelvin_needle[] = { 0, 4 };
static const U64 FS_matchlen_advance[] = { 0 };
static const U64 FS_exact_fit[] = { 12 };

//Wrapper rows: the Sensitive wrapper must not fold, both insensitive wrappers fold A-Z on ASCII
static const U64 WRAP_sensitive_k[] = { 3 };
static const U64 WRAP_insensitive_k[] = { 1, 3 };
static const U64 WRAP_hello_ins[] = { 0, 12 };

typedef struct FindAllCase {
	const C8 *name;
	const C8 *str;
	C8 c;
	EStringCase stringCase;
	U64 off, len;
	const U64 *expected;
	U64 expectedLength;
} FindAllCase;

typedef struct FindAllStringCase {
	const C8 *name;
	const C8 *str;
	const C8 *other;
	EStringCase stringCase;
	U64 off, len;
	const U64 *expected;
	U64 expectedLength;
} FindAllStringCase;

static const FindAllCase FIND_ALL_CASES[] = {
	{ "FA_sensitive_all", "Hello World Hello", 'l', EStringCase_Sensitive, 0, 0, FA_sensitive_all, 5 },
	{ "FA_window_off", "Hello World Hello", 'l', EStringCase_Sensitive, 4, 0, FA_window_off, 3 },
	{ "FA_window_offlen", "Hello World Hello", 'l', EStringCase_Sensitive, 4, 7, FA_window_offlen, 1 },
	{ "FA_no_hit", "Hello World Hello", 'q', EStringCase_Sensitive, 0, 0, NO_POSITIONS, 0 },
	{ "FA_off_eq_strlen", "Hello World Hello", 'l', EStringCase_Sensitive, 17, 0, NO_POSITIONS, 0 },
	{ "FA_exact_fit", "Hello World Hello", 'l', EStringCase_Sensitive, 2, 15, FA_exact_fit, 5 },
	{ "FA_insensitive_K", "aKbk", 'k', EStringCase_Insensitive, 0, 0, FA_insensitive_K, 2 },
	{ "FA_insensitiveAscii_K", "aKbk", 'k', EStringCase_InsensitiveAscii, 0, 0, FA_insensitiveAscii_K, 2 },
	{ "FA_insensitive_kelvin", "a" KELVIN "k", 'k', EStringCase_Insensitive, 0, 0, FA_insensitive_kelvin, 1 },
	{ "FA_insensitiveAscii_kelvin", "a" KELVIN "k", 'k', EStringCase_InsensitiveAscii, 0, 0, FA_insensitiveAscii_kelvin, 1 },
	{ "FA_empty", "", 'a', EStringCase_Sensitive, 0, 0, NO_POSITIONS, 0 }
};

static const FindAllStringCase FIND_ALL_STRING_CASES[] = {
	{ "FS_hello", "Hello World Hello", "Hello", EStringCase_Sensitive, 0, 0, FS_hello, 2 },
	{ "FS_hello_window", "Hello World Hello", "Hello", EStringCase_Sensitive, 4, 0, FS_hello_window, 1 },
	{ "FS_exact_fit", "Hello World Hello", "Hello", EStringCase_Sensitive, 2, 15, FS_exact_fit, 1 },
	{ "FS_hello_ins", "Hello World Hello", "hello", EStringCase_Insensitive, 0, 0, FS_hello_ins, 2 },
	{ "FS_aaaa", "aaaa", "aa", EStringCase_Sensitive, 0, 0, FS_aaaa, 2 },
	{ "FS_aaaa_ins", "aaaa", "aa", EStringCase_Insensitive, 0, 0, FS_aaaa_ins, 2 },
	{ "FS_ababab", "ababab", "ab", EStringCase_Sensitive, 0, 0, FS_ababab, 3 },
	{ "FS_no_hit", "abc", "zzz", EStringCase_Sensitive, 0, 0, NO_POSITIONS, 0 },
	{ "FS_needle_longer", "abc", "abcdef", EStringCase_Sensitive, 0, 0, NO_POSITIONS, 0 },
	{ "FS_needle_longer_win", "abab", "ab", EStringCase_Sensitive, 0, 1, NO_POSITIONS, 0 },
	{ "FS_kelvin_k_ins", "a" KELVIN "bkc", "k", EStringCase_Insensitive, 0, 0, FS_kelvin_k_ins, 2 },
	{ "FS_kelvin_k_ascii", "a" KELVIN "bkc", "k", EStringCase_InsensitiveAscii, 0, 0, FS_kelvin_k_ascii, 1 },
	{ "FS_kk_ins", "k" KELVIN "k", "kk", EStringCase_Insensitive, 0, 0, FS_kk_ins, 1 },
	{ "FS_kk_sens", "k" KELVIN "k", "kk", EStringCase_Sensitive, 0, 0, NO_POSITIONS, 0 },
	{ "FS_dotless_ins", "a" DOTLESS_I "b", "i", EStringCase_Insensitive, 0, 0, FS_dotless_ins, 1 },
	{ "FS_dotless_ascii", "a" DOTLESS_I "b", "i", EStringCase_InsensitiveAscii, 0, 0, NO_POSITIONS, 0 },
	{ "FS_kelvin_needle", KELVIN "x" KELVIN, KELVIN, EStringCase_Insensitive, 0, 0, FS_kelvin_needle, 2 },
	{ "FS_empty_haystack", "", "a", EStringCase_Sensitive, 0, 0, NO_POSITIONS, 0 },
	{ "FS_matchlen_advance", KELVIN KELVIN "k", "kk", EStringCase_Insensitive, 0, 0, FS_matchlen_advance, 1 }
};

static Bool Positions_eq(const ListU64 *l, const U64 *expected, U64 length) {

	if (l->length != length)
		return false;

	for (U64 i = 0; i < length; ++i)
		if (l->ptr[i] != expected[i])
			return false;

	return true;
}

static void Test_findAllCase(Test *t, const FindAllCase *row) {

	const CharString s = S(row->str);
	ListU64 finds = (ListU64) { 0 };
	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = row->off, .len = row->len, .result = &finds };

	Test_assert(t, row->name, CharString_findAll(&find, row->c, row->stringCase, &t->err));
	Test_assert(t, row->name, Positions_eq(&finds, row->expected, row->expectedLength));

	ListU64_free(&finds, t->alloc);
}

static void Test_findAllStringCase(Test *t, const FindAllStringCase *row) {

	const CharString s = S(row->str), other = S(row->other);
	ListU64 finds = (ListU64) { 0 };
	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = row->off, .len = row->len, .result = &finds };

	Test_assert(t, row->name, CharString_findAllString(&find, &other, row->stringCase, &t->err));
	Test_assert(t, row->name, Positions_eq(&finds, row->expected, row->expectedLength));

	ListU64_free(&finds, t->alloc);
}

static void Test_findAllPositions(Test *t) {

	Test_setModule(t, "CharString findAll positions");

	for (U64 i = 0; i < sizeof(FIND_ALL_CASES) / sizeof(FIND_ALL_CASES[0]); ++i)
		Test_findAllCase(t, &FIND_ALL_CASES[i]);
}

static void Test_findAllStringPositions(Test *t) {

	Test_setModule(t, "CharString findAllString positions");

	for (U64 i = 0; i < sizeof(FIND_ALL_STRING_CASES) / sizeof(FIND_ALL_STRING_CASES[0]); ++i)
		Test_findAllStringCase(t, &FIND_ALL_STRING_CASES[i]);
}

static void Test_findAllWrappers(Test *t) {

	Test_setModule(t, "CharString findAll wrappers");

	const CharString s = S("aKbk"), hay = S("Hello World Hello"), needle = S("hello");
	ListU64 finds = (ListU64) { 0 };
	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds };
	const CharStringFind stringFind = { .s = &hay, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds };

	Test_assert(t, "wrapper findAllSensitive", CharString_findAllSensitive(&find, 'k', &t->err));
	Test_assert(t, "wrapper findAllSensitive values", Positions_eq(&finds, WRAP_sensitive_k, 1));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "wrapper findAllInsensitive", CharString_findAllInsensitive(&find, 'k', &t->err));
	Test_assert(t, "wrapper findAllInsensitive values", Positions_eq(&finds, WRAP_insensitive_k, 2));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "wrapper findAllInsensitiveAscii", CharString_findAllInsensitiveAscii(&find, 'k', &t->err));
	Test_assert(t, "wrapper findAllInsensitiveAscii values", Positions_eq(&finds, WRAP_insensitive_k, 2));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "wrapper findAllStringSensitive", CharString_findAllStringSensitive(&stringFind, &needle, &t->err));
	Test_assert(t, "wrapper findAllStringSensitive values", Positions_eq(&finds, NO_POSITIONS, 0));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "wrapper findAllStringInsensitive", CharString_findAllStringInsensitive(&stringFind, &needle, &t->err));
	Test_assert(t, "wrapper findAllStringInsensitive values", Positions_eq(&finds, WRAP_hello_ins, 2));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "wrapper findAllStringInsensitiveAscii", CharString_findAllStringInsensitiveAscii(
		&stringFind, &needle, &t->err
	));

	Test_assert(t, "wrapper findAllStringInsensitiveAscii values", Positions_eq(&finds, WRAP_hello_ins, 2));
	ListU64_free(&finds, t->alloc);
}

//Every failing call runs once with a real Error and once with NULL, and the result list must come
//back untouched on every refused call. The Error is reset before every kind assert so a stale value
//from an earlier row cannot make the check vacuous.
static void Test_findAllErrors(Test *t) {

	Test_setModule(t, "CharString findAll errors");

	const CharString s = S("Hello World Hello");
	ListU64 finds = (ListU64) { 0 };
	Error error = Error_none();

	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "success without error pointer", CharString_findAll(&find, 'H', EStringCase_Sensitive, NULL));
	Test_assert(t, "success without error pointer values", Positions_eq(&finds, FA_H_all, 2));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "null find", !CharString_findAll(NULL, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "null find error kind", error.genericError == EGenericError_NullPointer);
	Test_assert(t, "null find without error pointer", !CharString_findAll(NULL, 'l', EStringCase_Sensitive, NULL));

	const CharStringFind noResult = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = NULL };

	error = Error_none();
	Test_assert(t, "null result", !CharString_findAll(&noResult, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "null result error kind", error.genericError == EGenericError_NullPointer);
	Test_assert(t, "null result without error pointer", !CharString_findAll(&noResult, 'l', EStringCase_Sensitive, NULL));

	Test_assert(t, "busy result setup", ListU64_pushBack(&finds, 7, t->alloc, &t->err));

	const CharStringFind busy = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "busy result", !CharString_findAll(&busy, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "busy result error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "busy result untouched", finds.length == 1 && finds.ptr[0] == 7);
	Test_assert(t, "busy result without error pointer", !CharString_findAll(&busy, 'l', EStringCase_Sensitive, NULL));

	ListU64_free(&finds, t->alloc);

	const CharStringFind pastEnd = { .s = &s, .alloc = t->alloc, .off = 18, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "off past end", !CharString_findAll(&pastEnd, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "off past end error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "off past end leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "off past end without error pointer", !CharString_findAll(&pastEnd, 'l', EStringCase_Sensitive, NULL));

	const CharStringFind tooLong = { .s = &s, .alloc = t->alloc, .off = 4, .len = 14, .result = &finds };

	error = Error_none();
	Test_assert(t, "len past window", !CharString_findAll(&tooLong, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "len past window error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "len past window leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "len past window without error pointer", !CharString_findAll(&tooLong, 'l', EStringCase_Sensitive, NULL));

	const CharStringFind maxOff = { .s = &s, .alloc = t->alloc, .off = U64_MAX, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "off U64_MAX", !CharString_findAll(&maxOff, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "off U64_MAX error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "off U64_MAX leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "off U64_MAX without error pointer", !CharString_findAll(&maxOff, 'l', EStringCase_Sensitive, NULL));

	const CharStringFind lenOneTooMany = { .s = &s, .alloc = t->alloc, .off = 2, .len = 16, .result = &finds };

	error = Error_none();
	Test_assert(t, "len limit plus one", !CharString_findAll(&lenOneTooMany, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "len limit plus one error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "len limit plus one leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "len limit plus one without error pointer", !CharString_findAll(
		&lenOneTooMany, 'l', EStringCase_Sensitive, NULL
	));

	const CharStringFind maxLen = { .s = &s, .alloc = t->alloc, .off = 0, .len = U64_MAX, .result = &finds };

	error = Error_none();
	Test_assert(t, "len U64_MAX", !CharString_findAll(&maxLen, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "len U64_MAX error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "len U64_MAX leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "len U64_MAX without error pointer", !CharString_findAll(&maxLen, 'l', EStringCase_Sensitive, NULL));
}

static void Test_findAllStringErrors(Test *t) {

	Test_setModule(t, "CharString findAllString errors");

	const CharString s = S("Hello World Hello"), empty = S(""), needle = S("Hello");
	ListU64 finds = (ListU64) { 0 };
	const CharStringFind find = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds };
	Error error = Error_none();

	error = Error_none();
	Test_assert(t, "success without error pointer", CharString_findAllString(&find, &needle, EStringCase_Sensitive, NULL));
	Test_assert(t, "success without error pointer values", Positions_eq(&finds, FS_hello, 2));
	ListU64_free(&finds, t->alloc);

	Test_assert(t, "null find", !CharString_findAllString(NULL, &empty, EStringCase_Sensitive, &error));
	Test_assert(t, "null find error kind", error.genericError == EGenericError_NullPointer);
	Test_assert(t, "null find without error pointer", !CharString_findAllString(NULL, &empty, EStringCase_Sensitive, NULL));

	const CharStringFind noResult = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = NULL };

	error = Error_none();
	Test_assert(t, "null result", !CharString_findAllString(&noResult, &empty, EStringCase_Sensitive, &error));
	Test_assert(t, "null result error kind", error.genericError == EGenericError_NullPointer);
	Test_assert(t, "null result without error pointer", !CharString_findAllString(
		&noResult, &empty, EStringCase_Sensitive, NULL
	));

	Test_assert(t, "busy result setup", ListU64_pushBack(&finds, 7, t->alloc, &t->err));

	const CharStringFind busy = { .s = &s, .alloc = t->alloc, .off = 0, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "busy result", !CharString_findAllString(&busy, &empty, EStringCase_Sensitive, &error));
	Test_assert(t, "busy result error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "busy result untouched", finds.length == 1 && finds.ptr[0] == 7);
	Test_assert(t, "busy result without error pointer", !CharString_findAllString(&busy, &empty, EStringCase_Sensitive, NULL));

	ListU64_free(&finds, t->alloc);

	error = Error_none();
	Test_assert(t, "empty other", !CharString_findAllString(&find, &empty, EStringCase_Sensitive, &error));
	Test_assert(t, "empty other error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "empty other leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "empty other without error pointer", !CharString_findAllString(&find, &empty, EStringCase_Sensitive, NULL));

	error = Error_none();
	Test_assert(t, "null other", !CharString_findAllString(&find, NULL, EStringCase_Sensitive, &error));
	Test_assert(t, "null other error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "null other leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "null other without error pointer", !CharString_findAllString(&find, NULL, EStringCase_Sensitive, NULL));

	const CharStringFind pastEnd = { .s = &s, .alloc = t->alloc, .off = 18, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "off past end", !CharString_findAllString(&pastEnd, &needle, EStringCase_Sensitive, &error));
	Test_assert(t, "off past end error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "off past end leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "off past end without error pointer", !CharString_findAllString(
		&pastEnd, &needle, EStringCase_Sensitive, NULL
	));

	const CharStringFind tooLong = { .s = &s, .alloc = t->alloc, .off = 4, .len = 14, .result = &finds };

	error = Error_none();
	Test_assert(t, "len past window", !CharString_findAllString(&tooLong, &needle, EStringCase_Sensitive, &error));
	Test_assert(t, "len past window error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "len past window leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "len past window without error pointer", !CharString_findAllString(
		&tooLong, &needle, EStringCase_Sensitive, NULL
	));

	const CharStringFind maxOff = { .s = &s, .alloc = t->alloc, .off = U64_MAX, .len = 0, .result = &finds };

	error = Error_none();
	Test_assert(t, "off U64_MAX", !CharString_findAllString(&maxOff, &needle, EStringCase_Sensitive, &error));
	Test_assert(t, "off U64_MAX error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "off U64_MAX leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "off U64_MAX without error pointer", !CharString_findAllString(
		&maxOff, &needle, EStringCase_Sensitive, NULL
	));

	const CharStringFind lenOneTooMany = { .s = &s, .alloc = t->alloc, .off = 2, .len = 16, .result = &finds };

	error = Error_none();
	Test_assert(t, "len limit plus one", !CharString_findAllString(&lenOneTooMany, &needle, EStringCase_Sensitive, &error));
	Test_assert(t, "len limit plus one error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "len limit plus one leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "len limit plus one without error pointer", !CharString_findAllString(
		&lenOneTooMany, &needle, EStringCase_Sensitive, NULL
	));

	const CharStringFind maxLen = { .s = &s, .alloc = t->alloc, .off = 0, .len = U64_MAX, .result = &finds };

	error = Error_none();
	Test_assert(t, "len U64_MAX", !CharString_findAllString(&maxLen, &needle, EStringCase_Sensitive, &error));
	Test_assert(t, "len U64_MAX error kind", error.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "len U64_MAX leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "len U64_MAX without error pointer", !CharString_findAllString(
		&maxLen, &needle, EStringCase_Sensitive, NULL
	));
}

//The reserve inside both functions is the first allocation they make, so failing allocator call 1
//refuses the whole call before anything is owned. A later pushBack growth (the list needs more slots
//than the reserve gave it) is the second allocation: the function must then free the list it owns and
//leave the result untouched, which is what the live==0 checks below pin down.
typedef struct FindAllFailAllocator {
	const Allocator *alloc;
	U64 calls, live, failCall;
} FindAllFailAllocator;

static Bool FindAllFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	FindAllFailAllocator *state = (FindAllFailAllocator*) allocator;

	if (++state->calls == state->failCall)
		retError(clean, Error_outOfMemory(0, "FindAllFail_alloc() injected allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void FindAllFail_free(void *allocator, Buffer buffer) {

	FindAllFailAllocator *state = (FindAllFailAllocator*) allocator;

	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

static void Test_findAllFailures(Test *t) {

	Test_setModule(t, "CharString findAll allocation failure");

	const CharString s = S("Hello World Hello"), other = S("Hello");
	const CharString many = S("llllllllllllllllllllllllllllllllllllllll");
	const CharString pairs = S("abababababababababababababababababababababababababababababababababababababababab");
	const CharString needle = S("ab");
	ListU64 finds = (ListU64) { 0 };
	FindAllFailAllocator state = { .alloc = t->alloc, .failCall = 1 };
	const Allocator alloc = { .ptr = &state, .alloc = FindAllFail_alloc, .free = FindAllFail_free };
	Error error = Error_none();

	const CharStringFind find = { .s = &s, .alloc = &alloc, .off = 0, .len = 0, .result = &finds };

	//reserve failure (call 1), findAll
	error = Error_none();
	Test_assert(t, "findAll reserve fails", !CharString_findAll(&find, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "findAll reserve failure kind", error.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "findAll reserve failure is the first allocation", state.calls == 1);
	Test_assert(t, "findAll reserve failure leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "findAll reserve failure allocates nothing", !state.live);

	state.calls = 0;
	error = Error_none();
	Test_assert(t, "findAll reserve fails without error pointer", !CharString_findAll(&find, 'l', EStringCase_Sensitive, NULL));
	Test_assert(t, "findAll reserve failure stays clean", state.calls == 1 && !state.live && finds.length == 0);

	//reserve failure (call 1), findAllString
	state.calls = 0;
	error = Error_none();
	Test_assert(t, "findAllString reserve fails", !CharString_findAllString(&find, &other, EStringCase_Sensitive, &error));
	Test_assert(t, "findAllString reserve failure kind", error.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "findAllString reserve failure is the first allocation", state.calls == 1);
	Test_assert(t, "findAllString reserve failure leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "findAllString reserve failure allocates nothing", !state.live);

	state.calls = 0;
	error = Error_none();
	Test_assert(t, "findAllString reserve fails without error pointer", !CharString_findAllString(
		&find, &other, EStringCase_Sensitive, NULL
	));

	Test_assert(t, "findAllString reserve failure stays clean", state.calls == 1 && !state.live && finds.length == 0);

	//growth failure (call 2), findAll: the 17-slot reserve succeeds and is owned, the 40 hits need
	//an 18th slot, that growth allocation is the second one and must be refused with the list freed
	const CharStringFind manyFind = { .s = &many, .alloc = &alloc, .off = 0, .len = 0, .result = &finds };
	state.calls = 0;
	state.failCall = 2;

	error = Error_none();
	Test_assert(t, "findAll growth fails", !CharString_findAll(&manyFind, 'l', EStringCase_Sensitive, &error));
	Test_assert(t, "findAll growth failure kind", error.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "findAll growth failure is the second allocation", state.calls == 2);
	Test_assert(t, "findAll growth failure leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "findAll growth failure frees the list", !state.live);

	state.calls = 0;
	error = Error_none();
	Test_assert(t, "findAll growth fails without error pointer", !CharString_findAll(
		&manyFind, 'l', EStringCase_Sensitive, NULL
	));

	Test_assert(t, "findAll growth failure stays clean", state.calls == 2 && !state.live && finds.length == 0);

	//growth failure (call 2), findAllString: 40 "ab" hits over an 80 byte haystack, same 17-slot
	//reserve, the 18th hit forces the growth allocation that must be refused with the list freed
	const CharStringFind pairsFind = { .s = &pairs, .alloc = &alloc, .off = 0, .len = 0, .result = &finds };
	state.calls = 0;
	state.failCall = 2;

	error = Error_none();
	Test_assert(t, "findAllString growth fails", !CharString_findAllString(&pairsFind, &needle, EStringCase_Sensitive, &error));
	Test_assert(t, "findAllString growth failure kind", error.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "findAllString growth failure is the second allocation", state.calls == 2);
	Test_assert(t, "findAllString growth failure leaves result empty", finds.ptr == NULL && finds.length == 0);
	Test_assert(t, "findAllString growth failure frees the list", !state.live);

	state.calls = 0;
	error = Error_none();
	Test_assert(t, "findAllString growth fails without error pointer", !CharString_findAllString(
		&pairsFind, &needle, EStringCase_Sensitive, NULL
	));

	Test_assert(t, "findAllString growth failure stays clean", state.calls == 2 && !state.live && finds.length == 0);
}

void Test_stringFindAll(Test *t) {

	Test_findAllPositions(t);
	Test_findAllStringPositions(t);
	Test_findAllWrappers(t);
	Test_findAllErrors(t);
	Test_findAllStringErrors(t);
	Test_findAllFailures(t);
}
