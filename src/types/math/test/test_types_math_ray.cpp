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

//types/math/test/test_types_math_ray.cpp
//Exercises ray.h and the oxc::RayF32 wrapper: viewport unprojection and box, sphere, triangle hits.

#include "types/math/ray.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_ray(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "ray");

	//========================= triangle =========================

	{
		const F32x4 p0 = F32x4_create4(0, 0, 5, 0), p1 = F32x4_create4(1, 0, 5, 0), p2 = F32x4_create4(0, 1, 5, 0);

		const RayF32 hitRay = { F32x4_create4(0.25f, 0.25f, 0, 0), F32x4_create4(0, 0, 1, 0) };
		F32 hitT = 0;
		F32x4 hitBary = F32x4_zero();
		const Bool hit = RayF32_intersectTriangle(hitRay, p0, p1, p2, &hitT, &hitBary);

		Test_assert(
			t, "ray triHit",
			hit && F32_abs(hitT - 5) < 5e-5f &&
			F32x4_eqApproxAdv4(hitBary, F32x4_create4(0.5f, 0.25f, 0.25f, 0), 0, 1e-4f)
		);

		const RayF32 scaledRay = { F32x4_create4(0.2f, 0.3f, 0, 0), F32x4_create4(0, 0, 2, 0) };
		F32 scaledT = 0;
		F32x4 scaledBary = F32x4_zero();
		const Bool scaled = RayF32_intersectTriangle(scaledRay, p0, p1, p2, &scaledT, &scaledBary);

		Test_assert(
			t, "ray triHitScaledDir",
			scaled && F32_abs(scaledT - 2.5f) < 2.5e-5f &&
			F32x4_eqApproxAdv4(scaledBary, F32x4_create4(0.5f, 0.2f, 0.3f, 0), 0, 1e-4f)
		);

		const RayF32 missRay = { F32x4_create4(1, 1, 0, 0), F32x4_create4(0, 0, 1, 0) };
		Test_assert(t, "ray triMiss", !RayF32_intersectTriangle(missRay, p0, p1, p2, nullptr, nullptr));

		const RayF32 behindRay = { F32x4_create4(0.25f, 0.25f, 10, 0), F32x4_create4(0, 0, 1, 0) };
		Test_assert(t, "ray triBehind", !RayF32_intersectTriangle(behindRay, p0, p1, p2, nullptr, nullptr));

		const RayF32 backRay = { F32x4_create4(0.25f, 0.25f, 10, 0), F32x4_create4(0, 0, -1, 0) };
		F32 backT = 0;
		const Bool back = RayF32_intersectTriangle(backRay, p0, p1, p2, &backT, nullptr);

		Test_assert(t, "ray triBackFace", back && F32_abs(backT - 5) < 5e-5f);

		const RayF32 parallelRay = { F32x4_create4(0.25f, 0.25f, 0, 0), F32x4_create4(1, 0, 0, 0) };
		Test_assert(t, "ray triParallel", !RayF32_intersectTriangle(parallelRay, p0, p1, p2, nullptr, nullptr));

		const RayF32 edgeRay = { F32x4_create4(0.5f, 0, 0, 0), F32x4_create4(0, 0, 1, 0) };
		F32 edgeT = 0;
		F32x4 edgeBary = F32x4_zero();
		const Bool edge = RayF32_intersectTriangle(edgeRay, p0, p1, p2, &edgeT, &edgeBary);

		Test_assert(
			t, "ray triEdge",
			edge && F32_abs(edgeT - 5) < 5e-5f &&
			F32x4_eqApproxAdv4(edgeBary, F32x4_create4(0.5f, 0.5f, 0, 0), 0, 1e-4f)
		);
	}

	//========================= box =========================

	{
		const F32x4 bmin = F32x4_create4(-1, -1, -1, 0), bmax = F32x4_create4(1, 1, 1, 0);

		const RayF32 hitRay = { F32x4_create4(-5, 0, 0, 0), F32x4_create4(1, 0, 0, 0) };
		F32 hitT = 0;
		const Bool hit = RayF32_intersectAabb(hitRay, bmin, bmax, &hitT);
		Test_assert(t, "ray boxHit", hit && F32_abs(hitT - 4) < 4e-5f);

		const RayF32 insideRay = { F32x4_zero(), F32x4_create4(1, 0, 0, 0) };
		F32 insideT = 0;
		const Bool inside = RayF32_intersectAabb(insideRay, bmin, bmax, &insideT);
		Test_assert(t, "ray boxInside", inside && insideT == 0);

		const RayF32 missRay = { F32x4_create4(-5, 2, 0, 0), F32x4_create4(1, 0, 0, 0) };
		Test_assert(t, "ray boxMiss", !RayF32_intersectAabb(missRay, bmin, bmax, nullptr));

		const RayF32 behindRay = { F32x4_create4(5, 0, 0, 0), F32x4_create4(1, 0, 0, 0) };
		Test_assert(t, "ray boxBehind", !RayF32_intersectAabb(behindRay, bmin, bmax, nullptr));

		const RayF32 scaledRay = { F32x4_create4(-5, 0, 0, 0), F32x4_create4(2, 0, 0, 0) };
		F32 scaledT = 0;
		const Bool scaled = RayF32_intersectAabb(scaledRay, bmin, bmax, &scaledT);
		Test_assert(t, "ray boxScaledDir", scaled && F32_abs(scaledT - 2) < 2e-5f);

		const RayF32 diagRay = { F32x4_create4(-5, -5, -5, 0), F32x4_create4(1, 1, 1, 0) };
		F32 diagT = 0;
		const Bool diag = RayF32_intersectAabb(diagRay, bmin, bmax, &diagT);
		Test_assert(t, "ray boxDiagonal", diag && F32_abs(diagT - 4) < 4e-5f);

		const RayF32 faceRay = { F32x4_create4(-5, 1, 0, 0), F32x4_create4(1, 0, 0, 0) };
		F32 faceT = 0;
		const Bool face = RayF32_intersectAabb(faceRay, bmin, bmax, &faceT);
		Test_assert(t, "ray boxParallelOnFace", face && F32_abs(faceT - 4) < 4e-5f);
	}

	//========================= sphere =========================

	{
		const F32x4 center = F32x4_create4(0, 0, 10, 0);
		const F32 radius = 2;

		const RayF32 hitRay = { F32x4_zero(), F32x4_create4(0, 0, 1, 0) };
		F32 hitT = 0;
		const Bool hit = RayF32_intersectSphere(hitRay, center, radius, &hitT);
		Test_assert(t, "ray sphereHit", hit && F32_abs(hitT - 8) < 8e-5f);

		const RayF32 insideRay = { center, F32x4_create4(0, 0, 1, 0) };
		F32 insideT = 0;
		const Bool inside = RayF32_intersectSphere(insideRay, center, radius, &insideT);
		Test_assert(t, "ray sphereInside", inside && insideT == 0);

		const RayF32 missRay = { F32x4_create4(3, 0, 0, 0), F32x4_create4(0, 0, 1, 0) };
		Test_assert(t, "ray sphereMiss", !RayF32_intersectSphere(missRay, center, radius, nullptr));

		const RayF32 tangentRay = { F32x4_create4(2, 0, 0, 0), F32x4_create4(0, 0, 1, 0) };
		F32 tangentT = 0;
		const Bool tangent = RayF32_intersectSphere(tangentRay, center, radius, &tangentT);
		Test_assert(t, "ray sphereTangent", tangent && F32_abs(tangentT - 10) < 1e-5f);

		const RayF32 behindRay = { F32x4_create4(0, 0, 20, 0), F32x4_create4(0, 0, 1, 0) };
		Test_assert(t, "ray sphereBehind", !RayF32_intersectSphere(behindRay, center, radius, nullptr));

		const RayF32 scaledRay = { F32x4_zero(), F32x4_create4(0, 0, 2, 0) };
		F32 scaledT = 0;
		const Bool scaled = RayF32_intersectSphere(scaledRay, center, radius, &scaledT);
		Test_assert(t, "ray sphereScaledDir", scaled && F32_abs(scaledT - 4) < 4e-5f);

		const RayF32 zeroRay = { F32x4_zero(), F32x4_zero() };
		Test_assert(t, "ray sphereZeroDir", !RayF32_intersectSphere(zeroRay, center, radius, nullptr));
	}

	//========================= viewport =========================

	{
		const F32x4x4 view = F32x4x4_lookAt(F32x4_create4(0, 0, -5, 0), F32x4_zero(), F32x4_create4(0, 1, 0, 0));

		const F32x4x4 persp = F32x4x4_perspective(F32_PI / 2, 1, 1, 100);
		F32x4x4 inv = F32x4x4_zero();
		const Bool invOk = F32x4x4_inverse(F32x4x4_mul(view, persp), &inv);
		Test_assert(t, "ray viewport inverse", invOk);

		RayF32 centerRay = { F32x4_zero(), F32x4_zero() };
		const Bool centerOk = RayF32_fromViewport(inv, 0, 0, &centerRay);
		const F32x4 unitZ = F32x4_create4(0, 0, 1, 0);

		Test_assert(
			t, "ray viewCenter",
			centerOk &&
			F32x4_eqApproxAdv4(centerRay.origin, F32x4_create4(0, 0, -4, 0), 0, 1e-4f) &&
			F32x4_eqApproxAdv4(centerRay.direction, unitZ, 0, 1e-4f)
		);

		RayF32 cornerRay = { F32x4_zero(), F32x4_zero() };
		const Bool cornerOk = RayF32_fromViewport(inv, 1, 1, &cornerRay);
		const F32 third = 0.57735f;

		Test_assert(
			t, "ray viewCorner",
			cornerOk &&
			F32x4_eqApproxAdv4(cornerRay.origin, F32x4_create4(1, 1, -4, 0), 0, 1e-4f) &&
			F32x4_eqApproxAdv4(cornerRay.direction, F32x4_create4(third, third, third, 0), 0, 1e-4f)
		);

		RayF32 offsetRay = { F32x4_zero(), F32x4_zero() };
		const Bool offsetOk = RayF32_fromViewport(inv, -0.5f, 0.25f, &offsetRay);
		const F32x4 offsetDir = F32x4_create4(-0.436436f, 0.218218f, 0.872872f, 0);

		Test_assert(
			t, "ray viewOffset",
			offsetOk &&
			F32x4_eqApproxAdv4(offsetRay.origin, F32x4_create4(-0.5f, 0.25f, -4, 0), 0, 1e-4f) &&
			F32x4_eqApproxAdv4(offsetRay.direction, offsetDir, 0, 1e-4f)
		);

		const F32x4x4 infinitePersp = F32x4x4_perspective(F32_PI / 2, 1, 1, F32_fromU32Bits(0x7F800000));
		F32x4x4 infiniteInv = F32x4x4_zero();
		const Bool infiniteOk = F32x4x4_inverse(F32x4x4_mul(view, infinitePersp), &infiniteInv);
		RayF32 infiniteRay = { F32x4_zero(), F32x4_zero() };
		const Bool infiniteRayOk = RayF32_fromViewport(infiniteInv, -0.5f, 0.25f, &infiniteRay);

		Test_assert(
			t, "ray viewInfiniteFar",
			infiniteOk && infiniteRayOk &&
			F32x4_eqApproxAdv4(infiniteRay.origin, offsetRay.origin, 0, 1e-4f) &&
			F32x4_eqApproxAdv4(infiniteRay.direction, offsetRay.direction, 0, 1e-4f)
		);

		const F32x4x4 ortho = F32x4x4_ortho(-2, 2, -1, 1, 0, 10);
		F32x4x4 orthoInv = F32x4x4_zero();
		const Bool orthoOk = F32x4x4_inverse(ortho, &orthoInv);
		RayF32 orthoRay = { F32x4_zero(), F32x4_zero() };
		const Bool orthoRayOk = RayF32_fromViewport(orthoInv, 0.5f, -1, &orthoRay);

		Test_assert(
			t, "ray viewOrtho",
			orthoOk && orthoRayOk &&
			F32x4_eqApproxAdv4(orthoRay.origin, F32x4_create4(1, -1, 0, 0), 0, 1e-4f) &&
			F32x4_eqApproxAdv4(orthoRay.direction, unitZ, 0, 1e-4f)
		);

		const F32x4x4 singular = F32x4x4_zero();
		RayF32 singularRay = { F32x4_zero(), F32x4_zero() };
		const Bool singularOk = RayF32_fromViewport(singular, 0, 0, &singularRay);

		Test_assert(
			t, "ray viewSingular",
			!singularOk &&
			F32x4_eqExact4(singularRay.origin, F32x4_zero()) &&
			F32x4_eqExact4(singularRay.direction, F32x4_zero())
		);

		const F32x4 triP0 = F32x4_create4(0, 0, 5, 0), triP1 = F32x4_create4(1, 0, 5, 0), triP2 = F32x4_create4(0, 1, 5, 0);
		const RayF32 triRay = { F32x4_create4(0.25f, 0.25f, 0, 0), unitZ };
		Test_assert(t, "ray nullOut", RayF32_intersectTriangle(triRay, triP0, triP1, triP2, nullptr, nullptr));
	}

	//========================= oxc::RayF32 wrapper =========================

	{
		const F32x4x4 view = F32x4x4_lookAt(F32x4_create4(0, 0, -5, 0), F32x4_zero(), F32x4_create4(0, 1, 0, 0));
		F32x4x4 inv = F32x4x4_zero();
		const Bool invOk = F32x4x4_inverse(F32x4x4_mul(view, F32x4x4_perspective(F32_PI / 2, 1, 1, 100)), &inv);

		RayF32 cRay = { F32x4_zero(), F32x4_zero() };
		const Bool cOk = RayF32_fromViewport(inv, -0.5f, 0.25f, &cRay);

		oxc::RayF32 wRay;
		const Bool wOk = oxc::RayF32::fromViewport(oxc::F32x4x4(inv), -0.5f, 0.25f, wRay);

		Test_assert(
			t, "ray hppFromViewport",
			invOk && cOk && wOk &&
			F32x4_eqExact4(wRay.handle().origin, cRay.origin) &&
			F32x4_eqExact4(wRay.handle().direction, cRay.direction)
		);

		const F32x4 p0 = F32x4_create4(0, 0, 5, 0), p1 = F32x4_create4(1, 0, 5, 0), p2 = F32x4_create4(0, 1, 5, 0);
		const oxc::RayF32 triRay = oxc::RayF32(
			oxc::F32x4(F32x4_create4(0.25f, 0.25f, 0, 0)), oxc::F32x4(F32x4_create4(0, 0, 1, 0))
		);

		F32 triT = 0;
		oxc::F32x4 triBary;
		const Bool triOk = triRay.intersectTriangle(
			oxc::F32x4(p0), oxc::F32x4(p1), oxc::F32x4(p2), triT, triBary
		);

		Test_assert(
			t, "ray hppTriangle",
			triOk && F32_abs(triT - 5) < 5e-5f &&
			F32x4_eqApproxAdv4(triBary.handle(), F32x4_create4(0.5f, 0.25f, 0.25f, 0), 0, 1e-4f)
		);

		const oxc::RayF32 boxRay = oxc::RayF32(
			oxc::F32x4(F32x4_create4(-5, 0, 0, 0)), oxc::F32x4(F32x4_create4(1, 0, 0, 0))
		);

		F32 boxT = 0;
		const Bool boxOk = boxRay.intersectAabb(
			oxc::F32x4(F32x4_create4(-1, -1, -1, 0)), oxc::F32x4(F32x4_create4(1, 1, 1, 0)), boxT
		);

		Test_assert(t, "ray hppBox", boxOk && F32_abs(boxT - 4) < 4e-5f);
	}
}
