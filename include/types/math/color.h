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

//types/math/color.h

//Y'Cb'Cr' <-> R'G'B' on encoded, display referred values: the transform between what a video frame stores and
// what a display takes. Everything here is normalized [0, 1], which is what an 8 bit plane through a UNORM view
// gives, so a shader converts what it sampled with no rescale of its own.
//
//Two settings travel with a frame and both come out of the container:
//
//  Matrix   the luma weights. BT.601 for SD, BT.709 for HD; they are far enough apart that picking the wrong
//           one is a visible color cast, not a subtlety.
//  Range    where black and white sit. Limited (studio swing) puts them at 16 and 235 of 8 bit codes for luma
//           and 16 and 240 for chroma; full range spans the whole 0..255.
//
//Chroma sits on 128/255 in both ranges: that is the code a codec writes for neutral, while the 0.5 shaders
//often subtract is half a code value off, which tints every grey.
//
//Both directions follow from the Kr/Kb luma weights each recommendation publishes, with Kg = 1 - Kr - Kb:
//
//  Y' = Kr R + Kg G + Kb B      Cb = (B - Y') / (2 (1 - Kb))      Cr = (R - Y') / (2 (1 - Kr))
//
//and the inverse of that pair, so a round trip is identity to float error. Out of range codes (a superblack,
//chroma a filter overshot) pass through unclamped; the 8 bit packers and a UNORM render target clamp on write.
//
//The HLSL twins in @color.hlsli use the same weights and fold them into a 3x3 as well - what differs is where
//the studio pedestal comes off. The HLSL subtracts it from the input before the matrix, mul(m, v - pedestal);
//this header pre-multiplies it through the matrix and adds that as an offset, F32x4_mul3x3(v, column) + offset.
//Same affine map, different association, and a GPU's fused multiply add is not required to contract the way the
//CPU's does, so the two are not guaranteed to come out bit for bit; their difference has not been measured.
//
//https://en.wikipedia.org/wiki/Rec._601
//https://en.wikipedia.org/wiki/Rec._709

#pragma once
#include "types/math/vec4f.h"
#include "types/math/vec4f_swizzle.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef enum EColorMatrix {
	EColorMatrix_BT601,          //ITU-R BT.601-7, the SD primaries (SMPTE 170M shares its luma weights)
	EColorMatrix_BT709,          //ITU-R BT.709-6, the HD primaries
	EColorMatrix_Count
} EColorMatrix;

typedef enum EColorRange {
	EColorRange_Limited,         //studio swing: 16..235 luma, 16..240 chroma
	EColorRange_Full,            //0..255, what a JPEG or a screen grab carries
	EColorRange_Count
} EColorRange;

//The luma weights of each matrix; green carries what is left. An unknown matrix answers as BT.709, which is
// what an untagged modern stream is.

static inline F32 Color_kr(EColorMatrix matrix) {
	return matrix == EColorMatrix_BT601 ? 0.299f : 0.2126f;
}

static inline F32 Color_kb(EColorMatrix matrix) {
	return matrix == EColorMatrix_BT601 ? 0.114f : 0.0722f;
}

//Where a range centers, as the values above state them: both directions read these two, so the pedestal and the
// neutral chroma code cannot drift apart between them.

static inline F32 Color_lumaPedestal(EColorRange range) {
	return range == EColorRange_Limited ? 16.0f / 255.0f : 0.0f;
}

static inline F32 Color_neutralChroma() {
	return 128.0f / 255.0f;
}

//Both directions publish their 3x3 and offset as a struct: rgb = mul3x3(ycbcr, column) + offset one way and
// ycbcr = mul3x3(rgb, column) + offset the other. Columns, matching F32x4_mul3x3 and the way tonemap.h
// publishes its matrices, so all four F32x4 can go to a shader as they are, and a per pixel caller picks the
// transform once per frame instead of rebuilding it (the divisions and the range branch) on every pixel. The
// F32x4_ functions below are the single value convenience form and rebuild the transform per call.

typedef struct ColorYcbcrToRgb {
	F32x4 column[3];
	F32x4 offset;
} ColorYcbcrToRgb;

static inline ColorYcbcrToRgb Color_ycbcrToRgbTransform(EColorMatrix matrix, EColorRange range) {

	const F32 kr = Color_kr(matrix), kb = Color_kb(matrix), kg = 1.0f - kr - kb;
	const Bool limited = range == EColorRange_Limited;

	//The studio swing is the only difference between the two ranges: luma carries 219 codes and chroma 224 of
	// the 255 a full range plane uses, so limited input expands by 255/219 and 255/224 once its pedestal is off

	const F32 yScale = limited ? 255.0f / 219.0f : 1.0f;
	const F32 cScale = limited ? 255.0f / 224.0f : 1.0f;
	const F32 yPedestal = Color_lumaPedestal(range), cPedestal = Color_neutralChroma();

	ColorYcbcrToRgb t;

	t.column[0] = F32x4_create3(yScale, yScale, yScale);
	t.column[1] = F32x4_create3(0.0f, -2.0f * kb * (1.0f - kb) / kg * cScale, 2.0f * (1.0f - kb) * cScale);
	t.column[2] = F32x4_create3(2.0f * (1.0f - kr) * cScale, -2.0f * kr * (1.0f - kr) / kg * cScale, 0.0f);
	t.offset = F32x4_negate(F32x4_mul3x3(F32x4_create3(yPedestal, cPedestal, cPedestal), t.column));

	return t;
}

//Encoded Y'Cb'Cr' in, encoded R'G'B' out, both [0, 1] with the range still in them. Alpha passes through.

static inline F32x4 F32x4_ycbcrToRgb(F32x4 v, EColorMatrix matrix, EColorRange range) {

	ColorYcbcrToRgb t = Color_ycbcrToRgbTransform(matrix, range);
	const F32x4 rgb = F32x4_add(F32x4_mul3x3(v, t.column), t.offset);

	return F32x4_setWCopy(rgb, F32x4_w(v));
}

//The other direction's struct, same shape as ColorYcbcrToRgb above, so a caller that encodes picks its
// transform once per frame the same way.

typedef struct ColorRgbToYcbcr {
	F32x4 column[3];
	F32x4 offset;
} ColorRgbToYcbcr;

static inline ColorRgbToYcbcr Color_rgbToYcbcrTransform(EColorMatrix matrix, EColorRange range) {

	const F32 kr = Color_kr(matrix), kb = Color_kb(matrix), kg = 1.0f - kr - kb;
	const Bool limited = range == EColorRange_Limited;

	const F32 yScale = limited ? 219.0f / 255.0f : 1.0f;
	const F32 cScale = limited ? 224.0f / 255.0f : 1.0f;

	//Rows of the published matrix, kept as columns for F32x4_mul3x3: luma is the weights themselves, and each
	// difference is how far a channel sits from luma over the room its primaries leave it

	ColorRgbToYcbcr t;

	t.column[0] = F32x4_create3(kr * yScale, -kr * cScale / (2.0f * (1.0f - kb)), 0.5f * cScale);
	t.column[1] = F32x4_create3(kg * yScale, -kg * cScale / (2.0f * (1.0f - kb)), -kg * cScale / (2.0f * (1.0f - kr)));
	t.column[2] = F32x4_create3(kb * yScale, 0.5f * cScale, -kb * cScale / (2.0f * (1.0f - kr)));
	t.offset = F32x4_create3(Color_lumaPedestal(range), Color_neutralChroma(), Color_neutralChroma());

	return t;
}

//The other direction, for building test frames and for anything that encodes. Alpha passes through.

static inline F32x4 F32x4_rgbToYcbcr(F32x4 v, EColorMatrix matrix, EColorRange range) {

	ColorRgbToYcbcr t = Color_rgbToYcbcrTransform(matrix, range);
	const F32x4 ycbcr = F32x4_add(F32x4_mul3x3(v, t.column), t.offset);

	return F32x4_setWCopy(ycbcr, F32x4_w(v));
}

#ifdef __cplusplus
	}
#endif
