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

//types/container/test/test_types_container_string_replace_string.cpp
//
//CharString_replaceString / CharString_replaceAllString: direct tests for the
// gap-scan row (T09, fix round 1). Expected values come from python
// str.find/rfind/replace/lower (replace_oracle.py), not from the code under
// test. The rows cover the window (replace->off / replace->len), Unicode
// Insensitive folding (U+212A Kelvin sign folds to k), same size and
// shrink/grow matches at the start and end, NULL argument refusal, const ref
// refusal and allocation failure.

#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c (after the wrapper,
// which already pulled its C-header deps into oxc::c). string_helper.h has no wrapper of its own and is a
// plain C header, so it joins the same oxc::c block.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/string_helper.h"
}}

using namespace oxc;

//UTF-8 is spelled out as bytes; U+212A Kelvin sign is 3 of them and folds to the 1 byte k.
#define KELVIN "\xE2\x84\xAA"

static c::Bool Test_strEq(c::CharString a, const c::C8 *b) {
	const c::CharString bs = c::CharString_createRefCStrConst(b);
	return c::CharString_equalsStringSensitive(&a, &bs);
}

typedef struct ReplaceRow {
	const c::C8 *name;
	const c::C8 *hay;
	const c::C8 *needle;
	const c::C8 *repl;
	c::Bool isFirst;      //for replaceString; true = first, false = last
	c::Bool isAll;        //true = replaceAllString, false = replaceString
	c::EStringCase mode;  //Sensitive, InsensitiveAscii or Insensitive
	c::U64 off;           //window start in bytes; 0 = from the start
	c::U64 len;           //window length in bytes; 0 = to the end of the string
	const c::C8 *expected;
} ReplaceRow;

static const ReplaceRow rows[] = {
	//Replacement shorter / equal / longer than the needle
	{ "replaceString_first_shorter", "hello world hello", "hello", "H", true, false,
		c::EStringCase_Sensitive, 0, 0, "H world hello" },
	{ "replaceString_first_equal", "abc", "b", "X", true, false, c::EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_first_longer", "abc", "b", "XYZ", true, false, c::EStringCase_Sensitive, 0, 0, "aXYZc" },
	{ "replaceString_last_shorter", "hello world hello", "hello", "H", false, false,
		c::EStringCase_Sensitive, 0, 0, "hello world H" },
	{ "replaceString_last_equal", "abc", "b", "X", false, false, c::EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_last_longer", "abc", "b", "XYZW", false, false, c::EStringCase_Sensitive, 0, 0, "aXYZWc" },
	//First vs last occurrence
	{ "replaceString_first_vs_last_a", "banana", "na", "X", true, false, c::EStringCase_Sensitive, 0, 0, "baXna" },
	{ "replaceString_first_vs_last_b", "banana", "na", "X", false, false, c::EStringCase_Sensitive, 0, 0, "banaX" },
	//Absent needle: unchanged
	{ "replaceString_first_absent", "abc", "z", "Q", true, false, c::EStringCase_Sensitive, 0, 0, "abc" },
	{ "replaceString_last_absent", "abc", "z", "Q", false, false, c::EStringCase_Sensitive, 0, 0, "abc" },
	{ "replaceAll_absent", "abc", "z", "Q", false, true, c::EStringCase_Sensitive, 0, 0, "abc" },
	//Needle == whole string
	{ "replaceString_first_whole", "abc", "abc", "X", true, false, c::EStringCase_Sensitive, 0, 0, "X" },
	{ "replaceString_last_whole", "abc", "abc", "XYZ", false, false, c::EStringCase_Sensitive, 0, 0, "XYZ" },
	{ "replaceAll_whole", "abc", "abc", "", false, true, c::EStringCase_Sensitive, 0, 0, "" },
	//Replace by empty (== erase)
	{ "replaceString_first_erase", "aXbXc", "X", "", true, false, c::EStringCase_Sensitive, 0, 0, "abXc" },
	{ "replaceString_last_erase", "aXbXc", "X", "", false, false, c::EStringCase_Sensitive, 0, 0, "aXbc" },
	{ "replaceAll_erase_all", "aXbXcX", "X", "", false, true, c::EStringCase_Sensitive, 0, 0, "abc" },
	//Replacement contains the needle (no re-scan)
	{ "replaceString_first_selfneed", "ab", "ab", "abab", true, false, c::EStringCase_Sensitive, 0, 0, "abab" },
	{ "replaceAll_selfneed", "ab", "ab", "abab", false, true, c::EStringCase_Sensitive, 0, 0, "abab" },
	//replaceAll: adjacent matches
	{ "replaceAll_adjacent", "XXXX", "XX", "Y", false, true, c::EStringCase_Sensitive, 0, 0, "YY" },
	{ "replaceAll_adjacent3", "aaaa", "aa", "", false, true, c::EStringCase_Sensitive, 0, 0, "" },
	//replaceAll: overlapping needle "aa" in "aaa"
	{ "replaceAll_overlap_aaa", "aaa", "aa", "X", false, true, c::EStringCase_Sensitive, 0, 0, "Xa" },
	{ "replaceAll_overlap_aaaa", "aaaa", "aa", "X", false, true, c::EStringCase_Sensitive, 0, 0, "XX" },
	{ "replaceAll_overlap_selfneed", "aaa", "aa", "aaa", false, true, c::EStringCase_Sensitive, 0, 0, "aaaa" },
	//Edge sizes: single char. The empty haystack is unreachable: CharString_createCopy
	// of an empty string returns a null (const ref) string, which both functions refuse.
	{ "replaceString_first_single_hit", "a", "a", "bb", true, false, c::EStringCase_Sensitive, 0, 0, "bb" },
	{ "replaceAll_single_hit", "a", "a", "", false, true, c::EStringCase_Sensitive, 0, 0, "" },
	//Case sensitivity: Sensitive vs InsensitiveAscii (ASCII inputs)
	{ "replaceAll_sensitive_case", "Hello hello HELLO", "hello", "X", false, true,
		c::EStringCase_Sensitive, 0, 0, "Hello X HELLO" },
	{ "replaceAll_insensitive_ascii", "Hello hello HELLO", "hello", "X", false, true,
		c::EStringCase_InsensitiveAscii, 0, 0, "X X X" },
	{ "replaceString_first_insensitive_ascii", "Hello hello HELLO", "HELLO", "X", true, false,
		c::EStringCase_InsensitiveAscii, 0, 0, "X hello HELLO" },
	{ "replaceString_last_insensitive_ascii", "Hello hello HELLO", "HeLLo", "X", false, false,
		c::EStringCase_InsensitiveAscii, 0, 0, "Hello hello X" },
	//Multiple matches with different lengths
	{ "replaceString_first_multi_longer", "aXbXc", "X", "ZZ", true, false, c::EStringCase_Sensitive, 0, 0, "aZZbXc" },
	{ "replaceAll_multi_grow", "aXbXc", "X", "ZZ", false, true, c::EStringCase_Sensitive, 0, 0, "aZZbZZc" },
	{ "replaceAll_multi_shrink", "aXXXbXXXc", "XXX", "X", false, true, c::EStringCase_Sensitive, 0, 0, "aXbXc" },
	//Same size match and replacement, several candidates
	{ "replaceAll_equal_multi", "aXbXc", "X", "Y", false, true, c::EStringCase_Sensitive, 0, 0, "aYbYc" },
	{ "replaceAll_equal_single", "abc", "b", "X", false, true, c::EStringCase_Sensitive, 0, 0, "aXc" },
	{ "replaceString_equal_multi_first", "aXbXc", "X", "Y", true, false, c::EStringCase_Sensitive, 0, 0, "aYbXc" },
	{ "replaceString_equal_multi_last", "aXbXc", "X", "Y", false, false, c::EStringCase_Sensitive, 0, 0, "aXbYc" },
	//Shrink and grow with the match at the start and/or the end
	{ "replaceAll_shrink_start_end", "XXXabcXXX", "XXX", "z", false, true, c::EStringCase_Sensitive, 0, 0, "zabcz" },
	{ "replaceAll_shrink_start", "XXXabc", "XXX", "z", false, true, c::EStringCase_Sensitive, 0, 0, "zabc" },
	{ "replaceAll_shrink_end", "abcXXX", "XXX", "z", false, true, c::EStringCase_Sensitive, 0, 0, "abcz" },
	{ "replaceAll_grow_start_end", "XabcX", "X", "YY", false, true, c::EStringCase_Sensitive, 0, 0, "YYabcYY" },
	{ "replaceAll_grow_start", "XXXabc", "X", "YY", false, true, c::EStringCase_Sensitive, 0, 0, "YYYYYYabc" },
	{ "replaceAll_grow_end", "abcXXX", "X", "YY", false, true, c::EStringCase_Sensitive, 0, 0, "abcYYYYYY" },
	//Window: match inside, outside and straddling the edge
	{ "replaceString_window_first", "aXbXcX", "X", "Y", true, false, c::EStringCase_Sensitive, 3, 3, "aXbYcX" },
	{ "replaceString_window_last", "aXbXcX", "X", "Y", false, false, c::EStringCase_Sensitive, 3, 3, "aXbXcY" },
	{ "replaceString_window_outside", "aXbXcX", "X", "Y", true, false, c::EStringCase_Sensitive, 2, 1, "aXbXcX" },
	{ "replaceAll_window_partial", "aXbXcX", "X", "Y", false, true, c::EStringCase_Sensitive, 2, 2, "aXbYcX" },
	{ "replaceString_window_straddle", "aXXb", "XXb", "Y", true, false, c::EStringCase_Sensitive, 0, 3, "aXXb" },
	{ "replaceAll_window_straddle", "aXXb", "XXb", "Y", false, true, c::EStringCase_Sensitive, 0, 3, "aXXb" },
	{ "replaceAll_insensitive_window_full", "a" KELVIN "bkc", "k", "X", false, true,
		c::EStringCase_Insensitive, 0, 7, "aXbXc" },
	{ "replaceAll_insensitive_window_partial", "a" KELVIN "bkc", "k", "X", false, true,
		c::EStringCase_Insensitive, 0, 5, "aXbkc" },
	//Unicode Insensitive: U+212A folds to k, match lengths differ
	{ "replaceAll_insensitive_mixed", "a" KELVIN "bkc", "k", "--", false, true, c::EStringCase_Insensitive, 0, 0, "a--b--c" },
	{ "replaceAll_insensitive_mixed_k", "k" KELVIN, KELVIN, "ab", false, true, c::EStringCase_Insensitive, 0, 0, "abab" },
	{ "replaceAll_insensitive_uniform_shrink", KELVIN "-" KELVIN, "k", "x", false, true,
		c::EStringCase_Insensitive, 0, 0, "x-x" },
	{ "replaceAll_insensitive_uniform_grow", KELVIN "a" KELVIN, "K", "abcde", false, true,
		c::EStringCase_Insensitive, 0, 0, "abcdeaabcde" },
	{ "replaceAll_insensitive_same_size", "kKk", "k", "x", false, true, c::EStringCase_Insensitive, 0, 0, "xxx" },
	{ "replaceAll_insensitive_all_forms", "K" KELVIN "k", "k", "z", false, true, c::EStringCase_Insensitive, 0, 0, "zzz" },
	{ "replaceString_first_insensitive_kelvin", "x" KELVIN "yk", "k", "!", true, false,
		c::EStringCase_Insensitive, 0, 0, "x!yk" },
	{ "replaceString_last_insensitive_kelvin", "x" KELVIN "yk", "k", "!", false, false,
		c::EStringCase_Insensitive, 0, 0, "x" KELVIN "y!" },
	//The only Insensitive row with off > 0: the window [1, 7) is strictly inside the string, so
	// replace->off + replace->len is the real window end. KELVIN@1 and k@4 are non-uniform matches;
	//KELVIN@5 starts inside the window but ends past its edge, so it is excluded.
	{ "replaceAll_insensitive_window_off", "x" KELVIN "k" KELVIN, "k", "z", false, true,
		c::EStringCase_Insensitive, 1, 6, "xzz" KELVIN },
};

static void Test_replaceString_rows(c::Test *t) {

	c::Test_setModule(t, "CharString replaceString/replaceAllString rows");

	const c::U64 nRows = sizeof(rows) / sizeof(rows[0]);

	for (c::U64 i = 0; i < nRows; ++i) {

		const ReplaceRow *r = &rows[i];

		c::CharString s = c::CharString_createNull();
		const c::CharString needle = c::CharString_createRefCStrConst(r->needle);

		const c::CharString repl = c::CharString_createRefCStrConst(r->repl);

		const c::Bool ok = c::CharString_createCopy(c::CharString_createRefCStrConst(r->hay), t->alloc, &s, &t->err);

		if (!ok) {
			Test_assert(t, r->name, false);
			continue;
		}

		const c::CharStringReplace2 replace = { &s, &needle, &repl, t->alloc, r->off, r->len };

		c::Bool result;

		if (r->isAll)
			result = c::CharString_replaceAllString(&replace, r->mode, &t->err);
		else
			result = c::CharString_replaceString(&replace, r->isFirst, r->mode, &t->err);

		Test_assert(t, r->name, result && Test_strEq(s, r->expected) && c::CharString_isNullTerminated(s));

		c::CharString_free(&s, t->alloc);

	}
}

static void Test_replaceString_constRef(c::Test *t) {

	c::Test_setModule(t, "CharString replaceString/replaceAllString const ref");

	//A const ref destination must be refused with a ConstData error, for both functions. The error is captured
	// and reset right after the call, since the framework counts an assert while an error is set as a failure.

	const c::CharString needle = c::CharString_createRefCStrConst("world");
	const c::CharString repl = c::CharString_createRefCStrConst("there");

	c::CharString s = c::CharString_createRefCStrConst("hello world");
	const c::CharStringReplace2 replace = { &s, &needle, &repl, t->alloc, 0, 0 };

	const c::Bool refused = !c::CharString_replaceString(&replace, true, c::EStringCase_Sensitive, &t->err);
	const c::Bool constData = t->err.genericError == c::EGenericError_ConstData;

	t->err = c::Error_none();

	Test_assert(t, "replaceString const ref rejected with ConstData", refused && constData);
	Test_assert(t, "const ref unchanged", Test_strEq(s, "hello world"));

	const c::Bool refusedAll = !c::CharString_replaceAllString(&replace, c::EStringCase_Sensitive, &t->err);
	const c::Bool constDataAll = t->err.genericError == c::EGenericError_ConstData;

	t->err = c::Error_none();

	Test_assert(t, "replaceAllString const ref rejected with ConstData", refusedAll && constDataAll);
	Test_assert(t, "const ref still unchanged", Test_strEq(s, "hello world"));

	//With e_rr NULL both calls must still refuse, without dereferencing it
	Test_assert(t, "replaceString const ref e_rr NULL",
		!c::CharString_replaceString(&replace, true, c::EStringCase_Sensitive, NULL)
	);

	Test_assert(t, "replaceAllString const ref e_rr NULL",
		!c::CharString_replaceAllString(&replace, c::EStringCase_Sensitive, NULL)
	);
}

//One NULL argument shape, for both functions: the call must be refused with a NullPointer error, once with a
// real Error and once with e_rr NULL. The error is captured and reset right after the call, since the framework
// counts an assert while an error is set as a failure.
static void Test_nullArgRefusal(
	c::Test *t, const c::C8 *name, const c::C8 *nameNull, const c::CharStringReplace2 *replace, c::Bool isAll
) {

	c::Bool refused;

	if (isAll)
		refused = !c::CharString_replaceAllString(replace, c::EStringCase_Sensitive, &t->err);
	else
		refused = !c::CharString_replaceString(replace, true, c::EStringCase_Sensitive, &t->err);

	const c::Bool nullPointer = t->err.genericError == c::EGenericError_NullPointer;

	t->err = c::Error_none();

	Test_assert(t, name, refused && nullPointer);

	c::Bool refusedNull;

	if (isAll)
		refusedNull = !c::CharString_replaceAllString(replace, c::EStringCase_Sensitive, NULL);
	else
		refusedNull = !c::CharString_replaceString(replace, true, c::EStringCase_Sensitive, NULL);

	Test_assert(t, nameNull, refusedNull);
}

static void Test_replaceString_nullArgs(c::Test *t) {

	c::Test_setModule(t, "CharString replaceString/replaceAllString NULL arguments");

	c::CharString s = c::CharString_createNull();

	Test_assert(t, "haystack created",
		c::CharString_createCopy(c::CharString_createRefCStrConst("aXbXc"), t->alloc, &s, &t->err)
	);

	const c::CharString search = c::CharString_createRefCStrConst("X");
	const c::CharString repl = c::CharString_createRefCStrConst("Y");

	const c::CharStringReplace2 nullS = { NULL, &search, &repl, t->alloc, 0, 0 };
	const c::CharStringReplace2 nullSearch = { &s, NULL, &repl, t->alloc, 0, 0 };
	const c::CharStringReplace2 nullReplace = { &s, &search, NULL, t->alloc, 0, 0 };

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

	c::CharString_free(&s, t->alloc);
}

//Same pattern as the failing allocator in test_types_container_string.c; each test file is its own translation
// unit, so the static helper there cannot be linked from here

typedef struct StringFailAllocator {
	const c::Allocator *alloc;
	c::U64 calls, live;
} StringFailAllocator;

//The Allocator stores these pointers and the C code calls them through them, so they are defined with
// C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function
// type, the same reason test_platforms_hpp.cpp defines its File_foreach callback here.
extern "C" {
	static c::Bool StringFail_alloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		c::Bool s_uccess = true;
		StringFailAllocator *state = (StringFailAllocator*) allocator;

		if(++state->calls == 2)
			retError(clean, c::Error_outOfMemory(0, "StringFail_alloc() injected suffix allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void StringFail_free(void *allocator, c::Buffer buffer) {

		StringFailAllocator *state = (StringFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

static void Test_replaceString_failAlloc(c::Test *t) {

	c::Test_setModule(t, "CharString replaceString/replaceAllString allocation failure");

	//The failing allocator lets the first allocation through and fails the second one. Every scenario lines up
	// exactly one allocation before the call under test, so the injected failure lands on the resize or reserve
	// the scenario is about, and the counter is reset between scenarios.

	StringFailAllocator state = { .alloc = t->alloc };
	const c::Allocator alloc = { .ptr = &state, .alloc = StringFail_alloc, .free = StringFail_free };

	//Growing replaceString: the haystack copy is allocation 1, the grow resize is allocation 2

	c::CharString growS = c::CharString_createNull();

	Test_assert(t, "grow haystack created", c::CharString_createCopy(
		c::CharString_createRefCStrConst("ab"), &alloc, &growS, &t->err
	));

	const c::CharString growSearch = c::CharString_createRefCStrConst("b");
	const c::CharString growRepl = c::CharString_createRefCStrConst("YY");
	const c::CharStringReplace2 growReplace = { &growS, &growSearch, &growRepl, &alloc, 0, 0 };

	const c::Bool growRefused = !c::CharString_replaceString(&growReplace, true, c::EStringCase_Sensitive, &t->err);
	const c::Bool growOOM = t->err.genericError == c::EGenericError_OutOfMemory;

	t->err = c::Error_none();

	Test_assert(t, "grow replaceString fails", growRefused && growOOM);
	Test_assert(t, "grow failure follows the copy allocation", state.calls == 2);
	Test_assert(t, "grow failure leaves string unchanged", Test_strEq(growS, "ab"));

	c::CharString_free(&growS, &alloc);

	Test_assert(t, "grow failure leaves nothing live", !state.live);

	//Growing replaceAllString: the find list is allocation 1, the grow resize is allocation 2. The haystack
	// itself is made through the normal allocator, so only the replace side goes through the failing one.

	state.calls = 0;
	state.live = 0;

	c::CharString findAllS = c::CharString_createNull();

	Test_assert(t, "find haystack created", c::CharString_createCopy(
		c::CharString_createRefCStrConst("ab"), t->alloc, &findAllS, &t->err
	));

	const c::CharString findSearch = c::CharString_createRefCStrConst("b");
	const c::CharString findRepl = c::CharString_createRefCStrConst("YY");
	const c::CharStringReplace2 findReplace = { &findAllS, &findSearch, &findRepl, &alloc, 0, 0 };

	const c::Bool findRefused = !c::CharString_replaceAllString(&findReplace, c::EStringCase_Sensitive, &t->err);
	const c::Bool findOOM = t->err.genericError == c::EGenericError_OutOfMemory;

	t->err = c::Error_none();

	Test_assert(t, "grow replaceAllString fails", findRefused && findOOM);
	Test_assert(t, "grow replaceAll follows the find allocation", state.calls == 2);
	Test_assert(t, "grow replaceAll leaves string unchanged", Test_strEq(findAllS, "ab"));

	c::CharString_free(&findAllS, t->alloc);

	Test_assert(t, "grow replaceAll leaves nothing live", !state.live);

	//Rebuild path: the Insensitive fold makes the matches differ in length (U+212A is 3 bytes, k is 1), so the
	// result is built anew; the find list is allocation 1 and the reserve of the rebuilt string is allocation 2

	state.calls = 0;
	state.live = 0;

	c::CharString rebuildS = c::CharString_createNull();

	Test_assert(t, "rebuild haystack created", c::CharString_createCopy(
		c::CharString_createRefCStrConst("a" KELVIN "bkc"), t->alloc, &rebuildS, &t->err
	));

	const c::CharString rebuildSearch = c::CharString_createRefCStrConst("k");
	const c::CharString rebuildRepl = c::CharString_createRefCStrConst("--");
	const c::CharStringReplace2 rebuildReplace = { &rebuildS, &rebuildSearch, &rebuildRepl, &alloc, 0, 0 };

	const c::Bool rebuildRefused = !c::CharString_replaceAllString(&rebuildReplace, c::EStringCase_Insensitive, &t->err);
	const c::Bool rebuildOOM = t->err.genericError == c::EGenericError_OutOfMemory;

	t->err = c::Error_none();

	Test_assert(t, "rebuild fails", rebuildRefused && rebuildOOM);
	Test_assert(t, "rebuild failure follows the find allocation", state.calls == 2);
	Test_assert(t, "rebuild failure leaves string unchanged", Test_strEq(rebuildS, "a" KELVIN "bkc"));

	c::CharString_free(&rebuildS, t->alloc);

	Test_assert(t, "rebuild failure leaves nothing live", !state.live);
}

extern "C" void Test_stringReplaceString(c::Test *t) {
	Test_replaceString_rows(t);
	Test_replaceString_constRef(t);
	Test_replaceString_nullArgs(t);
	Test_replaceString_failAlloc(t);
}
