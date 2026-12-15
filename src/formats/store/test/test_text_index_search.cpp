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
	#include "test_text_index_shared.h"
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

	TextIndexTest_find(t, "Token case fold", TextIndex_findToken, &index, "THE", expThe, 3, &alloc, &hits);
	TextIndexTest_find(t, "Token lower", TextIndex_findToken, &index, "day", expDay, 2, &alloc, &hits);
	TextIndexTest_find(t, "Token digit", TextIndex_findToken, &index, "7", expSeven, 1, &alloc, &hits);
	TextIndexTest_find(t, "Token punctuation run", TextIndex_findToken, &index, "!!!", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Token miss", TextIndex_findToken, &index, "seven", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Token cafe acute", TextIndex_findToken, &index, "caf\xC3\xA9", expCafe, 3, &alloc, &hits);
	TextIndexTest_find(t, "Token cafe upper fold", TextIndex_findToken, &index, "CAF\xC3\x89", expCafe, 3, &alloc, &hits);
	TextIndexTest_find(t, "Token sharp s stays", TextIndex_findToken, &index, "STRASSE", expStrasse, 1, &alloc, &hits);
	TextIndexTest_find(
		t, "Token sharp s query", TextIndex_findToken, &index, "Stra\xC3\x9F" "e", expStrasseEsz, 1, &alloc, &hits
	);

	TextIndexTest_find(t, "Token sigma capital", TextIndex_findToken, &index, "\xCE\xA3", expSigma, 3, &alloc, &hits);
	TextIndexTest_find(t, "Token sigma small", TextIndex_findToken, &index, "\xCF\x83", expSigma, 3, &alloc, &hits);
	TextIndexTest_find(t, "Token sigma final", TextIndex_findToken, &index, "\xCF\x82", expSigma, 3, &alloc, &hits);
	TextIndexTest_find(t, "Token boxed", TextIndex_findToken, &index, "boxed", expBoxed, 1, &alloc, &hits);
	TextIndexTest_find(t, "Token empty", TextIndex_findToken, &index, "", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Token null", TextIndex_findToken, &index, NULL, none, 0, &alloc, &hits);

	//Phrase search: consecutive positions, repeated words, a phrase at the document end, and one
	// that spans the two adds of doc 18 (day lands in the first add, of in the second).

	const U64 expDayOf[]        = { 1, 18 };
	const U64 expMusic[]        = { 2, 4 };
	const U64 expRightToChild[] = { 3, 4 };
	const U64 expTwo[]          = { 2 };

	TextIndexTest_find(
		t, "Phrase four words", TextIndex_findPhrase, &index, "children right to music", expTwo, 1, &alloc, &hits
	);

	TextIndexTest_find(t, "Phrase day of spans adds", TextIndex_findPhrase, &index, "day of", expDayOf, 2, &alloc, &hits);
	TextIndexTest_find(t, "Phrase of the", TextIndex_findPhrase, &index, "of the", expDayOf, 2, &alloc, &hits);
	TextIndexTest_find(t, "Phrase the day", TextIndex_findPhrase, &index, "the day", expDayOf, 2, &alloc, &hits);
	TextIndexTest_find(t, "Phrase at doc end", TextIndex_findPhrase, &index, "day of the day", expDayOf, 2, &alloc, &hits);
	TextIndexTest_find(t, "Phrase single word", TextIndex_findPhrase, &index, "music", expMusic, 2, &alloc, &hits);
	TextIndexTest_find(
		t, "Phrase right to children", TextIndex_findPhrase, &index, "right to children", expRightToChild, 2, &alloc, &hits
	);

	TextIndexTest_find(t, "Phrase wrong order", TextIndex_findPhrase, &index, "day the", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Phrase repeated token apart", TextIndex_findPhrase, &index, "box box", none, 0, &alloc, &hits);
	TextIndexTest_find(
		t, "Phrase absent term", TextIndex_findPhrase, &index, "children right to nowhere", none, 0, &alloc, &hits
	);

	TextIndexTest_find(t, "Phrase no tokens", TextIndex_findPhrase, &index, "!!!", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Phrase empty", TextIndex_findPhrase, &index, "", none, 0, &alloc, &hits);

	//Prefix search: hits, folds, a whole token as prefix, one longer than any token, shared
	// letters, separators, truncated and invalid bytes, and the empty prefix that matches all.

	const U64 expBoa[]   = { 5 };
	const U64 expBo[]    = { 5, 10 };
	const U64 expChild[] = { 2, 3, 4 };
	const U64 expC[]     = { 2, 3, 4, 6, 11, 12 };
	const U64 expCa[]    = { 6, 11, 12 };
	const U64 expStr[]   = { 13, 14 };
	const U64 expEvery[] = { 1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15, 16, 17, 18 };

	TextIndexTest_find(t, "Prefix boards", TextIndex_findPrefix, &index, "boa", expBoa, 1, &alloc, &hits);
	TextIndexTest_find(t, "Prefix case fold", TextIndex_findPrefix, &index, "BO", expBo, 2, &alloc, &hits);
	TextIndexTest_find(t, "Prefix whole token", TextIndex_findPrefix, &index, "child", expChild, 3, &alloc, &hits);
	TextIndexTest_find(t, "Prefix longer than any token", TextIndex_findPrefix, &index, "childrenx", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Prefix shared letter", TextIndex_findPrefix, &index, "c", expC, 6, &alloc, &hits);
	TextIndexTest_find(t, "Prefix acute fold", TextIndex_findPrefix, &index, "ca", expCa, 3, &alloc, &hits);
	TextIndexTest_find(t, "Prefix str fold", TextIndex_findPrefix, &index, "str", expStr, 2, &alloc, &hits);
	TextIndexTest_find(t, "Prefix sigma", TextIndex_findPrefix, &index, "\xCF\x83", expSigma, 3, &alloc, &hits);
	TextIndexTest_find(t, "Prefix miss", TextIndex_findPrefix, &index, "zz", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Prefix separator inside", TextIndex_findPrefix, &index, "da y", none, 0, &alloc, &hits);
	TextIndexTest_find(t, "Prefix truncated tail", TextIndex_findPrefix, &index, "da\xE2", expDay, 2, &alloc, &hits);
	TextIndexTest_find(t, "Prefix invalid byte", TextIndex_findPrefix, &index, "d\xFF" "ay", expDay, 2, &alloc, &hits);
	TextIndexTest_find(t, "Prefix empty matches every doc", TextIndex_findPrefix, &index, "", expEvery, 16, &alloc, &hits);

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

		TextIndexTest_find(t, "Token kelvin folds to k", TextIndex_findToken, &rowIndex, "k", expKelvin, 1, &alloc, &hits);
		TextIndexTest_find(t, "Token kelvin query K", TextIndex_findToken, &rowIndex, "K", expKelvin, 1, &alloc, &hits);
		TextIndexTest_find(
			t, "Token kelvin itself", TextIndex_findToken, &rowIndex, "\xE2\x84\xAA", expKelvin, 1, &alloc, &hits
		);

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

		TextIndexTest_find(t, "Token max docId", TextIndex_findToken, &rowIndex, "max", expMax, 1, &alloc, &hits);
		TextIndexTest_find(t, "Phrase max docId", TextIndex_findPhrase, &rowIndex, "max doc", expMax, 1, &alloc, &hits);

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

		TextIndexTest_find(t, "Phrase a a", TextIndex_findPhrase, &rowIndex, "a a", expOne, 1, &alloc, &hits);
		TextIndexTest_find(
			t, "Phrase middle word from second add", TextIndex_findPhrase,
			&rowIndex, "brown fox jumps", expTwoDocs, 1, &alloc, &hits
		);

		TextIndexTest_find(
			t, "Phrase skips middle word", TextIndex_findPhrase, &rowIndex, "quick fox jumps", none, 0, &alloc, &hits
		);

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

		TextIndexTest_find(t, "Prefix once per doc", TextIndex_findPrefix, &rowIndex, "ca", expCatCar, 2, &alloc, &hits);

		TextIndex_free(&rowIndex);
	}

	ListU64_free(&hits, &alloc);
	TextIndex_free(&index);

	Test_setModule(t, NULL);
}
