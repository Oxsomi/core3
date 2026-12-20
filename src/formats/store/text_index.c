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

//formats/store/text_index.c

#include "formats/store/text_index.h"
#include "text_index_internal.h"
#include "types/base/buffer_base.h"
#include "types/base/string_read.h"
#include "types/base/unicode.h"
#include "types/container/generic_list.h"
#include "types/container/list_impl.h"
#include "types/container/string.h"

TListImpl(TextIndexOccurrence);
TListImpl(TextIndexDictEntry);
TListImpl(TextIndexPosting);
TListImpl(TextIndexDocPosState);

//Every U32 field of the index is filled through this one check, so a count that would pass
// U32_MAX is refused instead of wrapping into a wrong offset.

Bool TextIndex_checkU32(U64 value, U32 *res, const C8 *who, Error *e_rr) {

	Bool s_uccess = true;

	if(!res)
		retError(clean, Error_nullPointer(1, "TextIndex_checkU32()::res is required"));

	if(value > U32_MAX)
		retError(clean, Error_outOfBounds(0, value, U32_MAX, who));

	*res = (U32) value;

clean:
	return s_uccess;
}

// -- tokenizing --------------------------------------------------------------------------

//Token class per code point: the ASCII alphanumerics, and every code point >= U+0080.
//There is no letter or digit predicate to reuse, so the header states the rule: every
// non-ASCII code point is a token character.

static Bool _isTokenCodePoint(UnicodeCodePoint c) {

	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}

//Fold one code point and append its UTF-8 bytes. The folded form can take more or fewer bytes
// than the input (U+212A folds to a one-byte k), so a token's length is measured on the folded
// output, never on the input run. A folded code point that does not encode leaves the string
// as it was.

Bool TextIndex_appendFoldedCodePoint(CharString *out, UnicodeCodePoint c, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	const UnicodeCodePoint folded = UnicodeCodePoint_caseFold(c);
	const U8 len = UnicodeCodePoint_lengthUTF8(folded);
	const U64 oldLen = CharString_bytes(*out);

	gotoIfError3(clean, CharString_resize(out, oldLen + len, 0, alloc, e_rr));

	if(!UnicodeCodePoint_toUTF8(folded, out->ptrNonConst + oldLen, len)) {
		CharString_resize(out, oldLen, 0, alloc, NULL);    //a failed encode leaves nothing behind
		retError(clean, Error_invalidState(0, "UnicodeCodePoint_toUTF8()::the folded code point does not encode"));
	}

clean:
	return s_uccess;
}

//Tokenizes text and appends one occurrence per token, positions starting at startPos (the
// document's cursor: a repeated docId continues its count instead of restarting at 0).
//foldInto is the scratch the occurrences reference (the index scratch during add, a local
// string for phrase queries). An invalid UTF-8 byte separates: it can fold to nothing, so it
// cannot join a token.

Bool TextIndex_tokenize(const CharString *text, U64 docId, U64 startPos, CharString *foldInto,
	ListTextIndexOccurrence *into, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	if(!text || !text->ptr)
		goto clean;    //an absent text tokenizes to nothing

	const U64 length = CharString_bytes(*text);
	const C8 *p = text->ptr;

	U64 position = startPos;
	U64 i = 0;

	while(i < length) {

		UnicodeCodePoint c = 0;
		const U8 bytes = UnicodeCodePoint_fromUTF8(p + i, length - i, &c);

		if(!bytes || !_isTokenCodePoint(c)) {
			++i;    //an invalid byte or a separator separates; separators are ASCII, one byte
			continue;
		}

		//A token run: fold every code point until a separator or the end.

		const U64 tokenOff = CharString_bytes(*foldInto);

		gotoIfError3(clean, TextIndex_appendFoldedCodePoint(foldInto, c, alloc, e_rr));

		U64 j = i + bytes;

		while(j < length) {

			UnicodeCodePoint rc = 0;
			const U8 rb = UnicodeCodePoint_fromUTF8(p + j, length - j, &rc);

			if(!rb || !_isTokenCodePoint(rc))
				break;

			gotoIfError3(clean, TextIndex_appendFoldedCodePoint(foldInto, rc, alloc, e_rr));

			j += rb;
		}

		U32 tokenOff32 = 0, tokenLen32 = 0, position32 = 0;

		gotoIfError3(clean, TextIndex_checkU32(tokenOff, &tokenOff32,
			"TextIndex::the folded token text passed U32_MAX", e_rr
		));

		gotoIfError3(clean, TextIndex_checkU32(CharString_bytes(*foldInto) - tokenOff, &tokenLen32,
			"TextIndex::a folded token passed U32_MAX", e_rr
		));

		gotoIfError3(clean, TextIndex_checkU32(position, &position32,
			"TextIndex::a document passed U32_MAX tokens", e_rr
		));

		const TextIndexOccurrence occ = {
			.tokenOff = tokenOff32, .tokenLen = tokenLen32, .docId = docId, .position = position32
		};

		gotoIfError3(clean, ListTextIndexOccurrence_pushBack(into, occ, alloc, e_rr));

		++position;
		i = j;
	}

clean:
	return s_uccess;
}

// -- build -------------------------------------------------------------------------------

//Sort by (token, docId, position). The token compare is CharString_compareSensitive:
// byte-lexicographic, then length, so tokens sharing a prefix stay adjacent for the prefix
// scan. Buffer_cmp orders by length first and would scatter them.
//The views are safe: a folded token never ends in 0x00, so createRefSizedConst keeps the
// full size.

static ECompareResult _cmpOccurrence(const void *a, const void *b, void *context) {

	const TextIndexOccurrence *x = (const TextIndexOccurrence *) a;
	const TextIndexOccurrence *y = (const TextIndexOccurrence *) b;
	const CharString *scratch = (const CharString *) context;

	const CharString tx = CharString_createRefSizedConst(scratch->ptr + x->tokenOff, x->tokenLen, false);
	const CharString ty = CharString_createRefSizedConst(scratch->ptr + y->tokenOff, y->tokenLen, false);

	const ECompareResult cmp = CharString_compareSensitive(&tx, &ty);

	if(cmp != ECompareResult_Eq)
		return cmp;

	if(x->docId != y->docId)
		return x->docId < y->docId ? ECompareResult_Lt : ECompareResult_Gt;

	return x->position < y->position ? ECompareResult_Lt : (x->position > y->position ? ECompareResult_Gt
		: ECompareResult_Eq);
}

static Bool _sameToken(const CharString *scratch, const TextIndexOccurrence *a, const TextIndexOccurrence *b) {

	return a->tokenLen == b->tokenLen && Buffer_eq(Buffer_createRefConst((const U8 *) scratch->ptr + a->tokenOff,
		a->tokenLen
	), Buffer_createRefConst((const U8 *) scratch->ptr + b->tokenOff, b->tokenLen));
}

//One token run of the sorted occurrences: appends the token's bytes to tokenText, then one
// posting per document of the run with its ascending positions. *runEnd is the first occurrence
// of the next token. The run's end bounds the walk: the next token's first occurrence can carry
// the same docId, and docId alone would merge across it.

static Bool _buildTokenRun(TextIndex *index, U64 i, U64 count, U64 *runEnd, Error *e_rr) {

	Bool s_uccess = true;

	const TextIndexOccurrence *tok = ListTextIndexOccurrence_ptrConst(index->occurrences, i);

	const CharString runText = CharString_createRefSizedConst(index->scratch.ptr + tok->tokenOff, tok->tokenLen,
		false
	);

	gotoIfError3(clean, CharString_appendString(&index->tokenText, &runText, index->alloc, e_rr));

	U64 run = i;

	while(run < count) {

		const TextIndexOccurrence *cur = ListTextIndexOccurrence_ptrConst(index->occurrences, run);

		if(!_sameToken(&index->scratch, tok, cur))
			break;

		++run;
	}

	U64 j = i;

	while(j < run) {

		const U64 docId = ListTextIndexOccurrence_ptrConst(index->occurrences, j)->docId;

		U32 posOff = 0;

		gotoIfError3(clean, TextIndex_checkU32(index->positions.length, &posOff,
			"TextIndex_build()::the positions count passed U32_MAX", e_rr
		));

		U64 posCount = 0;

		while(j < run) {

			const TextIndexOccurrence *cur = ListTextIndexOccurrence_ptrConst(index->occurrences, j);

			if(cur->docId != docId)
				break;

			gotoIfError3(clean, ListU32_pushBack(&index->positions, cur->position, index->alloc, e_rr));

			++posCount;
			++j;
		}

		U32 posCount32 = 0;

		gotoIfError3(clean, TextIndex_checkU32(posCount, &posCount32,
			"TextIndex_build()::a posting passed U32_MAX positions", e_rr
		));

		const TextIndexPosting posting = { .docId = docId, .positionsOff = posOff, .positionsLen = posCount32 };

		gotoIfError3(clean, ListTextIndexPosting_pushBack(&index->postings, posting, index->alloc, e_rr));
	}

	*runEnd = run;

clean:
	return s_uccess;
}

//Sorts by (token, docId, position) and folds occurrences into the dictionary: one dict entry
// per token, one posting per (token, document), positions ascending inside a posting.

Bool TextIndex_build(TextIndex *index, Error *e_rr) {

	Bool s_uccess = true;

	if(!index)
		retError(clean, Error_nullPointer(0, "TextIndex_build()::index is required"));

	if(index->built)
		goto clean;

	//A failed build leaves its half-built dictionary behind; clear it so a retry starts clean.
	CharString_free(&index->tokenText, index->alloc);
	ListTextIndexDictEntry_free(&index->dict, index->alloc);
	ListTextIndexPosting_free(&index->postings, index->alloc);
	ListU32_free(&index->positions, index->alloc);

	const U64 count = index->occurrences.length;

	if(count) {

		if(!ListTextIndexOccurrence_sortCustom(index->occurrences, _cmpOccurrence, &index->scratch))
			retError(clean, Error_invalidState(0, "TextIndex_build()::sorting the occurrences failed"));

		U64 i = 0;

		while(i < count) {

			const TextIndexOccurrence *tok = ListTextIndexOccurrence_ptrConst(index->occurrences, i);

			U32 tokenOff = 0, postingsOff = 0;

			gotoIfError3(clean, TextIndex_checkU32(CharString_bytes(index->tokenText), &tokenOff,
				"TextIndex_build()::the folded token text passed U32_MAX", e_rr
			));

			gotoIfError3(clean, TextIndex_checkU32(index->postings.length, &postingsOff,
				"TextIndex_build()::the postings count passed U32_MAX", e_rr
			));

			U64 runEnd = 0;

			gotoIfError3(clean, _buildTokenRun(index, i, count, &runEnd, e_rr));

			U32 postingsLen = 0;

			gotoIfError3(clean, TextIndex_checkU32(index->postings.length - postingsOff, &postingsLen,
				"TextIndex_build()::a token passed U32_MAX postings", e_rr
			));

			const TextIndexDictEntry entry = {
				.tokenOff = tokenOff, .tokenLen = tok->tokenLen,
				.postingsOff = postingsOff, .postingsLen = postingsLen
			};

			gotoIfError3(clean, ListTextIndexDictEntry_pushBack(&index->dict, entry, index->alloc, e_rr));

			i = runEnd;
		}
	}

	ListTextIndexOccurrence_free(&index->occurrences, index->alloc);
	CharString_free(&index->scratch, index->alloc);
	ListTextIndexDocPosState_free(&index->docPos, index->alloc);
	index->built = true;

clean:
	return s_uccess;
}

// -- lifecycle ----------------------------------------------------------------------------

//The position this document's next token starts, inserting its cursor when the docId is new.

static Bool _docPosFindOrInsert(TextIndex *index, U64 docId, U64 *next, Error *e_rr) {

	Bool s_uccess = true;

	ListTextIndexDocPosState *list = &index->docPos;

	U64 low = 0;
	U64 high = list->length;

	while(low < high) {

		const U64 mid = low + (high - low) / 2;
		const U64 at = ListTextIndexDocPosState_ptrConst(*list, mid)->docId;

		if(at == docId) {
			*next = ListTextIndexDocPosState_ptrConst(*list, mid)->nextPosition;
			goto clean;
		}

		if(at < docId)
			low = mid + 1;
		else
			high = mid;
	}

	const TextIndexDocPosState entry = { .docId = docId, .nextPosition = 0 };

	gotoIfError3(clean, ListTextIndexDocPosState_insert(list, low, entry, index->alloc, e_rr));

	*next = 0;

clean:
	return s_uccess;
}

//Advance the document's cursor by the tokens one text appended.

static void _docPosAdvance(TextIndex *index, U64 docId, U64 count) {

	const ListTextIndexDocPosState *list = &index->docPos;

	U64 low = 0;
	U64 high = list->length;

	while(low < high) {

		const U64 mid = low + (high - low) / 2;
		const U64 at = ListTextIndexDocPosState_ptrConst(*list, mid)->docId;

		if(at == docId) {
			TextIndexDocPosState *e = ListTextIndexDocPosState_ptr(*list, mid);
			e->nextPosition += count;
			return;
		}

		if(at < docId)
			low = mid + 1;
		else
			high = mid;
	}

	//Unreachable: add inserted the cursor before tokenizing.
}

Bool TextIndex_init(TextIndex *index, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	if(!index || !alloc || !alloc->alloc)
		retError(clean, Error_nullPointer(!index ? 0 : 1, "TextIndex_init()::index and alloc are required"));

	*index = (TextIndex) { 0 };
	index->alloc = alloc;

clean:
	return s_uccess;
}

//Adds one document's tokens at the document's current position. Re-adding the same docId
// continues the position count: phrases can span two adds. A text that is NULL or absent adds
// nothing and succeeds. After build the index refuses adds: a changed document needs a new
// index. A failed add leaves the index exactly as it was.

Bool TextIndex_add(TextIndex *index, U64 docId, const CharString *text, Error *e_rr) {

	Bool s_uccess = true;

	if(!index)
		retError(clean, Error_nullPointer(0, "TextIndex_add()::index is required"));

	if(index->built)
		retError(clean, Error_invalidOperation(0, "TextIndex_add()::the index is built; add before build"));

	if(!text || !text->ptr)
		goto clean;    //an absent text adds nothing

	U64 startPos = 0;

	gotoIfError3(clean, _docPosFindOrInsert(index, docId, &startPos, e_rr));

	const U64 startLen = index->occurrences.length;
	const U64 startBytes = CharString_bytes(index->scratch);

	s_uccess = TextIndex_tokenize(text, docId, startPos, &index->scratch, &index->occurrences, index->alloc, e_rr);

	if(s_uccess) {
		_docPosAdvance(index, docId, index->occurrences.length - startLen);
	} else {
		ListTextIndexOccurrence_resize(&index->occurrences, startLen, index->alloc, NULL);
		CharString_resize(&index->scratch, startBytes, 0, index->alloc, NULL);
	}

clean:
	return s_uccess;
}

U64 TextIndex_tokenCount(const TextIndex *index) {

	return index ? ListTextIndexDictEntry_toList(index->dict).length : 0;
}

U64 TextIndex_postingCount(const TextIndex *index) {

	return index ? ListTextIndexPosting_toList(index->postings).length : 0;
}

U64 TextIndex_memoryUsed(const TextIndex *index) {

	if(!index)
		return 0;

	return CharString_capacity(index->scratch) + CharString_capacity(index->tokenText) +
		GenericList_capacity(ListTextIndexOccurrence_toList(index->occurrences)) * sizeof(TextIndexOccurrence) +
		GenericList_capacity(ListTextIndexDictEntry_toList(index->dict)) * sizeof(TextIndexDictEntry) +
		GenericList_capacity(ListTextIndexPosting_toList(index->postings)) * sizeof(TextIndexPosting) +
		GenericList_capacity(ListU32_toList(index->positions)) * sizeof(U32) +
		GenericList_capacity(ListTextIndexDocPosState_toList(index->docPos)) * sizeof(TextIndexDocPosState);
}

void TextIndex_free(TextIndex *index) {

	if(!index)
		return;

	CharString_free(&index->scratch, index->alloc);
	CharString_free(&index->tokenText, index->alloc);
	ListTextIndexOccurrence_free(&index->occurrences, index->alloc);
	ListTextIndexDocPosState_free(&index->docPos, index->alloc);
	ListTextIndexDictEntry_free(&index->dict, index->alloc);
	ListTextIndexPosting_free(&index->postings, index->alloc);
	ListU32_free(&index->positions, index->alloc);
	*index = (TextIndex) { 0 };
}
