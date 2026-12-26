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

//types/math/test/test_types_math_mat_decompose.cpp

#include "types/math/mat.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

static Bool isClose(const oxc::F32x4 &a, const oxc::F32x4 &b) {
	return a.eqApprox(b, 1e-4f, 1e-5f);
}

//Plain floats: an F32x4 member after the name pads the struct, which MSVC on ARM64 refuses (C4324 as an error)

struct DecomposeRow {
	const C8 *name;
	F32 scale[3], axis[3];
	F32 angle;
	F32 expectedScale[3];
	Bool sameRotation;
};

static const DecomposeRow decomposeRows[] = {
	{ "identity", { 1, 1, 1 }, { 0, 0, 1 }, 0, { 1, 1, 1 }, true },
	{ "rotateZ", { 2, 3, 4 }, { 0, 0, 1 }, F32_PI / 2, { 2, 3, 4 }, true },
	{ "anyAxis", { 0.5f, 1.5f, 2.5f }, { 1, 2, 3 }, 2, { 0.5f, 1.5f, 2.5f }, true },
	{ "mirrorX", { -2, 3, 4 }, { 0, 0, 1 }, F32_PI / 2, { -2, 3, 4 }, true },

	//Mirroring y is the same as mirroring x with another rotation
	{ "mirrorY", { 2, -3, 4 }, { 0, 0, 1 }, F32_PI / 2, { -2, 3, 4 }, false }
};

extern "C" void Test_matDecompose(Test *t) {

	Test_setModule(t, "mat decompose");

	const oxc::F32x4 translate(10, 20, 30);
	const QuatF32 rotateZ = QuatF32_angleAxis(oxc::F32x4(0, 0, 1).handle(), F32_PI / 2);

	//w of the scale is 0 here

	const oxc::F32x4x4 composed = oxc::F32x4x4::transformSRTQuat(oxc::F32x4(2, 3, 4), rotateZ, translate);
	Test_assert(t, "composeX", isClose(composed[0], oxc::F32x4(0, -2, 0)));
	Test_assert(t, "composeY", isClose(composed[1], oxc::F32x4(3, 0, 0)));
	Test_assert(t, "composeZ", isClose(composed[2], oxc::F32x4(0, 0, 4)));
	Test_assert(t, "composeTranslate", isClose(composed[3], oxc::F32x4(10, 20, 30, 1)));

	for(const DecomposeRow &row : decomposeRows) {

		const oxc::F32x4 axis(row.axis[0], row.axis[1], row.axis[2]);
		const oxc::F32x4 rowScale(row.scale[0], row.scale[1], row.scale[2]);
		const oxc::F32x4 expectedScale(row.expectedScale[0], row.expectedScale[1], row.expectedScale[2]);

		const QuatF32 rotation = QuatF32_angleAxis(axis.handle(), row.angle);
		const oxc::F32x4x4 matrix = oxc::F32x4x4::transformSRTQuat(rowScale, rotation, translate);

		oxc::F32x4 scale, newTranslate;
		QuatF32 newRotation = QuatF32_identity();
		const Bool decomposed = matrix.decompose(scale, newRotation, newTranslate);

		Test_assert(t, row.name, decomposed);
		Test_assert(t, row.name, isClose(scale, expectedScale));
		Test_assert(t, row.name, isClose(newTranslate, translate));

		//q and -q are the same rotation

		const Bool sameRotation = F32_abs(F32x4_dot4(rotation, newRotation)) > 0.9999f;
		Test_assert(t, row.name, sameRotation == row.sameRotation);

		const oxc::F32x4x4 again = oxc::F32x4x4::transformSRTQuat(scale, newRotation, newTranslate);

		for(U8 i = 0; i < 4; ++i)
			Test_assert(t, row.name, isClose(again[i], matrix[i]));
	}

	QuatF32 onlyRotation = QuatF32_identity();
	const Bool noOutputs = F32x4x4_decompose(composed.handle(), NULL, &onlyRotation, NULL);
	Test_assert(t, "nullOutputs", noOutputs);

	oxc::F32x4 scale(7), kept(7);
	const oxc::F32x4x4 projective = oxc::F32x4x4::perspective(F32_PI / 2, 1, 1, 100);
	const Bool splitProjective = projective.decompose(scale, onlyRotation, kept);
	Test_assert(t, "projective", !splitProjective);

	const oxc::F32x4x4 flat = oxc::F32x4x4::scale(0, 1, 1);
	const Bool splitFlat = flat.decompose(scale, onlyRotation, kept);
	Test_assert(t, "zeroScale", !splitFlat);
	Test_assert(t, "outputsKept", scale == oxc::F32x4(7) && kept == oxc::F32x4(7));
}
