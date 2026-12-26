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

//formats/store/text_index.h

//An inverted text index: tokens to postings with positions, for token, phrase and prefix
// search over U64-keyed documents. The full contract is docs/file/text_index.md.

#pragma once
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/base/string_base.h"
#include "types/container/list.h"
#include "types/container/list_basic_types.h"

#ifdef __cplusplus
	extern "C" {
#endif

//The four structs below are the index's storage, not its API: they sit in the public header
// because TList needs them, and callers reach the index only through the functions underneath.

//One occurrence of a token, before build: folded token range in scratch text, document, position.

typedef struct TextIndexOccurrence {
	U32 tokenOff, tokenLen;
	U64 docId;
	U32 position, pad;
} TextIndexOccurrence;

//One token's run in the dictionary, sorted by token bytes.

typedef struct TextIndexDictEntry {
	U32 tokenOff, tokenLen;        //into tokenText
	U32 postingsOff, postingsLen;  //into postings
} TextIndexDictEntry;

//One (token, document) posting; docIds ascend within a token.

typedef struct TextIndexPosting {
	U64 docId;
	U32 positionsOff, positionsLen;        //into positions
} TextIndexPosting;

//Where one document's next token starts, sorted by docId: a docId added more than once
// continues its position count instead of restarting at 0.

typedef struct TextIndexDocPosState {
	U64 docId;
	U64 nextPosition;
} TextIndexDocPosState;

TList(TextIndexOccurrence);
TList(TextIndexDictEntry);
TList(TextIndexPosting);
TList(TextIndexDocPosState);

typedef struct TextIndex {

	const Allocator *alloc;
	Bool built;

	//Build phase, freed by build.

	CharString scratch;        //folded token bytes appended by add
	ListTextIndexOccurrence occurrences;
	ListTextIndexDocPosState docPos;    //sorted by docId: next position per document

	//Built phase.

	CharString tokenText;                        //unique folded tokens, concatenated, dictionary order
	ListTextIndexDictEntry dict;                 //sorted by token bytes
	ListTextIndexPosting postings;               //per dict entry: docIds ascending
	ListU32 positions;                           //token positions, ascending per posting
} TextIndex;

//Zero-initialised is not enough: the allocator is set here.
// The index holds no lock and is owned by whoever calls; concurrent use is undefined.

Bool TextIndex_init(TextIndex *index, const Allocator *alloc, Error *e_rr);

//Tokenizes text and appends its occurrences. docIds may repeat: both texts land on one
// document and the position count continues. A NULL text adds nothing and succeeds.
// Refused once built, and refused when a size would pass U32_MAX. A failed add leaves the
// index exactly as it was.

Bool TextIndex_add(TextIndex *index, U64 docId, const CharString *text, Error *e_rr);

//Sorts occurrences, writes the dictionary, frees the build scratch. Retrying a failed build
// is safe; building a built index is a no-op.

Bool TextIndex_build(TextIndex *index, Error *e_rr);

//All queries: on success outDocIds holds exactly the result ids, ascending, previous content
// replaced (an empty result is success, not "missing"); a refusal leaves it exactly as it
// was. Query text folds exactly like indexed text and a NULL query counts as an empty one.

//The documents holding exactly the token, ascending. A query of more than one token is
// refused with an invalid parameter; an empty token, or a NULL one, matches no document.

Bool TextIndex_findToken(const TextIndex *index, const CharString *token, ListU64 *outDocIds, Error *e_rr);

//Multi-word phrases match consecutive positions; a single-word phrase is a token search.

Bool TextIndex_findPhrase(const TextIndex *index, const CharString *phrase, ListU64 *outDocIds, Error *e_rr);

//Every document holding at least one token that starts with the (folded) prefix; an empty
// prefix matches every document that holds any token.

Bool TextIndex_findPrefix(const TextIndex *index, const CharString *prefix, ListU64 *outDocIds, Error *e_rr);

//Index statistics (built or not; sizes are capacities actually held).

U64 TextIndex_tokenCount(const TextIndex *index);
U64 TextIndex_postingCount(const TextIndex *index);        //(token, document) pairs
U64 TextIndex_memoryUsed(const TextIndex *index);          //bytes owned by the index

void TextIndex_free(TextIndex *index);

#ifdef __cplusplus
	}
#endif
