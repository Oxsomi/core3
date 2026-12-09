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

//formats/store/test/test_text_index_build.cpp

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
}}

using namespace oxc::c;

//True when every posting's positions strictly ascend.

static Bool Build_positionsAscend(const TextIndex *index) {

	for(U64 i = 0; i < ListTextIndexPosting_toList(index->postings).length; ++i) {

		const TextIndexPosting *p = ListTextIndexPosting_ptrConst(index->postings, i);

		for(U32 j = 1; j < p->positionsLen; ++j) {

			const U32 a = *ListU32_ptrConst(index->positions, p->positionsOff + j - 1);
			const U32 b = *ListU32_ptrConst(index->positions, p->positionsOff + j);

			if(b <= a)
				return false;
		}
	}

	return true;
}

//One token query: run it, check it succeeded, then check the ascending set equals expected.

static Bool Build_token(Test *t, const C8 *section, const TextIndex *index, const C8 *text,
	const U64 *expected, const U64 expectedLen, const Allocator *alloc, ListU64 *hits
) {

	Error err = Error_none();

	ListU64_resize(hits, 0, alloc, NULL);

	const CharString q = text ? CharString_createRefCStrConst(text) : CharString_createNull();
	const Bool ok = TextIndex_findToken(index, text ? &q : NULL, hits, &err);

	Bool s_uccess = Test_assert(t, section, ok && !err.genericError);

	s_uccess = Test_assert(t, section, ListU64_toList(*hits).length == expectedLen) && s_uccess;

	for(U64 i = 0; s_uccess && i < expectedLen; ++i)
		s_uccess = Test_assert(t, section, *ListU64_ptrConst(*hits, i) == expected[i]) && s_uccess;

	return s_uccess;
}

//One phrase query: run it, check it succeeded, then check the ascending set equals expected.

static Bool Build_phrase(Test *t, const C8 *section, const TextIndex *index, const C8 *text,
	const U64 *expected, const U64 expectedLen, const Allocator *alloc, ListU64 *hits
) {

	Error err = Error_none();

	ListU64_resize(hits, 0, alloc, NULL);

	const CharString q = text ? CharString_createRefCStrConst(text) : CharString_createNull();
	const Bool ok = TextIndex_findPhrase(index, text ? &q : NULL, hits, &err);

	Bool s_uccess = Test_assert(t, section, ok && !err.genericError);

	s_uccess = Test_assert(t, section, ListU64_toList(*hits).length == expectedLen) && s_uccess;

	for(U64 i = 0; s_uccess && i < expectedLen; ++i)
		s_uccess = Test_assert(t, section, *ListU64_ptrConst(*hits, i) == expected[i]) && s_uccess;

	return s_uccess;
}

void Test_textIndexBuild(Test *t) {

	Test_setModule(t, "TextIndex/build");

	const Allocator alloc = BasicAllocator_instance;
	const U64 one[] = { 1 };

	//Refusals before build: every query is refused with an invalid operation and leaves the
	// caller's list exactly as it was.

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("the day");
		TextIndex_add(&index, 1, &text, NULL);

		const U64 sentinel[] = { 99 };

		ListU64 hits = {};
		ListU64_pushBack(&hits, sentinel[0], &alloc, NULL);

		{
			Error err = Error_none();
			const CharString q = CharString_createRefCStrConst("day");

			const Bool refused = !TextIndex_findToken(&index, &q, &hits, &err);

			Test_assert(t, "Token before build", refused && err.genericError == EGenericError_InvalidOperation
				&& err.errorSubId == 1
			);

			Test_assert(t, "Token before build untouched",
				ListU64_toList(hits).length == 1 && *ListU64_ptrConst(hits, 0) == 99
			);
		}

		{
			Error err = Error_none();
			const CharString q = CharString_createRefCStrConst("the day");

			const Bool refused = !TextIndex_findPhrase(&index, &q, &hits, &err);

			Test_assert(t, "Phrase before build", refused && err.genericError == EGenericError_InvalidOperation
				&& err.errorSubId == 1
			);

			Test_assert(t, "Phrase before build untouched",
				ListU64_toList(hits).length == 1 && *ListU64_ptrConst(hits, 0) == 99
			);
		}

		{
			Error err = Error_none();
			const CharString q = CharString_createRefCStrConst("da");

			const Bool refused = !TextIndex_findPrefix(&index, &q, &hits, &err);

			Test_assert(t, "Prefix before build", refused && err.genericError == EGenericError_InvalidOperation
				&& err.errorSubId == 1
			);

			Test_assert(t, "Prefix before build untouched",
				ListU64_toList(hits).length == 1 && *ListU64_ptrConst(hits, 0) == 99
			);
		}

		//A NULL query on an unbuilt index still refuses on the build state, and says so.
		{
			Error err = Error_none();

			const Bool refused = !TextIndex_findToken(&index, NULL, &hits, &err);

			Test_assert(t, "Token null query before build", refused
				&& err.genericError == EGenericError_InvalidOperation && err.errorSubId == 1
			);
		}

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//Build is idempotent, and adds are refused once built: a changed document needs a new index.

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("the day of the day");
		TextIndex_add(&index, 1, &text, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Build once", TextIndex_build(&index, &err) && !err.genericError);
			const U64 countAfterFirst = TextIndex_tokenCount(&index);

			Test_assert(t, "Build twice", TextIndex_build(&index, &err) && !err.genericError);
			Test_assert(t, "Build twice keeps counts", countAfterFirst == TextIndex_tokenCount(&index));
		}

		{
			Error err = Error_none();
			const CharString more = CharString_createRefCStrConst("more");

			const Bool refused = !TextIndex_add(&index, 2, &more, &err);

			Test_assert(t, "Add after build", refused && err.genericError == EGenericError_InvalidOperation
				&& err.errorSubId == 0
			);
		}

		TextIndex_free(&index);
	}

	//A findToken query is tokenized like a document: punctuation drops, and a query of more
	// than one token is refused with an invalid parameter.

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("hello world");
		TextIndex_add(&index, 1, &text, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Tokenize build", TextIndex_build(&index, &err) && !err.genericError);
		}

		const U64 sentinel[] = { 99 };
		ListU64 hits = {};

		Build_token(t, "Token with punctuation", &index, "hello,", one, 1, &alloc, &hits);

		{
			Error err = Error_none();
			const CharString q = CharString_createRefCStrConst("hello world");

			ListU64_resize(&hits, 0, &alloc, NULL);
			ListU64_pushBack(&hits, sentinel[0], &alloc, NULL);

			const Bool refused = !TextIndex_findToken(&index, &q, &hits, &err);

			Test_assert(t, "Token multi-word", refused && err.genericError == EGenericError_InvalidParameter
				&& err.paramId == 1 && err.errorSubId == 0
			);

			Test_assert(t, "Token multi-word untouched",
				ListU64_toList(hits).length == 1 && *ListU64_ptrConst(hits, 0) == 99
			);
		}

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//Empty and absent text add nothing; a document of separators only holds no tokens.

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString empty = CharString_createRefCStrConst("");
		TextIndex_add(&index, 1, &empty, NULL);
		TextIndex_add(&index, 2, NULL, NULL);            //a NULL text adds nothing

		const CharString marks = CharString_createRefCStrConst("!!! ??? ...");
		TextIndex_add(&index, 3, &marks, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Empty build", TextIndex_build(&index, &err) && !err.genericError);
		}

		Test_assert(t, "No tokens from empty", TextIndex_tokenCount(&index) == 0);
		Test_assert(t, "No postings from empty", TextIndex_postingCount(&index) == 0);

		TextIndex_free(&index);
	}

	//A docId added twice continues its position count, so a phrase can span the two adds: "beta"
	// lands in the first add and "gamma" in the second, at consecutive positions.

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString first = CharString_createRefCStrConst("alpha beta");
		const CharString second = CharString_createRefCStrConst("gamma alpha");

		TextIndex_add(&index, 1, &first, NULL);
		TextIndex_add(&index, 1, &second, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Join build", TextIndex_build(&index, &err) && !err.genericError);
		}

		ListU64 hits = {};

		Build_phrase(t, "Phrase beta gamma spans join", &index, "beta gamma", one, 1, &alloc, &hits);
		Build_phrase(t, "Phrase gamma alpha", &index, "gamma alpha", one, 1, &alloc, &hits);
		Build_phrase(t, "Phrase alpha beta gamma", &index, "alpha beta gamma", one, 1, &alloc, &hits);

		//alpha appears twice in one document; the token query still returns that document once.
		Build_token(t, "Token alpha once", &index, "alpha", one, 1, &alloc, &hits);

		Test_assert(t, "Join positions ascend", Build_positionsAscend(&index));

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//NULL query semantics: a NULL token or phrase matches no document, a NULL prefix matches
	// every document that holds any token.

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("the day of the day");
		TextIndex_add(&index, 1, &text, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Null-sem build", TextIndex_build(&index, &err) && !err.genericError);
		}

		ListU64 hits = {};

		//NULL token -> no document; NULL phrase -> no document.
		Error err = Error_none();
		ListU64_resize(&hits, 0, &alloc, NULL);
		Test_assert(t, "Null token query", TextIndex_findToken(&index, NULL, &hits, &err)
			&& !err.genericError && ListU64_toList(hits).length == 0
		);

		err = Error_none();
		ListU64_resize(&hits, 0, &alloc, NULL);
		Test_assert(t, "Null phrase query", TextIndex_findPhrase(&index, NULL, &hits, &err)
			&& !err.genericError && ListU64_toList(hits).length == 0
		);

		//NULL prefix -> every document that holds any token (doc 1 here).
		err = Error_none();
		ListU64_resize(&hits, 0, &alloc, NULL);
		Test_assert(t, "Null prefix query", TextIndex_findPrefix(&index, NULL, &hits, &err)
			&& !err.genericError && ListU64_toList(hits).length == 1
			&& *ListU64_ptrConst(hits, 0) == 1
		);

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//A NULL row for every pointer parameter of every function, plus the counters' NULL cases and
	// free(NULL).

	{
		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("the day");
		TextIndex_add(&index, 1, &text, NULL);
		TextIndex_build(&index, NULL);

		ListU64 hits = {};
		const CharString q = CharString_createRefCStrConst("day");

		{
			Error err = Error_none();
			Test_assert(t, "Init null index",
				!TextIndex_init(NULL, &alloc, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 0
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "Init null alloc",
				!TextIndex_init(&index, NULL, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 1
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "Add null index",
				!TextIndex_add(NULL, 1, &text, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 0
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "Build null",
				!TextIndex_build(NULL, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 0
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "FindToken null out",
				!TextIndex_findToken(&index, &q, NULL, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 2
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "FindPhrase null out",
				!TextIndex_findPhrase(&index, &q, NULL, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 2
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "FindPrefix null out",
				!TextIndex_findPrefix(&index, &q, NULL, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 2
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "FindToken null index",
				!TextIndex_findToken(NULL, &q, &hits, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 0
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "FindPhrase null index",
				!TextIndex_findPhrase(NULL, &q, &hits, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 0
			);
		}
		{
			Error err = Error_none();
			Test_assert(t, "FindPrefix null index",
				!TextIndex_findPrefix(NULL, &q, &hits, &err) && err.genericError == EGenericError_NullPointer
				&& err.paramId == 0
			);
		}

		Test_assert(t, "TokenCount null", TextIndex_tokenCount(NULL) == 0);
		Test_assert(t, "PostingCount null", TextIndex_postingCount(NULL) == 0);
		Test_assert(t, "MemoryUsed null", TextIndex_memoryUsed(NULL) == 0);

		TextIndex_free(NULL);    //must not crash
		Test_assert(t, "Free null", true);

		ListU64_free(&hits, &alloc);
		TextIndex_free(&index);
	}

	//One document of ten thousand single-letter tokens cycling a..z, built in an exact-size heap
	// buffer; the checks accumulate and assert once after the loop.

	{
		const U64 tokCount = 10000;

		Buffer buf = Buffer_createNull();
		CharString text = CharString_createNull();

		Bool ok = true;
		{
			Error err = Error_none();

			ok = alloc.alloc(alloc.ptr, tokCount * 2 + 1, &buf, &err);

			if(ok) {

				C8 *p = (C8*) buf.ptr;

				for(U64 i = 0; i < tokCount; ++i) {
					p[i * 2] = (C8) ('a' + (i % 26));
					p[i * 2 + 1] = ' ';
				}

				p[tokCount * 2] = 0;

				text = CharString_createRefSizedConst(p, tokCount * 2, false);
			}
		}

		Test_assert(t, "Cycle alloc", ok);

		if(ok) {

			TextIndex index = {};
			TextIndex_init(&index, &alloc, NULL);

			{
				Error err = Error_none();
				Test_assert(t, "Cycle add", TextIndex_add(&index, 1, &text, &err) && !err.genericError);
				Test_assert(t, "Cycle build", TextIndex_build(&index, &err) && !err.genericError);
			}

			Bool s_uccess = TextIndex_tokenCount(&index) == 26 && Build_positionsAscend(&index);

			ListU64 hits = {};

			for(U64 L = 0; L < 26 && s_uccess; ++L) {

				const C8 letter[2] = { (C8) ('a' + L), 0 };
				const CharString lq = CharString_createRefCStrConst(letter);

				Error err = Error_none();
				ListU64_resize(&hits, 0, &alloc, NULL);

				const Bool okq = TextIndex_findToken(&index, &lq, &hits, &err);

				s_uccess = okq && !err.genericError && ListU64_toList(hits).length == 1 &&
					*ListU64_ptrConst(hits, 0) == 1;
			}

			//phrases at the cycle seam: "a b" sits inside one cycle, "z a" crosses from one cycle
			// into the next; both are consecutive, so both match the single document.
			{
				const CharString ab = CharString_createRefCStrConst("a b");
				const CharString za = CharString_createRefCStrConst("z a");

				for(U64 p = 0; p < 2 && s_uccess; ++p) {

					Error err = Error_none();
					ListU64_resize(&hits, 0, &alloc, NULL);

					const CharString q = p ? za : ab;
					const Bool okq = TextIndex_findPhrase(&index, &q, &hits, &err);

					s_uccess = okq && !err.genericError && ListU64_toList(hits).length == 1 &&
						*ListU64_ptrConst(hits, 0) == 1;
				}
			}

			Test_assert(t, "Cycle document", s_uccess);

			ListU64_free(&hits, &alloc);
			TextIndex_free(&index);
		}

		alloc.free(alloc.ptr, buf);
	}

	//Ten thousand single-token documents, one letter each (docId % 26). Each letter's postings
	// ascend, start at the smallest docId, and hold 385 (a..p) or 384 (q..z) documents.

	{
		const U64 docCount = 10000;

		TextIndex index = {};
		TextIndex_init(&index, &alloc, NULL);

		Bool ok = true;
		{
			Error err = Error_none();

			for(U64 d = 0; d < docCount && ok; ++d) {

				const C8 letter[2] = { (C8) ('a' + (d % 26)), 0 };
				const CharString text = CharString_createRefCStrConst(letter);

				ok = TextIndex_add(&index, d, &text, &err) && !err.genericError;
			}

			Test_assert(t, "Many docs add", ok);
			Test_assert(t, "Many docs build", TextIndex_build(&index, &err) && !err.genericError);
		}

		if(ok) {

			Bool s_uccess = TextIndex_tokenCount(&index) == 26 && Build_positionsAscend(&index);

			ListU64 hits = {};

			for(U64 L = 0; L < 26 && s_uccess; ++L) {

				const U64 expectedLen = (L < 16) ? 385 : 384;

				const C8 letter[2] = { (C8) ('a' + L), 0 };
				const CharString lq = CharString_createRefCStrConst(letter);

				Error err = Error_none();
				ListU64_resize(&hits, 0, &alloc, NULL);

				const Bool okq = TextIndex_findToken(&index, &lq, &hits, &err);

				s_uccess = okq && !err.genericError && ListU64_toList(hits).length == expectedLen;

				//ascending, and the first hit is the smallest docId with this letter.
				for(U64 i = 1; s_uccess && i < expectedLen; ++i)
					s_uccess = *ListU64_ptrConst(hits, i - 1) < *ListU64_ptrConst(hits, i);

				s_uccess = s_uccess && *ListU64_ptrConst(hits, 0) == L;
			}

			Test_assert(t, "Many docs per letter", s_uccess);

			ListU64_free(&hits, &alloc);
		}

		TextIndex_free(&index);
	}

	Test_setModule(t, NULL);
}
