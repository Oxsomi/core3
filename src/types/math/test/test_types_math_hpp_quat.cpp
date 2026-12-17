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

//The quaternion math itself is tested in test_types_math_quat.c

#include "types/math/quat.hpp"
#include "types/math/mat.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

static Bool isClose(const oxc::F32x4 &a, F32 x, F32 y, F32 z, F32 w) {
	return F32x4_eqApproxAdv4(a.handle(), F32x4_create4(x, y, z, w), 0, 1e-5f);
}

static Bool isClose(const oxc::QuatF32 &a, F32 x, F32 y, F32 z, F32 w) {
	return isClose(a.vector(), x, y, z, w);
}

extern "C" void Test_hppQuat(Test *t) {

	Test_setModule(t, "hppQuat");

	const oxc::F32x4 axisX(1, 0, 0), axisY(0, 1, 0), axisZ(0, 0, 1);
	const oxc::QuatF32 qx = oxc::QuatF32::angleAxis(axisX, F32_PI / 2);
	const oxc::QuatF32 qy = oxc::QuatF32::angleAxis(axisY, F32_PI / 2);
	const oxc::QuatF32 qz = oxc::QuatF32::angleAxis(axisZ, F32_PI / 2);
	const oxc::QuatF32 q1234(1, 2, 3, 4);

	Test_assert(t, "identity", isClose(oxc::QuatF32(), 0, 0, 0, 1));
	Test_assert(t, "components", q1234.x() == 1 && q1234.y() == 2 && q1234.z() == 3 && q1234.w() == 4);
	Test_assert(t, "index", q1234[2] == 3);

	oxc::QuatF32 changed = q1234;
	changed.setX(9);
	changed.set(2, 7);
	Test_assert(t, "setters", isClose(changed, 9, 2, 7, 4));

	Test_assert(t, "angleAxis", isClose(qx, 0.707107f, 0, 0, 0.707107f));
	Test_assert(t, "mulXY", isClose(qx * qy, 0.5f, 0.5f, 0.5f, 0.5f));
	Test_assert(t, "mulYX", isClose(qy * qx, 0.5f, 0.5f, -0.5f, 0.5f));

	oxc::QuatF32 product = qx;
	product *= qy;
	Test_assert(t, "mulAssign", isClose(product, 0.5f, 0.5f, 0.5f, 0.5f));

	Test_assert(t, "conj", isClose(q1234.conj(), -1, -2, -3, 4));
	Test_assert(t, "inverse", isClose(q1234.inverse(), -0.033333f, -0.066667f, -0.1f, 0.133333f));
	Test_assert(t, "inverseNormalized", isClose(qx.inverseNormalized(), -0.707107f, 0, 0, 0.707107f));
	Test_assert(t, "normalize", isClose(oxc::QuatF32(0, 0, 3, 4).normalize(), 0, 0, 0.6f, 0.8f));

	Test_assert(t, "applyToNormal", isClose(qz.applyToNormal(axisX), 0, -1, 0, 0));
	Test_assert(t, "forward", isClose(qy.forward(), -1, 0, 0, 0));
	Test_assert(t, "up", isClose(qz.up(), 1, 0, 0, 0));
	Test_assert(t, "right", isClose(qz.right(), 0, -1, 0, 0));

	Test_assert(t, "slerp", isClose(oxc::QuatF32::slerp(oxc::QuatF32(), qz, 0.5f), 0, 0, 0.382683f, 0.92388f));

	const oxc::QuatF32 halfTurn(0, 0, 1, 0);
	Test_assert(t, "lerp", isClose(oxc::QuatF32::lerp(oxc::QuatF32(), halfTurn, 0.5f), 0, 0, 0.5f, 0.5f));

	const oxc::QuatF32 euler = oxc::QuatF32::fromEuler(oxc::F32x4(30, 0, 0));
	const Bool sameEuler = F32x4_eqApproxAdv4(euler.toEuler().handle(), F32x4_create4(30, 0, 0, 0), 0, 1e-3f);
	Test_assert(t, "fromEuler", isClose(euler, 0.258819f, 0, 0, 0.965926f));
	Test_assert(t, "toEuler", sameEuler);

	Test_assert(t, "equal", oxc::QuatF32() == oxc::QuatF32(0, 0, 0, 1.0001f));
	Test_assert(t, "notEqual", oxc::QuatF32() != halfTurn);
	Test_assert(t, "eqPrecise", oxc::QuatF32().eqPrecise(oxc::QuatF32()));
	Test_assert(t, "neqPrecise", oxc::QuatF32().neqPrecise(halfTurn));

	//Different vectors for every argument, so swapped arguments can't pass

	const oxc::F32x4 origin(1, 2, 3), target(4, 6, 3);
	const QuatF32 direction = QuatF32_targetDirection(origin.handle(), target.handle(), axisY.handle());
	const oxc::QuatF32 cppDirection = oxc::QuatF32::targetDirection(origin, target, axisY);
	Test_assert(t, "targetDirection", F32x4_eqExact4(cppDirection.handle(), direction));

	const QuatF32 orientation = QuatF32_fromOrientation(axisZ.handle(), axisY.handle(), axisX.handle());
	const oxc::QuatF32 cppOrientation = oxc::QuatF32::fromOrientation(axisZ, axisY, axisX);
	Test_assert(t, "fromOrientation", F32x4_eqExact4(cppOrientation.handle(), orientation));

	Test_assert(t, "matrixRotate", oxc::F32x4x4::rotate(qx) == oxc::F32x4x4(F32x4x4_rotateQuat(qx.handle())));
}
