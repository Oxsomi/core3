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

//text/test/test_text_hpp.cpp
//
//Runs the text/*.hpp wrappers end to end: Font over the synthetic test font, Path + render of a
//square, the Atlas cycle, and a move that leaves ownership with exactly one Font.

#include "text/atlas.hpp"
#include "text/raster.hpp"
#include "text/truetype.hpp"

//Buffer_createZeroBits/Buffer_free below come from buffer.h, which atlas.hpp reaches through
//text/atlas.h; no separate buffer.hpp wrapper is needed.

#include <utility>

//Keep the system headers the C headers below reach at global scope: MSVC rejects a stdio.h first
//included inside a namespace (platforms/file.hpp documents the same discipline).

#include <stdalign.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

//The C test framework carries an extern "C" guard; it is included inside oxc::c so its types are
//the same declarations the wrappers see there (test_http_hpp.cpp does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "test_font.h"
}}

using namespace oxc;

extern "C" void Test_textHpp(oxc::c::Test *t) {

	Test_setModule(t, "Text/Hpp");

	c::TestFont font;

	c::TestFont_build(&font, false, false, true);

	oxc::text::Font f;

	if(!Test_assert(t, "fontInit", f.init(c::Buffer_createRef(font.bytes, font.length), NULL)))
		return;

	Test_assert(t, "glyphId", f.glyphId('A') == 1);

	c::U32 advance = 0;

	if(Test_assert(t, "advance", f.advance(1, &advance, NULL) && advance == 700)) {

		c::I32 lsb = 0;
		Test_assert(t, "lsb", f.leftSideBearing(1, &lsb, NULL) && lsb == 16);
		Test_assert(t, "kerning", f.kerning(1, 2) == -50);
	}

	//Move: after the move only the target parses and answers.

	oxc::text::Font moved = std::move(f);

	Test_assert(t, "movedGlyphId", moved.glyphId('B') == 2);

	//Path and render: an 8 x 8 px square at the origin, fully covered inside.

	oxc::text::Path path;

	if(!Test_assert(t, "pathInit", path.init(t->alloc, NULL)))
		return;

	path.moveTo(0, 0);
	path.lineTo(8 * RASTER_ONE, 0);
	path.lineTo(8 * RASTER_ONE, 8 * RASTER_ONE);
	path.lineTo(0, 8 * RASTER_ONE);
	path.close();

	Test_assert(t, "notFailed", !path.failed());

	c::Buffer cov = { { 0 } };

	if(Test_assert(t, "covInit", c::Buffer_createZeroBits(16 * 16 * 8, t->alloc, &cov, NULL))) {

		if(Test_assert(t, "render", oxc::text::render(path, 16, 16, cov.ptrNonConst, t->alloc, NULL)))
			Test_assert(t, "inside", cov.ptrNonConst[(16 - 4) * 16 + 4] == 255);

		c::Buffer_free(&cov, t->alloc);
	}

	//Atlas cycle: alloc a slot, write coverage, cache and find the placement, reset.

	oxc::text::Atlas atlas;

	if(!Test_assert(t, "atlasInit", atlas.init(64, 2, 2, t->alloc, NULL)))
		return;

	c::U32 page = 0;
	oxc::text::Rect rect = {};

	if(Test_assert(t, "atlasAlloc", atlas.alloc(10, 10, &page, &rect, NULL))) {

		static const c::U8 pixels[10 * 10] = { 7 };

		if(Test_assert(t, "atlasWrite", atlas.write(page, &rect, pixels, 10, 10, 10, NULL))) {

			const c::U64 key = oxc::text::Atlas::key(1, 2, 3);
			oxc::text::Entry found = {};

			Test_assert(t, "missBeforePut", !atlas.find(key, &found));
			Test_assert(t, "put", atlas.put(key, page, &rect, NULL));

			if(Test_assert(t, "hitAfterPut", atlas.find(key, &found)))
				Test_assert(t, "foundRect", found.rect.x == rect.x && found.rect.w == rect.w);

			atlas.reset();
			Test_assert(t, "missAfterReset", !atlas.find(key, &found));
		}
	}
}
