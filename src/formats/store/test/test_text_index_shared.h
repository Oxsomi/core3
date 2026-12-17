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

//formats/store/test/test_text_index_shared.h
//
//The query row shared by the build, hostile and search text index tests.

#pragma once
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/base/string_base.h"
#include "types/container/list_basic_types.h"
#include "types/test/test.h"
#include "formats/store/text_index.h"

typedef Bool (*TextIndexTestFind)(const TextIndex *index, const CharString *text, ListU64 *outDocIds, Error *e_rr);

//True when hits holds exactly the expected ids, in order.

static inline Bool TextIndexTest_hitsAre(const ListU64 *hits, const U64 *expected, U64 expectedLen) {

	Bool same = ListU64_toList(*hits).length == expectedLen;

	for(U64 i = 0; same && i < expectedLen; ++i)
		same = *ListU64_ptrConst(*hits, i) == expected[i];

	return same;
}

//Reset the caller's list, run one query and assert it succeeded with exactly the expected ids.
//A NULL text passes a NULL query, which counts as an empty one.

static inline Bool TextIndexTest_find(
	Test *t, const C8 *section, TextIndexTestFind find, const TextIndex *index, const C8 *text,
	const U64 *expected, U64 expectedLen, const Allocator *alloc, ListU64 *hits
) {

	Error err = Error_none();

	ListU64_resize(hits, 0, alloc, NULL);

	const CharString q = text ? CharString_createRefCStrConst(text) : CharString_createNull();
	const Bool ok = find(index, text ? &q : NULL, hits, &err);

	return Test_assert(t, section, ok && !err.genericError && TextIndexTest_hitsAre(hits, expected, expectedLen));
}
