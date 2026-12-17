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

//The C side of transformSRTQuat / decompose, checked against the lead's Python model. test_types_math_mat.c owns the
//rest of mat.c and test_types_math_hpp.cpp owns the wrapper; this TU owns the compose and decompose rows below.

//mat.hpp pulls vec4f.hpp, which pre-includes the system headers and the SSE intrinsics at global scope; they must
//not be pulled in for the first time inside a namespace (see the comment on vec_cvt.hpp). mat.h and quat.h come in
//through it, inside oxc::c.
#include "types/math/mat.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//A mirror comes back as a negative x scale, and q and -q are one rotation, so a quaternion matches when it or its
//negation lands within 1e-5 absolute of the expected one; fromOrientation may return either sign in its non-trace branches
static Bool quatEq(F32x4 got, F32x4 want) {
	return F32x4_all(F32x4_eqApproxAdv(got, want, 0, 1e-5f))
		|| F32x4_all(F32x4_eqApproxAdv(got, F32x4_mul(want, F32x4_xxxx4(-1)), 0, 1e-5f));
}

//F32x4x4 is a plain C struct, so C++ has no value constructor taking four rows; this builds one from four rows
static F32x4x4 mat4(F32x4 r0, F32x4 r1, F32x4 r2, F32x4 r3) {
	F32x4x4 m;
	m.v[0] = r0;
	m.v[1] = r1;
	m.v[2] = r2;
	m.v[3] = r3;
	return m;
}

extern "C" void Test_matDecompose(oxc::c::Test *t) {

	Test_setModule(t, "mat decompose");

	const QuatF32 qz = QuatF32_angleAxis(F32x4_create3(0, 0, 1), F32_PI / 2);      //= (0, 0, 0.707107, 0.707107)
	const F32x4 scale234 = F32x4_create3(2, 3, 4);
	const F32x4 trans102030 = F32x4_create3(10, 20, 30);
	const F32x4x4 composeRows = F32x4x4_transformSRTQuat(scale234, qz, trans102030);

	//========================= compose =========================

	Test_assert(t, "composeRows", F32x4x4_eqApproxAdv(composeRows, mat4(
		F32x4_create4(0, -2, 0, 0), F32x4_create4(3, 0, 0, 0),
		F32x4_create4(0, 0, 4, 0), F32x4_create4(10, 20, 30, 1)
	), 1e-4f, 1e-5f));

	Test_assert(t, "composePoint", F32x4_eqApprox4(
		F32x4x4_transformPoint(composeRows, F32x4_create3(1, 1, 1)), F32x4_create4(13, 18, 34, 1)
	));

	Test_assert(t, "matchesProduct", F32x4x4_eqApproxAdv(composeRows, F32x4x4_mul(
		F32x4x4_scale3(2, 3, 4), F32x4x4_mul(F32x4x4_rotateQuat(qz), F32x4x4_translate3(10, 20, 30))
	), 1e-4f, 1e-5f));

	//scale's w is ignored (it would otherwise land in m.v[3].w), so a w = 0 scale still gives row 3 w = 1
	Test_assert(t, "scaleWIgnored", F32x4x4_eqApproxAdv(
		F32x4x4_transformSRTQuat(F32x4_create4(2, 3, 4, 0), qz, trans102030), composeRows, 1e-4f, 1e-5f
	));

	//========================= decompose =========================

	{
		F32x4 scale; QuatF32 rotation; F32x4 translate;
		const Bool ok = F32x4x4_decompose(composeRows, &scale, &rotation, &translate);
		Test_assert(t, "roundTrip", ok
			&& F32x4_eqApprox4(scale, F32x4_create4(2, 3, 4, 0))
			&& quatEq(rotation, qz)
			&& F32x4_eqApprox4(translate, F32x4_create4(10, 20, 30, 0))
		);
	}

	{
		F32x4 scale; QuatF32 rotation; F32x4 translate;
		const F32x4x4 input = F32x4x4_transformSRTQuat(F32x4_create3(-2, 3, 4), qz, trans102030);
		const Bool ok = F32x4x4_decompose(input, &scale, &rotation, &translate);
		Test_assert(t, "mirrorX", ok
			&& F32x4_eqApprox4(scale, F32x4_create4(-2, 3, 4, 0))
			&& quatEq(rotation, qz)
		);
	}

	{
		//A y mirror flips the handedness too, so the rotation comes back as the conjugate z rotation
		F32x4 scale; QuatF32 rotation; F32x4 translate;
		const F32x4x4 input = F32x4x4_transformSRTQuat(F32x4_create3(2, -3, 4), qz, trans102030);
		const Bool ok = F32x4x4_decompose(input, &scale, &rotation, &translate);
		Test_assert(t, "mirrorY", ok
			&& F32x4_eqApprox4(scale, F32x4_create4(-2, 3, 4, 0))
			&& quatEq(rotation, F32x4_create4(0, 0, -0.707107, 0.707107))
			&& F32x4x4_eqApproxAdv(F32x4x4_transformSRTQuat(scale, rotation, translate), input, 1e-4f, 1e-5f)
		);
	}

	{
		const QuatF32 q = QuatF32_angleAxis(F32x4_create3(1, 2, 3), 2);            //= (0.224893, 0.449785, 0.674678, 0.540302)
		const F32x4x4 composed = F32x4x4_transformSRTQuat(F32x4_create3(0.5, 1.5, 2.5), q, F32x4_create3(-1, 2, -3));
		F32x4 scale; QuatF32 rotation; F32x4 translate;
		const Bool ok = F32x4x4_decompose(composed, &scale, &rotation, &translate);
		Test_assert(t, "arbitrary", F32x4x4_eqApproxAdv(composed, mat4(
			F32x4_create4(-0.157497, -0.263377, 0.39475, 0), F32x4_create4(1.39705, -0.0173, 0.54585, 0),
			F32x4_create4(-0.45645, 2.12485, 1.235583, 0), F32x4_create4(-1, 2, -3, 1)
		), 1e-4f, 1e-5f)
			&& ok
			&& F32x4_eqApprox4(scale, F32x4_create4(0.5, 1.5, 2.5, 0))
			&& quatEq(rotation, q)
			&& F32x4_eqApprox4(translate, F32x4_create4(-1, 2, -3, 0))
		);
	}

	{
		F32x4 scale; QuatF32 rotation; F32x4 translate;
		const Bool ok = F32x4x4_decompose(F32x4x4_identity(), &scale, &rotation, &translate);
		Test_assert(t, "identity", ok
			&& F32x4_eqApprox4(scale, F32x4_create4(1, 1, 1, 0))
			&& quatEq(rotation, F32x4_create4(0, 0, 0, 1))
			&& F32x4_eqApprox4(translate, F32x4_zero())
		);
	}

	{
		QuatF32 rotation;
		const Bool ok = F32x4x4_decompose(composeRows, NULL, &rotation, NULL);
		Test_assert(t, "nullOutputs", ok && quatEq(rotation, qz));
	}

	{
		//A projective matrix is refused and the outputs keep their sentinels
		F32x4 scale = F32x4_xxxx4(7); QuatF32 rotation = F32x4_xxxx4(7); F32x4 translate = F32x4_xxxx4(7);
		const Bool ok = F32x4x4_decompose(F32x4x4_perspective(F32_PI / 2, 1, 1, 100), &scale, &rotation, &translate);
		Test_assert(t, "refusesProjective", !ok
			&& F32x4_eqExact4(scale, F32x4_xxxx4(7))
			&& F32x4_eqExact4(rotation, F32x4_xxxx4(7))
			&& F32x4_eqExact4(translate, F32x4_xxxx4(7))
		);
	}

	{
		//A zero length row is refused and the outputs stay untouched
		F32x4 scale = F32x4_xxxx4(7); QuatF32 rotation = F32x4_xxxx4(7); F32x4 translate = F32x4_xxxx4(7);
		const F32x4x4 input = F32x4x4_transformSRTQuat(F32x4_create3(0, 1, 1), qz, F32x4_zero());
		const Bool ok = F32x4x4_decompose(input, &scale, &rotation, &translate);
		Test_assert(t, "refusesZeroScale", !ok
			&& F32x4_eqExact4(scale, F32x4_xxxx4(7))
			&& F32x4_eqExact4(rotation, F32x4_xxxx4(7))
			&& F32x4_eqExact4(translate, F32x4_xxxx4(7))
		);
	}
}
