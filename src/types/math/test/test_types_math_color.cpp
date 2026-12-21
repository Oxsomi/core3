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

#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/color.h"
}}

using namespace oxc::c;

//The 8 bit codes the recommendations publish for the three primaries, as { Y, Cb, Cr } per matrix.

static const U32 primaryCodes[EColorMatrix_Count][3][3] = {
	{ { 81, 90, 240 }, { 145, 54, 34 }, { 41, 240, 110 } },
	{ { 63, 102, 240 }, { 173, 42, 26 }, { 32, 240, 118 } }
};

static const F32 primaryRGB[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

//Luma weights per matrix; an out of range matrix answers as BT.709.

struct LumaWeight { const C8 *name; EColorMatrix matrix; F32 kr, kb; };

static const LumaWeight lumaWeights[2] = {
	{ "BT.601 luma weights", EColorMatrix_BT601, 0.299f, 0.114f },
	{ "BT.709 luma weights", EColorMatrix_BT709, 0.2126f, 0.0722f }
};

//Black, white and grey are neutral-chroma anchors, so the decode checks the range scale, not the matrix.

struct RangeAnchor { const C8 *name; EColorRange range; U32 code; F32 expected; };

static const RangeAnchor rangeAnchors[6] = {
	{ "limited black", EColorRange_Limited, 16, 0.0f },
	{ "limited white", EColorRange_Limited, 235, 1.0f },
	{ "limited grey", EColorRange_Limited, 128, 112.0f / 219.0f },
	{ "full black", EColorRange_Full, 0, 0.0f },
	{ "full white", EColorRange_Full, 255, 1.0f },
	{ "full grey", EColorRange_Full, 128, 128.0f / 255.0f }
};

static const F32 roundTripColors[3][4] = {
	{ 0.0f, 0.0f, 0.0f, 1.0f },
	{ 1.0f, 1.0f, 1.0f, 1.0f },
	{ 0.2f, 0.6f, 0.9f, 0.25f }
};

static Bool anchorDecodes(const RangeAnchor &anchor) {
	const oxc::F32x4 ycbcr((F32) anchor.code / 255.0f, Color_neutralChroma(), Color_neutralChroma(), 1);
	const oxc::F32x4 rgb(F32x4_ycbcrToRgb(ycbcr.handle(), EColorMatrix_BT709, anchor.range));
	return F32_abs(rgb.x() - anchor.expected) < 1e-6f && F32_abs(rgb.y() - anchor.expected) < 1e-6f &&
		F32_abs(rgb.z() - anchor.expected) < 1e-6f;
}

static void testColorWeights(Test *t) {
	Test_setModule(t, "Color weights");
	for(const LumaWeight &row : lumaWeights)
		Test_assert(t, row.name, Color_kr(row.matrix) == row.kr && Color_kb(row.matrix) == row.kb);
	Test_assert(t, "unknown matrix answers as BT.709",
		Color_kr((EColorMatrix) EColorMatrix_Count) == Color_kr(EColorMatrix_BT709) &&
		Color_kb((EColorMatrix) EColorMatrix_Count) == Color_kb(EColorMatrix_BT709)
	);
}

static void testColorRangeAnchors(Test *t) {
	Test_setModule(t, "Color range anchors");
	for(const RangeAnchor &anchor : rangeAnchors)
		Test_assert(t, anchor.name, anchorDecodes(anchor));
}

static void testColorPrimaries(Test *t) {
	Test_setModule(t, "Color primaries");
	Bool encoded = true, decoded = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {
		for(U32 p = 0; p < 3; ++p) {
			const oxc::F32x4 v(primaryRGB[p][0], primaryRGB[p][1], primaryRGB[p][2], 1);
			const oxc::F32x4 ycbcr(F32x4_rgbToYcbcr(v.handle(), (EColorMatrix) m, EColorRange_Limited));
			encoded &= F32_floor(ycbcr.x() * 255.0f + 0.5f) == (F32) primaryCodes[m][p][0] &&
				F32_floor(ycbcr.y() * 255.0f + 0.5f) == (F32) primaryCodes[m][p][1] &&
				F32_floor(ycbcr.z() * 255.0f + 0.5f) == (F32) primaryCodes[m][p][2];

			//The published codes are rounded to 8 bit, so a primary comes back within a code value and a half
			const oxc::F32x4 back(F32x4_ycbcrToRgb(ycbcr.handle(), (EColorMatrix) m, EColorRange_Limited));
			for(U8 c = 0; c < 3; ++c)
				decoded &= F32_abs(back[c] - primaryRGB[p][c]) <= 1.5f / 255.0f;
		}
	}
	Test_assert(t, "published primary codes", encoded);
	Test_assert(t, "primaries decode back", decoded);
}

static void testColorRoundTrip(Test *t) {
	Test_setModule(t, "Color round trip");
	Bool roundTrip = true, alpha = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {
		for(U32 r = 0; r < (U32) EColorRange_Count; ++r) {
			for(U32 i = 0; i < 3; ++i) {
				const oxc::F32x4 v(roundTripColors[i][0], roundTripColors[i][1], roundTripColors[i][2], roundTripColors[i][3]);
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
		oxc::F32x4(0, Color_neutralChroma(), Color_neutralChroma(), 1).handle(), EColorMatrix_BT709, EColorRange_Limited
	));

	Test_assert(t, "superblack stays negative", superblack.x() < -0.05f && superblack.z() < -0.05f);
	Test_assert(t, "superblack keeps its alpha", superblack.w() == 1.0f);
}

extern "C" void Test_color(oxc::c::Test *t) {
	testColorWeights(t);
	testColorRangeAnchors(t);
	testColorPrimaries(t);
	testColorRoundTrip(t);
	testColorPassThrough(t);
}
