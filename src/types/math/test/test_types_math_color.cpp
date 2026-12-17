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

static void testColorAnchors(Test *t) {

	Test_setModule(t, "Color anchors");

	Test_assert(t, "BT.601 luma weights", Color_kr(EColorMatrix_BT601) == 0.299f && Color_kb(EColorMatrix_BT601) == 0.114f);
	Test_assert(t, "BT.709 luma weights", Color_kr(EColorMatrix_BT709) == 0.2126f && Color_kb(EColorMatrix_BT709) == 0.0722f);

	//An out of range matrix answers as BT.709

	Bool answers = Color_kr((EColorMatrix) EColorMatrix_Count) == Color_kr(EColorMatrix_BT709) &&
		Color_kb((EColorMatrix) EColorMatrix_Count) == Color_kb(EColorMatrix_BT709);

	Test_assert(t, "unknown matrix answers as BT.709", answers);

	const F32 black = 16.0f / 255.0f, white = 235.0f / 255.0f, neutral = 128.0f / 255.0f;

	Bool limitedBlack = true, limitedWhite = true, limitedGrey = true;
	Bool fullBlack = true, fullWhite = true, fullGrey = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		const oxc::F32x4 limitedB(F32x4_ycbcrToRgb(
			oxc::F32x4(black, neutral, neutral, 1).handle(), (EColorMatrix) m, EColorRange_Limited
		));

		const oxc::F32x4 limitedW(F32x4_ycbcrToRgb(
			oxc::F32x4(white, neutral, neutral, 1).handle(), (EColorMatrix) m, EColorRange_Limited
		));

		const oxc::F32x4 limitedG(F32x4_ycbcrToRgb(
			oxc::F32x4(neutral, neutral, neutral, 1).handle(), (EColorMatrix) m, EColorRange_Limited
		));

		const oxc::F32x4 fullB(F32x4_ycbcrToRgb(
			oxc::F32x4(0, neutral, neutral, 1).handle(), (EColorMatrix) m, EColorRange_Full
		));

		const oxc::F32x4 fullW(F32x4_ycbcrToRgb(
			oxc::F32x4(1, neutral, neutral, 1).handle(), (EColorMatrix) m, EColorRange_Full
		));

		const oxc::F32x4 fullG(F32x4_ycbcrToRgb(
			oxc::F32x4(neutral, neutral, neutral, 1).handle(), (EColorMatrix) m, EColorRange_Full
		));

		limitedBlack &= anchorMatches(limitedB, 0.0f);
		limitedWhite &= anchorMatches(limitedW, 1.0f);
		limitedGrey &= anchorMatches(limitedG, 112.0f / 219.0f);

		fullBlack &= anchorMatches(fullB, 0.0f);
		fullWhite &= anchorMatches(fullW, 1.0f);
		fullGrey &= anchorMatches(fullG, neutral);
	}

	Test_assert(t, "limited black decodes to zero on all channels", limitedBlack);
	Test_assert(t, "limited white decodes to one on all channels", limitedWhite);
	Test_assert(t, "limited grey decodes to 112/219 on all channels", limitedGrey);
	Test_assert(t, "full black decodes to zero on all channels", fullBlack);
	Test_assert(t, "full white decodes to one on all channels", fullWhite);
	Test_assert(t, "full grey decodes to its own code on all channels", fullGrey);
}

static void testColorPrimaries(Test *t) {

	Test_setModule(t, "Color primaries");

	Bool encoded = true, decoded = true, weights = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		const F32 kg = 1.0f - Color_kr((EColorMatrix) m) - Color_kb((EColorMatrix) m);

		for(U32 p = 0; p < 3; ++p) {

			const oxc::F32x4 v = primary(p);

			const oxc::F32x4 ycbcr(F32x4_rgbToYcbcr(v.handle(), (EColorMatrix) m, EColorRange_Limited));

			encoded &= codeMatches(ycbcr.x(), primaryCodes[m][p][0]) &&
				codeMatches(ycbcr.y(), primaryCodes[m][p][1]) &&
				codeMatches(ycbcr.z(), primaryCodes[m][p][2]);

			const oxc::F32x4 rgb(F32x4_ycbcrToRgb(ycbcr.handle(), (EColorMatrix) m, EColorRange_Limited));

			//The published codes are rounded to 8 bit, so a primary comes back within a code value and a half

			for(U8 c = 0; c < 3; ++c)
				decoded &= F32_abs(rgb[c] - primaryRGB[p][c]) <= 1.5f / 255.0f;

			const F32 w = p == 0 ? Color_kr((EColorMatrix) m) : (p == 1 ? kg : Color_kb((EColorMatrix) m));
			const oxc::F32x4 fullY(F32x4_rgbToYcbcr(v.handle(), (EColorMatrix) m, EColorRange_Full));

			weights &= F32_abs(fullY.x() - w) < 1e-6f;
		}
	}

	Test_assert(t, "published primary codes", encoded);
	Test_assert(t, "primaries decode back", decoded);
	Test_assert(t, "full range luma is the weight", weights);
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
