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

//text/test/test_atlas.cpp

//Tests for the CPU glyph atlas (text/atlas.h): shelf packing, the key -> placement set, page pixel writes, and the guards.

//The atlas C++ layer manages its own namespaces, so it's included at global scope; plain C
// test headers go inside oxc::c (test.h has an extern "C" guard).
#include "text/atlas.hpp"
#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/base/allocator.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Shelf packing on a 64 px page with 2 px padding and two pages; each row checks one placement or refusal.
//The hand-computed expectation for a row sits in the comment above it.

extern "C" void Test_atlasPacking(Test *t) {

	Test_setModule(t, "Atlas/Packing");

	GlyphAtlas atlas;
	U32 page = 0;
	AtlasRect rect = { 0 };
	Error err = Error_none();

	if(!Test_assert(t, "init", GlyphAtlas_init(&atlas, 64, 2, 2, t->alloc, NULL)))
		return;

	//Slot 1: 10 x 10 reserves 12 x 12 at the origin; the shelf runs to x = 12.

	if(Test_assert(t, "first", GlyphAtlas_alloc(&atlas, 10, 10, &page, &rect, NULL)))
		Test_assert(t, "firstPos", page == 0 && rect.x == 0 && rect.y == 0 && rect.w == 10 && rect.h == 10);

	//Slot 2: 20 x 15 reserves 22 x 17. 12 + 22 = 34 <= 64 stays on the first shelf at x = 12,
	// the previous slot's 10 px plus 2 px padding.

	if(Test_assert(t, "second", GlyphAtlas_alloc(&atlas, 20, 15, &page, &rect, NULL)))
		Test_assert(t, "secondPos", page == 0 && rect.x == 12 && rect.y == 0 && rect.w == 20 && rect.h == 15);

	//Slot 3: 18 x 8 reserves 20 x 10. 34 + 20 = 54 <= 64 stays at x = 34.

	if(Test_assert(t, "third", GlyphAtlas_alloc(&atlas, 18, 8, &page, &rect, NULL)))
		Test_assert(t, "thirdPos", page == 0 && rect.x == 34 && rect.y == 0 && rect.w == 18 && rect.h == 8);

	//Slot 4: 40 x 10 reserves 42 x 12; 54 + 42 = 96 > 64 leaves the first shelf, so the slot
	// lands at (0, 17) on a new shelf of page 0.

	if(Test_assert(t, "wrap", GlyphAtlas_alloc(&atlas, 40, 10, &page, &rect, NULL)))
		Test_assert(t, "wrapPos", page == 0 && rect.x == 0 && rect.y == 17 && rect.w == 40 && rect.h == 10);

	//Slot 5: 8 x 48 reserves 10 x 50; the current shelf needs 17 + 50 = 67 > 64 and a new shelf
	// at y = 29 would need 29 + 50 = 79 > 64, so page 1 opens at (0, 0).

	if(Test_assert(t, "newPage", GlyphAtlas_alloc(&atlas, 8, 48, &page, &rect, NULL)))
		Test_assert(t, "newPagePos", page == 1 && rect.x == 0 && rect.y == 0 && rect.w == 8 && rect.h == 48);

	//Slot 6: 8 x 8 reserves 10 x 10; page 0's second shelf still has room (42 + 10 = 52 <= 64,
	// 17 + 10 = 27 <= 64), so the slot goes back to page 0 at (42, 17).

	if(Test_assert(t, "page0Shelf2", GlyphAtlas_alloc(&atlas, 8, 8, &page, &rect, NULL)))
		Test_assert(t, "page0Shelf2Pos", page == 0 && rect.x == 42 && rect.y == 17 && rect.w == 8 && rect.h == 8);

	//Slot 7: 54 x 62 reserves 56 x 64; 52 + 56 and 10 + 56 exceed the 64 px pages, so the full atlas refuses the call.

	page = 9;
	rect = AtlasRect{ 7, 8, 9, 10 };

	err = Error_none();
	Bool fullRefused = !GlyphAtlas_alloc(&atlas, 54, 62, &page, &rect, &err);

	Test_assert(t, "fullFails", fullRefused && err.genericError == EGenericError_OutOfMemory &&
		err.paramId == 0 && err.errorSubId == 1 && page == 9 && rect.x == 7 && rect.y == 8 && rect.w == 9 && rect.h == 10 &&
		atlas.pages.length == 2
	);

	GlyphAtlas_done(&atlas);

	//Second shelf page-full boundary: 30 x 30 reserves 32 x 32 at (0, 0); 62 x 30 reserves
	// 64 x 32, does not fit the first shelf (32 + 64 > 64) and exactly fills the second at (0, 32).
	GlyphAtlas shelf2;

	if(!Test_assert(t, "shelf2Init", GlyphAtlas_init(&shelf2, 64, 2, 1, t->alloc, NULL)))
		return;

	if(Test_assert(t, "shelf2First", GlyphAtlas_alloc(&shelf2, 30, 30, &page, &rect, NULL)))
		Test_assert(t, "shelf2FirstPos", page == 0 && rect.x == 0 && rect.y == 0 && rect.w == 30 && rect.h == 30);

	if(Test_assert(t, "shelf2Second", GlyphAtlas_alloc(&shelf2, 62, 30, &page, &rect, NULL)))
		Test_assert(t, "shelf2SecondPos", page == 0 && rect.x == 0 && rect.y == 32 && rect.w == 62 && rect.h == 30);

	GlyphAtlas_done(&shelf2);

	//Exact fit: a 62 x 62 slot reserves exactly 64 x 64 (62 + 2 padding) and succeeds at the
	// origin; one pixel more in either direction is refused and the outputs keep their sentinels.

	GlyphAtlas fit;

	if(!Test_assert(t, "fitInit", GlyphAtlas_init(&fit, 64, 2, 1, t->alloc, NULL)))
		return;

	if(Test_assert(t, "exactFit", GlyphAtlas_alloc(&fit, 62, 62, &page, &rect, NULL)))
		Test_assert(t, "exactFitPos", page == 0 && rect.x == 0 && rect.y == 0 && rect.w == 62 && rect.h == 62);

	page = 9;
	rect = AtlasRect{ 7, 8, 9, 10 };

	err = Error_none();
	Bool wideRefused = !GlyphAtlas_alloc(&fit, 63, 62, &page, &rect, &err);

	Test_assert(t, "fitPlusOneWide", wideRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 1 && err.errorSubId == 1 && page == 9 && rect.x == 7 && rect.y == 8 && rect.w == 9 && rect.h == 10 &&
		fit.pages.length == 1
	);

	err = Error_none();
	Bool tallRefused = !GlyphAtlas_alloc(&fit, 62, 63, &page, &rect, &err);

	Test_assert(t, "fitPlusOneTall", tallRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 2 && err.errorSubId == 1 && page == 9 && rect.x == 7 && rect.y == 8 && rect.w == 9 && rect.h == 10 &&
		fit.pages.length == 1
	);

	//Zero size is refused before anything is reserved; the atlas is unchanged.

	err = Error_none();
	Bool zeroWidthRefused = !GlyphAtlas_alloc(&fit, 0, 8, &page, &rect, &err);

	Test_assert(t, "zeroWidthFails", zeroWidthRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 1 && err.errorSubId == 0 && page == 9 && fit.pages.length == 1
	);

	err = Error_none();
	Bool zeroHeightRefused = !GlyphAtlas_alloc(&fit, 8, 0, &page, &rect, &err);

	Test_assert(t, "zeroHeightFails", zeroHeightRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 2 && err.errorSubId == 0 && page == 9 && fit.pages.length == 1
	);

	GlyphAtlas_done(&fit);

	//Padding is not range-checked at init; a padding that leaves no room is refused at alloc
	// with the same slot error, so a huge padding can never pack a slot out of bounds.

	GlyphAtlas pad;

	if(!Test_assert(t, "padInit", GlyphAtlas_init(&pad, 64, 64, 1, t->alloc, NULL)))
		return;

	err = Error_none();
	Bool padRefused = !GlyphAtlas_alloc(&pad, 1, 1, &page, &rect, &err);

	Test_assert(t, "hugePaddingFails", padRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 1 && err.errorSubId == 1 && pad.pages.length == 0
	);

	GlyphAtlas_done(&pad);

	//Init guards: both pointers are required, the page size must be in [1, 16384] and the page
	// count in [1, 0xFFFF]. Each bound gets its limit row and its limit + 1 row.

	GlyphAtlas bad;

	err = Error_none();
	Test_assert(t, "initNullAtlas", !GlyphAtlas_init(NULL, 64, 2, 1, t->alloc, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "initNullAlloc", !GlyphAtlas_init(&bad, 64, 2, 1, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 4 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "initZeroPage", !GlyphAtlas_init(&bad, 0, 2, 1, t->alloc, &err) &&
		err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "initPageOverLimit", !GlyphAtlas_init(&bad, 16385, 2, 1, t->alloc, &err) &&
		err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && err.errorSubId == 1
	);

	Test_assert(t, "initPageAtLimit", GlyphAtlas_init(&bad, 16384, 2, 1, t->alloc, NULL));
	GlyphAtlas_done(&bad);

	err = Error_none();
	Test_assert(t, "initZeroMax", !GlyphAtlas_init(&bad, 64, 2, 0, t->alloc, &err) &&
		err.genericError == EGenericError_InvalidParameter && err.paramId == 3 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "initMaxOverLimit", !GlyphAtlas_init(&bad, 64, 2, 0x10000, t->alloc, &err) &&
		err.genericError == EGenericError_InvalidParameter && err.paramId == 3 && err.errorSubId == 1
	);

	Test_assert(t, "initMaxAtLimit", GlyphAtlas_init(&bad, 64, 2, 0xFFFF, t->alloc, NULL));
	GlyphAtlas_done(&bad);
}

//Page reuse: a request that no page can take opens the next page but never marks earlier pages
// dead; smaller slots still find room on page 0 afterwards.

extern "C" void Test_atlasPageReuse(Test *t) {

	Test_setModule(t, "Atlas/PageReuse");

	GlyphAtlas atlas;

	if(!Test_assert(t, "init", GlyphAtlas_init(&atlas, 64, 2, 4, t->alloc, NULL)))
		return;

	U32 page = 0;
	AtlasRect rect = { 0 };

	//tall1: 33 x 60 reserves 35 x 62 at page 0's origin.

	if(Test_assert(t, "tall1", GlyphAtlas_alloc(&atlas, 33, 60, &page, &rect, NULL)))
		Test_assert(t, "tall1Pos", page == 0 && rect.x == 0 && rect.y == 0 && rect.w == 33 && rect.h == 60);

	//tall2: the same reserve. Page 0's shelf is 35 px in and 35 + 35 = 70 > 64; a new shelf
	// would start at 0 + 62 and 62 + 62 = 124 > 64. Page 1 opens and takes (0, 0).

	if(Test_assert(t, "tall2", GlyphAtlas_alloc(&atlas, 33, 60, &page, &rect, NULL)))
		Test_assert(t, "tall2Pos", page == 1 && rect.x == 0 && rect.y == 0 && rect.w == 33 && rect.h == 60);

	//small: 5 x 5 reserves 7 x 7. Page 0 is not dead: its first shelf still has 64 - 35 = 29 px
	// and the slot fits at (35, 0).

	if(Test_assert(t, "small", GlyphAtlas_alloc(&atlas, 5, 5, &page, &rect, NULL)))
		Test_assert(t, "smallPos", page == 0 && rect.x == 35 && rect.y == 0 && rect.w == 5 && rect.h == 5);

	//small2: 35 + 7 + 2 = 42 stays on the same shelf.

	if(Test_assert(t, "small2", GlyphAtlas_alloc(&atlas, 5, 5, &page, &rect, NULL)))
		Test_assert(t, "small2Pos", page == 0 && rect.x == 42 && rect.y == 0 && rect.w == 5 && rect.h == 5);

	GlyphAtlas_done(&atlas);
}

//The key -> placement set: miss, put, find round trip, update in place, a find that never
// repicks or consumes space, the pageIndex guard and reset.

extern "C" void Test_atlasEntries(Test *t) {

	Test_setModule(t, "Atlas/Entries");

	GlyphAtlas atlas;
	U32 page = 0;
	AtlasRect rect = { 0 };
	const AtlasRect bogus = { 1, 2, 3, 4 };
	Error err = Error_none();

	if(!Test_assert(t, "init", GlyphAtlas_init(&atlas, 64, 2, 2, t->alloc, NULL)))
		return;

	if(!Test_assert(t, "slot", GlyphAtlas_alloc(&atlas, 10, 10, &page, &rect, NULL)))
		return;

	const GlyphAtlasKey key = { 0x1234, 42, 16 };
	GlyphAtlasEntry found = {};

	//A key that was never put is a miss.

	Test_assert(t, "missBeforePut", !GlyphAtlas_find(&atlas, key, &found));

	//Put stores the placement under the key; success rows pass e_rr = NULL.

	Test_assert(t, "put", GlyphAtlas_put(&atlas, key, 0, &rect, NULL));

	if(Test_assert(t, "hitAfterPut", GlyphAtlas_find(&atlas, key, &found)))
		Test_assert(t, "hitRoundTrip", found.key.fontId == key.fontId && found.key.glyphId == key.glyphId &&
			found.key.sizePx == key.sizePx && found.page == 0 &&
			found.rect.x == 0 && found.rect.y == 0 && found.rect.w == 10 && found.rect.h == 10
		);

	//A key that differs in any tuple field is a miss.

	const GlyphAtlasKey otherFont = { 0x1235, 42, 16 };
	const GlyphAtlasKey otherGlyph = { 0x1234, 43, 16 };
	const GlyphAtlasKey otherSize = { 0x1234, 42, 17 };

	Test_assert(t, "missOtherFont", !GlyphAtlas_find(&atlas, otherFont, &found));
	Test_assert(t, "missOtherGlyph", !GlyphAtlas_find(&atlas, otherGlyph, &found));
	Test_assert(t, "missOtherSize", !GlyphAtlas_find(&atlas, otherSize, &found));

	//A second key with a different glyph gets its own entry; both keys find their own rect.

	const AtlasRect otherRect = { 1, 0, 10, 10 };

	GlyphAtlasEntry first = {};
	GlyphAtlasEntry second = {};

	Test_assert(t, "distinctKeysDistinctEntries",
		GlyphAtlas_put(&atlas, otherGlyph, 0, &otherRect, NULL) &&
		GlyphAtlas_find(&atlas, key, &first) && GlyphAtlas_find(&atlas, otherGlyph, &second) &&
		first.key.glyphId == key.glyphId && first.page == 0 &&
		first.rect.x == rect.x && first.rect.y == rect.y && first.rect.w == rect.w && first.rect.h == rect.h &&
		second.key.glyphId == otherGlyph.glyphId && second.page == 0 &&
		second.rect.x == otherRect.x && second.rect.y == otherRect.y &&
		second.rect.w == otherRect.w && second.rect.h == otherRect.h && atlas.entries.list.length == 2
	);

	//Put on an existing key updates the placement in place.

	const AtlasRect moved = { 50, 50, 3, 4 };

	Test_assert(t, "update", GlyphAtlas_put(&atlas, key, 1, &moved, NULL));

	if(Test_assert(t, "hitAfterUpdate", GlyphAtlas_find(&atlas, key, &found)))
		Test_assert(t, "updatedRoundTrip", found.page == 1 && found.rect.x == 50 && found.rect.y == 50 &&
			found.rect.w == 3 && found.rect.h == 4
		);

	Test_assert(t, "entryCount", atlas.entries.list.length == 2);

	//A find never repicks and consumes no shelf space: the cached placement comes back unchanged.
	//The finds leave the shelf where it was, so the next slots land at (12, 0) and then (20, 0).

	Test_assert(t, "findAfterPut1", GlyphAtlas_find(&atlas, key, &found));
	Test_assert(t, "findStillCached", found.page == 1 && found.rect.x == 50);

	if(Test_assert(t, "slotAfterFinds", GlyphAtlas_alloc(&atlas, 6, 6, &page, &rect, NULL)))
		Test_assert(t, "slotAfterFindsPos", page == 0 && rect.x == 12 && rect.y == 0 && rect.w == 6 && rect.h == 6);

	if(Test_assert(t, "findAfterPut2", GlyphAtlas_find(&atlas, key, &found)))
		Test_assert(t, "stillCached", found.page == 1 && found.rect.x == 50);

	if(Test_assert(t, "slotAfterFinds2", GlyphAtlas_alloc(&atlas, 6, 6, &page, &rect, NULL)))
		Test_assert(t, "slotAfterFinds2Pos", page == 0 && rect.x == 20 && rect.y == 0 && rect.w == 6 && rect.h == 6);

	//A pageIndex beyond the U16 range is refused; the set is unchanged.

	err = Error_none();

	Bool pageRefused = !GlyphAtlas_put(&atlas, key, 0x10000, &bogus, &err);

	Test_assert(t, "putPageOutOfRange", pageRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 2 && err.errorSubId == 0 && atlas.entries.list.length == 2
	);

	//Reset frees every page and empties the set; the key is a miss afterwards and the atlas
	// packs from scratch again.

	GlyphAtlas_reset(&atlas);

	Test_assert(t, "resetPages", atlas.pages.length == 0);
	Test_assert(t, "resetEntries", atlas.entries.list.length == 0);
	Test_assert(t, "missAfterReset", !GlyphAtlas_find(&atlas, key, &found));

	if(Test_assert(t, "reuseAfterReset", GlyphAtlas_alloc(&atlas, 8, 8, &page, &rect, NULL)))
		Test_assert(t, "reuseAfterResetPos", page == 0 && rect.x == 0 && rect.y == 0 && rect.w == 8 && rect.h == 8);

	GlyphAtlas_done(&atlas);
}

//Writes into page pixels on a 32 px page: content lands where the source says, everything outside the slot stays zero.
//Hostile arguments are refused with their own error; a short source zero-fills the remainder without reading past it.

extern "C" void Test_atlasWrite(Test *t) {

	Test_setModule(t, "Atlas/Write");

	GlyphAtlas atlas;
	U32 page = 0;
	AtlasRect rect = { 0 };
	Error err = Error_none();

	if(!Test_assert(t, "init", GlyphAtlas_init(&atlas, 32, 2, 1, t->alloc, NULL)))
		return;

	if(!Test_assert(t, "slot", GlyphAtlas_alloc(&atlas, 4, 3, &page, &rect, NULL)))
		return;

	//Content: a 4 x 3 slot takes rows 0..2 of a 4 x 5 pitch-5 source, so pixel (row, x) holds
	// 5 * row + x + 1: the rows hold 1 2 3 4, 6 7 8 9 and 11 12 13 14.

	U8 src[4 * 5];

	for(U32 i = 0; i < 4 * 5; ++i)
		src[i] = (U8) (i + 1);

	if(Test_assert(t, "write", GlyphAtlas_write(&atlas, 0, &rect, src, 4, 3, 5, NULL))) {

		const U8 *pixels = atlas.pages.ptr[0].pixels.ptr;
		Bool content = true;

		for(U32 row = 0; row < 3 && content; ++row)
			for(U32 x = 0; x < 4 && content; ++x)
				content = pixels[row * 32 + x] == (U8) (5 * row + x + 1);

		Test_assert(t, "contentLands", content);

		//Padding: a write only touches its own slot, so the padding column at x = 4 (rows 0..2)
		// and the padding row at y = 3 (x = 0..5) stay zero.

		Bool paddingZero = true;

		for(U32 row = 0; row < 3 && paddingZero; ++row)
			paddingZero = pixels[row * 32 + 4] == 0;

		for(U32 x = 0; x < 6 && paddingZero; ++x)
			paddingZero = pixels[3 * 32 + x] == 0;

		Test_assert(t, "paddingStaysZero", paddingZero);
	}

	//Exact fit at the corner: a 4 x 3 rect at (28, 28) reaches the 32 px edge in x (28 + 4 = 32);
	//the 2 x 2 source fills the first quadrant and the rest of the slot is zeroed.

	AtlasRect corner = { 28, 28, 4, 3 };
	U8 cornerSrc[4] = { 0xA1, 0xA2, 0xA3, 0xA4 };

	if(Test_assert(t, "cornerWrite", GlyphAtlas_write(&atlas, 0, &corner, cornerSrc, 2, 2, 2, NULL))) {

		const U8 *pixels = atlas.pages.ptr[0].pixels.ptr;

		Test_assert(t, "cornerContent", pixels[28 * 32 + 28] == 0xA1 && pixels[28 * 32 + 29] == 0xA2 &&
			pixels[29 * 32 + 28] == 0xA3 && pixels[29 * 32 + 29] == 0xA4 && pixels[28 * 32 + 30] == 0
		);
	}

	//One pixel past the exact fit in x: 29 + 4 = 33 > 32. The error names the rect.

	err = Error_none();
	AtlasRect pastEdge = { 29, 0, 4, 3 };
	Bool edgeRefused = !GlyphAtlas_write(&atlas, 0, &pastEdge, src, 4, 3, 5, &err);

	Test_assert(t, "rectPastEdge", edgeRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 2 && err.errorSubId == 0
	);

	//A page index past the last page is refused.

	err = Error_none();
	Bool pageRefused = !GlyphAtlas_write(&atlas, 9, &rect, src, 4, 3, 5, &err);

	Test_assert(t, "badPage", pageRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 1 && err.errorSubId == 0
	);

	//A pitch smaller than the source width cannot address the source rows; refused.

	err = Error_none();
	Bool pitchRefused = !GlyphAtlas_write(&atlas, 0, &rect, src, 4, 3, 3, &err);

	Test_assert(t, "badPitch", pitchRefused && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == 6 && err.errorSubId == 0
	);

	//Partial 2 x 2 source into a 4 x 2 slot dirtied with 0xFF: row y = 10 holds 1 2 0 0, row y = 11 holds 3 4 0 0.

	AtlasRect partial = { 10, 10, 4, 2 };
	U8 dirty4x2[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	U8 partialSrc[4] = { 1, 2, 3, 4 };

	Test_assert(t, "partialDirty", GlyphAtlas_write(&atlas, 0, &partial, dirty4x2, 4, 2, 4, NULL));

	if(Test_assert(t, "partialWrite", GlyphAtlas_write(&atlas, 0, &partial, partialSrc, 2, 2, 2, NULL))) {

		const U8 *pixels = atlas.pages.ptr[0].pixels.ptr;

		Test_assert(t, "partialContent", pixels[10 * 32 + 10] == 1 && pixels[10 * 32 + 11] == 2 &&
			pixels[10 * 32 + 12] == 0 && pixels[10 * 32 + 13] == 0 && pixels[11 * 32 + 10] == 3 &&
			pixels[11 * 32 + 11] == 4 && pixels[11 * 32 + 12] == 0 && pixels[11 * 32 + 13] == 0
		);
	}

	//Short source: a 2 x 1 source into a 2 x 3 slot at (20, 20) dirtied with 0xFF; row y = 20
	// holds 0x11 0x12 and the two missing rows are zero-filled.

	AtlasRect tall = { 20, 20, 2, 3 };
	U8 dirty2x3[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	U8 twoBytes[2] = { 0x11, 0x12 };

	Test_assert(t, "shortDirty", GlyphAtlas_write(&atlas, 0, &tall, dirty2x3, 2, 3, 2, NULL));

	if(Test_assert(t, "shortWrite", GlyphAtlas_write(&atlas, 0, &tall, twoBytes, 2, 1, 2, NULL))) {

		const U8 *pixels = atlas.pages.ptr[0].pixels.ptr;

		Test_assert(t, "shortContent", pixels[20 * 32 + 20] == 0x11 && pixels[20 * 32 + 21] == 0x12 &&
			pixels[21 * 32 + 20] == 0 && pixels[21 * 32 + 21] == 0 && pixels[22 * 32 + 20] == 0 &&
			pixels[22 * 32 + 21] == 0
		);
	}

	GlyphAtlas_done(&atlas);
}

//Every checked pointer argument gets a NULL row: the call is refused with NullPointer and the
// outputs keep their sentinels; the teardown paths take NULL silently.

extern "C" void Test_atlasNullguards(Test *t) {

	Test_setModule(t, "Atlas/Nullguards");

	GlyphAtlas atlas;
	U32 page = 0;
	AtlasRect rect = { 0 };
	GlyphAtlasEntry found = {};
	const U8 oneByte = 7;
	Error err = Error_none();

	if(!Test_assert(t, "init", GlyphAtlas_init(&atlas, 32, 2, 1, t->alloc, NULL)))
		return;

	if(!Test_assert(t, "slot", GlyphAtlas_alloc(&atlas, 4, 3, &page, &rect, NULL)))
		return;

	const GlyphAtlasKey key = { 1, 1, 8 };

	//alloc: the atlas pointer is checked first.

	err = Error_none();
	Test_assert(t, "allocNullAtlas", !GlyphAtlas_alloc(NULL, 4, 3, &page, &rect, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

	//Sentinels for the output rows below: a refused call must not write either output.

	page = 9;
	rect = AtlasRect{ 7, 8, 9, 10 };

	err = Error_none();
	Test_assert(t, "allocNullPageIndex", !GlyphAtlas_alloc(&atlas, 4, 3, NULL, &rect, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 3 && err.errorSubId == 0 &&
		page == 9 && rect.x == 7 && rect.y == 8 && rect.w == 9 && rect.h == 10
	);

	err = Error_none();
	Test_assert(t, "allocNullRect", !GlyphAtlas_alloc(&atlas, 4, 3, &page, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 4 && err.errorSubId == 0 &&
		page == 9 && rect.x == 7 && rect.y == 8 && rect.w == 9 && rect.h == 10
	);

	//write: atlas, rect and src are all checked.

	err = Error_none();
	Test_assert(t, "writeNullAtlas", !GlyphAtlas_write(NULL, 0, &rect, &oneByte, 1, 1, 1, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "writeNullRect", !GlyphAtlas_write(&atlas, 0, NULL, &oneByte, 1, 1, 1, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 2 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "writeNullSrc", !GlyphAtlas_write(&atlas, 0, &rect, NULL, 1, 1, 1, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 3 && err.errorSubId == 0
	);

	//find has no error channel: a NULL atlas or a NULL out is a plain miss.

	Test_assert(t, "findNullAtlas", !GlyphAtlas_find(NULL, key, &found));
	Test_assert(t, "findNullOut", !GlyphAtlas_find(&atlas, key, NULL));

	//put: atlas and rect are checked; the set is unchanged.

	err = Error_none();
	Test_assert(t, "putNullAtlas", !GlyphAtlas_put(NULL, key, 0, &rect, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "putNullRect", !GlyphAtlas_put(&atlas, key, 0, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 3 && err.errorSubId == 0 &&
		atlas.entries.list.length == 0
	);

	//The teardown paths take NULL silently.

	GlyphAtlas_done(NULL);
	GlyphAtlas_reset(NULL);

	GlyphAtlas_done(&atlas);
}

//Counter allocator: forwards to an inner allocator but refuses its failAt'th allocation (1 based; 0 disarms).
//Refusing the second call reaches the Buffer_free cleanup branch in GlyphAtlas_alloc, which a zeroed Allocator cannot.

typedef struct AtlasFailingAlloc {
	const Allocator *inner;
	U64 failAt;
	U64 count;
	Bool hit;
} AtlasFailingAlloc;

static Bool AtlasFailingAlloc_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	AtlasFailingAlloc *failing = (AtlasFailingAlloc*) allocator;

	if(failing->failAt && ++failing->count == failing->failAt) {
		failing->hit = true;
		retError(clean, Error_outOfMemory(0, "AtlasFailingAlloc_alloc() refuses this allocation"));
	}

	gotoIfError3(clean, failing->inner->alloc(failing->inner->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void AtlasFailingAlloc_free(void *allocator, Buffer buf) {
	const AtlasFailingAlloc *failing = (const AtlasFailingAlloc*) allocator;
	failing->inner->free(failing->inner->ptr, buf);
}

//Allocation failures: page creation, entry insert and the page list push are each refused; no page or entry is half created.
//After a refusal the same atlas points at the tracked allocator and packs and caches again.

extern "C" void Test_atlasAllocationFailure(Test *t) {

	Test_setModule(t, "Atlas/AllocationFailure");

	const Allocator failing = {};
	GlyphAtlas atlas;
	U32 page = 0;
	AtlasRect rect = { 0 };
	GlyphAtlasEntry found = {};
	Error err = Error_none();

	//init does not allocate, so it succeeds even with the failing allocator.

	if(!Test_assert(t, "initFailing", GlyphAtlas_init(&atlas, 64, 2, 2, &failing, NULL)))
		return;

	//A page creation fails: the refusal comes from the buffer layer, no page is created and the
	// atlas is unchanged.

	err = Error_none();
	Bool pageRefused = !GlyphAtlas_alloc(&atlas, 8, 8, &page, &rect, &err);

	Test_assert(t, "pageAllocFails", pageRefused && err.genericError == EGenericError_NullPointer &&
		err.paramId == 1 && atlas.pages.length == 0
	);

	//An entry insert fails the same way: the set is unchanged and the key is still a miss.

	const GlyphAtlasKey key = { 5, 6, 7 };

	err = Error_none();
	Bool putRefused = !GlyphAtlas_put(&atlas, key, 0, &rect, &err);

	Test_assert(t, "putFails", putRefused && err.genericError == EGenericError_NullPointer &&
		atlas.entries.list.length == 0 && !GlyphAtlas_find(&atlas, key, &found)
	);

	//Counter armed at call 2: the page pixels are created, the page list push is refused and the cleanup branch frees them.
	//The atlas keeps no page and the outputs keep their sentinels; the rows below show it packs and caches again.

	AtlasFailingAlloc counter = { t->alloc, 2, 0, false };
	Allocator counterAlloc = { &counter, AtlasFailingAlloc_alloc, AtlasFailingAlloc_free };

	atlas.alloc = &counterAlloc;

	page = 9;
	rect = AtlasRect{ 7, 8, 9, 10 };

	err = Error_none();
	Bool listRefused = !GlyphAtlas_alloc(&atlas, 8, 8, &page, &rect, &err);

	Test_assert(t, "pageListAllocFails", listRefused && err.genericError == EGenericError_OutOfMemory &&
		counter.hit && counter.count == 2 && atlas.pages.length == 0 && page == 9 && rect.x == 7 &&
		rect.y == 8 && rect.w == 9 && rect.h == 10
	);

	//The atlas holds its allocator by pointer; pointing it at the tracked one shows the failures
	// left nothing half done: the same atlas now packs and caches.

	atlas.alloc = t->alloc;

	if(Test_assert(t, "allocAfterFailure", GlyphAtlas_alloc(&atlas, 8, 8, &page, &rect, NULL)))
		Test_assert(t, "allocAfterFailurePos", page == 0 && rect.x == 0 && rect.y == 0 && rect.w == 8 && rect.h == 8);

	Test_assert(t, "putAfterFailure", GlyphAtlas_put(&atlas, key, 0, &rect, NULL));

	if(Test_assert(t, "findAfterFailure", GlyphAtlas_find(&atlas, key, &found)))
		Test_assert(t, "findAfterFailurePos", found.key.fontId == key.fontId && found.key.glyphId == key.glyphId &&
			found.key.sizePx == key.sizePx && found.page == 0 && found.rect.w == 8
		);

	GlyphAtlas_done(&atlas);
}
