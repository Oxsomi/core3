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

THashSetImplKeyField(GlyphAtlasEntry, U64, key);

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

	if(!atlas || !alloc) {
		if(e_rr) *e_rr = Error_nullPointer(0, "GlyphAtlas_init()::atlas and alloc are required");
		return false;
	}

	if(pageSize == 0 || pageSize > Atlas_maxPageSize || maxPages == 0 || maxPages > 0xFFFF) {
		if(e_rr) *e_rr = Error_invalidParameter(1, 0, "GlyphAtlas_init()::page size or page count out of range");
		return false;
	}

	atlas->pages = (ListGlyphAtlasPage) { 0 };
	atlas->entries = (HashSetGlyphAtlasEntry) { 0 };
	atlas->pageSize = pageSize;
	atlas->padding = padding;
	atlas->maxPages = maxPages;
	atlas->alloc = alloc;

	return true;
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

	if(!atlas || !pageIndex || !rect) {
		if(e_rr) *e_rr = Error_nullPointer(0, "GlyphAtlas_alloc()::atlas, pageIndex and rect are required");
		return false;
	}

	if(w == 0 || h == 0) {
		if(e_rr) *e_rr = Error_invalidParameter(1, 0, "GlyphAtlas_alloc()::slot size must be positive");
		return false;
	}

	const U64 slotW = (U64) w + atlas->padding;
	const U64 slotH = (U64) h + atlas->padding;

	if(slotW > atlas->pageSize || slotH > atlas->pageSize) {
		if(e_rr) *e_rr = Error_invalidParameter(1, 0, "GlyphAtlas_alloc()::slot larger than a page");
		return false;
	}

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
		return true;
	}

	if(atlas->pages.length >= atlas->maxPages) {
		if(e_rr) *e_rr = Error_invalidParameter(2, 0, "GlyphAtlas_alloc()::atlas is full");
		return false;
	}

	GlyphAtlasPage page = { 0 };

	const U64 pageBytes = (U64) atlas->pageSize * atlas->pageSize * 8;

	if(!Buffer_createZeroBits(pageBytes, atlas->alloc, &page.pixels, e_rr))
		return false;

	page.width = atlas->pageSize;
	page.height = atlas->pageSize;

	if(!ListGlyphAtlasPage_pushBack(&atlas->pages, page, atlas->alloc, e_rr)) {
		Buffer_free(&page.pixels, atlas->alloc);
		return false;
	}

	//The fresh page is empty and slotW/slotH fit a page, so the first shelf always takes the slot.

	return GlyphAtlas_alloc(atlas, w, h, pageIndex, rect, e_rr);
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

	if(!atlas || !rect || !src) {
		if(e_rr) *e_rr = Error_nullPointer(0, "GlyphAtlas_write()::atlas, rect and src are required");
		return false;
	}

	if(pageIndex >= atlas->pages.length) {
		if(e_rr) *e_rr = Error_invalidParameter(1, 0, "GlyphAtlas_write()::pageIndex out of range");
		return false;
	}

	GlyphAtlasPage *page = &atlas->pages.ptrNonConst[pageIndex];

	if (
		rect->x > page->width || page->width - rect->x < rect->w ||
		rect->y > page->height || page->height - rect->y < rect->h
	) {
		if(e_rr) *e_rr = Error_invalidParameter(2, 0, "GlyphAtlas_write()::rect outside the page");
		return false;
	}

	if(srcPitch < srcW) {
		if(e_rr) *e_rr = Error_invalidParameter(3, 0, "GlyphAtlas_write()::srcPitch smaller than srcW");
		return false;
	}

	//Only srcW x srcH of the source is read; the rest of the slot is zeroed so stale bytes from
	// an earlier glyph never show through.

	const U32 copyW = srcW < rect->w ? srcW : rect->w;
	const U32 copyH = srcH < rect->h ? srcH : rect->h;
	const U64 stride = (U64) page->width;

	for(U32 row = 0; row < rect->h; ++row) {

		const U64 dst = ((U64) rect->y + row) * stride + rect->x;
		const U64 srcRow = (U64) row * srcPitch;

		for(U32 x = 0; x < rect->w; ++x)
			page->pixels.ptrNonConst[dst + x] = (row < copyH && x < copyW) ? src[srcRow + x] : 0;
	}

	return true;
}

Bool GlyphAtlas_find(const GlyphAtlas *atlas, U64 key, GlyphAtlasEntry *out) {

	if(!atlas || !out)
		return false;

	const U64 idx = HashSetGlyphAtlasEntry_find(&atlas->entries, &key);

	if(idx == U64_MAX)
		return false;

	*out = atlas->entries.list.ptr[idx];
	return true;
}

Bool GlyphAtlas_put(GlyphAtlas *atlas, U64 key, U32 pageIndex, const AtlasRect *rect, Error *e_rr) {

	if(!atlas || !rect) {
		if(e_rr) *e_rr = Error_nullPointer(0, "GlyphAtlas_put()::atlas and rect are required");
		return false;
	}

	if(pageIndex > 0xFFFF) {
		if(e_rr) *e_rr = Error_invalidParameter(1, 0, "GlyphAtlas_put()::pageIndex out of range");
		return false;
	}

	GlyphAtlasEntry entry = { .key = key, .page = (U16) pageIndex, .rect = *rect };
	U64 existing = U64_MAX;

	if(!HashSetGlyphAtlasEntry_insert(&atlas->entries, entry, &existing, atlas->alloc, e_rr))
		return false;

	if(existing != U64_MAX)
		atlas->entries.list.ptrNonConst[existing] = entry;

	return true;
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

U64 GlyphAtlas_key(U64 fontId, U32 glyphId, U32 sizePx) {

	//splitmix64 finalizer over the mixed fields, so neighbouring ids and sizes spread apart.

	U64 h = fontId ^ ((U64) glyphId * 0x9E3779B97F4A7C15ull) ^ ((U64) sizePx * 0xC2B2AE3D27D4EB4Full);

	h ^= h >> 30;
	h *= 0xBF58476D1CE4E5B9ull;
	h ^= h >> 27;
	h *= 0x94D049BB133111EBull;
	h ^= h >> 31;

	return h;
}
