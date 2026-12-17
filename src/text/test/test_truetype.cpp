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

//text/test/test_truetype.cpp

#include "text/truetype.hpp"
#include "text/raster.hpp"
#include "types/base/error.hpp"
#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "test_font.h"
}}

using namespace oxc::c;
using namespace oxc::text;

extern "C" void Test_truetypeParse(Test *t) {

	Test_setModule(t, "TrueType/Parse");

	TestFont font;

	TestFont_build(&font, false, false, true);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	Font tt;

	if(!Test_assert(t, "init", tt.init(sfnt, NULL)))
		return;

	Test_assert(t, "unitsPerEm", tt.raw().unitsPerEm == TEST_FONT_UNITS_PER_EM);
	Test_assert(t, "numGlyphs", tt.raw().numGlyphs == TEST_FONT_NUM_GLYPHS);
	Test_assert(t, "glyphA", tt.glyphId('A') == 1);
	Test_assert(t, "glyphB", tt.glyphId('B') == 2);
	Test_assert(t, "glyphC", tt.glyphId('C') == 3);
	Test_assert(t, "glyphZ", tt.glyphId('Z') == 0);

	U32 advance = 0;

	Test_assert(t, "advanceA", tt.advance(1, &advance, NULL) && advance == 700);
	Test_assert(t, "advanceLast", tt.advance(3, &advance, NULL) && advance == 800);
	Test_assert(t, "advanceOutOfRange", !tt.advance(TEST_FONT_NUM_GLYPHS, &advance, NULL));

	I32 lsb = 0;

	if(Test_assert(t, "lsbB", tt.leftSideBearing(1, &lsb, NULL) && lsb == 16))

		//Glyph 3 is past numHMetrics, so it has no (advance, lsb) pair of its own: its lsb comes
		// from the lsb-only array that follows the pairs.
		Test_assert(t, "lsbLast", tt.leftSideBearing(3, &lsb, NULL) && lsb == 48);

	Test_assert(t, "lsbOutOfRange", !tt.leftSideBearing(TEST_FONT_NUM_GLYPHS, &lsb, NULL));

	//Truncating the hmtx record below the lsb-only entry's reach must make the same lsb read fail
	// with invalidParameter and leave the output untouched.

	{
		TestFont shortHmtx = font;

		shortHmtx.bytes[107] = 13;    //hmtx record length: 14 -> 13

		Buffer shortSfnt = Buffer_createRef(shortHmtx.bytes, shortHmtx.length);
		Font stt;

		if(Test_assert(t, "lsbTruncInit", stt.init(shortSfnt, NULL))) {

			I32 out = 123;
			Error err = Error_none();

			Bool ok = stt.leftSideBearing(3, &out, &err);

			Test_assert(t, "lsbTrunc", !ok && err.genericError == EGenericError_InvalidParameter &&
				err.paramId == 0 && err.errorSubId == 23 && out == 123
			);
		}
	}

	I32 xMin = 0, yMin = 0, xMax = 0, yMax = 0;

	Test_assert(t, "boundsTriangle", tt.glyphBounds(1, &xMin, &yMin, &xMax, &yMax, NULL) &&
		xMin == 0 && yMin == 0 && xMax == 512 && yMax == 512
	);

	Test_assert(t, "boundsEmpty", tt.glyphBounds(0, &xMin, &yMin, &xMax, &yMax, NULL) &&
		xMin == 0 && yMax == 0
	);

	Test_assert(t, "kernPair", tt.kerning(1, 2) == -50);
	Test_assert(t, "kernMissing", tt.kerning(2, 1) == 0);
	Test_assert(t, "kernOutOfRange", tt.kerning(99, 99) == 0);
}

extern "C" void Test_truetypeParseAlternates(Test *t) {

	Test_setModule(t, "TrueType/ParseAlternates");

	TestFont font;

	//Long loca and a format 12 cmap, no kern table.

	TestFont_build(&font, true, true, false);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	Font tt;

	if(!Test_assert(t, "init", tt.init(sfnt, NULL)))
		return;

	Test_assert(t, "longLoca", tt.raw().longLoca);
	Test_assert(t, "glyphB", tt.glyphId('B') == 2);
	Test_assert(t, "glyphPlane1", tt.glyphId(0x10000) == 3);
	Test_assert(t, "glyphGap", tt.glyphId(0x44) == 0);
	Test_assert(t, "noKern", tt.kerning(1, 2) == 0);
}

//Outlines: the triangle decodes to three line segments; the quadratic square decodes to lines
// plus one quadTo at the off-curve corner; the composite decodes to the triangle transformed.

extern "C" void Test_truetypeOutlines(Test *t) {

	Test_setModule(t, "TrueType/Outlines");

	TestFont font;

	TestFont_build(&font, false, false, true);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	Font tt;

	if(!Test_assert(t, "init", tt.init(sfnt, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//Empty glyph: valid, no segments.

	Test_assert(t, "emptyGlyph", tt.outline(0, &path, NULL) && path.segments.length == 0);

	//Triangle: three lines, closing back to the start.

	RasterPath_done(&path, t->alloc);
	if(!Test_assert(t, "pathReinit", RasterPath_init(&path, t->alloc, nullptr)))
		return;

	if(Test_assert(t, "triangle", tt.outline(1, &path, NULL))) {

		Bool ok = path.segments.length == 3;

		for(U64 i = 0; i < path.segments.length; ++i)
			ok = ok && !path.segments.ptr[i].isQuad;

		ok = ok && path.segments.ptr[0].x0 == 0 && path.segments.ptr[0].y0 == 0 &&
			path.segments.ptr[0].x1 == 512 && path.segments.ptr[0].y1 == 0;

		Test_assert(t, "triangleLines", ok);
	}

	//Quadratic square: exactly one quad segment, from (0,512) via control (256,640) to (512,512).

	RasterPath_done(&path, t->alloc);
	if(!Test_assert(t, "pathReinit", RasterPath_init(&path, t->alloc, nullptr)))
		return;

	if(Test_assert(t, "quadSquare", tt.outline(2, &path, NULL))) {

		U64 quads = 0;
		Bool quadOk = false;

		for(U64 i = 0; i < path.segments.length; ++i) {

			const RasterSegment *seg = &path.segments.ptr[i];

			if(seg->isQuad) {
				++quads;
				quadOk = seg->x0 == 0 && seg->y0 == 512 && seg->cx == 256 && seg->cy == 640 &&
					seg->x1 == 512 && seg->y1 == 512;
			}
		}

		Test_assert(t, "quadCount", quads == 1 && path.segments.length == 4);
		Test_assert(t, "quadPoints", quadOk);
	}

	//Composite: triangle at half scale translated (100, 200).

	RasterPath_done(&path, t->alloc);
	if(!Test_assert(t, "pathReinit", RasterPath_init(&path, t->alloc, nullptr)))
		return;

	if(Test_assert(t, "composite", tt.outline(3, &path, NULL))) {

		Bool ok = path.segments.length == 3 &&
			path.segments.ptr[0].x0 == 100 && path.segments.ptr[0].y0 == 200 &&
			path.segments.ptr[0].x1 == 356 && path.segments.ptr[0].y1 == 200 &&
			path.segments.ptr[1].x1 == 100 && path.segments.ptr[1].y1 == 456;

		Test_assert(t, "compositeTransformed", ok);
	}

	RasterPath_done(&path, t->alloc);
}

extern "C" void Test_truetypeOffCurve(Test *t) {

	Test_setModule(t, "TrueType/OffCurve");

	//A contour of only off-curve points: four control points at the corners of a square; the
	// quads come out in ring order, starting at the midpoint of the last and first points.

	static const U8 offCircle[36] = {

		0x00, 0x01,             //numContours = 1
		0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00,    //bounds
		0x00, 0x03,             //endPtsOfContours[0] = 3
		0x00, 0x00, 0x00, 0x00, //flags: all off-curve
		0x02, 0x00, 0x00, 0x00, 0xFE, 0x00, 0x00, 0x00,         //x deltas: 512, 0, -512, 0
		0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0xFE, 0x00,         //y deltas: 0, 512, 0, -512
		0x00, 0x00              //instructionLength
	};

	TestFontGlyph overrides[TEST_FONT_NUM_GLYPHS] = {};

	overrides[2] = TestFontGlyph{ .bytes = offCircle, .length = sizeof(offCircle) };

	TestFont font;

	TestFont_buildEx(&font, false, false, false, overrides, 0xFFFF);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	Font tt;

	if(!Test_assert(t, "init", tt.init(sfnt, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL)))
		return;

	if(Test_assert(t, "outline", tt.outline(2, &path, NULL))) {

		//Points: (512,0), (512,512), (0,512), (0,0), all off-curve. Start (256,0); quads to
		// (512,256), (256,512), (0,256), (256,0) with the corners as controls.

		Bool ok = path.segments.length == 4;

		const I32 starts[4][2] = { { 256, 0 }, { 512, 256 }, { 256, 512 }, { 0, 256 } };
		const I32 ctrls[4][2] = { { 512, 0 }, { 512, 512 }, { 0, 512 }, { 0, 0 } };
		const I32 endsArr[4][2] = { { 512, 256 }, { 256, 512 }, { 0, 256 }, { 256, 0 } };

		for(U64 i = 0; i < 4 && ok; ++i) {

			const RasterSegment *seg = &path.segments.ptr[i];

			ok = seg->isQuad && seg->x0 == starts[i][0] && seg->y0 == starts[i][1] &&
				seg->cx == ctrls[i][0] && seg->cy == ctrls[i][1] &&
				seg->x1 == endsArr[i][0] && seg->y1 == endsArr[i][1];
		}

		Test_assert(t, "ringOrder", ok);

		//Golden: the same contour rendered at 16 px.

		Path scaled;

		if(Test_assert(t, "scaledInit", scaled.init(t->alloc, nullptr))) {

			for(U64 i = 0; i < path.segments.length; ++i) {

				const RasterSegment *seg = &path.segments.ptr[i];

				if(i == 0)
					scaled.moveTo(seg->x0 << 10, seg->y0 << 10);

				scaled.quadTo(seg->cx << 10, seg->cy << 10, seg->x1 << 10, seg->y1 << 10);
			}

			oxc::Buffer cov(*t->alloc);

			Bool rendered = cov.createZeroBits(16 * 16 * 8, nullptr) &&
				render(scaled, 16, 16, cov.handle().ptrNonConst, t->alloc, NULL);

			if(Test_assert(t, "render", rendered && cov.handle().ptrNonConst != NULL)) {

				//The rendered disc: everything outside the circle is zero, the interior is fully
				// covered, and the curve-clipped edge pixels are partial.

				const U8 *c = cov.handle().ptrNonConst;

				Bool outsideZero = true;

				for(U32 row = 0; row < 8 && outsideZero; ++row)
					for(U32 x = 0; x < 16; ++x)
						if(c[row * 16 + x] != 0)
							outsideZero = false;

				for(U32 x = 8; x < 16 && outsideZero; ++x)
					for(U32 row = 0; row < 16; ++row)
						if(c[row * 16 + x] != 0)
							outsideZero = false;

				Test_assert(t, "circleOutsideZero", outsideZero);

				Bool interiorFull = true;

				for(U32 row = 9; row <= 14 && interiorFull; ++row)
					for(U32 x = 1; x <= 6; ++x)
						if(c[row * 16 + x] != 255)
							interiorFull = false;

				Test_assert(t, "circleInteriorFull", interiorFull);

				Bool edgesPartial = true;

				for(U32 x = 1; x <= 6; ++x) {

					const U8 top = c[8 * 16 + x];
					const U8 bottom = c[15 * 16 + x];

					if(top == 0 || top >= 255 || bottom == 0 || bottom >= 255)
						edgesPartial = false;
				}

				for(U32 row = 9; row <= 14; ++row) {

					const U8 left = c[row * 16 + 0];
					const U8 right = c[row * 16 + 7];

					if(left == 0 || left >= 255 || right == 0 || right >= 255)
						edgesPartial = false;
				}

				Test_assert(t, "circleEdgesPartial", edgesPartial);

				const U32 cornerRow[2] = { 8, 15 };
				const U32 cornerCol[2] = { 0, 7 };

				Bool cornersZero = true;

				for(U32 r = 0; r < 2 && cornersZero; ++r)
					for(U32 x = 0; x < 2; ++x)
						if(c[cornerRow[r] * 16 + cornerCol[x]] != 0)
							cornersZero = false;

				Test_assert(t, "circleCornersZero", cornersZero);

				Test_assert(t, "circleCenterFull", c[11 * 16 + 4] == 255);
			}
		}
	}

	RasterPath_done(&path, t->alloc);
}

//Glyph render: the test font's quad square at 16 px, pinned by hand-derived rows (no golden table).

extern "C" void Test_truetypeGlyphGolden(Test *t) {

	Test_setModule(t, "TrueType/GlyphGolden");

	TestFont font;

	TestFont_build(&font, false, false, true);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	Font tt;

	if(!Test_assert(t, "init", tt.init(sfnt, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL)))
		return;

	if(!Test_assert(t, "outline", tt.outline(2, &path, NULL))) {
		RasterPath_done(&path, t->alloc);
		return;
	}

	//Scale the glyph from font units to the 16 px raster and shift it 2 px right and 3 px up so it
	// sits inside the bitmap instead of on its left and bottom edges.

	const I32 offX = 2 << RASTER_BITS;
	const I32 offY = 3 << RASTER_BITS;

	Path scaled;

	if(!Test_assert(t, "scaledInit", scaled.init(t->alloc, nullptr))) {
		RasterPath_done(&path, t->alloc);
		return;
	}

	//Rebuild as one contour: move only where the next segment does not continue the pen.

	for(U64 i = 0; i < path.segments.length; ++i) {

		const RasterSegment *seg = &path.segments.ptr[i];
		const Bool moved = i == 0 || seg->x0 != path.segments.ptr[i - 1].x1 ||
			seg->y0 != path.segments.ptr[i - 1].y1;

		if(moved)
			scaled.moveTo((seg->x0 << 10) + offX, (seg->y0 << 10) + offY);

		if(seg->isQuad)
			scaled.quadTo((seg->cx << 10) + offX, (seg->cy << 10) + offY,
				(seg->x1 << 10) + offX, (seg->y1 << 10) + offY
			);
		else scaled.lineTo((seg->x1 << 10) + offX, (seg->y1 << 10) + offY);
	}

	scaled.close();

	oxc::Buffer cov(*t->alloc);

	Bool rendered = cov.createZeroBits(16 * 16 * 8, nullptr) &&
		render(scaled, 16, 16, cov.handle().ptrNonConst, t->alloc, NULL);

	if(Test_assert(t, "render", rendered && cov.handle().ptrNonConst != NULL)) {

		//The rendered quad square: the body and bulge land where the glyph geometry puts them and
		// the frame rows stay zero.

		const U8 *c = cov.handle().ptrNonConst;

		Bool frameZero = true;

		for(U32 row = 0; row <= 3 && frameZero; ++row)
			for(U32 x = 0; x < 16; ++x)
				if(c[row * 16 + x] != 0)
					frameZero = false;

		for(U32 row = 13; row < 16 && frameZero; ++row)
			for(U32 x = 0; x < 16; ++x)
				if(c[row * 16 + x] != 0)
					frameZero = false;

		for(U32 row = 0; row < 16 && frameZero; ++row) {

			if(c[row * 16 + 0] != 0 || c[row * 16 + 1] != 0 || c[row * 16 + 10] != 0)
				frameZero = false;

			for(U32 x = 11; x < 16; ++x)
				if(c[row * 16 + x] != 0)
					frameZero = false;
		}

		Test_assert(t, "glyphFrameZero", frameZero);

		Bool bodyFull = true;

		for(U32 row = 5; row <= 12 && bodyFull; ++row)
			for(U32 x = 2; x <= 9; ++x)
				if(c[row * 16 + x] != 255)
					bodyFull = false;

		Test_assert(t, "glyphBodyFull", bodyFull);

		static const U8 bulgeRow[8] = { 58, 154, 218, 250, 250, 218, 154, 58 };

		Bool bulgeExact = true;

		for(U32 x = 0; x < 8; ++x)
			if(c[4 * 16 + 2 + x] != bulgeRow[x])
				bulgeExact = false;

		Test_assert(t, "glyphBulgeRow", bulgeExact);

		Test_assert(t, "glyphSpotChecks",
			c[8 * 16 + 4] == 255 && c[8 * 16 + 10] == 0 && c[0] == 0 && c[15 * 16 + 4] == 0
		);
	}

	RasterPath_done(&path, t->alloc);
}
