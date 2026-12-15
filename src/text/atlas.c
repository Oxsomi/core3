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

//text/atlas.c

#include "text/atlas.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/hash_set_impl.h"
#include "types/container/list_impl.h"

TListImpl(GlyphAtlasPage);
TListImpl(GlyphAtlasEntry);

static U64 GlyphAtlasKey_hash(const void *key, U64 seed, void *context) {

	(void) context;

	const GlyphAtlasKey *k = (const GlyphAtlasKey*) key;
	const U64 hash = Buffer_fnv1a64Single(k->fontId, seed ^ Buffer_fnv1a64Offset);

	return Buffer_fnv1a64Single(k->glyphId | ((U64) k->sizePx << 32), hash);
}

static ECompareResult GlyphAtlasKey_compare(const void *a, const void *b, void *context) {

	(void) context;

	const GlyphAtlasKey *x = (const GlyphAtlasKey*) a;
	const GlyphAtlasKey *y = (const GlyphAtlasKey*) b;

	const Bool same = x->fontId == y->fontId && x->glyphId == y->glyphId && x->sizePx == y->sizePx;

	return same ? ECompareResult_Eq : ECompareResult_Lt;
}

THashSetImplKeyField(GlyphAtlasEntry, GlyphAtlasKey, key);

//A page edge of 16384 px is 256 MB of R8, far past any glyph atlas; keeping it under 2^14 also
// means every rect coordinate fits a U16 with room for the padding.
static const U32 Atlas_maxPageSize = 16384;

Bool GlyphAtlas_init(
	GlyphAtlas *atlas,
	U32 pageSize,
	U32 padding,
	U32 maxPages,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!atlas)
		retError(clean, Error_nullPointer(0, "GlyphAtlas_init()::atlas is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(4, "GlyphAtlas_init()::alloc is required"));

	if(pageSize == 0)
		retError(clean, Error_invalidParameter(1, 0, "GlyphAtlas_init()::pageSize must be positive"));

	if(pageSize > Atlas_maxPageSize)
		retError(clean, Error_invalidParameter(1, 1, "GlyphAtlas_init()::pageSize is over the page size limit"));

	if(maxPages == 0)
		retError(clean, Error_invalidParameter(3, 0, "GlyphAtlas_init()::maxPages must be positive"));

	if(maxPages > 0xFFFF)
		retError(clean, Error_invalidParameter(3, 1, "GlyphAtlas_init()::maxPages is over the page count limit"));

	atlas->pages = (ListGlyphAtlasPage) { 0 };
	atlas->entries = (HashSetGlyphAtlasEntry) { 0 };
	atlas->pageSize = pageSize;
	atlas->padding = padding;
	atlas->maxPages = maxPages;
	atlas->alloc = alloc;

clean:
	return s_uccess;
}

void GlyphAtlas_done(GlyphAtlas *atlas) {

	if(!atlas)
		return;

	for(U64 i = 0; i < atlas->pages.length; ++i)
		Buffer_free(&atlas->pages.ptrNonConst[i].pixels, atlas->alloc);

	ListGlyphAtlasPage_free(&atlas->pages, atlas->alloc);
	HashSetGlyphAtlasEntry_free(&atlas->entries, atlas->alloc);
	*atlas = (GlyphAtlas) { 0 };
}

Bool GlyphAtlas_alloc(GlyphAtlas *atlas, U32 w, U32 h, U32 *pageIndex, AtlasRect *rect, Error *e_rr) {

	Bool s_uccess = true;
	GlyphAtlasPage newPage = { 0 };

	if(!atlas)
		retError(clean, Error_nullPointer(0, "GlyphAtlas_alloc()::atlas is required"));

	if(!pageIndex)
		retError(clean, Error_nullPointer(3, "GlyphAtlas_alloc()::pageIndex is required"));

	if(!rect)
		retError(clean, Error_nullPointer(4, "GlyphAtlas_alloc()::rect is required"));

	if(w == 0)
		retError(clean, Error_invalidParameter(1, 0, "GlyphAtlas_alloc()::w must be positive"));

	if(h == 0)
		retError(clean, Error_invalidParameter(2, 0, "GlyphAtlas_alloc()::h must be positive"));

	const U64 slotW = (U64) w + atlas->padding;
	const U64 slotH = (U64) h + atlas->padding;

	if(slotW > atlas->pageSize)
		retError(clean, Error_invalidParameter(1, 1, "GlyphAtlas_alloc()::w plus padding is larger than a page"));

	if(slotH > atlas->pageSize)
		retError(clean, Error_invalidParameter(2, 1, "GlyphAtlas_alloc()::h plus padding is larger than a page"));

	for(U64 i = 0; i < atlas->pages.length; ++i) {

		GlyphAtlasPage *page = &atlas->pages.ptrNonConst[i];

		//Try the current shelf, then a new shelf below it. A request that does not fit must not
		// kill the page: a later, smaller slot may still find room.

		const Bool onShelf = page->shelfX + slotW <= page->width && page->shelfY + slotH <= page->height;
		const Bool newShelf = !onShelf && page->shelfHeight > 0 &&
			page->shelfY + page->shelfHeight + slotH <= page->height && slotW <= page->width;

		if(!onShelf && !newShelf)
			continue;

		if(newShelf) {
			page->shelfY += page->shelfHeight;
			page->shelfX = 0;
			page->shelfHeight = 0;
		}

		rect->x = (U16) page->shelfX;
		rect->y = (U16) page->shelfY;
		rect->w = (U16) w;
		rect->h = (U16) h;

		page->shelfX += (U32) slotW;

		if(slotH > page->shelfHeight)
			page->shelfHeight = (U32) slotH;

		*pageIndex = (U32) i;
		goto clean;
	}

	if(atlas->pages.length >= atlas->maxPages)
		retError(clean, Error_outOfMemory(1, "GlyphAtlas_alloc()::atlas is full"));

	const U64 pageBytes = (U64) atlas->pageSize * atlas->pageSize * 8;

	gotoIfError3(clean, Buffer_createZeroBits(pageBytes, atlas->alloc, &newPage.pixels, e_rr));

	newPage.width = atlas->pageSize;
	newPage.height = atlas->pageSize;

	gotoIfError3(clean, ListGlyphAtlasPage_pushBack(&atlas->pages, newPage, atlas->alloc, e_rr));

	//The list owns the page pixels now; a later failure must not free them again.

	newPage.pixels = Buffer_createNull();

	//The fresh page is empty and slotW/slotH fit a page, so the first shelf always takes the slot.

	gotoIfError3(clean, GlyphAtlas_alloc(atlas, w, h, pageIndex, rect, e_rr));

clean:

	if(!s_uccess && atlas)
		Buffer_free(&newPage.pixels, atlas->alloc);

	return s_uccess;
}

Bool GlyphAtlas_write(
	GlyphAtlas *atlas,
	U32 pageIndex,
	const AtlasRect *rect,
	const U8 *src,
	U32 srcW,
	U32 srcH,
	U32 srcPitch,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!atlas)
		retError(clean, Error_nullPointer(0, "GlyphAtlas_write()::atlas is required"));

	if(!rect)
		retError(clean, Error_nullPointer(2, "GlyphAtlas_write()::rect is required"));

	if(!src)
		retError(clean, Error_nullPointer(3, "GlyphAtlas_write()::src is required"));

	if(pageIndex >= atlas->pages.length)
		retError(clean, Error_invalidParameter(1, 0, "GlyphAtlas_write()::pageIndex is out of range"));

	GlyphAtlasPage *page = &atlas->pages.ptrNonConst[pageIndex];

	if (
		rect->x > page->width || page->width - rect->x < rect->w ||
		rect->y > page->height || page->height - rect->y < rect->h
	)
		retError(clean, Error_invalidParameter(2, 0, "GlyphAtlas_write()::rect is outside the page"));

	if(srcPitch < srcW)
		retError(clean, Error_invalidParameter(6, 0, "GlyphAtlas_write()::srcPitch is smaller than srcW"));

	//Only srcW x srcH of the source is read; the rest of the slot is zeroed so stale bytes from
	// an earlier glyph never show through.

	const U32 copyW = srcW < rect->w ? srcW : rect->w;
	const U32 copyH = srcH < rect->h ? srcH : rect->h;
	const U64 stride = (U64) page->width;

	for(U32 row = 0; row < rect->h; ++row) {

		const U64 dst = ((U64) rect->y + row) * stride + rect->x;
		const U32 width = row < copyH ? copyW : 0;

		if(width)
			Buffer_memmove(
				Buffer_createRef(page->pixels.ptrNonConst + dst, width),
				Buffer_createRefConst(src + (U64) row * srcPitch, width)
			);

		if(width < rect->w)
			gotoIfError3(clean, Buffer_unsetAllBits(
				Buffer_createRef(page->pixels.ptrNonConst + dst + width, rect->w - width), e_rr
			));
	}

clean:
	return s_uccess;
}

Bool GlyphAtlas_find(const GlyphAtlas *atlas, GlyphAtlasKey key, GlyphAtlasEntry *out) {

	if(!atlas || !out)
		return false;

	const U64 idx = HashSetGlyphAtlasEntry_find(&atlas->entries, &key);

	if(idx == U64_MAX)
		return false;

	*out = atlas->entries.list.ptr[idx];
	return true;
}

Bool GlyphAtlas_put(GlyphAtlas *atlas, GlyphAtlasKey key, U32 pageIndex, const AtlasRect *rect, Error *e_rr) {

	Bool s_uccess = true;

	if(!atlas)
		retError(clean, Error_nullPointer(0, "GlyphAtlas_put()::atlas is required"));

	if(!rect)
		retError(clean, Error_nullPointer(3, "GlyphAtlas_put()::rect is required"));

	if(pageIndex > 0xFFFF)
		retError(clean, Error_invalidParameter(2, 0, "GlyphAtlas_put()::pageIndex is out of range"));

	GlyphAtlasEntry entry = { .key = key, .page = (U16) pageIndex, .rect = *rect };
	U64 existing = U64_MAX;

	gotoIfError3(clean, HashSetGlyphAtlasEntry_insert(&atlas->entries, entry, &existing, atlas->alloc, e_rr));

	if(existing != U64_MAX)
		atlas->entries.list.ptrNonConst[existing] = entry;

clean:
	return s_uccess;
}

void GlyphAtlas_reset(GlyphAtlas *atlas) {

	if(!atlas)
		return;

	for(U64 i = 0; i < atlas->pages.length; ++i)
		Buffer_free(&atlas->pages.ptrNonConst[i].pixels, atlas->alloc);

	if(!ListGlyphAtlasPage_clear(&atlas->pages, NULL))
		return;

	HashSetGlyphAtlasEntry_clear(&atlas->entries, NULL);
}
