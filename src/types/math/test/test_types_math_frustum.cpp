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

//types/math/test/test_types_math_frustum.cpp

#include "types/math/frustum.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

static const F32 infinity = F32_fromU32Bits(0x7F800000);

struct FrustumPlanesRow {
	const C8 *name;
	oxc::F32x4x4 viewProjection;
	oxc::F32x4 planes[EFrustumPlane_Count];        //Left, right, bottom, top, near, far
};

//The camera is at z = -5 and looks at +z, the near plane is at -4 and the far plane at 95

static oxc::F32x4x4 frustumCamera() {
	return oxc::F32x4x4::translate(0, 0, 5) * oxc::F32x4x4::perspective(F32_PI / 2, 1, 1, 100);
}

static void Test_frustumPlanes(Test *t) {

	const F32 s = 0.707107f;

	const FrustumPlanesRow rows[] = {
		{
			"camera", frustumCamera(),
			{
				{ s, 0, s, 5 * s }, { -s, 0, s, 5 * s },
				{ 0, s, s, 5 * s }, { 0, -s, s, 5 * s },
				{ 0, 0, 1, 4 }, { 0, 0, -1, 95 }
			}
		},
		{
			"infinite", oxc::F32x4x4::perspective(F32_PI / 2, 1, 1, infinity),
			{ { s, 0, s, 0 }, { -s, 0, s, 0 }, { 0, s, s, 0 }, { 0, -s, s, 0 }, { 0, 0, 1, -1 }, { 0, 0, 0, 1 } }
		},
		{
			"aspect", oxc::F32x4x4::perspective(F32_PI / 3, 2, 0.5f, 50),
			{
				{ 0.654654f, 0, 0.755929f, 0 }, { -0.654654f, 0, 0.755929f, 0 },
				{ 0, 0.866025f, 0.5f, 0 }, { 0, -0.866025f, 0.5f, 0 },
				{ 0, 0, 1, -0.5f }, { 0, 0, -1, 50 }
			}
		},
		{
			"ortho", oxc::F32x4x4::ortho(-2, 2, -1, 1, 0, 10),
			{ { 1, 0, 0, 2 }, { -1, 0, 0, 2 }, { 0, 1, 0, 1 }, { 0, -1, 0, 1 }, { 0, 0, 1, 0 }, { 0, 0, -1, 10 } }
		}
	};

	for(const FrustumPlanesRow &row : rows) {

		const oxc::FrustumF32 frustum = oxc::FrustumF32::fromViewProjection(row.viewProjection);

		for(U8 i = 0; i < EFrustumPlane_Count; ++i) {
			const oxc::F32x4 plane = frustum.plane((EFrustumPlane) i);
			Test_assert(t, row.name, F32x4_eqApproxAdv4(plane.handle(), row.planes[i].handle(), 1e-4f, 1e-5f));
		}
	}
}

extern "C" void Test_frustum(Test *t) {

	Test_setModule(t, "frustum");
	Test_frustumPlanes(t);

	const oxc::FrustumF32 camera = oxc::FrustumF32::fromViewProjection(frustumCamera());

	Test_assert(t, "pointInside", camera.contains({ 0, 0, 0 }));
	Test_assert(t, "pointBeforeNear", !camera.contains({ 0, 0, -4.5f }));
	Test_assert(t, "pointRight", !camera.contains({ 10, 0, 0 }));
	Test_assert(t, "pointPastFar", !camera.contains({ 0, 0, 96 }));

	Test_assert(t, "sphereTouchesNear", camera.intersectsSphere({ 0, 0, -4.5f }, 0.6f));
	Test_assert(t, "sphereBeforeNear", !camera.intersectsSphere({ 0, 0, -4.5f }, 0.4f));
	Test_assert(t, "sphereTouchesRight", camera.intersectsSphere({ 10, 0, 0 }, 3.6f));
	Test_assert(t, "sphereRight", !camera.intersectsSphere({ 10, 0, 0 }, 3.5f));

	Test_assert(t, "boxInside", camera.intersectsAabb({ -1, -1, -1 }, { 1, 1, 1 }));
	Test_assert(t, "boxTouchesRight", camera.intersectsAabb({ 5, -1, -1 }, { 7, 1, 1 }));
	Test_assert(t, "boxRight", !camera.intersectsAabb({ 12, -1, -1 }, { 14, 1, 1 }));
	Test_assert(t, "boxBehind", !camera.intersectsAabb({ -1, -1, -10 }, { 1, 1, -6 }));

	const oxc::F32x4x4 infinite = oxc::F32x4x4::perspective(F32_PI / 2, 1, 1, infinity);
	Test_assert(t, "infiniteFar", oxc::FrustumF32::fromViewProjection(infinite).contains({ 0, 0, 1e30f }));
	Test_assert(t, "planeOutOfRange", camera.plane(EFrustumPlane_Count) == oxc::F32x4::zero());
}
