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

//formats/store/test/test_text_index_hostile.cpp

#include <stdlib.h>

namespace oxc { namespace c {
	#include "types/base/allocator.h"
	#include "types/base/error.h"
	#include "types/base/string_base.h"
	#include "types/container/list.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/test/basic_alloc.h"
	#include "types/test/test.h"
	#include "formats/store/text_index.h"
	#include "../text_index_internal.h"
	#include "test_text_index_shared.h"
}}

using namespace oxc::c;

//The failing allocator. It wraps BasicAllocator and fails the n-th allocation, counting what is
// still live so a refused sequence can be checked for leaks without touching any global state.

typedef struct HostileFailState {
	U64 failAt;      //0 never fails, otherwise the allocCount-th allocation fails
	U64 allocCount;  //allocations seen so far this iteration
	U64 liveCount;   //outstanding allocations: successful allocs minus frees
} HostileFailState;

extern "C" Bool Hostile_failAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr);
extern "C" void Hostile_failFree(void *allocator, Buffer buf);

extern "C" Bool Hostile_failAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	HostileFailState *st = (HostileFailState*) allocator;

	++st->allocCount;

	if(st->failAt && st->allocCount == st->failAt) {

		if(output)
			*output = Buffer_createNull();

		if(e_rr)
			*e_rr = Error_outOfMemory(0, "hostile: the failing allocator said no");

		return false;
	}

	const Bool ok = BasicAllocator_instance.alloc(&BasicAllocator_instance, length, output, e_rr);

	if(ok)
		++st->liveCount;

	return ok;
}

extern "C" void Hostile_failFree(void *allocator, Buffer buf) {

	HostileFailState *st = (HostileFailState*) allocator;

	if(st->liveCount)
		--st->liveCount;

	BasicAllocator_instance.free(&BasicAllocator_instance, buf);
}

//One add/build/query sequence. Returns false as soon as a step fails (which is what the failing
// allocator forces), and always frees everything it can on the way out.

static Bool Hostile_seq(const Allocator *alloc) {

	Bool s_uccess = true;

	TextIndex index = {};
	ListU64 hits = {};

	const CharString t1 = CharString_createRefCStrConst("alpha beta");
	const CharString t2 = CharString_createRefCStrConst("beta gamma");
	const CharString t3 = CharString_createRefCStrConst("gamma alpha");
	const CharString q  = CharString_createRefCStrConst("beta");
	const CharString ph = CharString_createRefCStrConst("beta gamma");
	const CharString pf = CharString_createRefCStrConst("gam");

	if(!TextIndex_init(&index, alloc, NULL)) { s_uccess = false; goto clean; }
	if(!TextIndex_add(&index, 1, &t1, NULL)) { s_uccess = false; goto clean; }
	if(!TextIndex_add(&index, 2, &t2, NULL)) { s_uccess = false; goto clean; }
	if(!TextIndex_add(&index, 3, &t3, NULL)) { s_uccess = false; goto clean; }
	if(!TextIndex_build(&index, NULL)) { s_uccess = false; goto clean; }

	if(!TextIndex_findToken(&index, &q, &hits, NULL)) { s_uccess = false; goto clean; }
	ListU64_resize(&hits, 0, alloc, NULL);
	if(!TextIndex_findPhrase(&index, &ph, &hits, NULL)) { s_uccess = false; goto clean; }
	ListU64_resize(&hits, 0, alloc, NULL);
	if(!TextIndex_findPrefix(&index, &pf, &hits, NULL)) { s_uccess = false; goto clean; }

clean:
	ListU64_free(&hits, alloc);
	TextIndex_free(&index);

	return s_uccess;
}

//True when hits equals ref exactly: same length, same ascending values.

static Bool Hostile_hitsEqual(const ListU64 *hits, const ListU64 *ref) {

	if(ListU64_toList(*hits).length != ListU64_toList(*ref).length)
		return false;

	for(U64 i = 0; i < ListU64_toList(*ref).length; ++i) {
		if(*ListU64_ptrConst(*hits, i) != *ListU64_ptrConst(*ref, i))
			return false;
	}

	return true;
}

//A single token of 1 MiB, held in a heap buffer of exactly the size it needs. The same buffer also
// serves as the query, which folding only ever reads.

static Bool Hostile_bigToken(Test *t, const Allocator *alloc) {

	const U64 bigLen = 1024 * 1024;

	Buffer buf = {};
	Error err = Error_none();

	if(!Test_assert(t, "Big token: exact-size buffer",
		alloc->alloc(alloc->ptr, bigLen + 1, &buf, &err) && !err.genericError
	))
		return false;

	U8 *p = buf.ptrNonConst;

	for(U64 i = 0; i < bigLen; ++i)
		p[i] = 'a';
	p[bigLen] = 0;

	Bool s_uccess = true;

	TextIndex index = {};
	s_uccess = Test_assert(t, "Big token: init", TextIndex_init(&index, alloc, NULL));

	const CharString text = CharString_createRefSizedConst((const C8*) p, bigLen, false);
	const CharString query = CharString_createRefSizedConst((const C8*) p, bigLen, false);

	const U64 expOne[] = { 1 };
	ListU64 hits = {};

	s_uccess = s_uccess && Test_assert(t, "Big token: add", TextIndex_add(&index, 1, &text, NULL));
	s_uccess = s_uccess && Test_assert(t, "Big token: build", TextIndex_build(&index, NULL));
	s_uccess = s_uccess && Test_assert(t, "Big token: one token", TextIndex_tokenCount(&index) == 1);
	s_uccess = s_uccess && Test_assert(t, "Big token: query ok", TextIndex_findToken(&index, &query, &hits, NULL));
	s_uccess = s_uccess && Test_assert(t, "Big token: the document", TextIndexTest_hitsAre(&hits, expOne, 1));

	ListU64_free(&hits, alloc);
	TextIndex_free(&index);
	alloc->free(alloc->ptr, buf);

	return s_uccess;
}

//A 64 KiB run of separators before a single word: the run must not merge with, or erase, the word.

static Bool Hostile_separatorRun(Test *t, const Allocator *alloc) {

	const U64 sepLen = 64 * 1024;
	const U64 total = sepLen + 3 + 1;

	Buffer buf = {};
	Error err = Error_none();

	if(!Test_assert(t, "Separator run: exact-size buffer",
		alloc->alloc(alloc->ptr, total, &buf, &err) && !err.genericError
	))
		return false;

	U8 *p = buf.ptrNonConst;

	for(U64 i = 0; i < sepLen; ++i)
		p[i] = ' ';
	p[sepLen + 0] = 'e';
	p[sepLen + 1] = 'n';
	p[sepLen + 2] = 'd';
	p[sepLen + 3] = 0;

	Bool s_uccess = true;

	TextIndex index = {};
	s_uccess = Test_assert(t, "Separator run: init", TextIndex_init(&index, alloc, NULL));

	const CharString text = CharString_createRefCStrConst((const C8*) p);

	s_uccess = s_uccess && Test_assert(t, "Separator run: add", TextIndex_add(&index, 1, &text, NULL));
	s_uccess = s_uccess && Test_assert(t, "Separator run: build", TextIndex_build(&index, NULL));
	s_uccess = s_uccess && Test_assert(t, "Separator run: one token", TextIndex_tokenCount(&index) == 1);
	s_uccess = s_uccess && Test_assert(t, "Separator run: one posting", TextIndex_postingCount(&index) == 1);

	const U64 expOne[] = { 1 };
	ListU64 hits = {};
	const CharString q = CharString_createRefCStrConst("end");
	s_uccess = s_uccess && Test_assert(t, "Separator run: query ok", TextIndex_findToken(&index, &q, &hits, NULL));
	s_uccess = s_uccess && Test_assert(t, "Separator run: the document", TextIndexTest_hitsAre(&hits, expOne, 1));

	ListU64_free(&hits, alloc);
	TextIndex_free(&index);
	alloc->free(alloc->ptr, buf);

	return s_uccess;
}

void Test_textIndexHostile(Test *t) {

	Test_setModule(t, "TextIndex/hostile");

	const Allocator alloc = BasicAllocator_instance;

	const U64 expDoc1[] = { 1 };
	const U64 expNone[] = { 0 };

	//Invalid UTF-8 in a document separates: the bytes around it still form tokens, and the invalid
	// byte itself never joins one. An overlong lead (C0) is rejected the same way.

	{
		TextIndex index = {};
		Test_assert(t, "Invalid UTF-8: init", TextIndex_init(&index, &alloc, NULL));

		const CharString text = CharString_createRefCStrConst("ab\xFF" "cd");
		Test_assert(t, "Invalid UTF-8: add", TextIndex_add(&index, 1, &text, NULL));
		Test_assert(t, "Invalid UTF-8: build", TextIndex_build(&index, NULL));

		ListU64 hits = {};
		TextIndexTest_find(t, "Invalid UTF-8: ab survives", TextIndex_findToken, &index, "ab", expDoc1, 1, &alloc, &hits);
		TextIndexTest_find(t, "Invalid UTF-8: cd survives", TextIndex_findToken, &index, "cd", expDoc1, 1, &alloc, &hits);
		TextIndexTest_find(
			t, "Invalid UTF-8: abcd never forms", TextIndex_findToken, &index, "abcd", expNone, 0, &alloc, &hits
		);

		TextIndexTest_find(
			t, "Invalid UTF-8: query drops the bad byte", TextIndex_findToken, &index, "ab\xFF", expDoc1, 1, &alloc, &hits
		);

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	{
		TextIndex index = {};
		Test_assert(t, "Truncated lead: init", TextIndex_init(&index, &alloc, NULL));

		const CharString text = CharString_createRefCStrConst("\xC3");
		Test_assert(t, "Truncated lead: add", TextIndex_add(&index, 1, &text, NULL));
		Test_assert(t, "Truncated lead: build", TextIndex_build(&index, NULL));

		Test_assert(t, "Truncated lead: no tokens", TextIndex_tokenCount(&index) == 0);
		Test_assert(t, "Truncated lead: no postings", TextIndex_postingCount(&index) == 0);

		TextIndex_free(&index);
	}

	{
		TextIndex index = {};
		Test_assert(t, "Truncated lead then text: init", TextIndex_init(&index, &alloc, NULL));

		const CharString text = CharString_createRefCStrConst("\xC3" "abc");
		Test_assert(t, "Truncated lead then text: add", TextIndex_add(&index, 1, &text, NULL));
		Test_assert(t, "Truncated lead then text: build", TextIndex_build(&index, NULL));

		ListU64 hits = {};
		TextIndexTest_find(t, "Truncated lead then text: abc", TextIndex_findToken, &index, "abc", expDoc1, 1, &alloc, &hits);
		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	{
		TextIndex index = {};
		Test_assert(t, "Overlong lead: init", TextIndex_init(&index, &alloc, NULL));

		const CharString text = CharString_createRefCStrConst("a\xC0\xAF" "b");
		Test_assert(t, "Overlong lead: add", TextIndex_add(&index, 1, &text, NULL));
		Test_assert(t, "Overlong lead: build", TextIndex_build(&index, NULL));

		ListU64 hits = {};
		TextIndexTest_find(t, "Overlong lead: a survives", TextIndex_findToken, &index, "a", expDoc1, 1, &alloc, &hits);
		TextIndexTest_find(t, "Overlong lead: b survives", TextIndex_findToken, &index, "b", expDoc1, 1, &alloc, &hits);
		TextIndexTest_find(t, "Overlong lead: ab never forms", TextIndex_findToken, &index, "ab", expNone, 0, &alloc, &hits);
		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//The U32 narrowing seam, driven directly: an exact fit passes, the value past the limit is
	// refused with Error_outOfBounds and leaves the out parameter alone; a missing out is null.

	{
		U32 res = 0;

		Error err = Error_none();
		const Bool okFit = TextIndex_checkU32(U32_MAX, &res, "hostile", &err);
		Test_assert(t, "checkU32: exact fit", okFit && !err.genericError && res == U32_MAX);

		res = 0x12345678;
		err = Error_none();
		const Bool okOver = TextIndex_checkU32((U64) U32_MAX + 1, &res, "hostile", &err);
		Test_assert(
			t, "checkU32: past the limit refused",
			!okOver && err.genericError == EGenericError_OutOfBounds && err.paramId == 0
		);

		Test_assert(t, "checkU32: refusal leaves res", res == 0x12345678);

		err = Error_none();
		const Bool okNull = TextIndex_checkU32(42, NULL, "hostile", &err);
		Test_assert(
			t, "checkU32: missing out refused",
			!okNull && err.genericError == EGenericError_NullPointer && err.paramId == 1
		);
	}

	//A refusal must leave the caller's list exactly as it was, and a fresh error before each call.

	{
		ListU64 hits = {};
		const U64 sentinel = 99;
		ListU64_pushBack(&hits, sentinel, &alloc, NULL);

		TextIndex index = {};
		Test_assert(t, "Refusal: init", TextIndex_init(&index, &alloc, NULL));

		//Deliberately not built.

		const CharString q = CharString_createRefCStrConst("alpha");

		Error err = Error_none();
		const Bool ok = TextIndex_findToken(&index, &q, &hits, &err);
		Test_assert(
			t, "Refusal: unbuilt query refused",
			!ok && err.genericError == EGenericError_InvalidOperation && err.errorSubId == 1
		);

		Test_assert(t, "Refusal: length untouched", ListU64_toList(hits).length == 1);
		Test_assert(t, "Refusal: value untouched", ListU64_toList(hits).length == 1 && *ListU64_ptrConst(hits, 0) == sentinel);

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//The big rows.

	Hostile_bigToken(t, &alloc);
	Hostile_separatorRun(t, &alloc);

	//One add/build/query sequence under an allocator that fails at every possible point: every
	// failure is survived without a crash and without leaving anything allocated.

	{
		Bool foundSuccess = false;
		Bool allClean = true;

		for(U64 n = 1; n <= 1000; ++n) {

			HostileFailState st = { .failAt = n, .allocCount = 0, .liveCount = 0 };
			Allocator failAlloc = { .ptr = &st, .alloc = Hostile_failAlloc, .free = Hostile_failFree };

			const Bool ok = Hostile_seq(&failAlloc);

			if(st.liveCount != 0)
				allClean = false;

			if(ok) {
				foundSuccess = true;
				break;
			}
		}

		Test_assert(t, "Failing allocator: every failure cleaned up", allClean);
		Test_assert(t, "Failing allocator: sequence succeeds unforced", foundSuccess);
	}

	//Fail-then-retry: fail the n-th allocation inside add or build, retry the same index once the
	// allocator is disarmed, and compare the result against an index that never failed.

	{
		const CharString t1 = CharString_createRefCStrConst("alpha beta");
		const CharString t2 = CharString_createRefCStrConst("beta gamma");
		const CharString t3 = CharString_createRefCStrConst("gamma alpha");
		const CharString q  = CharString_createRefCStrConst("beta");
		const CharString ph = CharString_createRefCStrConst("beta gamma");
		const CharString pf = CharString_createRefCStrConst("gam");

		//The reference: the same three documents, built without any forced failure.

		TextIndex ref = {};
		TextIndex_init(&ref, &alloc, NULL);

		TextIndex_add(&ref, 1, &t1, NULL);
		TextIndex_add(&ref, 2, &t2, NULL);
		TextIndex_add(&ref, 3, &t3, NULL);

		const U64 refOccs = ListTextIndexOccurrence_toList(ref.occurrences).length;

		TextIndex_build(&ref, NULL);

		const U64 refTokens = TextIndex_tokenCount(&ref);
		const U64 refPostings = TextIndex_postingCount(&ref);

		ListU64 refTokenHits = {};
		ListU64 refPhraseHits = {};
		ListU64 refPrefixHits = {};

		TextIndex_findToken(&ref, &q, &refTokenHits, NULL);
		TextIndex_findPhrase(&ref, &ph, &refPhraseHits, NULL);
		TextIndex_findPrefix(&ref, &pf, &refPrefixHits, NULL);

		Bool allEqual = true;
		Bool allClean = true;
		U64 addFailed = 0;
		U64 buildFailed = 0;

		for(U64 n = 1; n <= 1000; ++n) {

			HostileFailState st = { .failAt = n, .allocCount = 0, .liveCount = 0 };
			Allocator failAlloc = { .ptr = &st, .alloc = Hostile_failAlloc, .free = Hostile_failFree };

			TextIndex index = {};
			ListU64 tokenHits = {};
			ListU64 phraseHits = {};
			ListU64 prefixHits = {};

			TextIndex_init(&index, &failAlloc, NULL);

			//A failed add rolls back and a failed build resets, so every step can be retried on
			// the same index once the allocator is disarmed.

			if(!TextIndex_add(&index, 1, &t1, NULL)) {
				++addFailed;
				st.failAt = 0;
				TextIndex_add(&index, 1, &t1, NULL);
			}

			if(!TextIndex_add(&index, 2, &t2, NULL)) {
				++addFailed;
				st.failAt = 0;
				TextIndex_add(&index, 2, &t2, NULL);
			}

			if(!TextIndex_add(&index, 3, &t3, NULL)) {
				++addFailed;
				st.failAt = 0;
				TextIndex_add(&index, 3, &t3, NULL);
			}

			const U64 occs = ListTextIndexOccurrence_toList(index.occurrences).length;

			if(!TextIndex_build(&index, NULL)) {
				++buildFailed;
				st.failAt = 0;
				TextIndex_build(&index, NULL);
			}

			//The queries compare, so they run on the disarmed allocator and must not fail.

			st.failAt = 0;

			TextIndex_findToken(&index, &q, &tokenHits, NULL);
			TextIndex_findPhrase(&index, &ph, &phraseHits, NULL);
			TextIndex_findPrefix(&index, &pf, &prefixHits, NULL);

			//Build consumes the occurrences, and duplicate rows collapse into one posting, so
			// the pre-build occurrence count is what exposes a missing add rollback.

			const Bool equal = TextIndex_tokenCount(&index) == refTokens &&
				TextIndex_postingCount(&index) == refPostings &&
				occs == refOccs &&
				Hostile_hitsEqual(&tokenHits, &refTokenHits) &&
				Hostile_hitsEqual(&phraseHits, &refPhraseHits) &&
				Hostile_hitsEqual(&prefixHits, &refPrefixHits);

			allEqual = allEqual && equal;

			ListU64_free(&tokenHits, &failAlloc);
			ListU64_free(&phraseHits, &failAlloc);
			ListU64_free(&prefixHits, &failAlloc);
			TextIndex_free(&index);

			if(st.liveCount != 0)
				allClean = false;
		}

		Test_assert(t, "Retry: failed steps recover and everything cleans up", allEqual && allClean);
		Test_assert(t, "Retry: some adds failed", addFailed > 0);
		Test_assert(t, "Retry: some builds failed", buildFailed > 0);

		ListU64_free(&refTokenHits, &alloc);
		ListU64_free(&refPhraseHits, &alloc);
		ListU64_free(&refPrefixHits, &alloc);
		TextIndex_free(&ref);
	}

	//The last allocation of a four-hit query grows the destination from two ids.

	{
		const C8 *const texts[] = { "alpha one", "alpha two", "alpha three", "alpha four" };
		const CharString q = CharString_createRefCStrConst("alpha");
		HostileFailState st = {};
		const Allocator failAlloc = { .ptr = &st, .alloc = Hostile_failAlloc, .free = Hostile_failFree };
		TextIndex index = {};
		ListU64 hits = {};
		Bool ready = TextIndex_init(&index, &failAlloc, &t->err);
		U64 id = 0;

		for(const C8 *text : texts) {
			const CharString doc = CharString_createRefCStrConst(text);
			ready = ready && TextIndex_add(&index, ++id, &doc, &t->err);
		}

		const U64 seedIds[] = { 5, 7 };
		const U64 expected[] = { 1, 2, 3, 4 };

		auto seed = [&]() -> Bool {
			if(!ListU64_create(2, &failAlloc, &hits, &t->err))
				return false;

			hits.ptrNonConst[0] = seedIds[0];
			hits.ptrNonConst[1] = seedIds[1];
			return GenericList_capacity(ListU64_toList(hits)) < 4;
		};

		ready = ready && TextIndex_build(&index, &t->err) && seed();
		const U64 before = st.allocCount;
		ready = ready && TextIndex_findToken(&index, &q, &hits, &t->err) && TextIndexTest_hitsAre(&hits, expected, 4);
		const U64 allocations = st.allocCount - before;
		ListU64_free(&hits, &failAlloc);

		Bool kept = ready && allocations > 0;

		for(U64 n = 1; kept && n <= allocations; ++n) {
			if(!seed()) {
				kept = false;
				break;
			}

			st.failAt = st.allocCount + n;
			Error err = Error_none();
			kept = !TextIndex_findToken(&index, &q, &hits, &err) && st.allocCount == st.failAt &&
				err.genericError == EGenericError_OutOfMemory && err.paramId == 0 && err.errorSubId == 0 &&
				TextIndexTest_hitsAre(&hits, seedIds, 2);
			st.failAt = 0;
			ListU64_free(&hits, &failAlloc);
		}

		ListU64_free(&hits, &failAlloc);
		TextIndex_free(&index);
		Test_assert(t, "Refused query keeps the old ids", kept && !st.liveCount);
	}
}
