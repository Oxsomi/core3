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

//types/container/test/test_types_container_string_replace_string.c
//
//CharString_replaceString / CharString_replaceAllString: direct tests for the
//gap-scan row (T09, fix round 1). Expected values come from python
//str.find/rfind/replace/lower (replace_oracle.py), not from the code under
//test. The rows cover the window (replace->off / replace->len), Unicode
//Insensitive folding (U+212A Kelvin sign folds to k), same size and
//shrink/grow matches at the start and end, NULL argument refusal, const ref
//refusal and allocation failure.

#include "test_types_container_shared.h"
#include "types/base/string_read_helper.h"
#include "types/base/allocator.h"
#include "types/container/string.h"
#include "types/container/string_helper.h"

//UTF-8 is spelled out as bytes; U+212A Kelvin sign is 3 of them and folds to the 1 byte k.
#define KELVIN "\xE2\x84\xAA"

static Bool Test_strEq(CharString a, const C8 *b) {
	const CharString bs = CharString_createRefCStrConst(b);
	return CharString_equalsStringSensitive(&a, &bs);
}

typedef struct ReplaceRow {
	const C8 *name;
	const C8 *hay;
	const C8 *needle;
	const C8 *repl;
	Bool isFirst;      //for replaceString; true = first, false = last
	Bool isAll;        //true = replaceAllString, false = replaceString
	EStringCase mode;  //Sensitive, InsensitiveAscii or Insensitive
	U64 off;           //window start in bytes; 0 = from the start
	U64 len;           //window length in bytes; 0 = to the end of the string
	const C8 *expected;
} ReplaceRow;

static const ReplaceRow rows[] = {
	//Replacement shorter / equal / longer than the needle
	{ "replaceString_first_shorter", "hello world hello", "hello", "H", true, false,
		EStringCase_Sensitive, 0, 0, "H world hello" },
	{ "replaceString_first_equal", "abc", "b", "X", true, false, EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_first_longer", "abc", "b", "XYZ", true, false, EStringCase_Sensitive, 0, 0, "aXYZc" },
	{ "replaceString_last_shorter", "hello world hello", "hello", "H", false, false,
		EStringCase_Sensitive, 0, 0, "hello world H" },
	{ "replaceString_last_equal", "abc", "b", "X", false, false, EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_last_longer", "abc", "b", "XYZW", false, false, EStringCase_Sensitive, 0, 0, "aXYZWc" },
	//First vs last occurrence
	{ "replaceString_first_vs_last_a", "banana", "na", "X", true, false, EStringCase_Sensitive, 0, 0, "baXna" },
	{ "replaceString_first_vs_last_b", "banana", "na", "X", false, false, EStringCase_Sensitive, 0, 0, "banaX" },
	//Absent needle: unchanged
	{ "replaceString_first_absent", "abc", "z", "Q", true, false, EStringCase_Sensitive, 0, 0, "abc" },
	{ "replaceString_last_absent", "abc", "z", "Q", false, false, EStringCase_Sensitive, 0, 0, "abc" },
	{ "replaceAll_absent", "abc", "z", "Q", false, true, EStringCase_Sensitive, 0, 0, "abc" },
	//Needle == whole string
	{ "replaceString_first_whole", "abc", "abc", "X", true, false, EStringCase_Sensitive, 0, 0, "X" },
	{ "replaceString_last_whole", "abc", "abc", "XYZ", false, false, EStringCase_Sensitive, 0, 0, "XYZ" },
	{ "replaceAll_whole", "abc", "abc", "", false, true, EStringCase_Sensitive, 0, 0, "" },
	//Replace by empty (== erase)
	{ "replaceString_first_erase", "aXbXc", "X", "", true, false, EStringCase_Sensitive, 0, 0, "abXc" },
	{ "replaceString_last_erase", "aXbXc", "X", "", false, false, EStringCase_Sensitive, 0, 0, "aXbc" },
	{ "replaceAll_erase_all", "aXbXcX", "X", "", false, true, EStringCase_Sensitive, 0, 0, "abc" },
	//Replacement contains the needle (no re-scan)
	{ "replaceString_first_selfneed", "ab", "ab", "abab", true, false, EStringCase_Sensitive, 0, 0, "abab" },
	{ "replaceAll_selfneed", "ab", "ab", "abab", false, true, EStringCase_Sensitive, 0, 0, "abab" },
	//replaceAll: adjacent matches
	{ "replaceAll_adjacent", "XXXX", "XX", "Y", false, true, EStringCase_Sensitive, 0, 0, "YY" },
	{ "replaceAll_adjacent3", "aaaa", "aa", "", false, true, EStringCase_Sensitive, 0, 0, "" },
	//replaceAll: overlapping needle "aa" in "aaa"
	{ "replaceAll_overlap_aaa", "aaa", "aa", "X", false, true, EStringCase_Sensitive, 0, 0, "Xa" },
	{ "replaceAll_overlap_aaaa", "aaaa", "aa", "X", false, true, EStringCase_Sensitive, 0, 0, "XX" },
	{ "replaceAll_overlap_selfneed", "aaa", "aa", "aaa", false, true, EStringCase_Sensitive, 0, 0, "aaaa" },
	//Edge sizes: single char. The empty haystack is unreachable: CharString_createCopy
	//of an empty string returns a null (const ref) string, which both functions refuse.
	{ "replaceString_first_single_hit", "a", "a", "bb", true, false, EStringCase_Sensitive, 0, 0, "bb" },
	{ "replaceAll_single_hit", "a", "a", "", false, true, EStringCase_Sensitive, 0, 0, "" },
	//Case sensitivity: Sensitive vs InsensitiveAscii (ASCII inputs)
	{ "replaceAll_sensitive_case", "Hello hello HELLO", "hello", "X", false, true,
		EStringCase_Sensitive, 0, 0, "Hello X HELLO" },
	{ "replaceAll_insensitive_ascii", "Hello hello HELLO", "hello", "X", false, true,
		EStringCase_InsensitiveAscii, 0, 0, "X X X" },
	{ "replaceString_first_insensitive_ascii", "Hello hello HELLO", "HELLO", "X", true, false,
		EStringCase_InsensitiveAscii, 0, 0, "X hello HELLO" },
	{ "replaceString_last_insensitive_ascii", "Hello hello HELLO", "HeLLo", "X", false, false,
		EStringCase_InsensitiveAscii, 0, 0, "Hello hello X" },
	//Multiple matches with different lengths
	{ "replaceString_first_multi_longer", "aXbXc", "X", "ZZ", true, false, EStringCase_Sensitive, 0, 0, "aZZbXc" },
	{ "replaceAll_multi_grow", "aXbXc", "X", "ZZ", false, true, EStringCase_Sensitive, 0, 0, "aZZbZZc" },
	{ "replaceAll_multi_shrink", "aXXXbXXXc", "XXX", "X", false, true, EStringCase_Sensitive, 0, 0, "aXbXc" },
	//Same size match and replacement, several candidates
	{ "replaceAll_equal_multi", "aXbXc", "X", "Y", false, true, EStringCase_Sensitive, 0, 0, "aYbYc" },
	{ "replaceAll_equal_single", "abc", "b", "X", false, true, EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_equal_multi_first", "aXbXc", "X", "Y", true, false, EStringCase_Sensitive, 0, 0, "aYbXc" },
	{ "replaceString_equal_multi_last", "aXbXc", "X", "Y", false, false, EStringCase_Sensitive, 0, 0, "aXbYc" },
	//Shrink and grow with the match at the start and/or the end
	{ "replaceAll_shrink_start_end", "XXXabcXXX", "XXX", "z", false, true, EStringCase_Sensitive, 0, 0, "zabcz" },
	{ "replaceAll_shrink_start", "XXXabc", "XXX", "z", false, true, EStringCase_Sensitive, 0, 0, "zabc" },
	{ "replaceAll_shrink_end", "abcXXX", "XXX", "z", false, true, EStringCase_Sensitive, 0, 0, "abcz" },
	{ "replaceAll_grow_start_end", "XabcX", "X", "YY", false, true, EStringCase_Sensitive, 0, 0, "YYabcYY" },
	{ "replaceAll_grow_start", "XXXabc", "X", "YY", false, true, EStringCase_Sensitive, 0, 0, "YYYYYYabc" },
	{ "replaceAll_grow_end", "abcXXX", "X", "YY", false, true, EStringCase_Sensitive, 0, 0, "abcYYYYYY" },
	//Window: match inside, outside and straddling the edge
	{ "replaceString_window_first", "aXbXcX", "X", "Y", true, false, EStringCase_Sensitive, 3, 3, "aXbYcX" },
	{ "replaceString_window_last", "aXbXcX", "X", "Y", false, false, EStringCase_Sensitive, 3, 3, "aXbXcY" },
	{ "replaceString_window_outside", "aXbXcX", "X", "Y", true, false, EStringCase_Sensitive, 2, 1, "aXbXcX" },
	{ "replaceAll_window_partial", "aXbXcX", "X", "Y", false, true, EStringCase_Sensitive, 2, 2, "aXbYcX" },
	{ "replaceString_window_straddle", "aXXb", "XXb", "Y", true, false, EStringCase_Sensitive, 0, 3, "aXXb" },
	{ "replaceAll_window_straddle", "aXXb", "XXb", "Y", false, true, EStringCase_Sensitive, 0, 3, "aXXb" },
	{ "replaceAll_insensitive_window_full", "a" KELVIN "bkc", "k", "X", false, true,
		EStringCase_Insensitive, 0, 7, "aXbXc" },
	{ "replaceAll_insensitive_window_partial", "a" KELVIN "bkc", "k", "X", false, true,
		EStringCase_Insensitive, 0, 5, "aXbkc" },
	//Unicode Insensitive: U+212A folds to k, match lengths differ
	{ "replaceAll_insensitive_mixed", "a" KELVIN "bkc", "k", "--", false, true, EStringCase_Insensitive, 0, 0, "a--b--c" },
	{ "replaceAll_insensitive_mixed_k", "k" KELVIN, KELVIN, "ab", false, true, EStringCase_Insensitive, 0, 0, "abab" },
	{ "replaceAll_insensitive_uniform_shrink", KELVIN "-" KELVIN, "k", "x", false, true,
		EStringCase_Insensitive, 0, 0, "x-x" },
	{ "replaceAll_insensitive_uniform_grow", KELVIN "a" KELVIN, "K", "abcde", false, true,
		EStringCase_Insensitive, 0, 0, "abcdeaabcde" },
	{ "replaceAll_insensitive_same_size", "kKk", "k", "x", false, true, EStringCase_Insensitive, 0, 0, "xxx" },
	{ "replaceAll_insensitive_all_forms", "K" KELVIN "k", "k", "z", false, true, EStringCase_Insensitive, 0, 0, "zzz" },
	{ "replaceString_first_insensitive_kelvin", "x" KELVIN "yk", "k", "!", true, false,
		EStringCase_Insensitive, 0, 0, "x!yk" },
	{ "replaceString_last_insensitive_kelvin", "x" KELVIN "yk", "k", "!", false, false,
		EStringCase_Insensitive, 0, 0, "x" KELVIN "y!" },
	//The only Insensitive row with off > 0: the window [1, 7) is strictly inside the string, so
	//replace->off + replace->len is the real window end. KELVIN@1 and k@4 are non-uniform matches;
	//KELVIN@5 starts inside the window but ends past its edge, so it is excluded.
	{ "replaceAll_insensitive_window_off", "x" KELVIN "k" KELVIN, "k", "z", false, true,
		EStringCase_Insensitive, 1, 6, "xzz" KELVIN },
};

static void Test_replaceString_rows(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString rows");

	const U64 nRows = sizeof(rows) / sizeof(rows[0]);

	for (U64 i = 0; i < nRows; ++i) {

		const ReplaceRow *r = &rows[i];

		CharString s = CharString_createNull();
		const CharString needle = CharString_createRefCStrConst(r->needle);

		const CharString repl = CharString_createRefCStrConst(r->repl);

		const Bool ok = CharString_createCopy(CharString_createRefCStrConst(r->hay), t->alloc, &s, &t->err);

		if (!ok) {
			Test_assert(t, r->name, false);
			continue;
		}

		const CharStringReplace2 replace = { &s, &needle, &repl, t->alloc, r->off, r->len };

		Bool result;

		if (r->isAll)
			result = CharString_replaceAllString(&replace, r->mode, &t->err);
		else
			result = CharString_replaceString(&replace, r->isFirst, r->mode, &t->err);

		Test_assert(t, r->name, result && Test_strEq(s, r->expected) && CharString_isNullTerminated(s));

		CharString_free(&s, t->alloc);

	}
}

static void Test_replaceString_constRef(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString const ref");

	//A const ref destination must be refused with a ConstData error, for both functions. The error is captured
	//and reset right after the call, since the framework counts an assert while an error is set as a failure.

	const CharString needle = CharString_createRefCStrConst("world");
	const CharString repl = CharString_createRefCStrConst("there");

	CharString s = CharString_createRefCStrConst("hello world");
	const CharStringReplace2 replace = { &s, &needle, &repl, t->alloc, 0, 0 };

	const Bool refused = !CharString_replaceString(&replace, true, EStringCase_Sensitive, &t->err);
	const Bool constData = t->err.genericError == EGenericError_ConstData;

	t->err = Error_none();

	Test_assert(t, "replaceString const ref rejected with ConstData", refused && constData);
	Test_assert(t, "const ref unchanged", Test_strEq(s, "hello world"));

	const Bool refusedAll = !CharString_replaceAllString(&replace, EStringCase_Sensitive, &t->err);
	const Bool constDataAll = t->err.genericError == EGenericError_ConstData;

	t->err = Error_none();

	Test_assert(t, "replaceAllString const ref rejected with ConstData", refusedAll && constDataAll);
	Test_assert(t, "const ref still unchanged", Test_strEq(s, "hello world"));

	//With e_rr NULL both calls must still refuse, without dereferencing it
	Test_assert(t, "replaceString const ref e_rr NULL", !CharString_replaceString(&replace, true, EStringCase_Sensitive, NULL));
	Test_assert(t, "replaceAllString const ref e_rr NULL", !CharString_replaceAllString(&replace, EStringCase_Sensitive, NULL));
}

//One NULL argument shape, for both functions: the call must be refused with a NullPointer error, once with a
//real Error and once with e_rr NULL. The error is captured and reset right after the call, since the framework
//counts an assert while an error is set as a failure.
static void Test_nullArgRefusal(Test *t, const C8 *name, const C8 *nameNull, const CharStringReplace2 *replace, Bool isAll) {

	Bool refused;

	if (isAll)
		refused = !CharString_replaceAllString(replace, EStringCase_Sensitive, &t->err);
	else
		refused = !CharString_replaceString(replace, true, EStringCase_Sensitive, &t->err);

	const Bool nullPointer = t->err.genericError == EGenericError_NullPointer;

	t->err = Error_none();

	Test_assert(t, name, refused && nullPointer);

	Bool refusedNull;

	if (isAll)
		refusedNull = !CharString_replaceAllString(replace, EStringCase_Sensitive, NULL);
	else
		refusedNull = !CharString_replaceString(replace, true, EStringCase_Sensitive, NULL);

	Test_assert(t, nameNull, refusedNull);
}

static void Test_replaceString_nullArgs(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString NULL arguments");

	CharString s = CharString_createNull();

	Test_assert(t, "haystack created", CharString_createCopy(CharString_createRefCStrConst("aXbXc"), t->alloc, &s, &t->err));

	const CharString search = CharString_createRefCStrConst("X");
	const CharString repl = CharString_createRefCStrConst("Y");

	const CharStringReplace2 nullS = { NULL, &search, &repl, t->alloc, 0, 0 };
	const CharStringReplace2 nullSearch = { &s, NULL, &repl, t->alloc, 0, 0 };
	const CharStringReplace2 nullReplace = { &s, &search, NULL, t->alloc, 0, 0 };

	//The fourth shape is replace itself being NULL, so the call takes a NULL pointer directly

	Test_nullArgRefusal(t, "replaceString NULL replace", "replaceString NULL replace e_rr NULL", NULL, false);
	Test_nullArgRefusal(t, "replaceString NULL s", "replaceString NULL s e_rr NULL", &nullS, false);
	Test_nullArgRefusal(t, "replaceString NULL search", "replaceString NULL search e_rr NULL", &nullSearch, false);
	Test_nullArgRefusal(t, "replaceString NULL replace member", "replaceString NULL replace member e_rr NULL",
		&nullReplace, false
	);

	Test_nullArgRefusal(t, "replaceAllString NULL replace", "replaceAllString NULL replace e_rr NULL", NULL, true);
	Test_nullArgRefusal(t, "replaceAllString NULL s", "replaceAllString NULL s e_rr NULL", &nullS, true);
	Test_nullArgRefusal(t, "replaceAllString NULL search", "replaceAllString NULL search e_rr NULL", &nullSearch, true);
	Test_nullArgRefusal(t, "replaceAllString NULL replace member", "replaceAllString NULL replace member e_rr NULL",
		&nullReplace, true
	);

	Test_assert(t, "haystack unchanged", Test_strEq(s, "aXbXc"));

	CharString_free(&s, t->alloc);
}

//Same pattern as the failing allocator in test_types_container_string.c; each test file is its own translation
//unit, so the static helper there cannot be linked from here

typedef struct StringFailAllocator {
	const Allocator *alloc;
	U64 calls, live;
} StringFailAllocator;

static Bool StringFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	StringFailAllocator *state = (StringFailAllocator*) allocator;

	if(++state->calls == 2)
		retError(clean, Error_outOfMemory(0, "StringFail_alloc() injected suffix allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void StringFail_free(void *allocator, Buffer buffer) {

	StringFailAllocator *state = (StringFailAllocator*) allocator;

	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

static void Test_replaceString_failAlloc(Test *t) {

	Test_setModule(t, "CharString replaceString/replaceAllString allocation failure");

	//The failing allocator lets the first allocation through and fails the second one. Every scenario lines up
	//exactly one allocation before the call under test, so the injected failure lands on the resize or reserve
	//the scenario is about, and the counter is reset between scenarios.

	StringFailAllocator state = { .alloc = t->alloc };
	const Allocator alloc = { .ptr = &state, .alloc = StringFail_alloc, .free = StringFail_free };

	//Growing replaceString: the haystack copy is allocation 1, the grow resize is allocation 2

	CharString growS = CharString_createNull();

	Test_assert(t, "grow haystack created", CharString_createCopy(
		CharString_createRefCStrConst("ab"), &alloc, &growS, &t->err
	));

	const CharString growSearch = CharString_createRefCStrConst("b");
	const CharString growRepl = CharString_createRefCStrConst("YY");
	const CharStringReplace2 growReplace = { &growS, &growSearch, &growRepl, &alloc, 0, 0 };

	const Bool growRefused = !CharString_replaceString(&growReplace, true, EStringCase_Sensitive, &t->err);
	const Bool growOOM = t->err.genericError == EGenericError_OutOfMemory;

	t->err = Error_none();

	Test_assert(t, "grow replaceString fails", growRefused && growOOM);
	Test_assert(t, "grow failure follows the copy allocation", state.calls == 2);
	Test_assert(t, "grow failure leaves string unchanged", Test_strEq(growS, "ab"));

	CharString_free(&growS, &alloc);

	Test_assert(t, "grow failure leaves nothing live", !state.live);

	//Growing replaceAllString: the find list is allocation 1, the grow resize is allocation 2. The haystack
	//itself is made through the normal allocator, so only the replace side goes through the failing one.

	state.calls = 0;
	state.live = 0;

	CharString findAllS = CharString_createNull();

	Test_assert(t, "find haystack created", CharString_createCopy(
		CharString_createRefCStrConst("ab"), t->alloc, &findAllS, &t->err
	));

	const CharString findSearch = CharString_createRefCStrConst("b");
	const CharString findRepl = CharString_createRefCStrConst("YY");
	const CharStringReplace2 findReplace = { &findAllS, &findSearch, &findRepl, &alloc, 0, 0 };

	const Bool findRefused = !CharString_replaceAllString(&findReplace, EStringCase_Sensitive, &t->err);
	const Bool findOOM = t->err.genericError == EGenericError_OutOfMemory;

	t->err = Error_none();

	Test_assert(t, "grow replaceAllString fails", findRefused && findOOM);
	Test_assert(t, "grow replaceAll follows the find allocation", state.calls == 2);
	Test_assert(t, "grow replaceAll leaves string unchanged", Test_strEq(findAllS, "ab"));

	CharString_free(&findAllS, t->alloc);

	Test_assert(t, "grow replaceAll leaves nothing live", !state.live);

	//Rebuild path: the Insensitive fold makes the matches differ in length (U+212A is 3 bytes, k is 1), so the
	//result is built anew; the find list is allocation 1 and the reserve of the rebuilt string is allocation 2

	state.calls = 0;
	state.live = 0;

	CharString rebuildS = CharString_createNull();

	Test_assert(t, "rebuild haystack created", CharString_createCopy(
		CharString_createRefCStrConst("a" KELVIN "bkc"), t->alloc, &rebuildS, &t->err
	));

	const CharString rebuildSearch = CharString_createRefCStrConst("k");
	const CharString rebuildRepl = CharString_createRefCStrConst("--");
	const CharStringReplace2 rebuildReplace = { &rebuildS, &rebuildSearch, &rebuildRepl, &alloc, 0, 0 };

	const Bool rebuildRefused = !CharString_replaceAllString(&rebuildReplace, EStringCase_Insensitive, &t->err);
	const Bool rebuildOOM = t->err.genericError == EGenericError_OutOfMemory;

	t->err = Error_none();

	Test_assert(t, "rebuild fails", rebuildRefused && rebuildOOM);
	Test_assert(t, "rebuild failure follows the find allocation", state.calls == 2);
	Test_assert(t, "rebuild failure leaves string unchanged", Test_strEq(rebuildS, "a" KELVIN "bkc"));

	CharString_free(&rebuildS, t->alloc);

	Test_assert(t, "rebuild failure leaves nothing live", !state.live);
}

void Test_stringReplaceString(Test *t) {
	Test_replaceString_rows(t);
	Test_replaceString_constRef(t);
	Test_replaceString_nullArgs(t);
	Test_replaceString_failAlloc(t);
}
