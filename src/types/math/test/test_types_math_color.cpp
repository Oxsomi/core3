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
//
//BT.601/BT.709 Y'CbCr <-> R'G'B' colour conversion. The code goldens below are the 8 bit codes the two
//recommendations publish for the three primaries, written out by hand from the standards; the round trips
//and the enum mismatch checks are self checking properties.

//C++ header first: it lands the vec4f C API in oxc::c and pre-includes the system and intrinsic headers at
//the global scope they require, the way every other C++ test in this suite does
#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/color.h"  //the vec4f.h and vec4f_swizzle.h it includes are already in oxc::c
}}

//The C API names resolve as they do in the C suites. Not oxc:: itself: its F32x4 wrapper class would
//shadow the C struct this test exercises.

using namespace oxc::c;

//The references below are the 8 bit codes the recommendations publish for the three primaries. Comparing on
//codes rather than on floats is what makes a wrong weight, a wrong swing or a swapped Cb and Cr show up by a
//whole code value instead of hiding inside a tolerance.

static const U32 primaryCodes[EColorMatrix_Count][3][3] = {
	{ { 81, 90, 240 }, { 145, 54, 34 }, { 41, 240, 110 } },     //BT.601 red, green, blue as { Y, Cb, Cr }
	{ { 63, 102, 240 }, { 173, 42, 26 }, { 32, 240, 118 } }     //BT.709
};

static const F32 primaryRGB[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

static Bool codeMatches(F32 v, U32 code) {
	return F32_floor(v * 255.0f + 0.5f) == (F32) code;
}

static F32x4 primary(U32 channel) {
	return F32x4_create4(primaryRGB[channel][0], primaryRGB[channel][1], primaryRGB[channel][2], 1);
}

static void testColorWeights(Test *t) {

	Test_setModule(t, "Color luma weights");

	Test_assert(t, "BT.601 Kr", Color_kr(EColorMatrix_BT601) == 0.299f);
	Test_assert(t, "BT.601 Kb", Color_kb(EColorMatrix_BT601) == 0.114f);
	Test_assert(t, "BT.709 Kr", Color_kr(EColorMatrix_BT709) == 0.2126f);
	Test_assert(t, "BT.709 Kb", Color_kb(EColorMatrix_BT709) == 0.0722f);

	//An out of range matrix answers as BT.709, which is what an untagged stream is

	Bool answers = Color_kr((EColorMatrix) EColorMatrix_Count) == Color_kr(EColorMatrix_BT709) &&
		Color_kb((EColorMatrix) EColorMatrix_Count) == Color_kb(EColorMatrix_BT709);

	Test_assert(t, "unknown matrix answers as BT.709", answers);

	//Full range white encodes to Y = 1 for both matrices: Kr + Kg + Kb sums to one, which is what keeps the
	// luma row of the transform normalized

	Bool whiteY = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		const F32x4 ycbcr = F32x4_rgbToYcbcr(F32x4_create4(1, 1, 1, 1), (EColorMatrix) m, EColorRange_Full);
		whiteY &= F32_abs(F32x4_x(ycbcr) - 1.0f) < 1e-6f;
	}

	Test_assert(t, "full range white encodes to Y = 1", whiteY);
}

//The anchors below land on their expected value on all three channels within float tolerance: the black code
// decodes to zero and the white code to one in both ranges, limited grey to 112/219 of full swing (the 128
// code sits that far between the 16 and 235 codes) and full range grey to its own code, where no pedestal
// comes off and the neutral chroma contributes nothing

static Bool anchorMatches(F32x4 v, F32 expected) {
	return F32_abs(F32x4_x(v) - expected) < 1e-6f && F32_abs(F32x4_y(v) - expected) < 1e-6f &&
		F32_abs(F32x4_z(v) - expected) < 1e-6f;
}

static void testYcbcrToRgbAnchors(Test *t) {

	Test_setModule(t, "ycbcrToRgb anchors");

	const F32 black = 16.0f / 255.0f, white = 235.0f / 255.0f, neutral = 128.0f / 255.0f;

	Bool limitedBlack = true, limitedWhite = true, limitedGrey = true;
	Bool fullBlack = true, fullWhite = true, fullGrey = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		const F32x4 b = F32x4_ycbcrToRgb(F32x4_create4(black, neutral, neutral, 1), (EColorMatrix) m, EColorRange_Limited);
		const F32x4 w = F32x4_ycbcrToRgb(F32x4_create4(white, neutral, neutral, 1), (EColorMatrix) m, EColorRange_Limited);
		const F32x4 g = F32x4_ycbcrToRgb(F32x4_create4(neutral, neutral, neutral, 1), (EColorMatrix) m, EColorRange_Limited);

		//Every anchor is checked on all three channels: a dropped or zeroed matrix coefficient shows up on
		// the channel it belongs to, where one sided bounds on R and B alone would miss it

		limitedBlack &= anchorMatches(b, 0.0f);
		limitedWhite &= anchorMatches(w, 1.0f);
		limitedGrey &= anchorMatches(g, 112.0f / 219.0f);

		const F32x4 fb = F32x4_ycbcrToRgb(F32x4_create4(0, neutral, neutral, 1), (EColorMatrix) m, EColorRange_Full);
		const F32x4 fw = F32x4_ycbcrToRgb(F32x4_create4(1, neutral, neutral, 1), (EColorMatrix) m, EColorRange_Full);
		const F32x4 fg = F32x4_ycbcrToRgb(F32x4_create4(neutral, neutral, neutral, 1), (EColorMatrix) m, EColorRange_Full);

		//Full range carries no pedestal and neutral chroma contributes nothing, so the grey code decodes
		// to itself; the limited grey above is the one value the swing moves off the code

		fullBlack &= anchorMatches(fb, 0.0f);
		fullWhite &= anchorMatches(fw, 1.0f);
		fullGrey &= anchorMatches(fg, neutral);
	}

	Test_assert(t, "limited black decodes to zero on all channels", limitedBlack);
	Test_assert(t, "limited white decodes to one on all channels", limitedWhite);
	Test_assert(t, "limited grey decodes to 112/219 on all channels", limitedGrey);
	Test_assert(t, "full black decodes to zero on all channels", fullBlack);
	Test_assert(t, "full white decodes to one on all channels", fullWhite);
	Test_assert(t, "full grey decodes to its own code on all channels", fullGrey);
}

static void testYcbcrToRgbPrimaries(Test *t) {

	Test_setModule(t, "ycbcrToRgb primaries");

	Bool back = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		for(U32 p = 0; p < 3; ++p) {

			const F32x4 in = F32x4_create4(
				(F32) primaryCodes[m][p][0] / 255.0f, (F32) primaryCodes[m][p][1] / 255.0f,
				(F32) primaryCodes[m][p][2] / 255.0f, 1
			);

			const F32x4 rgb = F32x4_ycbcrToRgb(in, (EColorMatrix) m, EColorRange_Limited);

			//The primary comes back within a code value and a half: the published codes are rounded to 8 bit,
			//so the round trip through them cannot be tighter than that

			for(U8 c = 0; c < 3; ++c)
				back &= F32_abs(F32x4_get(rgb, c) - primaryRGB[p][c]) <= 1.5f / 255.0f;
		}
	}

	Test_assert(t, "published primaries decode back", back);
}

static void testRgbToYcbcr(Test *t) {

	Test_setModule(t, "rgbToYcbcr");

	Bool matches = true, neutral = true, weights = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		const F32 kg = 1.0f - Color_kr((EColorMatrix) m) - Color_kb((EColorMatrix) m);

		for(U32 p = 0; p < 3; ++p) {

			const F32x4 ycbcr = F32x4_rgbToYcbcr(primary(p), (EColorMatrix) m, EColorRange_Limited);

			matches &= codeMatches(F32x4_x(ycbcr), primaryCodes[m][p][0]) &&
				codeMatches(F32x4_y(ycbcr), primaryCodes[m][p][1]) &&
				codeMatches(F32x4_z(ycbcr), primaryCodes[m][p][2]);

			//Full range luma of a primary is its own weight, which is what the matrix is named for

			const F32 w = p == 0 ? Color_kr((EColorMatrix) m) : (p == 1 ? kg : Color_kb((EColorMatrix) m));
			const F32 fullY = F32x4_x(F32x4_rgbToYcbcr(primary(p), (EColorMatrix) m, EColorRange_Full));

			weights &= F32_abs(fullY - w) < 1e-6f;
		}

		//Any grey lands on the neutral chroma code, in both ranges

		for(U32 i = 0; i <= 255; i += 16) {

			for(U32 r = 0; r < (U32) EColorRange_Count; ++r) {

				const F32 g = (F32) i / 255.0f;
				const F32x4 ycbcr = F32x4_rgbToYcbcr(F32x4_create4(g, g, g, 1), (EColorMatrix) m, (EColorRange) r);

				neutral &= F32_abs(F32x4_y(ycbcr) - 128.0f / 255.0f) < 1e-6f &&
					F32_abs(F32x4_z(ycbcr) - 128.0f / 255.0f) < 1e-6f;
			}
		}
	}

	Test_assert(t, "published primary codes", matches);
	Test_assert(t, "grey chroma is 128", neutral);
	Test_assert(t, "full range luma is the weight", weights);
}

static void testColorRoundTrip(Test *t) {

	Test_setModule(t, "color round trip");

	Bool roundTrip = true, alpha = true;

	for(U32 m = 0; m < (U32) EColorMatrix_Count; ++m) {

		for(U32 r = 0; r < (U32) EColorRange_Count; ++r) {

			//i sweeps 0..1 in full; the j += 3 and k += 7 strides keep the sample count down while still
			// hitting 0 and values near 1 on every axis (j: 0, 0.3, 0.6, 0.9; k: 0, 0.7), so the corners
			// and the interior are both covered by the one assert below

			for(U32 i = 0; i <= 10; ++i) {

				for(U32 j = 0; j <= 10; j += 3) {

					for(U32 k = 0; k <= 10; k += 7) {

						const F32x4 v = F32x4_create4((F32) i / 10.0f, (F32) j / 10.0f, (F32) k / 10.0f, 0.25f);
						const F32x4 y = F32x4_rgbToYcbcr(v, (EColorMatrix) m, (EColorRange) r);
						const F32x4 back = F32x4_ycbcrToRgb(y, (EColorMatrix) m, (EColorRange) r);

						roundTrip &= F32_abs(F32x4_x(back) - F32x4_x(v)) < 1e-5f &&
							F32_abs(F32x4_y(back) - F32x4_y(v)) < 1e-5f &&
							F32_abs(F32x4_z(back) - F32x4_z(v)) < 1e-5f;

						alpha &= F32x4_w(back) == F32x4_w(v);
					}
				}
			}
		}
	}

	Test_assert(t, "rgb through ycbcr and back", roundTrip);
	Test_assert(t, "alpha survives both directions", alpha);
}

static void testColorMismatches(Test *t) {

	Test_setModule(t, "color matrix and range");

	//A frame encoded one way and decoded the other must not come out the same, or one of the two enums is
	//being ignored somewhere

	const F32x4 in = F32x4_create4(150.0f / 255.0f, 90.0f / 255.0f, 200.0f / 255.0f, 1);

	const F32x4 limited601 = F32x4_ycbcrToRgb(in, EColorMatrix_BT601, EColorRange_Limited);
	const F32x4 limited709 = F32x4_ycbcrToRgb(in, EColorMatrix_BT709, EColorRange_Limited);
	const F32x4 full601 = F32x4_ycbcrToRgb(in, EColorMatrix_BT601, EColorRange_Full);

	F32 matrixDelta = 0, rangeDelta = 0;

	for(U8 i = 0; i < 3; ++i) {
		matrixDelta += F32_abs(F32x4_get(limited601, i) - F32x4_get(limited709, i));
		rangeDelta += F32_abs(F32x4_get(limited601, i) - F32x4_get(full601, i));
	}

	Test_assert(t, "matrix changes the answer", matrixDelta > 0.05f);
	Test_assert(t, "range changes the answer", rangeDelta > 0.05f);

	//Out of range codes pass through: a superblack stays below zero rather than becoming 16/255 grey

	const F32x4 superblack = F32x4_ycbcrToRgb(
		F32x4_create4(0, 128.0f / 255.0f, 128.0f / 255.0f, 1), EColorMatrix_BT709, EColorRange_Limited
	);

	Test_assert(t, "superblack stays negative", F32x4_x(superblack) < -0.05f && F32x4_z(superblack) < -0.05f);
	Test_assert(t, "superblack keeps its alpha", F32x4_w(superblack) == 1.0f);
}

static void testColorTransformStruct(Test *t) {

	Test_setModule(t, "ColorYcbcrToRgb");

	//The struct is what goes to a shader as constants, so it is checked against the rounded three decimal
	//magic numbers every reference implementation prints, and not against itself

	ColorYcbcrToRgb transform = Color_ycbcrToRgbTransform(EColorMatrix_BT601, EColorRange_Limited);

	Bool columns = F32_abs(F32x4_x(transform.column[0]) - 1.164f) < 1e-3f &&
		F32_abs(F32x4_x(transform.column[2]) - 1.596f) < 1e-3f &&
		F32_abs(F32x4_y(transform.column[1]) + 0.391f) < 1e-3f &&
		F32_abs(F32x4_y(transform.column[2]) + 0.813f) < 1e-3f &&
		F32_abs(F32x4_z(transform.column[1]) - 2.017f) < 1e-3f;

	Test_assert(t, "BT.601 limited matrix", columns);

	//The red row's offset is both pedestals costing what that row charges for them: 16/255 through luma's
	//scale and the neutral chroma code through the Cr coefficient, and negative, since it comes off

	Bool offset = F32_abs(F32x4_x(transform.offset) + (1.164f * 16.0f / 255.0f + 1.596f * 128.0f / 255.0f)) < 1e-3f;
	Test_assert(t, "pedestals folded into the offset", offset);
}

extern "C" void Test_color(oxc::c::Test *t) {

	testColorWeights(t);
	testYcbcrToRgbAnchors(t);
	testYcbcrToRgbPrimaries(t);
	testRgbToYcbcr(t);
	testColorRoundTrip(t);
	testColorMismatches(t);
	testColorTransformStruct(t);
}
