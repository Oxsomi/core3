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

//Y'Cb'Cr' <-> R'G'B' on encoded values, the pair of types/math/color.h. It documents the two matrices, the two
// ranges, why chroma is centered on 128/255 and that out of range codes pass through unclamped; EColorMatrix
// and EColorRange are the same enums and the weights are the same literals.

#pragma once
#include "@types.hlsli"

enum EColorMatrix {
	EColorMatrix_BT601,
	EColorMatrix_BT709,
	EColorMatrix_Count
};

enum EColorRange {
	EColorRange_Limited,
	EColorRange_Full,
	EColorRange_Count
};

//ITU-R BT.601-7 and BT.709-6 luma weights; an unknown matrix answers as BT.709

F32 colorKr(EColorMatrix matrix) {
	return matrix == EColorMatrix_BT601 ? 0.299 : 0.2126;
}

F32 colorKb(EColorMatrix matrix) {
	return matrix == EColorMatrix_BT601 ? 0.114 : 0.0722;
}

F32 colorYPedestal(EColorRange range) {
	return range == EColorRange_Limited ? 16.0 / 255.0 : 0.0;
}

F32 colorNeutralChroma() {
	return 128.0 / 255.0;
}

//Encoded Y'Cb'Cr' to encoded R'G'B', [0, 1] both sides with the range still in them.
//The studio swing expands luma by 255/219 and chroma by 255/224 once the pedestal is off; the other direction
// shrinks by the reciprocals.

F32x3 ycbcrToRgb(F32x3 v, EColorMatrix matrix, EColorRange range) {

	const F32 kr = colorKr(matrix), kb = colorKb(matrix), kg = 1.0 - kr - kb;
	const F32 ys = range == EColorRange_Limited ? 255.0 / 219.0 : 1.0;
	const F32 cs = range == EColorRange_Limited ? 255.0 / 224.0 : 1.0;

	const F32x3x3 m = {
		ys, 0.0, 2.0 * (1.0 - kr) * cs,
		ys, -2.0 * kb * (1.0 - kb) / kg * cs, -2.0 * kr * (1.0 - kr) / kg * cs,
		ys, 2.0 * (1.0 - kb) * cs, 0.0
	};

	return mul(m, v - F32x3(colorYPedestal(range), colorNeutralChroma(), colorNeutralChroma()));
}

//The other direction, the exact inverse of the above for the same matrix and range

F32x3 rgbToYcbcr(F32x3 v, EColorMatrix matrix, EColorRange range) {

	const F32 kr = colorKr(matrix), kb = colorKb(matrix), kg = 1.0 - kr - kb;
	const F32 ys = range == EColorRange_Limited ? 219.0 / 255.0 : 1.0;
	const F32 cs = range == EColorRange_Limited ? 224.0 / 255.0 : 1.0;

	const F32x3x3 m = {
		kr * ys, kg * ys, kb * ys,
		-kr * cs / (2.0 * (1.0 - kb)), -kg * cs / (2.0 * (1.0 - kb)), 0.5 * cs,
		0.5 * cs, -kg * cs / (2.0 * (1.0 - kr)), -kb * cs / (2.0 * (1.0 - kr))
	};

	return mul(m, v) + F32x3(colorYPedestal(range), colorNeutralChroma(), colorNeutralChroma());
}
