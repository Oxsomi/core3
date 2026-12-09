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

//formats/store/test/test_text_index_search.cpp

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

//The corpus. Non-ASCII text uses UTF-8 byte escapes: 6/11/12 fold to one token (cafe acute),
// 13 keeps the sharp s while 14 does not, 15/16/17 are the sigma folds; 8 is empty, 9 punctuation only.

typedef struct SearchDoc {
	U64 docId;
	const C8 *text;
} SearchDoc;

static const SearchDoc Search_corpus[] = {

	{ 1,  "The Day of the Day"        },
	{ 2,  "Children Right to Music"   },
	{ 3,  "Right to Children"         },
	{ 4,  "Music Right to Children"   },
	{ 5,  "the boards were stolen"    },
	{ 6,  "Caf\xC3\xA9 dreams"        },
	{ 7,  "7 eleven"                  },
	{ 8,  ""                          },
	{ 9,  "!!! ???"                   },
	{ 10, "boxed box"                 },
	{ 11, "CAF\xC3\x89 night"         },
	{ 12, "caf\xC3\xA9 morning"       },
	{ 13, "Stra\xC3\x9F" "e built"       },
	{ 14, "STRASSE built"             },
	{ 15, "\xCE\xA3"                  },
	{ 16, "\xCF\x83"                  },
	{ 17, "\xCF\x82"                  },
};

//True when every posting's positions strictly ascend (the structural invariant a phrase relies on).

static Bool Search_positionsAscend(const TextIndex *index) {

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

//Check that hits equals expected exactly: same length, same ascending order.

static Bool Search_checkHits(Test *t, const C8 *section, ListU64 *hits, const U64 *expected,
	const U64 expectedLen
) {

	Bool s_uccess = Test_assert(t, section, ListU64_toList(*hits).length == expectedLen);

	for(U64 i = 0; s_uccess && i < expectedLen; ++i)
		s_uccess = Test_assert(t, section, *ListU64_ptrConst(*hits, i) == expected[i]);

	return s_uccess;
}

//One query row: reset the caller's list, run the query with a fresh error, then check the set.
//A NULL text passes a NULL query, which counts as an empty one.

static Bool Search_token(Test *t, const C8 *section, const TextIndex *index, const C8 *text,
	const U64 *expected, const U64 expectedLen, const Allocator *alloc, ListU64 *hits
) {

	Error err = Error_none();

	ListU64_resize(hits, 0, alloc, NULL);

	const CharString q = text ? CharString_createRefCStrConst(text) : CharString_createNull();
	const Bool ok = TextIndex_findToken(index, text ? &q : NULL, hits, &err);

	if(!Test_assert(t, section, ok && !err.genericError))
		return false;

	return Search_checkHits(t, section, hits, expected, expectedLen);
}

static Bool Search_phrase(Test *t, const C8 *section, const TextIndex *index, const C8 *text,
	const U64 *expected, const U64 expectedLen, const Allocator *alloc, ListU64 *hits
) {

	Error err = Error_none();

	ListU64_resize(hits, 0, alloc, NULL);

	const CharString q = text ? CharString_createRefCStrConst(text) : CharString_createNull();
	const Bool ok = TextIndex_findPhrase(index, text ? &q : NULL, hits, &err);

	if(!Test_assert(t, section, ok && !err.genericError))
		return false;

	return Search_checkHits(t, section, hits, expected, expectedLen);
}

static Bool Search_prefix(Test *t, const C8 *section, const TextIndex *index, const C8 *text,
	const U64 *expected, const U64 expectedLen, const Allocator *alloc, ListU64 *hits
) {

	Error err = Error_none();

	ListU64_resize(hits, 0, alloc, NULL);

	const CharString q = text ? CharString_createRefCStrConst(text) : CharString_createNull();
	const Bool ok = TextIndex_findPrefix(index, text ? &q : NULL, hits, &err);

	if(!Test_assert(t, section, ok && !err.genericError))
		return false;

	return Search_checkHits(t, section, hits, expected, expectedLen);
}

void Test_textIndexSearch(Test *t) {

	Test_setModule(t, "TextIndex/search");

	const Allocator alloc = BasicAllocator_instance;

	const U64 none[] = { 0 };

	//Build the corpus. Doc 18 is added twice on purpose: its second text continues the position
	// count, so a phrase can match across the two adds.

	TextIndex index = {};
	TextIndex_init(&index, &alloc, NULL);

	for(U64 i = 0; i < sizeof(Search_corpus) / sizeof(Search_corpus[0]); ++i) {

		const CharString text = CharString_createRefCStrConst(Search_corpus[i].text);

		TextIndex_add(&index, Search_corpus[i].docId, &text, NULL);
	}

	{
		const CharString first = CharString_createRefCStrConst("the day");
		const CharString second = CharString_createRefCStrConst("of the day");

		TextIndex_add(&index, 18, &first, NULL);
		TextIndex_add(&index, 18, &second, NULL);
	}

	Test_assert(t, "Build", TextIndex_build(&index, NULL));

	//Token search: case, digits, punctuation, the unicode folds, misses, empty and NULL.

	const U64 expThe[]        = { 1, 5, 18 };
	const U64 expDay[]        = { 1, 18 };
	const U64 expSeven[]      = { 7 };
	const U64 expCafe[]       = { 6, 11, 12 };
	const U64 expStrasse[]    = { 14 };
	const U64 expStrasseEsz[] = { 13 };
	const U64 expSigma[]      = { 15, 16, 17 };
	const U64 expBoxed[]      = { 10 };

	ListU64 hits = { { 0 } };

	Search_token(t, "Token case fold", &index, "THE", expThe, 3, &alloc, &hits);
	Search_token(t, "Token lower", &index, "day", expDay, 2, &alloc, &hits);
	Search_token(t, "Token digit", &index, "7", expSeven, 1, &alloc, &hits);
	Search_token(t, "Token punctuation run", &index, "!!!", none, 0, &alloc, &hits);
	Search_token(t, "Token miss", &index, "seven", none, 0, &alloc, &hits);
	Search_token(t, "Token cafe acute", &index, "caf\xC3\xA9", expCafe, 3, &alloc, &hits);
	Search_token(t, "Token cafe upper fold", &index, "CAF\xC3\x89", expCafe, 3, &alloc, &hits);
	Search_token(t, "Token sharp s stays", &index, "STRASSE", expStrasse, 1, &alloc, &hits);
	Search_token(t, "Token sharp s query", &index, "Stra\xC3\x9F" "e", expStrasseEsz, 1, &alloc, &hits);
	Search_token(t, "Token sigma capital", &index, "\xCE\xA3", expSigma, 3, &alloc, &hits);
	Search_token(t, "Token sigma small", &index, "\xCF\x83", expSigma, 3, &alloc, &hits);
	Search_token(t, "Token sigma final", &index, "\xCF\x82", expSigma, 3, &alloc, &hits);
	Search_token(t, "Token boxed", &index, "boxed", expBoxed, 1, &alloc, &hits);
	Search_token(t, "Token empty", &index, "", none, 0, &alloc, &hits);
	Search_token(t, "Token null", &index, NULL, none, 0, &alloc, &hits);

	//Phrase search: consecutive positions, repeated words, a phrase at the document end, and one
	// that spans the two adds of doc 18 (day lands in the first add, of in the second).

	const U64 expDayOf[]        = { 1, 18 };
	const U64 expMusic[]        = { 2, 4 };
	const U64 expRightToChild[] = { 3, 4 };
	const U64 expTwo[]          = { 2 };

	Search_phrase(t, "Phrase four words", &index, "children right to music", expTwo, 1, &alloc, &hits);
	Search_phrase(t, "Phrase day of spans adds", &index, "day of", expDayOf, 2, &alloc, &hits);
	Search_phrase(t, "Phrase of the", &index, "of the", expDayOf, 2, &alloc, &hits);
	Search_phrase(t, "Phrase the day", &index, "the day", expDayOf, 2, &alloc, &hits);
	Search_phrase(t, "Phrase at doc end", &index, "day of the day", expDayOf, 2, &alloc, &hits);
	Search_phrase(t, "Phrase single word", &index, "music", expMusic, 2, &alloc, &hits);
	Search_phrase(t, "Phrase right to children", &index, "right to children", expRightToChild, 2, &alloc, &hits);
	Search_phrase(t, "Phrase wrong order", &index, "day the", none, 0, &alloc, &hits);
	Search_phrase(t, "Phrase repeated token apart", &index, "box box", none, 0, &alloc, &hits);
	Search_phrase(t, "Phrase absent term", &index, "children right to nowhere", none, 0, &alloc, &hits);
	Search_phrase(t, "Phrase no tokens", &index, "!!!", none, 0, &alloc, &hits);
	Search_phrase(t, "Phrase empty", &index, "", none, 0, &alloc, &hits);

	//Prefix search: hits, folds, a whole token as prefix, one longer than any token, shared
	// letters, separators, truncated and invalid bytes, and the empty prefix that matches all.

	const U64 expBoa[]   = { 5 };
	const U64 expBo[]    = { 5, 10 };
	const U64 expChild[] = { 2, 3, 4 };
	const U64 expC[]     = { 2, 3, 4, 6, 11, 12 };
	const U64 expCa[]    = { 6, 11, 12 };
	const U64 expStr[]   = { 13, 14 };
	const U64 expEvery[] = { 1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15, 16, 17, 18 };

	Search_prefix(t, "Prefix boards", &index, "boa", expBoa, 1, &alloc, &hits);
	Search_prefix(t, "Prefix case fold", &index, "BO", expBo, 2, &alloc, &hits);
	Search_prefix(t, "Prefix whole token", &index, "child", expChild, 3, &alloc, &hits);
	Search_prefix(t, "Prefix longer than any token", &index, "childrenx", none, 0, &alloc, &hits);
	Search_prefix(t, "Prefix shared letter", &index, "c", expC, 6, &alloc, &hits);
	Search_prefix(t, "Prefix acute fold", &index, "ca", expCa, 3, &alloc, &hits);
	Search_prefix(t, "Prefix str fold", &index, "str", expStr, 2, &alloc, &hits);
	Search_prefix(t, "Prefix sigma", &index, "\xCF\x83", expSigma, 3, &alloc, &hits);
	Search_prefix(t, "Prefix miss", &index, "zz", none, 0, &alloc, &hits);
	Search_prefix(t, "Prefix separator inside", &index, "da y", none, 0, &alloc, &hits);
	Search_prefix(t, "Prefix truncated tail", &index, "da\xE2", expDay, 2, &alloc, &hits);
	Search_prefix(t, "Prefix invalid byte", &index, "d\xFF" "ay", expDay, 2, &alloc, &hits);
	Search_prefix(t, "Prefix empty matches every doc", &index, "", expEvery, 16, &alloc, &hits);

	//Structural: every posting's positions ascend, and the statistics match the corpus by hand.

	Test_assert(t, "Positions ascend", Search_positionsAscend(&index));
	Test_assert(t, "Token count", TextIndex_tokenCount(&index) == 22);
	Test_assert(t, "Posting count", TextIndex_postingCount(&index) == 38);
	Test_assert(t, "Memory used", TextIndex_memoryUsed(&index) > 0);

	//The remaining rows each run on their own small index, so the corpus above stays exact.

	//The Kelvin sign U+212A folds to a small k, so every query for k finds the document.
	{
		TextIndex rowIndex = {};
		TextIndex_init(&rowIndex, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("\xE2\x84\xAA");
		TextIndex_add(&rowIndex, 1, &text, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Kelvin build", TextIndex_build(&rowIndex, &err) && !err.genericError);
		}

		const U64 expKelvin[] = { 1 };

		Search_token(t, "Token kelvin folds to k", &rowIndex, "k", expKelvin, 1, &alloc, &hits);
		Search_token(t, "Token kelvin query K", &rowIndex, "K", expKelvin, 1, &alloc, &hits);
		Search_token(t, "Token kelvin itself", &rowIndex, "\xE2\x84\xAA", expKelvin, 1, &alloc, &hits);

		TextIndex_free(&rowIndex);
	}

	//docId U64_MAX is stored, queried and returned like any other.
	{
		TextIndex rowIndex = {};
		TextIndex_init(&rowIndex, &alloc, NULL);

		const CharString text = CharString_createRefCStrConst("max doc");
		TextIndex_add(&rowIndex, U64_MAX, &text, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Max doc build", TextIndex_build(&rowIndex, &err) && !err.genericError);
		}

		const U64 expMax[] = { U64_MAX };

		Search_token(t, "Token max docId", &rowIndex, "max", expMax, 1, &alloc, &hits);
		Search_phrase(t, "Phrase max docId", &rowIndex, "max doc", expMax, 1, &alloc, &hits);

		TextIndex_free(&rowIndex);
	}

	//The phrase "a a" is one word twice; and a phrase whose middle word starts the second add of
	// the same docId matches when its neighbours line up.
	{
		TextIndex rowIndex = {};
		TextIndex_init(&rowIndex, &alloc, NULL);

		const CharString repeated = CharString_createRefCStrConst("a a");
		const CharString first = CharString_createRefCStrConst("quick brown");
		const CharString second = CharString_createRefCStrConst("fox jumps");

		TextIndex_add(&rowIndex, 1, &repeated, NULL);
		TextIndex_add(&rowIndex, 2, &first, NULL);
		TextIndex_add(&rowIndex, 2, &second, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Repeated build", TextIndex_build(&rowIndex, &err) && !err.genericError);
		}

		const U64 expOne[] = { 1 };
		const U64 expTwoDocs[] = { 2 };

		Search_phrase(t, "Phrase a a", &rowIndex, "a a", expOne, 1, &alloc, &hits);
		Search_phrase(t, "Phrase middle word from second add", &rowIndex, "brown fox jumps", expTwoDocs, 1, &alloc, &hits);
		Search_phrase(t, "Phrase skips middle word", &rowIndex, "quick fox jumps", none, 0, &alloc, &hits);

		TextIndex_free(&rowIndex);
	}

	//Several tokens of one document match the prefix; the document still comes back once.
	{
		TextIndex rowIndex = {};
		TextIndex_init(&rowIndex, &alloc, NULL);

		const CharString first = CharString_createRefCStrConst("cat car");
		const CharString second = CharString_createRefCStrConst("cat");

		TextIndex_add(&rowIndex, 1, &first, NULL);
		TextIndex_add(&rowIndex, 2, &second, NULL);

		{
			Error err = Error_none();
			Test_assert(t, "Prefix once build", TextIndex_build(&rowIndex, &err) && !err.genericError);
		}

		const U64 expCatCar[] = { 1, 2 };

		Search_prefix(t, "Prefix once per doc", &rowIndex, "ca", expCatCar, 2, &alloc, &hits);

		TextIndex_free(&rowIndex);
	}

	ListU64_free(&hits, &alloc);
	TextIndex_free(&index);

	Test_setModule(t, NULL);
}
