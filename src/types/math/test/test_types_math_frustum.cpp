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

extern "C" void Test_frustum(oxc::c::Test *t) {

	Test_setModule(t, "frustum");

	//========================= plane extraction =========================

	{
		const F32x4x4 P = F32x4x4_perspective(F32_PI / 2, 1, 1, 100);
		const FrustumF32 f = FrustumF32_fromViewProjection(P);

		const F32x4 want[EFrustumPlane_Count] = {
			F32x4_create4( 0.707107f, 0, 0.707107f, 0),   //left
			F32x4_create4(-0.707107f, 0, 0.707107f, 0),   //right
			F32x4_create4( 0, 0.707107f, 0.707107f, 0),   //bottom
			F32x4_create4( 0,-0.707107f, 0.707107f, 0),   //top
			F32x4_create4( 0, 0, 1, -1),                  //near, reverse Z: z <= w
			F32x4_create4( 0, 0,-1, 100)                  //far
		};

		Test_assert(t, "perspLeft", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Left], want[EFrustumPlane_Left], 1e-4f, 1e-5f
		));

		Test_assert(t, "perspRight", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Right], want[EFrustumPlane_Right], 1e-4f, 1e-5f
		));

		Test_assert(t, "perspBottom", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Bottom], want[EFrustumPlane_Bottom], 1e-4f, 1e-5f
		));

		Test_assert(t, "perspTop", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Top], want[EFrustumPlane_Top], 1e-4f, 1e-5f
		));

		Test_assert(t, "perspNear", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Near], want[EFrustumPlane_Near], 1e-4f, 1e-5f
		));

		Test_assert(t, "perspFar", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Far], want[EFrustumPlane_Far], 1e-4f, 1e-5f
		));

	}

	{
		const F32x4x4 P = F32x4x4_perspective(F32_PI / 2, 1, 1, F32_fromU32Bits(0x7F800000));
		const FrustumF32 f = FrustumF32_fromViewProjection(P);

		const F32x4 want[EFrustumPlane_Count] = {
			F32x4_create4( 0.707107f, 0, 0.707107f, 0),
			F32x4_create4(-0.707107f, 0, 0.707107f, 0),
			F32x4_create4( 0, 0.707107f, 0.707107f, 0),
			F32x4_create4( 0,-0.707107f, 0.707107f, 0),
			F32x4_create4( 0, 0, 1, -1),
			F32x4_create4( 0, 0, 0, 1)                  //zero normal kept, never culls
		};

		Test_assert(t, "infLeft", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Left], want[EFrustumPlane_Left], 1e-4f, 1e-5f
		));

		Test_assert(t, "infRight", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Right], want[EFrustumPlane_Right], 1e-4f, 1e-5f
		));

		Test_assert(t, "infBottom", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Bottom], want[EFrustumPlane_Bottom], 1e-4f, 1e-5f
		));

		Test_assert(t, "infTop", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Top], want[EFrustumPlane_Top], 1e-4f, 1e-5f
		));

		Test_assert(t, "infNear", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Near], want[EFrustumPlane_Near], 1e-4f, 1e-5f
		));

		Test_assert(t, "infFar", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Far], want[EFrustumPlane_Far], 1e-4f, 1e-5f
		));

	}

	{
		const F32x4x4 P = F32x4x4_perspective(F32_PI / 3, 2, 0.5, 50);
		const FrustumF32 f = FrustumF32_fromViewProjection(P);

		const F32x4 want[EFrustumPlane_Count] = {
			F32x4_create4( 0.654654f, 0, 0.755929f, 0),
			F32x4_create4(-0.654654f, 0, 0.755929f, 0),
			F32x4_create4( 0, 0.866025f, 0.5f, 0),
			F32x4_create4( 0,-0.866025f, 0.5f, 0),
			F32x4_create4( 0, 0, 1, -0.5),
			F32x4_create4( 0, 0,-1, 50)
		};

		Test_assert(t, "fovLeft", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Left], want[EFrustumPlane_Left], 1e-4f, 1e-5f
		));

		Test_assert(t, "fovRight", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Right], want[EFrustumPlane_Right], 1e-4f, 1e-5f
		));

		Test_assert(t, "fovBottom", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Bottom], want[EFrustumPlane_Bottom], 1e-4f, 1e-5f
		));

		Test_assert(t, "fovTop", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Top], want[EFrustumPlane_Top], 1e-4f, 1e-5f
		));

		Test_assert(t, "fovNear", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Near], want[EFrustumPlane_Near], 1e-4f, 1e-5f
		));

		Test_assert(t, "fovFar", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Far], want[EFrustumPlane_Far], 1e-4f, 1e-5f
		));

	}

	{
		const F32x4x4 O = F32x4x4_ortho(-2, 2, -1, 1, 0, 10);
		const FrustumF32 f = FrustumF32_fromViewProjection(O);

		const F32x4 want[EFrustumPlane_Count] = {
			F32x4_create4( 1, 0, 0, 2),
			F32x4_create4(-1, 0, 0, 2),
			F32x4_create4( 0, 1, 0, 1),
			F32x4_create4( 0,-1, 0, 1),
			F32x4_create4( 0, 0, 1, 0),
			F32x4_create4( 0, 0,-1, 10)
		};

		Test_assert(t, "orthoLeft", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Left], want[EFrustumPlane_Left], 1e-4f, 1e-5f
		));

		Test_assert(t, "orthoRight", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Right], want[EFrustumPlane_Right], 1e-4f, 1e-5f
		));

		Test_assert(t, "orthoBottom", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Bottom], want[EFrustumPlane_Bottom], 1e-4f, 1e-5f
		));

		Test_assert(t, "orthoTop", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Top], want[EFrustumPlane_Top], 1e-4f, 1e-5f
		));

		Test_assert(t, "orthoNear", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Near], want[EFrustumPlane_Near], 1e-4f, 1e-5f
		));

		Test_assert(t, "orthoFar", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Far], want[EFrustumPlane_Far], 1e-4f, 1e-5f
		));

	}

	{
		const F32x4x4 view = F32x4x4_lookAt(
			F32x4_create4(0, 0, -5, 1), F32x4_create4(0, 0, 0, 1), F32x4_create4(0, 1, 0, 0)
		);

		const F32x4x4 P = F32x4x4_perspective(F32_PI / 2, 1, 1, 100);
		const F32x4x4 VP = F32x4x4_mul(view, P);
		const FrustumF32 f = FrustumF32_fromViewProjection(VP);

		const F32x4 want[EFrustumPlane_Count] = {
			F32x4_create4( 0.707107f, 0, 0.707107f, 3.535534f),
			F32x4_create4(-0.707107f, 0, 0.707107f, 3.535534f),
			F32x4_create4( 0, 0.707107f, 0.707107f, 3.535534f),
			F32x4_create4( 0,-0.707107f, 0.707107f, 3.535534f),
			F32x4_create4( 0, 0, 1, 4),
			F32x4_create4( 0, 0,-1, 95)
		};

		Test_assert(t, "vpLeft", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Left], want[EFrustumPlane_Left], 1e-4f, 1e-5f
		));

		Test_assert(t, "vpRight", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Right], want[EFrustumPlane_Right], 1e-4f, 1e-5f
		));

		Test_assert(t, "vpBottom", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Bottom], want[EFrustumPlane_Bottom], 1e-4f, 1e-5f
		));

		Test_assert(t, "vpTop", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Top], want[EFrustumPlane_Top], 1e-4f, 1e-5f
		));

		Test_assert(t, "vpNear", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Near], want[EFrustumPlane_Near], 1e-4f, 1e-5f
		));

		Test_assert(t, "vpFar", F32x4_eqApproxAdv4(
			f.planes[EFrustumPlane_Far], want[EFrustumPlane_Far], 1e-4f, 1e-5f
		));

	}

	//========================= point, sphere and AABB =========================

	{
		const F32x4x4 view = F32x4x4_lookAt(
			F32x4_create4(0, 0, -5, 1), F32x4_create4(0, 0, 0, 1), F32x4_create4(0, 1, 0, 0)
		);

		const F32x4x4 P = F32x4x4_perspective(F32_PI / 2, 1, 1, 100);
		const F32x4x4 VP = F32x4x4_mul(view, P);
		const FrustumF32 f = FrustumF32_fromViewProjection(VP);

		Test_assert(t, "frustum pointInside", FrustumF32_containsPoint(f, F32x4_create4(0, 0, 0, 1)));
		Test_assert(t, "frustum pointBehindNear", !FrustumF32_containsPoint(f, F32x4_create4(0, 0, -4.5, 1)));
		Test_assert(t, "frustum pointRightOut", !FrustumF32_containsPoint(f, F32x4_create4(10, 0, 0, 1)));
		Test_assert(t, "frustum pointBeforeFar", FrustumF32_containsPoint(f, F32x4_create4(0, 0, 94, 1)));
		Test_assert(t, "frustum pointPastFar", !FrustumF32_containsPoint(f, F32x4_create4(0, 0, 96, 1)));

		Test_assert(t, "frustum sphereTouchesNear", FrustumF32_intersectsSphere(f, F32x4_create4(0, 0, -4.5, 1), 0.6f));
		Test_assert(t, "frustum sphereBehindNear", !FrustumF32_intersectsSphere(f, F32x4_create4(0, 0, -4.5, 1), 0.4f));
		Test_assert(t, "frustum sphereTouchesRight", FrustumF32_intersectsSphere(f, F32x4_create4(10, 0, 0, 1), 3.6f));
		Test_assert(t, "frustum sphereRightOut", !FrustumF32_intersectsSphere(f, F32x4_create4(10, 0, 0, 1), 3.5f));

		Test_assert(t, "frustum boxInside", FrustumF32_intersectsAabb(
			f, F32x4_create4(-1, -1, -1, 1), F32x4_create4(1, 1, 1, 1)
		));

		Test_assert(t, "frustum boxBehind", !FrustumF32_intersectsAabb(
			f, F32x4_create4(-1, -1, -10, 1), F32x4_create4(1, 1, -6, 1)
		));

		Test_assert(t, "frustum boxStraddlesRight", FrustumF32_intersectsAabb(
			f, F32x4_create4(5, -1, -1, 1), F32x4_create4(7, 1, 1, 1)
		));

		Test_assert(t, "frustum boxRightOut", !FrustumF32_intersectsAabb(
			f, F32x4_create4(12, -1, -1, 1), F32x4_create4(14, 1, 1, 1)
		));
	}

	//========================= boundaries =========================

	{
		const F32x4x4 O = F32x4x4_ortho(-2, 2, -1, 1, 0, 10);
		const FrustumF32 f = FrustumF32_fromViewProjection(O);

		Test_assert(t, "frustum onRightPlane", FrustumF32_containsPoint(f, F32x4_create4(2, 0, 5, 1)));
		Test_assert(t, "frustum pastRightPlane", !FrustumF32_containsPoint(f, F32x4_create4(2.001f, 0, 5, 1)));
	}

	{
		const F32x4x4 P = F32x4x4_perspective(F32_PI / 2, 1, 1, F32_fromU32Bits(0x7F800000));
		const FrustumF32 f = FrustumF32_fromViewProjection(P);

		//The zero normal far plane lets anything through the back
		Test_assert(t, "frustum farAway", FrustumF32_containsPoint(f, F32x4_create4(0, 0, 1e30f, 1)));
	}

	//========================= C++ wrapper =========================

	{
		const F32x4x4 view = F32x4x4_lookAt(
			F32x4_create4(0, 0, -5, 1), F32x4_create4(0, 0, 0, 1), F32x4_create4(0, 1, 0, 0)
		);

		const F32x4x4 P = F32x4x4_perspective(F32_PI / 2, 1, 1, 100);
		const F32x4x4 VP = F32x4x4_mul(view, P);

		const oxc::FrustumF32 hf = oxc::FrustumF32::fromViewProjection(VP);
		const FrustumF32 cf = FrustumF32_fromViewProjection(VP);

		Test_assert(t, "frustum hppFromViewProjection", F32x4_eqExact4(
			hf.plane(EFrustumPlane_Near).handle(), cf.planes[EFrustumPlane_Near]
		));

		const F32x4 inside = F32x4_create4(0, 0, 0, 1);
		const F32x4 outside = F32x4_create4(10, 0, 0, 1);
		const F32x4 sphereCenter = F32x4_create4(0, 0, -4.5, 1);
		const F32x4 boxMin = F32x4_create4(-1, -1, -1, 1);
		const F32x4 boxMax = F32x4_create4(1, 1, 1, 1);
		const F32x4 farBoxMin = F32x4_create4(12, -1, -1, 1);
		const F32x4 farBoxMax = F32x4_create4(14, 1, 1, 1);

		Test_assert(t, "frustum hppTests", (
			hf.contains(inside) == FrustumF32_containsPoint(cf, inside) &&
			hf.contains(outside) == FrustumF32_containsPoint(cf, outside) &&
			hf.intersectsSphere(sphereCenter, 0.6f) == FrustumF32_intersectsSphere(cf, sphereCenter, 0.6f) &&
			hf.intersectsSphere(sphereCenter, 0.4f) == FrustumF32_intersectsSphere(cf, sphereCenter, 0.4f) &&
			hf.intersectsAabb(boxMin, boxMax) == FrustumF32_intersectsAabb(cf, boxMin, boxMax) &&
			hf.intersectsAabb(farBoxMin, farBoxMax) == FrustumF32_intersectsAabb(cf, farBoxMin, farBoxMax)
		));
	}

	{
		const oxc::FrustumF32 hf;

		Test_assert(t, "frustum hppPlaneOutOfRange", F32x4_eqExact4(
			hf.plane(EFrustumPlane_Count).handle(), F32x4_zero()
		));
	}
}
