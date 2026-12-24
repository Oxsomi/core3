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

//text/test/test_font.h

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A tiny, fully synthetic TrueType font built in memory: no licensed font bytes anywhere in the
// suite, and every table is hand-assembled so the parser is pinned against known-exact values.
//
//Glyphs: 0 .notdef (empty), 1 a three-point triangle, 2 a square with one quadratic corner,
// 3 a composite of glyph 1 (half scale, translated). Codepoints 'A'..'C' map to 1..3.
//Kerning: pair (1, 2) = -50.

static const U16 TEST_FONT_UNITS_PER_EM = 1024;
static const U16 TEST_FONT_NUM_GLYPHS = 4;

typedef struct TestFont {
	U8 bytes[4096];
	U64 length;
} TestFont;

//longLoca switches loca to 32 bit entries; cmapFormat12 uses a format 12 cmap (which also maps
// U+10000 to glyph 3); withKern adds the format 0 kern table.

void TestFont_build(TestFont *font, Bool longLoca, Bool cmapFormat12, Bool withKern);

//One glyph's raw bytes, for hostile variants: the builder places them verbatim (4-aligned) and
// computes loca around them.

typedef struct TestFontGlyph {
	const U8 *bytes;    //NULL keeps the built-in glyph
	U32 length;
} TestFontGlyph;

//glyphOverrides is a TEST_FONT_NUM_GLYPHS-entry array (entries with bytes NULL keep the built-in
// glyph); kernCoverage overrides the kern subtable coverage word (0xFFFF keeps the default).

void TestFont_buildEx(
	TestFont *font,
	Bool longLoca,
	Bool cmapFormat12,
	Bool withKern,
	const TestFontGlyph *glyphOverrides,
	U16 kernCoverage
);

#ifdef __cplusplus
	}
#endif
