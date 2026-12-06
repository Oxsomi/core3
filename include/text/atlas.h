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

//text/atlas.h

#pragma once
#include "types/base/types.h"
#include "types/container/buffer.h"
#include "types/container/hash_set.h"
#include "types/container/list.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

//CPU glyph atlas: R8 coverage pages packed with a shelf allocator, and a key -> placement map.
//Callers rasterize with the rasterizer, ask for a slot, blit the coverage in, and cache the
// placement under GlyphAtlas_key(). Pages are square; every slot keeps `padding` transparent
// pixels on its right and bottom edge, which is what stops neighbouring glyphs bleeding into
// each other when a renderer samples with any filter. There is no eviction: when no page can
// hold a slot the atlas reports failure and the caller resets or grows it.

typedef struct AtlasRect {
	U16 x, y, w, h;
} AtlasRect;

typedef struct GlyphAtlasPage {

	Buffer pixels;            //R8, width * height bytes, zeroed at creation
	U32 width, height;
	U32 shelfX;               //Left edge of the next free spot on the current shelf
	U32 shelfY;               //Top edge of the current shelf
	U32 shelfHeight;          //Tallest slot taken on the current shelf

} GlyphAtlasPage;

TList(GlyphAtlasPage);

//One cached placement. The key is a GlyphAtlas_key() value; page indexes are only valid until the
// next reset.
typedef struct GlyphAtlasEntry {
	U64 key;
	U16 page;
	AtlasRect rect;
} GlyphAtlasEntry;

TList(GlyphAtlasEntry);
THashSet(GlyphAtlasEntry);

typedef struct GlyphAtlas {

	ListGlyphAtlasPage pages;
	HashSetGlyphAtlasEntry entries;
	U32 pageSize;               //Square page edge in pixels
	U32 padding;                //Transparent pixels kept right of and below each slot
	U32 maxPages;
	const Allocator *alloc;

} GlyphAtlas;

Bool GlyphAtlas_init(GlyphAtlas *atlas, U32 pageSize, U32 padding, U32 maxPages,
	const Allocator *alloc, Error *e_rr);
void GlyphAtlas_done(GlyphAtlas *atlas);

//Reserves a w x h slot (the padding is added on top) and reports its page and rect. Slots wider
// than a page minus one padding column fail; otherwise a new page is opened when the existing ones
// are full, up to maxPages.
Bool GlyphAtlas_alloc(GlyphAtlas *atlas, U32 w, U32 h, U32 *pageIndex, AtlasRect *rect, Error *e_rr);

//Copies srcW x srcH coverage rows (srcPitch >= srcW) into a slot's rect area. Only the first
// min(srcW, rect->w) x min(srcH, rect->h) source pixels are read; the rest of the slot is zeroed
// so stale bytes from an earlier use never show through. The padding stays zero.
Bool GlyphAtlas_write(GlyphAtlas *atlas, U32 pageIndex, const AtlasRect *rect, const U8 *src,
	U32 srcW, U32 srcH, U32 srcPitch, Error *e_rr);

//Placement lookup: find copies the entry, put inserts or updates it. put does not check that the
// slot belongs to the atlas; it is the caller's cache, keyed by GlyphAtlas_key().
Bool GlyphAtlas_find(const GlyphAtlas *atlas, U64 key, GlyphAtlasEntry *out);
Bool GlyphAtlas_put(GlyphAtlas *atlas, U64 key, U32 pageIndex, const AtlasRect *rect, Error *e_rr);

//Drops every page and placement.
void GlyphAtlas_reset(GlyphAtlas *atlas);

//Mixes font identity, glyph id and pixel size into a cache key. Two different (font, glyph, size)
// triples collide with map probability, which is fine for a cache: a wrong hit is a wrong glyph,
// so keys have to be well spread rather than merely equal.
U64 GlyphAtlas_key(U64 fontId, U32 glyphId, U32 sizePx);

#ifdef __cplusplus
	}
#endif
