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

//types/math/test/test_types_math_hpp_quat.cpp

//Each row checks a QuatF32 wrapper member or the F32x4x4 rotate overload against the C call or
// lead-computed value it wraps; test_types_math_quat.c owns the quaternion math itself.

#include "types/math/quat.hpp"
#include "types/math/mat.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_hppQuat(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	//The wrapper shares its names with the C quaternion; these pick the wrapper
	using oxc::QuatF32;
	using oxc::F32x4;
	using oxc::F32x4x4;

	Test_setModule(t, "hppQuat");

	//Values below come from python in double precision; the compare is absolute
	auto near = [&](const QuatF32 &a, F32 x, F32 y, F32 z, F32 w) {
		return F32x4_eqApproxAdv4(a.vector().handle(), F32x4_create4(x, y, z, w), 0, 1e-5f);
	};

	auto nearV = [&](const F32x4 &a, F32 x, F32 y, F32 z, F32 w) {
		return F32x4_eqApproxAdv4(a.handle(), F32x4_create4(x, y, z, w), 0, 1e-5f);
	};

	const F32x4 axisX(1, 0, 0), axisY(0, 1, 0), axisZ(0, 0, 1);
	const QuatF32 qx = QuatF32::angleAxis(axisX, F32_PI / 2);
	const QuatF32 qy = QuatF32::angleAxis(axisY, F32_PI / 2);

	//========================= oxc::QuatF32 =========================

	Test_assert(t, "QuatF32: default is identity", near(QuatF32(), 0, 0, 0, 1));

	{
		const QuatF32 q(1, 2, 3, 4);
		Test_assert(
			t, "QuatF32: components",
			q.x() == 1 && q.y() == 2 && q.z() == 3 && q.w() == 4 && q[3] == 4
		);
	}

	{
		//The setters mutate in place, so the C calls run on a parallel copy and the two are compared

		QuatF32 s(1, 2, 3, 4);
		auto craw = s.handle();
		s.setX(9);
		QuatF32_setX(&craw, 9);
		s.set(2, 7);
		QuatF32_set(&craw, 2, 7);
		Test_assert(t, "QuatF32: setters", near(s, 9, 2, 7, 4) && F32x4_eqExact4(s.handle(), craw));
	}

	Test_assert(t, "QuatF32: angleAxis", near(qx, 0.707107f, 0, 0, 0.707107f));

	//Order matters: qx * qy and qy * qx differ, so a swapped operand shows up

	Test_assert(
		t, "QuatF32: mul order",
		near(qx * qy, 0.5f, 0.5f, 0.5f, 0.5f) && near(qy * qx, 0.5f, 0.5f, -0.5f, 0.5f)
	);

	{
		QuatF32 q = qx;
		q *= qy;
		Test_assert(t, "QuatF32: *=", near(q, 0.5f, 0.5f, 0.5f, 0.5f));
	}

	Test_assert(
		t, "QuatF32: conj",
		F32x4_eqExact4(QuatF32(1, 2, 3, 4).conj().handle(), QuatF32(-1, -2, -3, 4).handle())
	);

	Test_assert(
		t, "QuatF32: inverse",
		near(QuatF32(1, 2, 3, 4).inverse(), -0.033333f, -0.066667f, -0.1f, 0.133333f)
	);

	Test_assert(
		t, "QuatF32: inverseNormalized",
		F32x4_eqExact4(qx.inverseNormalized().handle(), qx.conj().handle())
	);

	Test_assert(t, "QuatF32: normalize", near(QuatF32(0, 0, 3, 4).normalize(), 0, 0, 0.6f, 0.8f));

	//quat.h's convention: conj(q) * p * q, so +90 degrees around +Z maps +X to -Y

	Test_assert(
		t, "QuatF32: applyToNormal",
		nearV(QuatF32::angleAxis(axisZ, F32_PI / 2).applyToNormal(F32x4(1, 0, 0, 0)), 0, -1, 0, 0)
	);

	Test_assert(t, "QuatF32: forward", nearV(qy.forward(), -1, 0, 0, 0));

	Test_assert(
		t, "QuatF32: slerp",
		near(
			QuatF32::slerp(QuatF32(), QuatF32::angleAxis(axisZ, F32_PI / 2), 0.5f),
			0, 0, 0.382683f, 0.92388f
		)
	);

	//The C lerp does not normalize, so the result's length is under 1

	Test_assert(t, "QuatF32: lerp", near(QuatF32::lerp(QuatF32(0, 0, 0, 1), QuatF32(0, 0, 1, 0), 0.5f), 0, 0, 0.5f, 0.5f));

	Test_assert(t, "QuatF32: fromEuler", near(QuatF32::fromEuler(F32x4(30, 0, 0)), 0.258819f, 0, 0, 0.965926f));

	{
		const F32x4 e = QuatF32::fromEuler(F32x4(30, 0, 0)).toEuler();
		Test_assert(
			t, "QuatF32: toEuler",
			F32x4_eqApproxAdv4(e.handle(), F32x4_create4(30, 0, 0, 0), 0, 1e-3f)
		);
	}

	Test_assert(
		t, "QuatF32: equality",
		QuatF32(0, 0, 0, 1) == QuatF32(0, 0, 0, 1.0001f) && QuatF32(0, 0, 0, 1) != QuatF32(0, 0, 1, 0)
	);

	Test_assert(
		t, "QuatF32: eqPrecise",
		QuatF32(0, 0, 0, 1).eqPrecise(QuatF32(0, 0, 0, 1)) && !QuatF32(0, 0, 0, 1).eqPrecise(QuatF32(0, 0, 1, 0))
	);

	{
		//The wrapper result must be exactly what the C call gives on the same vectors

		const F32x4 origin(1, 2, 3), target(4, 6, 3), up(0, 1, 0);
		const QuatF32 td = QuatF32::targetDirection(origin, target, up);
		Test_assert(
			t, "QuatF32: targetDirection",
			F32x4_eqExact4(td.handle(), QuatF32_targetDirection(origin.handle(), target.handle(), up.handle()))
		);

		const F32x4 right(0, 0, 1), fwd(1, 0, 0);
		const QuatF32 fo = QuatF32::fromOrientation(right, up, fwd);
		Test_assert(
			t, "QuatF32: fromOrientation",
			F32x4_eqExact4(fo.handle(), QuatF32_fromOrientation(right.handle(), up.handle(), fwd.handle()))
		);
	}

	//========================= F32x4x4::rotate =========================

	Test_assert(
		t, "F32x4x4: rotate(QuatF32)",
		F32x4x4::rotate(qx) == F32x4x4(F32x4x4_rotateQuat(qx.handle()))
	);
}
