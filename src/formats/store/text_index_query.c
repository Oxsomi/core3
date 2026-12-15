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

//formats/store/text_index_query.c

#include "formats/store/text_index.h"
#include "text_index_internal.h"
#include "types/base/buffer_base.h"
#include "types/base/string_read.h"
#include "types/base/unicode.h"
#include "types/container/string.h"

//Lower bound: first dict entry whose token is >= key, in the same byte-lexicographic order
// the sort used. Tokens sharing a prefix stay adjacent, so a prefix walk is contiguous.

static U64 _dictLowerBound(const TextIndex *index, const CharString *key) {

	U64 low = 0;
	U64 high = index->dict.length;

	while(low < high) {

		const U64 mid = low + (high - low) / 2;
		const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, mid);

		const CharString tok = CharString_createRefSizedConst(index->tokenText.ptr + e->tokenOff, e->tokenLen, false);

		const ECompareResult cmp = CharString_compareSensitive(&tok, key);

		if(cmp == ECompareResult_Lt)
			low = mid + 1;
		else
			high = mid;
	}

	return low;
}

//First dict entry that could hold a token starting with prefix, or dict.length. Entries are
// sorted by token, so the prefix run is contiguous from here on.

static U64 _dictPrefixStart(const TextIndex *index, const CharString *prefix) {

	const U64 plen = CharString_bytes(*prefix);

	U64 low = 0;
	U64 high = index->dict.length;

	while(low < high) {

		const U64 mid = low + (high - low) / 2;
		const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, mid);

		const CharString tok = CharString_createRefSizedConst(index->tokenText.ptr + e->tokenOff, e->tokenLen, false);

		const ECompareResult cmp = CharString_compareSensitive(&tok, prefix);

		if(cmp == ECompareResult_Lt)
			low = mid + 1;
		else
			high = mid;
	}

	if(low < index->dict.length) {

		const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, low);

		if(e->tokenLen >= plen && Buffer_cmp(
			Buffer_createRefConst((const U8 *) index->tokenText.ptr + e->tokenOff, plen),
			CharString_bufferConst(*prefix)
		) == ECompareResult_Eq)
			return low;
	}

	return index->dict.length;
}

//Index of docId's posting inside one token, or -1.

static I64 _postingFind(const TextIndex *index, const TextIndexDictEntry *e, U64 docId) {

	U64 low = e->postingsOff;
	U64 high = e->postingsOff + e->postingsLen;

	while(low < high) {

		const U64 mid = low + (high - low) / 2;
		const U64 at = ListTextIndexPosting_ptrConst(index->postings, mid)->docId;

		if(at == docId)
			return (I64) mid;

		if(at < docId)
			low = mid + 1;
		else
			high = mid;
	}

	return -1;
}

//Whether one posting holds a position.

static Bool _positionsHas(const TextIndex *index, const TextIndexPosting *p, U32 position) {

	U64 low = p->positionsOff;
	U64 high = p->positionsOff + p->positionsLen;

	while(low < high) {

		const U64 mid = low + (high - low) / 2;
		const U32 at = *ListU32_ptrConst(index->positions, mid);

		if(at == position)
			return true;

		if(at < position)
			low = mid + 1;
		else
			high = mid;
	}

	return false;
}

static Bool _checkBuilt(const TextIndex *index, const C8 *who, Error *e_rr) {

	Bool s_uccess = true;

	if(!index)
		retError(clean, Error_nullPointer(0, "TextIndex query::index is required"));

	if(!index->built)
		retError(clean, Error_invalidOperation(1, who));

clean:
	return s_uccess;
}

//Fold a query the way indexed text is folded: every code point through
// UnicodeCodePoint_caseFold, separators included, because a prefix is matched against tokens
// byte-wise and "the " is no token's prefix. An invalid UTF-8 byte drops: it cannot fold, and
// in documents it separates. An absent query folds to nothing.

static Bool _foldQuery(const TextIndex *index, const CharString *text, CharString *out, Error *e_rr) {

	Bool s_uccess = true;

	if(!text || !text->ptr)
		goto clean;

	const U64 length = CharString_bytes(*text);
	const C8 *p = text->ptr;

	for(U64 i = 0; i < length; ) {

		UnicodeCodePoint c = 0;
		const U8 bytes = UnicodeCodePoint_fromUTF8(p + i, length - i, &c);

		if(!bytes) {
			++i;    //an invalid byte drops
			continue;
		}

		gotoIfError3(clean, TextIndex_appendFoldedCodePoint(out, c, index->alloc, e_rr));

		i += bytes;
	}

clean:
	return s_uccess;
}

//Every document of one token's postings, in order.

static Bool _collectPostingsDocs(const TextIndex *index, const TextIndexDictEntry *e, ListU64 *results,
	Error *e_rr
) {

	Bool s_uccess = true;

	for(U32 pi = 0; pi < e->postingsLen; ++pi) {

		const U64 docId = ListTextIndexPosting_ptrConst(index->postings, e->postingsOff + pi)->docId;

		gotoIfError3(clean, ListU64_pushBack(results, docId, index->alloc, e_rr));
	}

clean:
	return s_uccess;
}

//The documents holding exactly the folded token, ascending (the token's postings are
// docId-sorted).

static Bool _collectTokenDocs(const TextIndex *index, const CharString *folded, ListU64 *results, Error *e_rr) {

	Bool s_uccess = true;

	const U64 at = _dictLowerBound(index, folded);

	if(at < index->dict.length) {

		const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, at);

		if(e->tokenLen == CharString_bytes(*folded) && Buffer_cmp(
			Buffer_createRefConst((const U8 *) index->tokenText.ptr + e->tokenOff, e->tokenLen),
			CharString_bufferConst(*folded)
		) == ECompareResult_Eq)
			gotoIfError3(clean, _collectPostingsDocs(index, e, results, e_rr));
	}

clean:
	return s_uccess;
}

//Move the gathered documents into the caller's list: on success it holds exactly the result
// ids, ascending, previous content replaced; a failed transfer leaves it exactly as it was.
//Reserving first is the only step that can fail, so nothing is touched before it succeeds.

static Bool _transferDocIds(ListU64 *outDocIds, const ListU64 *results, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	gotoIfError3(clean, ListU64_reserve(outDocIds, results->length, alloc, e_rr));
	gotoIfError3(clean, ListU64_resize(outDocIds, 0, alloc, e_rr));
	gotoIfError3(clean, ListU64_pushAll(outDocIds, *results, alloc, e_rr));

clean:
	return s_uccess;
}

//Resolve every term of a phrase to its dictionary entry, remembering the rarest one for the
// walk. A term that is absent makes the phrase match nothing: entryIdx then stays short of
// terms.length.

static Bool _phraseResolve(const TextIndex *index, const CharString *folded,
	const ListTextIndexOccurrence *terms, ListI64 *entryIdx, I64 *rarest, Error *e_rr
) {

	Bool s_uccess = true;
	U64 rarestLen = U64_MAX;

	for(U64 t = 0; t < terms->length; ++t) {

		const TextIndexOccurrence *occ = ListTextIndexOccurrence_ptrConst(*terms, t);

		const CharString term = CharString_createRefSizedConst(folded->ptr + occ->tokenOff, occ->tokenLen, false);

		const U64 at = _dictLowerBound(index, &term);
		Bool found = false;

		if(at < index->dict.length) {

			const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, at);

			if(e->tokenLen == occ->tokenLen && Buffer_cmp(
				Buffer_createRefConst((const U8 *) index->tokenText.ptr + e->tokenOff, e->tokenLen),
				CharString_bufferConst(term)
			) == ECompareResult_Eq) {

				found = true;

				if(e->postingsLen < rarestLen) {
					rarestLen = e->postingsLen;
					*rarest = (I64) t;
				}
			}
		}

		if(!found)
			break;        //term absent: the phrase cannot match

		gotoIfError3(clean, ListI64_pushBack(entryIdx, (I64) at, index->alloc, e_rr));
	}

clean:
	return s_uccess;
}

//Every term of the phrase holds this docId (the rarest one does by construction).

static Bool _phraseHasDoc(const TextIndex *index, const ListTextIndexOccurrence *terms,
	const ListI64 *entryIdx, I64 rarest, U64 docId
) {

	for(U64 t = 0; t < terms->length; ++t) {

		if((I64) t == rarest)
			continue;

		const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict,
			(U64) *ListI64_ptrConst(*entryIdx, t)
		);

		if(_postingFind(index, e, docId) < 0)
			return false;
	}

	return true;
}

//Some start position of term 0 chains through all following terms at consecutive positions.
//start + t is range-checked: a wrapped U32 could false-match a position near 0.

static Bool _phraseChained(const TextIndex *index, const ListTextIndexOccurrence *terms,
	const ListI64 *entryIdx, const TextIndexPosting *fp, U64 docId
) {

	for(U32 si = 0; si < fp->positionsLen; ++si) {

		const U32 start = *ListU32_ptrConst(index->positions, fp->positionsOff + si);
		Bool chained = true;

		for(U64 t = 1; t < terms->length && chained; ++t) {

			const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict,
				(U64) *ListI64_ptrConst(*entryIdx, t)
			);

			const I64 po = _postingFind(index, e, docId);

			if(po < 0 || start > U32_MAX - (U32) t || !_positionsHas(index,
				ListTextIndexPosting_ptrConst(index->postings, (U64) po), start + (U32) t
			))
				chained = false;
		}

		if(chained)
			return true;
	}

	return false;
}

//Walk the rarest term's postings; a document matches when every other term holds it and some
// start position of term 0 chains through all following terms.

static Bool _phraseChain(const TextIndex *index, const ListTextIndexOccurrence *terms,
	const ListI64 *entryIdx, I64 rarest, ListU64 *results, Error *e_rr
) {

	Bool s_uccess = true;

	const TextIndexDictEntry *rareEntry = ListTextIndexDictEntry_ptrConst(index->dict,
		(U64) *ListI64_ptrConst(*entryIdx, (U64) rarest)
	);

	for(U32 pi = 0; pi < rareEntry->postingsLen; ++pi) {

		const U64 docId = ListTextIndexPosting_ptrConst(index->postings, rareEntry->postingsOff + pi)->docId;

		if(!_phraseHasDoc(index, terms, entryIdx, rarest, docId))
			continue;

		const TextIndexDictEntry *firstEntry = ListTextIndexDictEntry_ptrConst(index->dict,
			(U64) *ListI64_ptrConst(*entryIdx, 0)
		);

		const I64 firstPosting = _postingFind(index, firstEntry, docId);

		if(firstPosting < 0)
			continue;

		if(_phraseChained(index, terms, entryIdx,
			ListTextIndexPosting_ptrConst(index->postings, (U64) firstPosting), docId
		))
			gotoIfError3(clean, ListU64_pushBack(results, docId, index->alloc, e_rr));
	}

clean:
	return s_uccess;
}

//The documents holding exactly the token, ascending. The query is tokenized like a document:
// a query of more than one token is refused, an empty one matches nothing.

Bool TextIndex_findToken(const TextIndex *index, const CharString *token, ListU64 *outDocIds, Error *e_rr) {

	Bool s_uccess = true;
	CharString folded = CharString_createNull();
	ListTextIndexOccurrence terms = { { 0 } };
	ListU64 results = { { 0 } };

	if(!_checkBuilt(index, "TextIndex_findToken()::the index is not built", e_rr))
		return false;

	if(!outDocIds)
		retError(clean, Error_nullPointer(2, "TextIndex_findToken()::outDocIds is required"));

	gotoIfError3(clean, TextIndex_tokenize(token, 0, 0, &folded, &terms, index->alloc, e_rr));

	if(terms.length > 1)
		retError(clean, Error_invalidParameter(1, 0, "TextIndex_findToken()::the query holds more than one token"));

	if(terms.length == 1) {

		const TextIndexOccurrence *t = ListTextIndexOccurrence_ptrConst(terms, 0);

		const CharString term = CharString_createRefSizedConst(folded.ptr + t->tokenOff, t->tokenLen, false);

		gotoIfError3(clean, _collectTokenDocs(index, &term, &results, e_rr));
	}

	//terms.length == 0: an empty query matches nothing.

	gotoIfError3(clean, _transferDocIds(outDocIds, &results, index->alloc, e_rr));

clean:
	ListTextIndexOccurrence_free(&terms, index->alloc);
	ListU64_free(&results, index->alloc);
	CharString_free(&folded, index->alloc);
	return s_uccess;
}

//The documents holding the phrase as consecutive tokens, ascending. An empty token list (a
// phrase of nothing but separators) matches nothing; a single-word phrase is a token search.

Bool TextIndex_findPhrase(const TextIndex *index, const CharString *phrase, ListU64 *outDocIds, Error *e_rr) {

	Bool s_uccess = true;
	CharString folded = CharString_createNull();
	ListTextIndexOccurrence terms = { { 0 } };
	ListI64 entryIdx = { { 0 } };
	ListU64 results = { { 0 } };
	I64 rarest = -1;

	if(!_checkBuilt(index, "TextIndex_findPhrase()::the index is not built", e_rr))
		return false;

	if(!outDocIds)
		retError(clean, Error_nullPointer(2, "TextIndex_findPhrase()::outDocIds is required"));

	gotoIfError3(clean, TextIndex_tokenize(phrase, 0, 0, &folded, &terms, index->alloc, e_rr));

	if(terms.length == 1) {

		const TextIndexOccurrence *t = ListTextIndexOccurrence_ptrConst(terms, 0);

		const CharString term = CharString_createRefSizedConst(folded.ptr + t->tokenOff, t->tokenLen, false);

		gotoIfError3(clean, _collectTokenDocs(index, &term, &results, e_rr));
	} else if(terms.length > 1) {

		gotoIfError3(clean, _phraseResolve(index, &folded, &terms, &entryIdx, &rarest, e_rr));

		if(entryIdx.length == terms.length)
			gotoIfError3(clean, _phraseChain(index, &terms, &entryIdx, rarest, &results, e_rr));
	}

	//terms.length == 0: a phrase with no tokens matches nothing.

	gotoIfError3(clean, _transferDocIds(outDocIds, &results, index->alloc, e_rr));

clean:
	ListI64_free(&entryIdx, index->alloc);
	ListTextIndexOccurrence_free(&terms, index->alloc);
	ListU64_free(&results, index->alloc);
	CharString_free(&folded, index->alloc);
	return s_uccess;
}

//The documents holding at least one token starting with the folded prefix, ascending. An
// empty prefix matches every document that holds any token; an empty token matches nothing.

Bool TextIndex_findPrefix(const TextIndex *index, const CharString *prefix, ListU64 *outDocIds, Error *e_rr) {

	Bool s_uccess = true;
	CharString folded = CharString_createNull();
	ListU64 results = { { 0 } };

	if(!_checkBuilt(index, "TextIndex_findPrefix()::the index is not built", e_rr))
		return false;

	if(!outDocIds)
		retError(clean, Error_nullPointer(2, "TextIndex_findPrefix()::outDocIds is required"));

	gotoIfError3(clean, _foldQuery(index, prefix, &folded, e_rr));

	if(CharString_bytes(folded) == 0) {

		//Every document that holds any token.

		for(U64 i = 0; i < index->dict.length; ++i) {

			const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, i);

			gotoIfError3(clean, _collectPostingsDocs(index, e, &results, e_rr));
		}
	} else {

		U64 i = _dictPrefixStart(index, &folded);
		const U64 plen = CharString_bytes(folded);

		while(i < index->dict.length) {

			const TextIndexDictEntry *e = ListTextIndexDictEntry_ptrConst(index->dict, i);

			if(e->tokenLen < plen || Buffer_cmp(
				Buffer_createRefConst((const U8 *) index->tokenText.ptr + e->tokenOff, plen),
				CharString_bufferConst(folded)
			) != ECompareResult_Eq)
				break;

			gotoIfError3(clean, _collectPostingsDocs(index, e, &results, e_rr));

			++i;
		}
	}

	if(results.length > 1) {

		//The same document can hold several matching tokens: sort and unique.

		if(!ListU64_sort(results))
			retError(clean, Error_invalidState(0, "TextIndex_findPrefix()::sorting results failed"));

		U64 keep = 1;

		for(U64 i2 = 1; i2 < results.length; ++i2) {

			if(*ListU64_ptrConst(results, i2) != *ListU64_ptrConst(results, keep - 1)) {
				*ListU64_ptr(results, keep) = *ListU64_ptrConst(results, i2);
				++keep;
			}
		}

		gotoIfError3(clean, ListU64_resize(&results, keep, index->alloc, e_rr));
	}

	gotoIfError3(clean, _transferDocIds(outDocIds, &results, index->alloc, e_rr));

clean:
	ListU64_free(&results, index->alloc);
	CharString_free(&folded, index->alloc);
	return s_uccess;
}
