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

//text/test/test_font.cpp

//Wrapper include before the namespace block (the C++ test file rule): c8.hpp brings the system
//headers in at global scope and the basic types into oxc::c, the way the truetype/raster
//wrappers do in the sibling test TUs.

#include "types/base/c8.hpp"

#include <string.h>

//The builder and its helpers live in oxc::c, the namespace the sibling test TUs see test_font.h
//in: TestFont and the extern "C" builders are one declaration everywhere.

namespace oxc { namespace c {

	#include "test_font.h"

static void Tf_put8(TestFont *f, U8 v) {
	f->bytes[f->length++] = v;
}

static void Tf_put16(TestFont *f, U16 v) {
	Tf_put8(f, (U8) (v >> 8));
	Tf_put8(f, (U8) (v & 0xFF));
}

static void Tf_put32(TestFont *f, U32 v) {
	Tf_put16(f, (U16) (v >> 16));
	Tf_put16(f, (U16) (v & 0xFFFF));
}

static void Tf_putTag(TestFont *f, const C8 *tag) {

	for(U32 i = 0; i < 4; ++i)
		Tf_put8(f, (U8) tag[i]);
}

static void Tf_pad4(TestFont *f) {

	while(f->length & 3)
		Tf_put8(f, 0);
}

//Table body writers: each returns its length, writing into a scratch region appended later.

static U32 Tf_headBody(TestFont *f, Bool longLoca) {

	Tf_put32(f, 0x00010000);    //version
	Tf_put32(f, 0x00010000);    //fontRevision
	Tf_put32(f, 0);             //checkSumAdjustment
	Tf_put32(f, 0x5F0F3CF5);    //magicNumber
	Tf_put16(f, 0);             //flags
	Tf_put16(f, TEST_FONT_UNITS_PER_EM);

	for(U32 i = 0; i < 2; ++i) {

		Tf_put32(f, 0);    //created high/low
		Tf_put32(f, 0);    //modified high/low
	}

	Tf_put16(f, 0);    //xMin
	Tf_put16(f, 0);    //yMin
	Tf_put16(f, 1024);    //xMax
	Tf_put16(f, 1024);    //yMax
	Tf_put16(f, 0);    //macStyle
	Tf_put16(f, 6);    //lowestRecPPEM
	Tf_put16(f, 0);    //fontDirectionHint
	Tf_put16(f, longLoca ? 1 : 0);    //indexToLocFormat
	Tf_put16(f, 0);    //glyphDataFormat

	return 54;
}

static U32 Tf_hheaBody(TestFont *f) {

	Tf_put32(f, 0x00010000);    //version
	Tf_put16(f, 800);           //ascender
	Tf_put16(f, (U16) -200);    //descender
	Tf_put16(f, 0);             //lineGap
	Tf_put16(f, 1024);          //advanceWidthMax
	Tf_put16(f, 0);             //minLeftSideBearing
	Tf_put16(f, 0);             //minRightSideBearing
	Tf_put16(f, 1024);          //xMaxExtent
	Tf_put16(f, 1);             //caretSlopeRise
	Tf_put16(f, 0);             //caretSlopeRun

	for(U32 i = 0; i < 4; ++i)
		Tf_put16(f, 0);    //caretOffset + reserved

	Tf_put16(f, 0);    //reserved
	Tf_put16(f, 0);    //metricDataFormat
	Tf_put16(f, 3);    //numberOfHMetrics

	return 36;
}

static U32 Tf_maxpBody(TestFont *f) {

	Tf_put32(f, 0x00010000);
	Tf_put16(f, TEST_FONT_NUM_GLYPHS);

	return 6;
}

//Glyph 1: triangle (0,0) (512,0) (0,512), all on curve, counter clockwise.
static U32 Tf_glyphTriangle(TestFont *f) {

	Tf_put16(f, 1);        //numberOfContours
	Tf_put16(f, 0);        //xMin
	Tf_put16(f, 0);        //yMin
	Tf_put16(f, 512);      //xMax
	Tf_put16(f, 512);      //yMax
	Tf_put16(f, 2);        //endPtsOfContours[0]
	Tf_put8(f, 0x01);      //on curve
	Tf_put8(f, 0x01);
	Tf_put8(f, 0x01);
	Tf_put16(f, 0);        //x deltas: 0, 512, -512
	Tf_put16(f, 512);
	Tf_put16(f, (U16) -512);
	Tf_put16(f, 0);        //y deltas: 0, 0, 512
	Tf_put16(f, 0);
	Tf_put16(f, 512);
	Tf_put16(f, 0);        //instructionLength

	return 30;
}

//Glyph 2: square with the top-right corner rounded by a quadratic: points
//(0,0) on, (0,512) on, (256,640) off, (512,512) on, (512,0) on.
static U32 Tf_glyphQuadSquare(TestFont *f) {

	Tf_put16(f, 1);
	Tf_put16(f, 0);        //xMin
	Tf_put16(f, 0);        //yMin
	Tf_put16(f, 512);      //xMax
	Tf_put16(f, 640);      //yMax (control point extent)
	Tf_put16(f, 4);        //endPtsOfContours[0]
	Tf_put8(f, 0x01);
	Tf_put8(f, 0x01);
	Tf_put8(f, 0x00);      //off curve
	Tf_put8(f, 0x01);
	Tf_put8(f, 0x01);
	Tf_put16(f, 0);        //x deltas: 0, 0, 256, 256, 0
	Tf_put16(f, 0);
	Tf_put16(f, 256);
	Tf_put16(f, 256);
	Tf_put16(f, 0);
	Tf_put16(f, 0);        //y deltas: 0, 512, 128, -128, -512
	Tf_put16(f, 512);
	Tf_put16(f, 128);
	Tf_put16(f, (U16) -128);
	Tf_put16(f, (U16) -512);
	Tf_put16(f, 0);        //instructionLength

	return 44;
}

//Glyph 3: composite of glyph 1 at half scale, translated (100, 200).
static U32 Tf_glyphComposite(TestFont *f) {

	Tf_put16(f, (U16) -1);    //numberOfContours: composite
	Tf_put16(f, 0);        //xMin
	Tf_put16(f, 0);        //yMin
	Tf_put16(f, 356);      //xMax = 512/2 + 100
	Tf_put16(f, 456);      //yMax = 512/2 + 200
	Tf_put16(f, 0x0001 | 0x0002 | 0x0008);    //words, xy values, one scale
	Tf_put16(f, 1);        //glyphIndex
	Tf_put16(f, 100);      //dx
	Tf_put16(f, 200);      //dy
	Tf_put16(f, 0x2000);   //scale 0.5 in F2Dot14

	return 20;
}

static U32 Tf_cmapBody4(TestFont *f) {

	Tf_put16(f, 0);        //version
	Tf_put16(f, 1);        //numTables
	Tf_put16(f, 3);        //platform 3
	Tf_put16(f, 1);        //encoding 1 (Unicode BMP)
	Tf_put32(f, 12);       //subtable offset

	Tf_put16(f, 4);        //format
	Tf_put16(f, 32);       //length
	Tf_put16(f, 0);        //language
	Tf_put16(f, 4);        //segCountX2 (2 segments)
	Tf_put16(f, 4);        //searchRange
	Tf_put16(f, 1);        //entrySelector
	Tf_put16(f, 0);        //rangeShift
	Tf_put16(f, 0x0043);   //endCode[0]
	Tf_put16(f, 0xFFFF);   //endCode[1]
	Tf_put16(f, 0);        //reservedPad
	Tf_put16(f, 0x0041);   //startCode[0]
	Tf_put16(f, 0xFFFF);   //startCode[1]
	Tf_put16(f, (U16) (I16) (1 - 0x41));    //idDelta[0]: 'A' -> 1
	Tf_put16(f, 1);        //idDelta[1]
	Tf_put16(f, 0);        //idRangeOffset[0]
	Tf_put16(f, 0);        //idRangeOffset[1]

	return 56;
}

static U32 Tf_cmapBody12(TestFont *f) {

	Tf_put16(f, 0);        //version
	Tf_put16(f, 1);        //numTables
	Tf_put16(f, 0);        //platform 0 (Unicode)
	Tf_put16(f, 4);        //encoding 4
	Tf_put32(f, 12);       //subtable offset

	Tf_put16(f, 12);       //format
	Tf_put16(f, 0);        //reserved
	Tf_put32(f, 40);    //length
	Tf_put32(f, 0);        //language
	Tf_put32(f, 2);        //numGroups
	Tf_put32(f, 0x0041);   //startChar[0]
	Tf_put32(f, 0x0043);   //endChar[0]
	Tf_put32(f, 1);        //startGlyph[0]
	Tf_put32(f, 0x10000);  //startChar[1]
	Tf_put32(f, 0x10000);  //endChar[1]
	Tf_put32(f, 3);        //startGlyph[1]

	return 72;
}

static U32 Tf_kernBody(TestFont *f, U16 coverage) {

	Tf_put16(f, 0);        //version
	Tf_put16(f, 1);        //nTables
	Tf_put16(f, 0);        //subtable version
	Tf_put16(f, 20);       //subtable length
	Tf_put16(f, coverage);    //coverage: format in the high byte, flags in the low byte
	Tf_put16(f, 1);        //nPairs
	Tf_put16(f, 6);        //searchRange
	Tf_put16(f, 0);        //entrySelector
	Tf_put16(f, 0);        //rangeShift
	Tf_put16(f, 1);        //left
	Tf_put16(f, 2);        //right
	Tf_put16(f, (U16) (I16) (-50));    //value

	return 28;
}

void TestFont_build(TestFont *font, Bool longLoca, Bool cmapFormat12, Bool withKern) {

	TestFont_buildEx(font, longLoca, cmapFormat12, withKern, NULL, 0xFFFF);
}

void TestFont_buildEx(TestFont *font, Bool longLoca, Bool cmapFormat12, Bool withKern,
	const TestFontGlyph *glyphOverrides, U16 kernCoverage) {

	*font = TestFont{};

	//Build the glyph bodies first to learn their sizes, then lay out the directory.

	const U32 numTables = withKern ? 8 : 7;
	const U64 dirEnd = 12 + (U64) numTables * 16;

	//Glyph offsets depend only on the glyph sizes, known here: empty, 30, 44, 20, aligned to 4.

	U32 glyphOffsets[TEST_FONT_NUM_GLYPHS + 1];
	U32 glyphSizes[TEST_FONT_NUM_GLYPHS] = { 0, 32, 44, 20 };    //30 padded to 32

	if(glyphOverrides) {

		for(U32 i = 0; i < TEST_FONT_NUM_GLYPHS; ++i)
			if(glyphOverrides[i].bytes) {

				U32 sz = glyphOverrides[i].length;

				while(sz & 3)
					++sz;

				glyphSizes[i] = sz;
			}
	}

	//Table order: head hhea maxp loca glyf hmtx cmap kern. Sizes are fixed per variant.

	const U32 locaSize = (TEST_FONT_NUM_GLYPHS + 1) * (longLoca ? 4 : 2);

	U32 tableSizes[8] = { 54, 36, 6, locaSize, 0, 14, (U32) (cmapFormat12 ? 52 : 44), (U32) (withKern ? 24 : 0) };
	U32 glyfSize = 0;

	for(U32 i = 0; i < TEST_FONT_NUM_GLYPHS; ++i) {

		glyphOffsets[i] = glyfSize;
		glyfSize += glyphSizes[i];
	}

	glyphOffsets[TEST_FONT_NUM_GLYPHS] = glyfSize;
	tableSizes[4] = glyfSize;

	U32 tableOffsets[8];
	U32 at = (U32) dirEnd;

	for(U32 i = 0; i < numTables; ++i) {

		tableOffsets[i] = at;
		at += tableSizes[i];

		while(at & 3)
			++at;
	}

	//Offset table.

	U32 power = 1;
	U32 powerLog = 0;

	while(power * 2 <= numTables) {

		power *= 2;
		++powerLog;
	}

	Tf_put32(font, 0x00010000);
	Tf_put16(font, (U16) numTables);
	Tf_put16(font, (U16) (power * 16));                 //searchRange
	Tf_put16(font, (U16) powerLog);                     //entrySelector
	Tf_put16(font, (U16) (numTables * 16 - power * 16));    //rangeShift

	static const C8 *tags[8] = { "head", "hhea", "maxp", "loca", "glyf", "hmtx", "cmap", "kern" };

	for(U32 i = 0; i < numTables; ++i) {

		Tf_putTag(font, tags[i]);
		Tf_put32(font, 0);    //checksum
		Tf_put32(font, tableOffsets[i]);
		Tf_put32(font, tableSizes[i]);
	}

	while(font->length < dirEnd)
		Tf_put8(font, 0);

	//head, hhea, maxp.

	//Each table must end 4-aligned, matching the aligned layout below.

	Tf_headBody(font, longLoca);
	Tf_pad4(font);

	Tf_hheaBody(font);
	Tf_pad4(font);

	Tf_maxpBody(font);
	Tf_pad4(font);

	//loca.

	for(U32 i = 0; i <= TEST_FONT_NUM_GLYPHS; ++i) {

		if(longLoca)
			Tf_put32(font, glyphOffsets[i]);
		else
			Tf_put16(font, (U16) (glyphOffsets[i] / 2));
	}

	Tf_pad4(font);

	//glyf: empty slot 0, then the three glyphs. Slot sizes are already 4-aligned, and slot 0 is
	//empty: writing must not pad it, or every loca offset would lie.

	for(U32 i = 0; i < TEST_FONT_NUM_GLYPHS; ++i) {

		const U64 slotStart = font->length;

		if(glyphOverrides && glyphOverrides[i].bytes) {

			for(U32 b = 0; b < glyphOverrides[i].length; ++b)
				Tf_put8(font, glyphOverrides[i].bytes[b]);
		}
		else if(i == 1)
			Tf_glyphTriangle(font);
		else if(i == 2)
			Tf_glyphQuadSquare(font);
		else if(i == 3)
			Tf_glyphComposite(font);

		//Pad to the slot size the loca offsets were computed from, whatever the body wrote.

		while(font->length - slotStart < glyphSizes[i])
			Tf_put8(font, 0);
	}

	//hmtx: 3 metrics (600, 700, 800) with bearings, then one lsb-only entry.

	Tf_put16(font, 600);
	Tf_put16(font, 0);
	Tf_put16(font, 700);
	Tf_put16(font, 16);
	Tf_put16(font, 800);
	Tf_put16(font, 32);
	Tf_put16(font, 48);    //lsb-only entry for the last glyph
	Tf_pad4(font);

	//cmap.

	if(cmapFormat12)
		Tf_cmapBody12(font);
	else
		Tf_cmapBody4(font);

	Tf_pad4(font);

	if(withKern) {

		Tf_kernBody(font, kernCoverage == 0xFFFF ? 0x0001 : kernCoverage);
		Tf_pad4(font);
	}
}

}}
