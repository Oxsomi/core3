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

//types/math/test/test_types_math_color.cpp

//BT.601/BT.709 Y'CbCr <-> R'G'B' color conversion against the published 8 bit primary codes.

#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/color.h"
}}

using namespace oxc::c;

//The 8 bit codes the recommendations publish for the three primaries, as { Y, Cb, Cr }.

static const U32 primaryCodes[EColorMatrix_Count][3][3] = {
	{ { 81, 90, 240 }, { 145, 54, 34 }, { 41, 240, 110 } },
	{ { 63, 102, 240 }, { 173, 42, 26 }, { 32, 240, 118 } }
};

static const F32 primaryRGB[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

static Bool codeMatches(F32 v, U32 code) {
	return F32_floor(v * 255.0f + 0.5f) == (F32) code;
}

static oxc::F32x4 primary(U32 channel) {
	return oxc::F32x4(primaryRGB[channel][0], primaryRGB[channel][1], primaryRGB[channel][2], 1);
}

static Bool anchorMatches(const oxc::F32x4 &v, F32 expected) {
	return F32_abs(v.x() - expected) < 1e-6f && F32_abs(v.y() - expected) < 1e-6f &&
		F32_abs(v.z() - expected) < 1e-6f;
}

static const F32 neutral = 128.0f / 255.0f;

static const F32 black = 16.0f / 255.0f;

static const F32 white = 235.0f / 255.0f;

static Bool anchorAt(EColorMatrix m, F32 y, EColorRange range, F32 expected) {
	return anchorMatches(F32x4_ycbcrToRgb(oxc::F32x4(y, neutral, neutral, 1).handle(), m, range), expected);
}

struct AnchorRow {
	const C8 *name;
	EColorMatrix m;
	EColorRange range;
	F32 y;
	F32 expected;
};

static const AnchorRow anchorRows[] = {
	{ "BT.601 limited black", EColorMatrix_BT601, EColorRange_Limited, black, 0.0f },
	{ "BT.601 limited white", EColorMatrix_BT601, EColorRange_Limited, white, 1.0f },
	{ "BT.601 limited grey", EColorMatrix_BT601, EColorRange_Limited, neutral, 112.0f / 219.0f },
	{ "BT.601 full black", EColorMatrix_BT601, EColorRange_Full, 0.0f, 0.0f },
	{ "BT.601 full white", EColorMatrix_BT601, EColorRange_Full, 1.0f, 1.0f },
	{ "BT.601 full grey", EColorMatrix_BT601, EColorRange_Full, neutral, neutral },
	{ "BT.709 limited black", EColorMatrix_BT709, EColorRange_Limited, black, 0.0f },
	{ "BT.709 limited white", EColorMatrix_BT709, EColorRange_Limited, white, 1.0f },
	{ "BT.709 limited grey", EColorMatrix_BT709, EColorRange_Limited, neutral, 112.0f / 219.0f },
	{ "BT.709 full black", EColorMatrix_BT709, EColorRange_Full, 0.0f, 0.0f },
	{ "BT.709 full white", EColorMatrix_BT709, EColorRange_Full, 1.0f, 1.0f },
	{ "BT.709 full grey", EColorMatrix_BT709, EColorRange_Full, neutral, neutral }
};

static void testColorAnchors(Test *t) {

	Test_setModule(t, "Color anchors");

	Test_assert(t, "BT.601 luma weights", Color_kr(EColorMatrix_BT601) == 0.299f && Color_kb(EColorMatrix_BT601) == 0.114f);
	Test_assert(t, "BT.709 luma weights", Color_kr(EColorMatrix_BT709) == 0.2126f && Color_kb(EColorMatrix_BT709) == 0.0722f);

	//An out of range matrix answers as BT.709

	Bool answers = Color_kr((EColorMatrix) EColorMatrix_Count) == Color_kr(EColorMatrix_BT709) &&
		Color_kb((EColorMatrix) EColorMatrix_Count) == Color_kb(EColorMatrix_BT709);

	Test_assert(t, "unknown matrix answers as BT.709", answers);

	for(U32 i = 0; i < (U32) (sizeof(anchorRows) / sizeof(anchorRows[0])); ++i) {
		const AnchorRow &row = anchorRows[i];
		Test_assert(t, row.name, anchorAt(row.m, row.y, row.range, row.expected));
	}
}

static Bool primaryCodeMatches(EColorMatrix m, U32 p) {
	const oxc::F32x4 ycbcr(F32x4_rgbToYcbcr(primary(p).handle(), m, EColorRange_Limited));
	return codeMatches(ycbcr.x(), primaryCodes[m][p][0]) &&
		codeMatches(ycbcr.y(), primaryCodes[m][p][1]) &&
		codeMatches(ycbcr.z(), primaryCodes[m][p][2]);
}

static Bool primaryDecodesBack(EColorMatrix m, U32 p) {

	//The published codes are rounded to 8 bit, so a primary comes back within a code value and a half

	const oxc::F32x4 ycbcr(F32x4_rgbToYcbcr(primary(p).handle(), m, EColorRange_Limited));
	const oxc::F32x4 rgb(F32x4_ycbcrToRgb(ycbcr.handle(), m, EColorRange_Limited));

	Bool matches = true;

	for(U8 c = 0; c < 3; ++c)
		matches &= F32_abs(rgb[c] - primaryRGB[p][c]) <= 1.5f / 255.0f;

	return matches;
}

static Bool primaryLumaIsWeight(EColorMatrix m, U32 p) {
	const F32 kg = 1.0f - Color_kr(m) - Color_kb(m);
	const F32 w = p == 0 ? Color_kr(m) : (p == 1 ? kg : Color_kb(m));
	const oxc::F32x4 fullY(F32x4_rgbToYcbcr(primary(p).handle(), m, EColorRange_Full));
	return F32_abs(fullY.x() - w) < 1e-6f;
}

struct PrimaryRow {
	const C8 *name;
	EColorMatrix m;
	U32 p;
	Bool (*check)(EColorMatrix m, U32 p);
};

static const PrimaryRow primaryRows[] = {
	{ "BT.601 red code", EColorMatrix_BT601, 0, primaryCodeMatches },
	{ "BT.601 red decode", EColorMatrix_BT601, 0, primaryDecodesBack },
	{ "BT.601 red luma", EColorMatrix_BT601, 0, primaryLumaIsWeight },
	{ "BT.601 green code", EColorMatrix_BT601, 1, primaryCodeMatches },
	{ "BT.601 green decode", EColorMatrix_BT601, 1, primaryDecodesBack },
	{ "BT.601 green luma", EColorMatrix_BT601, 1, primaryLumaIsWeight },
	{ "BT.601 blue code", EColorMatrix_BT601, 2, primaryCodeMatches },
	{ "BT.601 blue decode", EColorMatrix_BT601, 2, primaryDecodesBack },
	{ "BT.601 blue luma", EColorMatrix_BT601, 2, primaryLumaIsWeight },
	{ "BT.709 red code", EColorMatrix_BT709, 0, primaryCodeMatches },
	{ "BT.709 red decode", EColorMatrix_BT709, 0, primaryDecodesBack },
	{ "BT.709 red luma", EColorMatrix_BT709, 0, primaryLumaIsWeight },
	{ "BT.709 green code", EColorMatrix_BT709, 1, primaryCodeMatches },
	{ "BT.709 green decode", EColorMatrix_BT709, 1, primaryDecodesBack },
	{ "BT.709 green luma", EColorMatrix_BT709, 1, primaryLumaIsWeight },
	{ "BT.709 blue code", EColorMatrix_BT709, 2, primaryCodeMatches },
	{ "BT.709 blue decode", EColorMatrix_BT709, 2, primaryDecodesBack },
	{ "BT.709 blue luma", EColorMatrix_BT709, 2, primaryLumaIsWeight }
};

static void testColorPrimaries(Test *t) {

	Test_setModule(t, "Color primaries");

	for(U32 i = 0; i < (U32) (sizeof(primaryRows) / sizeof(primaryRows[0])); ++i) {
		const PrimaryRow &row = primaryRows[i];
		Test_assert(t, row.name, row.check(row.m, row.p));
	}
}

static void testColorRoundTrip(Test *t) {

	Test_setModule(t, "Color round trip");

	static const F32 colors[5][4] = {
		{ 0.0f, 0.0f, 0.0f, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f },
		{ 1.0f, 0.0f, 0.0f, 1.0f },
		{ 0.2f, 0.6f, 0.9f, 0.25f },
		{ 0.5f, 0.25f, 0.75f, 1.0f }
	};

	Bool roundTrip = true, alpha = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		for(U32 r = 0; r < (U32) EColorRange_Count; ++r) {

			for(U32 i = 0; i < 5; ++i) {

				const oxc::F32x4 v(colors[i][0], colors[i][1], colors[i][2], colors[i][3]);
				const oxc::F32x4 ycbcr(F32x4_rgbToYcbcr(v.handle(), (EColorMatrix) m, (EColorRange) r));
				const oxc::F32x4 back(F32x4_ycbcrToRgb(ycbcr.handle(), (EColorMatrix) m, (EColorRange) r));

				roundTrip &= F32_abs(back.x() - v.x()) < 1e-5f && F32_abs(back.y() - v.y()) < 1e-5f &&
					F32_abs(back.z() - v.z()) < 1e-5f;

				alpha &= back.w() == v.w();
			}
		}
	}

	Test_assert(t, "rgb through ycbcr and back", roundTrip);
	Test_assert(t, "alpha survives both directions", alpha);
}

static void testColorPassThrough(Test *t) {

	Test_setModule(t, "Color pass through");

	//Out of range codes pass through: a superblack stays below zero rather than becoming 16/255 grey

	const oxc::F32x4 superblack(F32x4_ycbcrToRgb(
		oxc::F32x4(0, 128.0f / 255.0f, 128.0f / 255.0f, 1).handle(), EColorMatrix_BT709, EColorRange_Limited
	));

	Test_assert(t, "superblack stays negative", superblack.x() < -0.05f && superblack.z() < -0.05f);
	Test_assert(t, "superblack keeps its alpha", superblack.w() == 1.0f);
}

extern "C" void Test_color(oxc::c::Test *t) {

	testColorAnchors(t);
	testColorPrimaries(t);
	testColorRoundTrip(t);
	testColorPassThrough(t);
}
