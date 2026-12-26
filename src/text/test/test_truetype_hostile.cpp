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

//text/test/test_truetype_hostile.cpp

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

static Bool TestFont_checkKern(
	Test *t,
	const TestFont &font,
	const U8 *bytes,
	U32 length,
	U16 patchLength,
	I32 expected
) {
	const U64 kernDir = 12 + 7 * 16;

	if(font.length < kernDir + 16 || font.length > sizeof(font.bytes) || length < 8)
		return false;

	const U32 kernOffset = ((U32) font.bytes[kernDir + 8] << 24) | ((U32) font.bytes[kernDir + 9] << 16) |
		((U32) font.bytes[kernDir + 10] << 8) | font.bytes[kernDir + 11];

	if(kernOffset < kernDir + 16 || kernOffset > font.length || length > sizeof(font.bytes) - kernOffset)
		return false;

	oxc::Buffer sfnt(*t->alloc);

	if(!sfnt.createUninitializedBytes(kernOffset + length, &t->err))
		return false;

	U8 *data = sfnt.handle().ptrNonConst;

	Buffer_memcpy(Buffer_createRef(data, kernOffset), Buffer_createRefConst(font.bytes, kernOffset));
	Buffer_memcpy(Buffer_createRef(data + kernOffset, length), Buffer_createRefConst(bytes, length));

	data[kernDir + 12] = 0;
	data[kernDir + 13] = 0;
	data[kernDir + 14] = (U8) (length >> 8);
	data[kernDir + 15] = (U8) length;

	if(patchLength != 0) {
		data[kernOffset + 6] = (U8) (patchLength >> 8);
		data[kernOffset + 7] = (U8) patchLength;
	}

	Font tt;

	if(!tt.init(sfnt.handle(), &t->err))
		return false;

	const I32 kern = tt.kerning(1, 2);
	return kern == expected;
}

//Hostile fonts: one named row per bounds check the parser must make, asserting the error kind,
// sub id, and untouched outputs for each corrupted field.

extern "C" void Test_truetypeHostile(Test *t) {

	Test_setModule(t, "TrueType/Hostile");

	TestFont font;

	TestFont_build(&font, false, false, true);

	const struct InitCase {
		const C8 *name;
		U16 offset;
		U8 bytes[4];
		U8 count;
		EGenericError error;
		U8 param, sub;
	} rows[] = {
		{ "tableRecordPastEnd", 22, { 0x01, 0x9C }, 2, EGenericError_NotFound, 0, 0 },
		{ "cmapSubtablePastTable", 375, { 0x46 }, 1, EGenericError_NotFound, 0, 7 },
		{ "ottoRefusal", 0, { 'O', 'T', 'T', 'O' }, 4, EGenericError_InvalidParameter, 1, 22 },
		{ "inflatedNumGlyphs", 236, { 0xEA, 0x60 }, 2, EGenericError_InvalidParameter, 3, 2 }
	};

	for(const InitCase &row : rows) {

		TestFont broken = font;
		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);

		Buffer_memcpy(Buffer_createRef(broken.bytes + row.offset, row.count), Buffer_createRefConst(row.bytes, row.count));

		//A format 4 header outside the cmap must still be rejected.

		if(row.offset == 375) {
			broken.bytes[434] = 0;
			broken.bytes[435] = 4;
		}

		//Only the C entry lets us seed the output field before a failed init.

		TrueType tt{};
		Error err = Error_none();

		tt.numGlyphs = 99;
		Test_assert(t, row.name, !TrueType_init(&tt, sfnt, &err) && err.genericError == row.error &&
			err.paramId == row.param && err.errorSubId == row.sub && !tt.numGlyphs && !tt.sfnt.ptr
		);

		TrueType_done(&tt);
	}

	//Format 4 glyph array past the end: idRangeOffset[0] is set so the glyph index for 'A' lands
	// past the buffer, and glyphId must return 0.

	{
		TestFont broken = font;

		broken.bytes[405] = 0x28;    //idRangeOffset[0]: 0 -> 40
		broken.bytes[444] = 0x00;    //planted glyph index
		broken.bytes[445] = 0x41;

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		Font tt;

		if(Test_assert(t, "f4GlyphArrayPastEndInit", tt.init(sfnt, NULL)))
			Test_assert(t, "f4GlyphArrayPastEnd", tt.glyphId('A') == 0);
	}

	//Format 12 numGroups past the end: numGroups claims more groups than fit before the kern
	// table, and glyphId(0x10000) must return 0.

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
		Font tt;

		if(Test_assert(t, "f12NumGroupsPastEndInit", tt.init(sfnt, NULL)))
			Test_assert(t, "f12NumGroupsPastEnd", tt.glyphId(0x10000) == 0);
	}

	//loca entry past glyf: loca[3] is set so glyph 2 would end past the glyf table, and
	// glyphBounds must refuse with invalidParameter sub 4 and leave the outputs untouched.

	{
		TestFont broken = font;

		broken.bytes[247] = 0x64;    //loca[3]: 38 -> 100 (glyph offset 76 -> 200)

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		Font tt;

		if(Test_assert(t, "locaEntryPastGlyfInit", tt.init(sfnt, NULL))) {

			I32 xMin = 7, yMin = 8, xMax = 9, yMax = 10;
			Error err = Error_none();

			Bool ok = tt.glyphBounds(2, &xMin, &yMin, &xMax, &yMax, &err);

			Test_assert(t, "locaEntryPastGlyf", !ok &&
				err.genericError == EGenericError_InvalidParameter && err.errorSubId == 4 &&
				xMin == 7 && yMin == 8 && xMax == 9 && yMax == 10
			);
		}
	}

	//Composite depth: a glyph that references itself must fail with invalidParameter sub 14
	// before the component budget can catch the cycle.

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
		Font tt;

		if(Test_assert(t, "compositeDepthInit", tt.init(sfnt, NULL))) {

			RasterPath path = {};

			if(Test_assert(t, "compositeDepthPath", RasterPath_init(&path, t->alloc, NULL))) {

				Error err = Error_none();
				Bool ok = tt.outline(2, &path, &err);

				Test_assert(t, "compositeDepth", !ok &&
					err.genericError == EGenericError_InvalidParameter && err.errorSubId == 14 &&
					path.segments.length == 0
				);

				RasterPath_done(&path, t->alloc);
			}
		}
	}

	//A composite with negative ARGS_ARE_XY_VALUES offsets: the translation must keep its sign.

	{

		static const U8 negativeComposite[20] = {
			0xFF, 0xFF,    //numberOfContours: composite
			0xFF, 0x9C, 0xFF, 0x38, 0x00, 0x9C, 0x00, 0x38,    //bounds
			0x00, 0x0B,    //flags: word args, xy values, scale
			0x00, 0x01,    //glyphIndex: glyph 1
			0xFF, 0x9C,    //dx = -100
			0xFF, 0x38,    //dy = -200
			0x20, 0x00     //scale 0.5
		};

		TestFontGlyph overrides[TEST_FONT_NUM_GLYPHS] = {};

		overrides[3].bytes = negativeComposite;
		overrides[3].length = sizeof(negativeComposite);

		TestFont broken = {};

		TestFont_buildEx(&broken, false, false, false, overrides, 0xFFFF);

		Buffer sfnt = Buffer_createRef(broken.bytes, broken.length);
		Font tt;

		if(Test_assert(t, "negativeCompositeInit", tt.init(sfnt, NULL))) {

			RasterPath path = {};

			if(Test_assert(t, "negativeCompositePath", RasterPath_init(&path, t->alloc, NULL))) {

				Bool ok = tt.outline(3, &path, NULL) && path.segments.length == 3 &&
					path.segments.ptr[0].x0 == -100 && path.segments.ptr[0].y0 == -200 &&
					path.segments.ptr[0].x1 == 156 && path.segments.ptr[0].y1 == -200 &&
					path.segments.ptr[1].x1 == -100 && path.segments.ptr[1].y1 == 56
				;

				Test_assert(t, "negativeCompositeOffset", ok);

				RasterPath_done(&path, t->alloc);
			}
		}
	}

	//Kern nPairs past the table: nPairs claims more pairs than the pair array holds, and kerning
	// must return 0.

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
		Font tt;

		if(Test_assert(t, "kernNPairsPastTableInit", tt.init(sfnt, NULL)))
			Test_assert(t, "kernNPairsPastTable", tt.kerning(1, 2) == 0);
	}

	//Kern subtable navigation and malformed lengths, one row per behaviour.

	static const U8 kernAfterVertical[38] = {
		0x00, 0x00, 0x00, 0x02,    //version, nTables: 2
		0x00, 0x00, 0x00, 0x0E, 0x00, 0x00,    //first: version, length 14, coverage 0 (vertical)
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00,    //first: nPairs 0, searchRange, entrySelector
		0x00, 0x00,    //first: rangeShift
		0x00, 0x00, 0x00, 0x14, 0x00, 0x01,    //second: version, length 20, coverage 1
		0x00, 0x01, 0x00, 0x06, 0x00, 0x00,    //second: nPairs 1, searchRange 6, entrySelector
		0x00, 0x00,    //second: rangeShift
		0x00, 0x01, 0x00, 0x02, 0xFF, 0xCE    //pair (1, 2) = -50
	};

	static const U8 kernShortSkipped[30] = {
		0x00, 0x00, 0x00, 0x02,    //version, nTables: 2
		0x00, 0x00, 0x00, 0x06, 0x01, 0x01,    //first: version, length 6, coverage 0x0101
		0x00, 0x00, 0x00, 0x14, 0x00, 0x01,    //second: version, length 20, coverage 1
		0x00, 0x01, 0x00, 0x06, 0x00, 0x00,    //second: nPairs 1, searchRange 6, entrySelector
		0x00, 0x00,    //second: rangeShift
		0x00, 0x01, 0x00, 0x02, 0xFF, 0xCE    //pair (1, 2) = -50
	};

	static const U8 kernCrossesSubtable[24] = {
		0x00, 0x00, 0x00, 0x01,    //version, nTables: 1
		0x00, 0x00, 0x00, 0x0E, 0x00, 0x01,    //version, length 14, coverage 1
		0x00, 0x01, 0x00, 0x06, 0x00, 0x00,    //nPairs 1, searchRange 6, entrySelector
		0x00, 0x00,    //rangeShift: the declared subtable ends here, at 14 bytes
		0x00, 0x01, 0x00, 0x02, 0xFF, 0xCE    //pair (1, 2) = -50
	};

	Test_assert(t, "kernAfterVertical", TestFont_checkKern(t, font, kernAfterVertical, sizeof(kernAfterVertical), 0, -50));
	Test_assert(t, "kernShortSkipped", TestFont_checkKern(t, font, kernShortSkipped, sizeof(kernShortSkipped), 0, -50));

	auto checkLength = [&](U16 length) {
		return TestFont_checkKern(t, font, kernCrossesSubtable, sizeof(kernCrossesSubtable), length, 0);
	};

	Test_assert(t, "kernCrossesSubtable", checkLength(14));
	Test_assert(t, "kernBelowHeader", checkLength(5));
	Test_assert(t, "kernPastTable", checkLength(21));
	Test_assert(t, "kernNoPairRoom", checkLength(13));

	//Success row: a valid font inits with e_rr = NULL and reports the builder's glyph count.

	{
		Buffer sfnt = Buffer_createRef(font.bytes, font.length);
		Font tt;

		Test_assert(t, "successNullError", tt.init(sfnt, NULL) &&
			tt.raw().numGlyphs == TEST_FONT_NUM_GLYPHS
		);
	}
}

extern "C" void Test_truetypeHostile2(Test *t) {

	Test_setModule(t, "TrueType/Hostile2");

	//Two contours whose per-contour spans fit but whose total point count exceeds the parser's
	// working set: the total must be rejected even though no single contour is over the limit.

	U8 manyPoints[80] = {};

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
	Font tt;

	if(!Test_assert(t, "init", tt.init(sfnt, NULL)))
		return;

	RasterPath path = {};

	if(Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL))) {
		Error err = Error_none();

		Test_assert(t, "manyPointsRejected", !tt.outline(2, &path, &err) &&
			err.genericError == EGenericError_InvalidParameter && err.paramId == 0 && err.errorSubId == 24
		);

		RasterPath_done(&path, t->alloc);
	}

	//A composite listing 300 components of glyph 1: without a component budget the outline is
	// 900 segments of pure padding, and recursive references make such counts exponential.

	U8 manyComp[10 + 300 * 8] = {};

	manyComp[0] = 0xFF;
	manyComp[1] = 0xFF;         //numContours = -1, composite

	for(U32 comp = 0; comp < 300; ++comp) {

		const U64 at = 10 + comp * 8;

		//Each component is a translated copy of glyph 1; the component budget (256) is what must
		// stop the list, not a point-attach refusal.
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

	if(!Test_assert(t, "init2", tt.init(sfnt, NULL)))
		return;

	if(Test_assert(t, "pathInit2", RasterPath_init(&path, t->alloc, NULL))) {
		Test_assert(t, "componentBudget", !tt.outline(3, &path, NULL));
		RasterPath_done(&path, t->alloc);
	}

	//Point-based component attachment (ARGS_ARE_XY_VALUES clear): unsupported, and silently
	// placing the component unshifted is a wrong glyph, so it must be an error.

	static const U8 pointAttach[18] = {

		0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0,         //header
		0x00, 0x01,                                       //flags: WORDS args, NOT xy values
		0x00, 0x01,                                       //glyph 1
		0x00, 0x00, 0x00, 0x00                            //point numbers 0 and 0
	};

	overrides[3] = TestFontGlyph{ .bytes = pointAttach, .length = sizeof(pointAttach) };

	TestFont_buildEx(&font, false, false, false, overrides, 0xFFFF);

	sfnt = Buffer_createRef(font.bytes, font.length);

	if(!Test_assert(t, "init3", tt.init(sfnt, NULL)))
		return;

	if(Test_assert(t, "pathInit3", RasterPath_init(&path, t->alloc, NULL))) {
		Test_assert(t, "pointAttachRefused", !tt.outline(3, &path, NULL));
		RasterPath_done(&path, t->alloc);
	}

	//cmap format 12: a group whose computed glyph id exceeds the font's glyph count must map to
	// .notdef (0), not wrap to a small id.

	{
		TestFont wrap;

		TestFont_build(&wrap, false, true, false);

		wrap.bytes[398] = 0xFF;    //group 1 startGlyph: 3 -> 0xFFFF
		wrap.bytes[399] = 0xFF;

		Font wtt;

		if(Test_assert(t, "f12WrapInit", wtt.init(Buffer_createRef(wrap.bytes, wrap.length), NULL)))
			Test_assert(t, "f12WrapToNotdef", wtt.glyphId(0x10000) == 0);
	}

	//cmap format 4: idDelta is added with wrap-around; a result past the last glyph must map to
	// .notdef as well.

	{
		TestFont wrap;

		TestFont_build(&wrap, false, false, false);

		wrap.bytes[384] = 0x01;    //idDelta[0]: 0xFFC0 -> 0x0100
		wrap.bytes[385] = 0x00;

		Font wtt;

		if(Test_assert(t, "f4WrapInit", wtt.init(Buffer_createRef(wrap.bytes, wrap.length), NULL)))
			Test_assert(t, "f4WrapToNotdef", wtt.glyphId('A') == 0);
	}

	//A kern subtable whose coverage high byte names format 1 is not format 0 and must be skipped.

	TestFont fmt1;

	TestFont_buildEx(&fmt1, false, false, true, NULL, 0x0100);

	Font ktt;

	if(Test_assert(t, "initFmt1", ktt.init(Buffer_createRef(fmt1.bytes, fmt1.length), NULL)))
		Test_assert(t, "kernFormat1Skipped", ktt.kerning(1, 2) == 0);
}
