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

//types/container/test/test_types_container_generic_list_sort_string.cpp
//GenericList_sortString: the comparator rows, the corpus row and the rejection rows.

#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/generic_list.h"
	#include "types/base/algorithm.h"
	#include "types/base/string_base.h"
	#include "types/base/string_read.h"
}}

//This TU drives the C GenericList API directly (the oxc::List RAII wrapper is deliberately not used), so the
// whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//The LCG and FNV-1a constants used to generate and checksum the inputs.
#define sortLcgSeed 20261205ULL
#define sortLcgMul 6364136223846793005ULL
#define sortLcgInc 1442695040888963407ULL
#define sortFnvOffset 14695981039346656037ULL
#define sortFnvPrime 1099511628211ULL

//Handcrafted string cases, pasted as constants.
static const C8 *sortStrInPrefix[] = { "ab", "a", "abc" };
static const C8 *sortStrWantPrefix[] = { "a", "ab", "abc" };
static const C8 *sortStrInEmptyFirst[] = { "b", "", "a" };
static const C8 *sortStrWantEmptyFirst[] = { "", "a", "b" };
static const C8 *sortStrInCaseSensitive[] = { "a", "B", "c" };
static const C8 *sortStrWantCaseSensitive[] = { "B", "a", "c" };
static const C8 *sortStrInInsensitiveAscii[] = { "B", "a", "C" };
static const C8 *sortStrWantInsensitiveAscii[] = { "a", "B", "C" };
static const C8 *sortStrInInsensitive[] = { "C", "a", "B" };
static const C8 *sortStrWantInsensitive[] = { "a", "B", "C" };

//The fold order input: MICRO SIGN and KELVIN SIGN plus a, ordered differently by the two insensitive modes.
static const C8 *sortStrInFoldOrder[] = { "\xC2\xB5", "\xE2\x84\xAA", "a" };
static const C8 *sortStrWantFoldOrderAscii[] = { "a", "\xC2\xB5", "\xE2\x84\xAA" };
static const C8 *sortStrWantFoldOrderInsensitive[] = { "a", "\xE2\x84\xAA", "\xC2\xB5" };

//The 100 string corpus row, checksum plus the three strings at each end.
#define sortStringCorpusSum 0x9D55C33017128397ULL
static const C8 *sortStrCorpusFirst3[] = { "0LUPaN", "0z", "1gDgJ0zcbU3" };
static const C8 *sortStrCorpusLast3[] = { "yb", "z", "zsTaf" };

//Regenerates the 100 string corpus: the LCG stream supplies one draw per
// string for the length, and the characters continue locally from that same draw.
static void fillSortStrings(C8 out[100][13]) {
	static const C8 alphabet[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	U64 x = sortLcgSeed;

	for(U64 s = 0; s < 100; ++s) {
		x = x * sortLcgMul + sortLcgInc;
		const U64 len = 1 + (x % 12);
		U64 cx = x;

		for(U64 i = 0; i < len; ++i) {
			cx = cx * sortLcgMul + sortLcgInc;
			out[s][i] = alphabet[cx % 62];
		}

		out[s][len] = '\0';
	}
}

//Fills a CharString list from the oracle string table and compares against the expected table
// with the sensitive comparator, which checks exact placement for every EStringCase.
#define Test_stringRow(section, caseExpr, in, want, count) \
	{ \
		CharString strs[count]; \
		GenericList list = { }; \
		Bool same = false; \
		for(U64 i = 0; i < (count); ++i) \
			strs[i] = CharString_createRefCStrConst((in)[i]); \
		if(GenericList_createRef(strs, (count), sizeof(CharString), &list, e_rr)) { \
			same = GenericList_sortString(list, caseExpr); \
			for(U64 i = 0; i < (count); ++i) { \
				const CharString w = CharString_createRefCStrConst((want)[i]); \
				same = same && CharString_compareSensitive(&strs[i], &w) == ECompareResult_Eq; \
			} \
			Test_assert(t, "GenericList_sortString " section, same); \
		} else { \
			Test_assert(t, "GenericList_sortString " section " create", false); \
		} \
	}

extern "C" void Test_genericListSortString(Test *t) {
	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "GenericListSortString");

	//The handcrafted string rows: byte order, prefixes, the empty string first, and both
	// insensitive modes folding A-Z.
	Test_stringRow("prefix", EStringCase_Sensitive, sortStrInPrefix, sortStrWantPrefix, 3);
	Test_stringRow("emptyFirst", EStringCase_Sensitive, sortStrInEmptyFirst, sortStrWantEmptyFirst, 3);
	Test_stringRow("caseSensitive", EStringCase_Sensitive, sortStrInCaseSensitive, sortStrWantCaseSensitive, 3);
	Test_stringRow("insensitiveAscii", EStringCase_InsensitiveAscii, sortStrInInsensitiveAscii, sortStrWantInsensitiveAscii, 3);
	Test_stringRow("insensitive", EStringCase_Insensitive, sortStrInInsensitive, sortStrWantInsensitive, 3);

	//The fold order rows: one input, two insensitive modes, two different strict orders. This is
	// the row that tells the two insensitive comparator selections apart.
	Test_stringRow("foldOrder ascii", EStringCase_InsensitiveAscii, sortStrInFoldOrder, sortStrWantFoldOrderAscii, 3);
	Test_stringRow("foldOrder insensitive", EStringCase_Insensitive, sortStrInFoldOrder, sortStrWantFoldOrderInsensitive, 3);

	//The 100 string corpus row: checksum plus the three strings at each end.
	{
		static C8 bufs[100][13];
		CharString strs[100];
		GenericList list = { };

		fillSortStrings(bufs);
		for(U64 i = 0; i < 100; ++i)
			strs[i] = CharString_createRefCStrConst(bufs[i]);

		if(GenericList_createRef(strs, 100, sizeof(CharString), &list, e_rr)) {
			const Bool sorted = GenericList_sortString(list, EStringCase_Sensitive);
			U64 h = sortFnvOffset;

			for(U64 i = 0; i < 100; ++i) {
				const C8 *b = CharString_beginConst(strs[i]);
				const U64 len = CharString_length(strs[i]);

				for(U64 j = 0; j < len; ++j) {
					h ^= (U8) b[j];
					h *= sortFnvPrime;
				}
			}

			Bool same = sorted && h == sortStringCorpusSum;
			for(U64 i = 0; i < 3; ++i) {
				const CharString wf = CharString_createRefCStrConst(sortStrCorpusFirst3[i]);
				const CharString wl = CharString_createRefCStrConst(sortStrCorpusLast3[i]);

				same = same && CharString_compareSensitive(&strs[i], &wf) == ECompareResult_Eq
					&& CharString_compareSensitive(&strs[97 + i], &wl) == ECompareResult_Eq;
			}

			Test_assert(t, "GenericList_sortString lcg 100", same);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortString lcg 100 create", false);
		}
	}

	//sortString rejects a list whose stride is not a CharString and leaves it untouched.
	{
		U32 wrongIn[] = { 3, 1, 2 };
		GenericList list = { };

		if(GenericList_createRef(wrongIn, 3, sizeof(U32), &list, e_rr)) {
			const Bool rejected = !GenericList_sortString(list, EStringCase_Sensitive);
			const Bool untouched = wrongIn[0] == 3 && wrongIn[1] == 1 && wrongIn[2] == 2;

			Test_assert(t, "GenericList_sortString wrong stride rejected", rejected && untouched);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortString wrong stride rejected create", false);
		}
	}

	//sortString rejects a const-ref list and leaves it untouched.
	{
		CharString strs[3];
		GenericList list = { };

		strs[0] = CharString_createRefCStrConst("b");
		strs[1] = CharString_createRefCStrConst("C");
		strs[2] = CharString_createRefCStrConst("a");

		if(GenericList_createRefConst(strs, 3, sizeof(CharString), &list, e_rr)) {
			const CharString e0 = CharString_createRefCStrConst("b");
			const CharString e1 = CharString_createRefCStrConst("C");
			const CharString e2 = CharString_createRefCStrConst("a");
			const Bool sorted = GenericList_sortString(list, EStringCase_Sensitive);

			Test_assert(t, "GenericList_sortString const ref rejected",
				!sorted && CharString_compareSensitive(&strs[0], &e0) == ECompareResult_Eq
					&& CharString_compareSensitive(&strs[1], &e1) == ECompareResult_Eq
					&& CharString_compareSensitive(&strs[2], &e2) == ECompareResult_Eq
			);
		} else {
			Test_assert(t, "GenericList_sortString const ref rejected create", false);
		}
	}

	Test_setModule(t, NULL);
}
