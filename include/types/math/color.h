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

//Y'Cb'Cr' <-> R'G'B' on encoded, display referred values, normalized [0, 1]; Matrix and Range come from the container.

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
	EColorRange_Full,            //0..255
	EColorRange_Count
} EColorRange;

//The luma weights of each matrix; an unknown matrix answers as BT.709

static inline F32 Color_kr(EColorMatrix matrix) {
	return matrix == EColorMatrix_BT601 ? 0.299f : 0.2126f;
}

static inline F32 Color_kb(EColorMatrix matrix) {
	return matrix == EColorMatrix_BT601 ? 0.114f : 0.0722f;
}

static inline F32 Color_lumaPedestal(EColorRange range) {
	return range == EColorRange_Limited ? 16.0f / 255.0f : 0.0f;
}

static inline F32 Color_neutralChroma() {
	return 128.0f / 255.0f;
}

//Both directions return their 3x3 columns and offset, so a caller can pick the transform once per frame.

typedef struct ColorTransform {
	F32x4 column[3];
	F32x4 offset;
} ColorTransform;

static inline ColorTransform Color_ycbcrToRgbTransform(EColorMatrix matrix, EColorRange range) {

	const F32 kr = Color_kr(matrix), kb = Color_kb(matrix), kg = 1.0f - kr - kb;
	const Bool limited = range == EColorRange_Limited;

	const F32 yScale = limited ? 255.0f / 219.0f : 1.0f;
	const F32 cScale = limited ? 255.0f / 224.0f : 1.0f;
	const F32 yPedestal = Color_lumaPedestal(range), cPedestal = Color_neutralChroma();

	ColorTransform t;

	t.column[0] = F32x4_create3(yScale, yScale, yScale);
	t.column[1] = F32x4_create3(0.0f, -2.0f * kb * (1.0f - kb) / kg * cScale, 2.0f * (1.0f - kb) * cScale);
	t.column[2] = F32x4_create3(2.0f * (1.0f - kr) * cScale, -2.0f * kr * (1.0f - kr) / kg * cScale, 0.0f);
	t.offset = F32x4_negate(F32x4_mul3x3(F32x4_create3(yPedestal, cPedestal, cPedestal), t.column));

	return t;
}

//Encoded Y'Cb'Cr' in, encoded R'G'B' out, both [0, 1] with the range still in them. Alpha passes through.

static inline F32x4 F32x4_ycbcrToRgb(F32x4 v, EColorMatrix matrix, EColorRange range) {
	ColorTransform t = Color_ycbcrToRgbTransform(matrix, range);
	const F32x4 rgb = F32x4_add(F32x4_mul3x3(v, t.column), t.offset);
	return F32x4_setWCopy(rgb, F32x4_w(v));
}

static inline ColorTransform Color_rgbToYcbcrTransform(EColorMatrix matrix, EColorRange range) {

	const F32 kr = Color_kr(matrix), kb = Color_kb(matrix), kg = 1.0f - kr - kb;
	const Bool limited = range == EColorRange_Limited;

	const F32 yScale = limited ? 219.0f / 255.0f : 1.0f;
	const F32 cScale = limited ? 224.0f / 255.0f : 1.0f;

	ColorTransform t;

	t.column[0] = F32x4_create3(kr * yScale, -kr * cScale / (2.0f * (1.0f - kb)), 0.5f * cScale);
	t.column[1] = F32x4_create3(kg * yScale, -kg * cScale / (2.0f * (1.0f - kb)), -kg * cScale / (2.0f * (1.0f - kr)));
	t.column[2] = F32x4_create3(kb * yScale, 0.5f * cScale, -kb * cScale / (2.0f * (1.0f - kr)));
	t.offset = F32x4_create3(Color_lumaPedestal(range), Color_neutralChroma(), Color_neutralChroma());

	return t;
}

//The other direction, for encoding. Alpha passes through.

static inline F32x4 F32x4_rgbToYcbcr(F32x4 v, EColorMatrix matrix, EColorRange range) {
	ColorTransform t = Color_rgbToYcbcrTransform(matrix, range);
	const F32x4 ycbcr = F32x4_add(F32x4_mul3x3(v, t.column), t.offset);
	return F32x4_setWCopy(ycbcr, F32x4_w(v));
}

#ifdef __cplusplus
	}
#endif
