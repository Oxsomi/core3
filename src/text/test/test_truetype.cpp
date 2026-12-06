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

//The truetype/raster C++ layer manages its own namespaces, so it's included at global scope;
//plain C test headers go inside oxc::c (test.h has an extern "C" guard).
#include "text/truetype.hpp"
#include "text/raster.hpp"
#include "types/base/error.hpp"
#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "test_font.h"
}}

using namespace oxc::c;

extern "C" void Test_truetypeParse(Test *t) {

	Test_setModule(t, "TrueType/Parse");

	TestFont font;

	TestFont_build(&font, false, false, true);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	TrueType tt = {};

	if(!Test_assert(t, "init", TrueType_init(&tt, sfnt, NULL)))
		return;

	Test_assert(t, "unitsPerEm", tt.unitsPerEm == TEST_FONT_UNITS_PER_EM);
	Test_assert(t, "numGlyphs", tt.numGlyphs == TEST_FONT_NUM_GLYPHS);
	Test_assert(t, "glyphA", TrueType_glyphId(&tt, 'A') == 1);
	Test_assert(t, "glyphB", TrueType_glyphId(&tt, 'B') == 2);
	Test_assert(t, "glyphC", TrueType_glyphId(&tt, 'C') == 3);
	Test_assert(t, "glyphZ", TrueType_glyphId(&tt, 'Z') == 0);

	U32 advance = 0;

	Test_assert(t, "advanceA", TrueType_advance(&tt, 1, &advance, NULL) && advance == 700);
	Test_assert(t, "advanceLast", TrueType_advance(&tt, 3, &advance, NULL) && advance == 800);
	Test_assert(t, "advanceOutOfRange", !TrueType_advance(&tt, TEST_FONT_NUM_GLYPHS, &advance, NULL));

	I32 lsb = 0;

	if(Test_assert(t, "lsbB", TrueType_leftSideBearing(&tt, 1, &lsb, NULL) && lsb == 16))

		//Glyph 3 is past numHMetrics (3), so it has no (advance, lsb) pair of its own: its lsb
		//sits in the lsb-only array after the pairs, at hmtxOffset + numHMetrics * 4, which the
		//builder fills with 48. (The last pair's lsb is 32; returning that for glyph 3 was the
		//old bug, and this row used to enshrine it.)
		Test_assert(t, "lsbLast", TrueType_leftSideBearing(&tt, 3, &lsb, NULL) && lsb == 48);

	Test_assert(t, "lsbOutOfRange", !TrueType_leftSideBearing(&tt, TEST_FONT_NUM_GLYPHS, &lsb, NULL));

	//Exact fit and limit+1 for the lsb-only entry: glyph 3's lsb occupies hmtx bytes 12..14 and
	//the hmtx record length is exactly 14, so the read above just fits. Truncating the record to
	//13 bytes must make the same read fail with invalidParameter (param 0, sub 4) and leave the
	//output untouched. The hmtx record is directory record 5, so its length field is at bytes
	//12 + 5 * 16 + 12 = 104..108.

	{
		TestFont shortHmtx = font;

		shortHmtx.bytes[107] = 13;    //hmtx record length: 14 -> 13

		Buffer shortSfnt = Buffer_createRef(shortHmtx.bytes, shortHmtx.length);
		TrueType stt = {};

		if(Test_assert(t, "lsbTruncInit", TrueType_init(&stt, shortSfnt, NULL))) {

			I32 out = 123;
			Error err = Error_none();

			Bool ok = TrueType_leftSideBearing(&stt, 3, &out, &err);

			Test_assert(t, "lsbTrunc", !ok && err.genericError == EGenericError_InvalidParameter &&
				err.errorSubId == 4 && out == 123
			);
		}

		TrueType_done(&stt);
	}

	I32 xMin = 0, yMin = 0, xMax = 0, yMax = 0;

	Test_assert(t, "boundsTriangle", TrueType_glyphBounds(&tt, 1, &xMin, &yMin, &xMax, &yMax, NULL) &&
		xMin == 0 && yMin == 0 && xMax == 512 && yMax == 512
	);

	Test_assert(t, "boundsEmpty", TrueType_glyphBounds(&tt, 0, &xMin, &yMin, &xMax, &yMax, NULL) &&
		xMin == 0 && yMax == 0
	);

	Test_assert(t, "kernPair", TrueType_kerning(&tt, 1, 2) == -50);
	Test_assert(t, "kernMissing", TrueType_kerning(&tt, 2, 1) == 0);
	Test_assert(t, "kernOutOfRange", TrueType_kerning(&tt, 99, 99) == 0);

	TrueType_done(&tt);
}

extern "C" void Test_truetypeParseAlternates(Test *t) {

	Test_setModule(t, "TrueType/ParseAlternates");

	TestFont font;

	//Long loca and a format 12 cmap, no kern table.

	TestFont_build(&font, true, true, false);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	TrueType tt = {};

	if(!Test_assert(t, "init", TrueType_init(&tt, sfnt, NULL)))
		return;

	Test_assert(t, "longLoca", tt.longLoca);
	Test_assert(t, "glyphB", TrueType_glyphId(&tt, 'B') == 2);
	Test_assert(t, "glyphPlane1", TrueType_glyphId(&tt, 0x10000) == 3);
	Test_assert(t, "glyphGap", TrueType_glyphId(&tt, 0x44) == 0);
	Test_assert(t, "noKern", TrueType_kerning(&tt, 1, 2) == 0);

	TrueType_done(&tt);
}

//Outlines: the triangle decodes to three line segments; the quadratic square decodes to lines
//plus one quadTo at the off-curve corner; the composite decodes to the triangle transformed.

extern "C" void Test_truetypeOutlines(Test *t) {

	Test_setModule(t, "TrueType/Outlines");

	TestFont font;

	TestFont_build(&font, false, false, true);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	TrueType tt = {};

	if(!Test_assert(t, "init", TrueType_init(&tt, sfnt, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//Empty glyph: valid, no segments.

	Test_assert(t, "emptyGlyph", TrueType_outline(&tt, 0, &path, NULL) && path.segments.length == 0);

	//Triangle: three lines, closing back to the start.

	RasterPath_done(&path, t->alloc);
	RasterPath_init(&path, t->alloc, NULL);

	if(Test_assert(t, "triangle", TrueType_outline(&tt, 1, &path, NULL))) {

		Bool ok = path.segments.length == 3;

		for(U64 i = 0; i < path.segments.length; ++i)
			ok = ok && !path.segments.ptr[i].isQuad;

		ok = ok && path.segments.ptr[0].x0 == 0 && path.segments.ptr[0].y0 == 0 &&
			path.segments.ptr[0].x1 == 512 && path.segments.ptr[0].y1 == 0;

		Test_assert(t, "triangleLines", ok);
	}

	//Quadratic square: exactly one quad segment, from (0,512) via control (256,640) to (512,512).

	RasterPath_done(&path, t->alloc);
	RasterPath_init(&path, t->alloc, NULL);

	if(Test_assert(t, "quadSquare", TrueType_outline(&tt, 2, &path, NULL))) {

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
	RasterPath_init(&path, t->alloc, NULL);

	if(Test_assert(t, "composite", TrueType_outline(&tt, 3, &path, NULL))) {

		Bool ok = path.segments.length == 3 &&
			path.segments.ptr[0].x0 == 100 && path.segments.ptr[0].y0 == 200 &&
			path.segments.ptr[0].x1 == 356 && path.segments.ptr[0].y1 == 200 &&
			path.segments.ptr[1].x1 == 100 && path.segments.ptr[1].y1 == 456;

		Test_assert(t, "compositeTransformed", ok);
	}

	RasterPath_done(&path, t->alloc);
	TrueType_done(&tt);
}

//Hostile fonts: one named row per bounds check the parser must make. Each row corrupts exactly
//one field of the synthetic font, calls with err = Error_none() first, and asserts the error kind
//and sub id plus untouched outputs. The old every-prefix truncation sweep asserted nothing but
//"did not crash"; these rows pin each check individually. A few rows plant bytes past font.length
//but inside the 4096-byte TestFont array: the check under test is bounded by the buffer length,
//so only a mutant that drops the check can observe the planted bytes.

extern "C" void Test_truetypeHostile(Test *t) {

	Test_setModule(t, "TrueType/Hostile");

	TestFont font;

	TestFont_build(&font, false, false, true);

	//Table record past the end: the head record's offset (directory record 0, bytes 20..24) is
	//set to 412, so head + 54 bytes runs past the 432-byte buffer. init must refuse with
	//notFound sub 0. The mutant that drops the offset+length check in Tt_findTable instead reads
	//unitsPerEm from bytes 430..432 (the kern pair value, 65486 > 16384) and fails with
	//invalidParameter sub 1, so this row also kills that mutant.

	{
		TestFont broken = font;

		broken.bytes[22] = 0x01;    //head offset 140 -> 412
		broken.bytes[23] = 0x9C;

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};
		tt.numGlyphs = 99;    //sentinel: a failed init must leave the font zeroed

		Error err = Error_none();
		Bool ok = TrueType_init(&tt, sfnt, &err);

		Test_assert(t, "tableRecordPastEnd", !ok && err.genericError == EGenericError_NotFound &&
			err.errorSubId == 0 && tt.numGlyphs == 0 && tt.sfnt.ptr == NULL
		);
	}

	//cmap subtable offset past the cmap table: the subtable offset field (bytes 372..376) is set
	//to 70, so the subtable would start at 434, past the 408-byte cmap table. init must refuse
	//with notFound sub 7. The mutant that drops the subAbs+4 check builds a cursor whose length
	//offset+length-subAbs underflows to a huge U64 and reads the planted format 4 header at
	//bytes 434..436 (past font.length, inside the array), so it inits successfully and this row
	//kills it.

	{
		TestFont broken = font;

		broken.bytes[375] = 0x46;    //cmap subtable offset 12 -> 70
		broken.bytes[434] = 0x00;    //planted format 4 header
		broken.bytes[435] = 0x04;

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};
		tt.numGlyphs = 99;

		Error err = Error_none();
		Bool ok = TrueType_init(&tt, sfnt, &err);

		Test_assert(t, "cmapSubtablePastTable", !ok && err.genericError == EGenericError_NotFound &&
			err.errorSubId == 7 && tt.numGlyphs == 0 && tt.sfnt.ptr == NULL
		);
	}

	//Format 4 glyph array past the end: idRangeOffset[0] (bytes 404..406) is set to 40, so the
	//glyph index for 'A' lands at subtable byte 444, past the 432-byte buffer. glyphId must
	//return 0. The planted 0x0041 at bytes 444..446 (past font.length, inside the array) makes
	//the mutant that drops the glyphAddr check observably return 1 instead.

	{
		TestFont broken = font;

		broken.bytes[405] = 0x28;    //idRangeOffset[0]: 0 -> 40
		broken.bytes[444] = 0x00;    //planted glyph index
		broken.bytes[445] = 0x41;

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};

		if(Test_assert(t, "f4GlyphArrayPastEndInit", TrueType_init(&tt, sfnt, NULL))) {

			Test_assert(t, "f4GlyphArrayPastEnd", TrueType_glyphId(&tt, 'A') == 0);

			TrueType_done(&tt);
		}
	}

	//Format 12 numGroups past the end: a format 12 cmap with numGroups (bytes 388..392) claiming
	//5 groups; only 24 bytes of group array fit before the kern table. glyphId(0x10000) must
	//return 0. The planted group at bytes 416..428 (past the cmap table, inside the array) has
	//start 0x20000, above the probe codepoint, so the mutant that drops the numGroups*12 check
	//walks its binary search onto the real group 1 and observably returns 3 instead.

	{
		TestFont f12;

		TestFont_build(&f12, false, true, true);

		f12.bytes[391] = 0x05;    //numGroups: 2 -> 5
		f12.bytes[416] = 0x00;    //planted group (0x20000, 0x20000, 3)
		f12.bytes[417] = 0x02;
		f12.bytes[418] = 0x00;
		f12.bytes[419] = 0x00;
		f12.bytes[420] = 0x00;
		f12.bytes[421] = 0x02;
		f12.bytes[422] = 0x00;
		f12.bytes[423] = 0x00;
		f12.bytes[424] = 0x00;
		f12.bytes[425] = 0x00;
		f12.bytes[426] = 0x00;
		f12.bytes[427] = 0x03;

		Buffer sfnt = Buffer_createRef(f12.bytes, f12.length);
		TrueType tt = {};

		if(Test_assert(t, "f12NumGroupsPastEndInit", TrueType_init(&tt, sfnt, NULL))) {

			Test_assert(t, "f12NumGroupsPastEnd", TrueType_glyphId(&tt, 0x10000) == 0);

			TrueType_done(&tt);
		}
	}

	//loca entry past glyf: loca[3] (bytes 246..248, stored as offset/2) is set to 100, so glyph
	//2 would end at byte 200, past the 96-byte glyf table. glyphBounds must refuse with
	//invalidParameter sub 4 and leave the outputs untouched.

	{
		TestFont broken = font;

		broken.bytes[247] = 0x64;    //loca[3]: 38 -> 100 (glyph offset 76 -> 200)

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};

		if(Test_assert(t, "locaEntryPastGlyfInit", TrueType_init(&tt, sfnt, NULL))) {

			I32 xMin = 7, yMin = 8, xMax = 9, yMax = 10;
			Error err = Error_none();

			Bool ok = TrueType_glyphBounds(&tt, 2, &xMin, &yMin, &xMax, &yMax, &err);

			Test_assert(t, "locaEntryPastGlyf", !ok &&
				err.genericError == EGenericError_InvalidParameter && err.errorSubId == 4 &&
				xMin == 7 && yMin == 8 && xMax == 9 && yMax == 10
			);

			TrueType_done(&tt);
		}
	}

	//Composite depth: a glyph that references itself must fail with invalidParameter sub 14
	//before the component budget can catch the cycle. The mutant that drops the depth check is
	//caught by the budget at sub 20, so the sub id assert kills it. The failed outline adds no
	//segments: the depth check fires before any component is expanded.

	{
		static const U8 selfComposite[18] = {
			0xFF, 0xFF,    //numberOfContours: negative marks a composite
			0, 0, 0, 0, 0, 0, 0, 0,    //xMin..yMax
			0x00, 0x03,    //flags: word args, xy values
			0x00, 0x02,    //glyphIndex: this glyph
			0x00, 0x00,    //dx
			0x00, 0x00     //dy
		};

		TestFontGlyph overrides[TEST_FONT_NUM_GLYPHS] = {};

		overrides[2].bytes = selfComposite;
		overrides[2].length = sizeof(selfComposite);

		TestFont broken = {};

		TestFont_buildEx(&broken, false, false, false, overrides, 0xFFFF);

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};

		if(Test_assert(t, "compositeDepthInit", TrueType_init(&tt, sfnt, NULL))) {

			RasterPath path = {};

			if(Test_assert(t, "compositeDepthPath", RasterPath_init(&path, t->alloc, NULL))) {

				Error err = Error_none();
				Bool ok = TrueType_outline(&tt, 2, &path, &err);

				Test_assert(t, "compositeDepth", !ok &&
					err.genericError == EGenericError_InvalidParameter && err.errorSubId == 14 &&
					path.segments.length == 0
				);

				RasterPath_done(&path, t->alloc);
			}

			TrueType_done(&tt);
		}
	}

	//Kern nPairs past the table: nPairs (bytes 418..420) claims 2 pairs but only 6 bytes of pair
	//array remain. kerning must return 0. The planted pair (1, 2, -77) at bytes 432..438 (past
	//font.length, inside the array) makes the mutant that drops the nPairs*6 check observably
	//return -77: its probe cursor keeps a fixed remaining of 6 and walks off the table.

	{
		TestFont broken = font;

		broken.bytes[419] = 0x02;    //nPairs: 1 -> 2
		broken.bytes[432] = 0x00;    //planted pair (1, 2, -77)
		broken.bytes[433] = 0x01;
		broken.bytes[434] = 0x00;
		broken.bytes[435] = 0x02;
		broken.bytes[436] = 0xFF;
		broken.bytes[437] = 0xB3;

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};

		if(Test_assert(t, "kernNPairsPastTableInit", TrueType_init(&tt, sfnt, NULL))) {

			Test_assert(t, "kernNPairsPastTable", TrueType_kerning(&tt, 1, 2) == 0);

			TrueType_done(&tt);
		}
	}

	//OTTO (CFF) sfnt: refused with invalidParameter sub 22 before any table lookup. The mutant
	//that drops the refusal accepts the header and inits a font that has no glyf table, so the
	//row fails on it.

	{
		TestFont broken = font;

		broken.bytes[0] = 'O';
		broken.bytes[1] = 'T';
		broken.bytes[2] = 'T';
		broken.bytes[3] = 'O';

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};
		tt.numGlyphs = 99;

		Error err = Error_none();
		Bool ok = TrueType_init(&tt, sfnt, &err);

		Test_assert(t, "ottoRefusal", !ok && err.genericError == EGenericError_InvalidParameter &&
			err.errorSubId == 22 && tt.numGlyphs == 0 && tt.sfnt.ptr == NULL
		);
	}

	//A font claiming 60000 glyphs: the 10-byte loca covers at most 5 entries, so init must
	//refuse with invalidParameter sub 2 (loca too small) rather than index out of bounds later.

	{
		TestFont broken = font;

		broken.bytes[236] = 0xEA;    //maxp numGlyphs: 4 -> 60000
		broken.bytes[237] = 0x60;

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		TrueType tt = {};
		tt.numGlyphs = 99;

		Error err = Error_none();
		Bool ok = TrueType_init(&tt, sfnt, &err);

		Test_assert(t, "inflatedNumGlyphs", !ok && err.genericError == EGenericError_InvalidParameter &&
			err.errorSubId == 2 && tt.numGlyphs == 0 && tt.sfnt.ptr == NULL
		);
	}

	//Success row: a valid font inits with e_rr = NULL and reports the builder's glyph count.

	{
		Buffer sfnt = Buffer_createRef(font.bytes, font.length);
		TrueType tt = {};

		Test_assert(t, "successNullError", TrueType_init(&tt, sfnt, NULL) &&
			tt.numGlyphs == TEST_FONT_NUM_GLYPHS
		);

		TrueType_done(&tt);
	}
}

extern "C" void Test_truetypeHostile2(Test *t) {

	Test_setModule(t, "TrueType/Hostile2");

	//Two contours ending at 4000 and 8000: every per-contour span is within the limit, but the
	//total point count (8001) exceeds the parser's working set. The flag stream repeats to cover
	//all points, so the bounds check has to happen on the total, before any flag is stored.

	static U8 manyPoints[80];

	manyPoints[0] = 0x00;
	manyPoints[1] = 0x02;             //numContours = 2
	manyPoints[10] = 0x0F;
	manyPoints[11] = 0xA0;                 //endPtsOfContours[0] = 4000
	manyPoints[12] = 0x1F;
	manyPoints[13] = 0x40;            //endPtsOfContours[1] = 8000

	U64 fill = 14;

	while(fill + 1 < sizeof(manyPoints)) {

		manyPoints[fill] = 0x09;         //on-curve with repeat
		manyPoints[fill + 1] = 250;        //251 flags per pair
		fill += 2;
	}

	TestFontGlyph overrides[TEST_FONT_NUM_GLYPHS] = {};

	overrides[2] = TestFontGlyph{ .bytes = manyPoints, .length = (U32) fill };

	TestFont font;

	TestFont_buildEx(&font, false, false, false, overrides, 0xFFFF);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	TrueType tt = {};

	if(!Test_assert(t, "init", TrueType_init(&tt, sfnt, NULL)))
		return;

	RasterPath path = {};

	if(Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL))) {

		Test_assert(t, "manyPointsRejected", !TrueType_outline(&tt, 2, &path, NULL));
		RasterPath_done(&path, t->alloc);
	}

	TrueType_done(&tt);

	//A composite listing 300 components of glyph 1: without a component budget the outline is
	//900 segments of pure padding, and recursive references make such counts exponential.

	static U8 manyComp[10 + 300 * 8];

	manyComp[0] = 0xFF;
	manyComp[1] = 0xFF;         //numContours = -1, composite

	for(U32 comp = 0; comp < 300; ++comp) {

		const U64 at = 10 + comp * 8;

		//Flags are a big-endian U16: high byte first. 0x0023 = MORE_COMPONENTS | ARGS_ARE_XY_VALUES
		//| ARG_1_AND_2_ARE_WORDS, so each component is a translated copy of glyph 1 and the
		//component budget (256) is what must stop the list, not a point-attach refusal.
		manyComp[at] = 0x00;
		manyComp[at + 1] = (U8) ((comp + 1 < 300 ? 0x0020 : 0x0000) | 0x0003);
		manyComp[at + 2] = 0x00;
		manyComp[at + 3] = 0x01;            //glyph 1
		manyComp[at + 4] = 0x00;
		manyComp[at + 5] = 0x0A;            //dx = 10
		manyComp[at + 6] = 0x00;
		manyComp[at + 7] = 0x00;            //dy = 0
	}

	overrides[2] = TestFontGlyph{ .bytes = NULL, .length = 0 };
	overrides[3] = TestFontGlyph{ .bytes = manyComp, .length = sizeof(manyComp) };

	TestFont_buildEx(&font, false, false, false, overrides, 0xFFFF);

	sfnt = Buffer_createRef(font.bytes, font.length);

	if(!Test_assert(t, "init2", TrueType_init(&tt, sfnt, NULL)))
		return;

	if(Test_assert(t, "pathInit2", RasterPath_init(&path, t->alloc, NULL))) {

		Test_assert(t, "componentBudget", !TrueType_outline(&tt, 3, &path, NULL));
		RasterPath_done(&path, t->alloc);
	}

	TrueType_done(&tt);

	//Point-based component attachment (ARGS_ARE_XY_VALUES clear): unsupported, and silently
	//placing the component unshifted is a wrong glyph, so it must be an error.

	static const U8 pointAttach[18] = {

		0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0,         //header
		0x00, 0x01,                                       //flags: WORDS args, NOT xy values
		0x00, 0x01,                                       //glyph 1
		0x00, 0x00, 0x00, 0x00                            //point numbers 0 and 0
	};

	overrides[3] = TestFontGlyph{ .bytes = pointAttach, .length = sizeof(pointAttach) };

	TestFont_buildEx(&font, false, false, false, overrides, 0xFFFF);

	sfnt = Buffer_createRef(font.bytes, font.length);

	if(!Test_assert(t, "init3", TrueType_init(&tt, sfnt, NULL)))
		return;

	if(Test_assert(t, "pathInit3", RasterPath_init(&path, t->alloc, NULL))) {

		Test_assert(t, "pointAttachRefused", !TrueType_outline(&tt, 3, &path, NULL));
		RasterPath_done(&path, t->alloc);
	}

	TrueType_done(&tt);

	//cmap format 12: a group whose computed glyph id exceeds the font's glyph count must map to
	//.notdef (0), not wrap to a small id. In the format 12 font the U+10000 group's startGlyph is
	//at bytes 396..400; setting it to 0xFFFF makes glyphId(0x10000) compute 0xFFFF, which is past
	//the last glyph, so it must return 0.

	{
		TestFont wrap;

		TestFont_build(&wrap, false, true, false);

		wrap.bytes[398] = 0xFF;    //group 1 startGlyph: 3 -> 0xFFFF
		wrap.bytes[399] = 0xFF;

		TrueType wtt = {};

		if(Test_assert(t, "f12WrapInit", TrueType_init(&wtt, Buffer_createRef(wrap.bytes, wrap.length), NULL))) {

			Test_assert(t, "f12WrapToNotdef", TrueType_glyphId(&wtt, 0x10000) == 0);
			TrueType_done(&wtt);
		}
	}

	//cmap format 4: idDelta is added with wrap-around; a result past the last glyph must map to
	//.notdef as well. In the format 4 font the first idDelta (0xFFC0 for 'A'..'C') is at bytes
	//384..386; setting it to 0x0100 makes 'A' map to 0x0141, which is past the last glyph.

	{
		TestFont wrap;

		TestFont_build(&wrap, false, false, false);

		wrap.bytes[384] = 0x01;    //idDelta[0]: 0xFFC0 -> 0x0100
		wrap.bytes[385] = 0x00;

		TrueType wtt = {};

		if(Test_assert(t, "f4WrapInit", TrueType_init(&wtt, Buffer_createRef(wrap.bytes, wrap.length), NULL))) {

			Test_assert(t, "f4WrapToNotdef", TrueType_glyphId(&wtt, 'A') == 0);
			TrueType_done(&wtt);
		}
	}

	//A kern subtable whose coverage high byte names format 1 is not format 0 and must be skipped.

	TestFont fmt1;

	TestFont_buildEx(&fmt1, false, false, true, NULL, 0x0100);

	TrueType ktt = {};

	if(Test_assert(t, "initFmt1", TrueType_init(&ktt, Buffer_createRef(fmt1.bytes, fmt1.length), NULL))) {

		Test_assert(t, "kernFormat1Skipped", TrueType_kerning(&ktt, 1, 2) == 0);
		TrueType_done(&ktt);
	}
}

extern "C" void Test_truetypeOffCurve(Test *t) {

	Test_setModule(t, "TrueType/OffCurve");

	//A contour of only off-curve points: four control points at the corners of a square. The
	//contour starts at the midpoint of its last and first points and must then visit point 0
	//first, so the quads come out in ring order.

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
	TrueType tt = {};

	if(!Test_assert(t, "init", TrueType_init(&tt, sfnt, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL))) {

		TrueType_done(&tt);
		return;
	}

	if(Test_assert(t, "outline", TrueType_outline(&tt, 2, &path, NULL))) {

		//Points: (512,0), (512,512), (0,512), (0,0), all off-curve. Start (256,0); quads to
		//(512,256), (256,512), (0,256), (256,0) with the corners as controls.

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

		RasterPath scaled = {};

		if(Test_assert(t, "scaledInit", RasterPath_init(&scaled, t->alloc, NULL))) {

			for(U64 i = 0; i < path.segments.length; ++i) {

				const RasterSegment *seg = &path.segments.ptr[i];

				if(i == 0)
					RasterPath_moveTo(&scaled, seg->x0 << 10, seg->y0 << 10);

				RasterPath_quadTo(&scaled, seg->cx << 10, seg->cy << 10, seg->x1 << 10, seg->y1 << 10);
			}

			Buffer cov = {};

			Bool rendered = Buffer_createZeroBits(16 * 16 * 8, t->alloc, &cov, NULL) &&
				Raster_render(&scaled, 16, 16, cov.ptrNonConst, t->alloc, NULL);

			if(Test_assert(t, "render", rendered && cov.ptrNonConst != NULL)) {

				//The off-curve contour is the four-quad approximation of a circle inscribed in the
				//512x512 em square: it passes through the four edge midpoints and uses the square's
				//corners as control points, so it stays inside that square. Scaled by 1024 it spans
				//8x8 px; with row 0 at the top (ey = 15 - row) the disc lands in the bottom-left 8x8
				//of the 16x16 bitmap. The exact partial values on the curve depend on the quadratic
				//coverage integration, so only the structure that follows is pinned by hand, derived
				//from the quad geometry rather than read back from the renderer:
				//- rows 0-7 and cols 8-15 lie outside the disc: zero. The disc reaches y = 8 px only
				//  at its single top midpoint, so the ey = 8 pixel (row 7) has zero area too.
				//- the interior (rows 9-14, cols 1-6) is fully covered: 255.
				//- the top/bottom edges (rows 8 and 15, cols 1-6) and left/right edges (cols 0 and 7,
				//  rows 9-14) are clipped by the curve: non-zero but below 255.
				//- the four bounding-box corners (rows 8/15 with cols 0/7) are outside: zero.

				const U8 *c = cov.ptrNonConst;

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

			Buffer_free(&cov, t->alloc);
			RasterPath_done(&scaled, t->alloc);
		}
	}

	RasterPath_done(&path, t->alloc);
	TrueType_done(&tt);
}

//Glyph render: the test font's quad square at 16 px, pinned by hand-derived rows (no golden table).

extern "C" void Test_truetypeGlyphGolden(Test *t) {

	Test_setModule(t, "TrueType/GlyphGolden");

	TestFont font;

	TestFont_build(&font, false, false, true);

	Buffer sfnt = Buffer_createRef(font.bytes, font.length);
	TrueType tt = {};

	if(!Test_assert(t, "init", TrueType_init(&tt, sfnt, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL))) {

		TrueType_done(&tt);
		return;
	}

	if(!Test_assert(t, "outline", TrueType_outline(&tt, 2, &path, NULL))) {

		RasterPath_done(&path, t->alloc);
		TrueType_done(&tt);
		return;
	}

	//Scale font units to 16 px: px = units * 16 / 1024 = units / 64, and raster units are px * 65536,
	//so raster = units * 1024 = units << 10. The glyph is shifted 2 px right and 3 px up so it sits
	//inside the bitmap instead of on its left and bottom edges.

	const I32 offX = 2 << RASTER_BITS;
	const I32 offY = 3 << RASTER_BITS;

	RasterPath scaled = {};

	if(!Test_assert(t, "scaledInit", RasterPath_init(&scaled, t->alloc, NULL))) {

		RasterPath_done(&path, t->alloc);
		TrueType_done(&tt);
		return;
	}

	//Rebuild as one contour: move only where the next segment does not continue the pen.

	for(U64 i = 0; i < path.segments.length; ++i) {

		const RasterSegment *seg = &path.segments.ptr[i];
		const Bool moved = i == 0 || seg->x0 != path.segments.ptr[i - 1].x1 ||
			seg->y0 != path.segments.ptr[i - 1].y1;

		if(moved)
			RasterPath_moveTo(&scaled, (seg->x0 << 10) + offX, (seg->y0 << 10) + offY);

		if(seg->isQuad)
			RasterPath_quadTo(&scaled, (seg->cx << 10) + offX, (seg->cy << 10) + offY,
				(seg->x1 << 10) + offX, (seg->y1 << 10) + offY
			);
		else
			RasterPath_lineTo(&scaled, (seg->x1 << 10) + offX, (seg->y1 << 10) + offY);
	}

	RasterPath_close(&scaled);

	Buffer cov = {};

	Bool rendered = Buffer_createZeroBits(16 * 16 * 8, t->alloc, &cov, NULL) &&
		Raster_render(&scaled, 16, 16, cov.ptrNonConst, t->alloc, NULL);

	if(Test_assert(t, "render", rendered && cov.ptrNonConst != NULL)) {

		//The glyph is the test font's quad square: a 512x512 square whose top edge is a quadratic
		//bulge peaking one pixel higher at the middle. Scaled by 1024 and shifted (2, 3) px it spans
		//x in [2, 10] and y in [3, 12] px. With row 0 at the top the body fills rows 5-12, the bulge
		//clips row 4, and rows 0-3 and 13-15 are untouched. Because the control point makes x linear
		//in t, the bulge's top edge is exactly the parabola y(x) = 11 + (x - 2)(10 - x) / 16, so row
		//4's coverage is 255 times the integral of (y(x) - 11) across each pixel column, which hands
		//out 58, 154, 218, 250 and, by symmetry, 250, 218, 154, 58. Everything below is pinned by
		//that geometry rather than read back from the renderer.

		const U8 *c = cov.ptrNonConst;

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

	Buffer_free(&cov, t->alloc);
	RasterPath_done(&scaled, t->alloc);
	RasterPath_done(&path, t->alloc);
	TrueType_done(&tt);
}
