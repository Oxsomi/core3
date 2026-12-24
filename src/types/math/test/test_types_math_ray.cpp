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

#include "types/math/ray.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

static Bool isClose(const oxc::F32x4 &a, const oxc::F32x4 &b) {
	return a.eqApprox(b, 0, 1e-4f);
}

static Bool isClose(F32 a, F32 b) { return F32_abs(a - b) <= 1e-4f; }

static const F32 notANumber = F32_fromU32Bits(0x7FC00000);

struct RayRow {
	const C8 *name;
	oxc::F32x4 origin, direction;
	Bool hit;
	F32 t;
};

static void Test_rayTriangle(Test *t) {

	const oxc::F32x4 p0(0, 0, 5), p1(1, 0, 5), p2(0, 1, 5);

	struct TriangleRow { RayRow ray; oxc::F32x4 barycentrics; };

	const TriangleRow rows[] = {
		{ { "triangleHit", { 0.2f, 0.3f, 0 }, { 0, 0, 1 }, true, 5 }, { 0.5f, 0.2f, 0.3f } },
		{ { "triangleLongDirection", { 0.2f, 0.3f, 0 }, { 0, 0, 2 }, true, 2.5f }, { 0.5f, 0.2f, 0.3f } },
		{ { "triangleBackFace", { 0.2f, 0.3f, 10 }, { 0, 0, -1 }, true, 5 }, { 0.5f, 0.2f, 0.3f } },
		{ { "triangleEdge", { 0.5f, 0, 0 }, { 0, 0, 1 }, true, 5 }, { 0.5f, 0.5f, 0 } },
		{ { "triangleMiss", { 1, 1, 0 }, { 0, 0, 1 }, false, 0 }, {} },
		{ { "triangleBehind", { 0.2f, 0.3f, 10 }, { 0, 0, 1 }, false, 0 }, {} },
		{ { "triangleParallel", { 0.2f, 0.3f, 0 }, { 1, 0, 0 }, false, 0 }, {} },
		{ { "triangleNaN", { notANumber, 0, 0 }, { 0, 0, 1 }, false, 0 }, {} }
	};

	for(const TriangleRow &row : rows) {
		F32 distance = 0;
		oxc::F32x4 barycentrics;
		const oxc::RayF32 ray(row.ray.origin, row.ray.direction);
		const Bool hit = ray.intersectTriangle(p0, p1, p2, distance, barycentrics);
		Test_assert(t, row.ray.name, hit == row.ray.hit);
		Test_assert(t, row.ray.name, isClose(distance, row.ray.t));
		Test_assert(t, row.ray.name, isClose(barycentrics, row.barycentrics));
	}

	const oxc::RayF32 ray(rows[0].ray.origin, rows[0].ray.direction);
	const Bool hit = RayF32_intersectTriangle(ray.handle(), p0.handle(), p1.handle(), p2.handle(), nullptr, nullptr);
	Test_assert(t, "triangleNoOutputs", hit);
}

static void Test_rayBox(Test *t) {

	const oxc::F32x4 boxMin(-1, -1, -1), boxMax(1, 1, 1);

	const RayRow rows[] = {
		{ "boxHit", { -5, 0, 0 }, { 1, 0, 0 }, true, 4 },
		{ "boxInside", { 0, 0, 0 }, { 1, 0, 0 }, true, 0 },
		{ "boxLongDirection", { -5, 0, 0 }, { 2, 0, 0 }, true, 2 },
		{ "boxDiagonal", { -5, -5, -5 }, { 1, 1, 1 }, true, 4 },
		{ "boxAlongFace", { -5, 1, 0 }, { 1, 0, 0 }, true, 4 },
		{ "boxMiss", { -5, 2, 0 }, { 1, 0, 0 }, false, 0 },
		{ "boxBehind", { 5, 0, 0 }, { 1, 0, 0 }, false, 0 },
		{ "boxNaN", { notANumber, 0, 0 }, { 1, 0, 0 }, false, 0 },
		{ "boxNaNStillAxis", { -5, notANumber, 0 }, { 1, 0, 0 }, false, 0 }
	};

	for(const RayRow &row : rows) {
		F32 distance = 0;
		const Bool hit = oxc::RayF32(row.origin, row.direction).intersectAabb(boxMin, boxMax, distance);
		Test_assert(t, row.name, hit == row.hit);
		Test_assert(t, row.name, isClose(distance, row.t));
	}
}

static void Test_raySphere(Test *t) {

	const oxc::F32x4 center(0, 0, 10);

	const RayRow rows[] = {
		{ "sphereHit", { 0, 0, 0 }, { 0, 0, 1 }, true, 8 },
		{ "sphereInside", { 0, 0, 10 }, { 0, 0, 1 }, true, 0 },
		{ "sphereLongDirection", { 0, 0, 0 }, { 0, 0, 2 }, true, 4 },
		{ "sphereTangent", { 2, 0, 0 }, { 0, 0, 1 }, true, 10 },
		{ "sphereMiss", { 3, 0, 0 }, { 0, 0, 1 }, false, 0 },
		{ "sphereBehind", { 0, 0, 20 }, { 0, 0, 1 }, false, 0 },
		{ "sphereNoDirection", { 0, 0, 0 }, { 0, 0, 0 }, false, 0 },
		{ "sphereNaN", { notANumber, 0, 0 }, { 0, 0, 1 }, false, 0 }
	};

	for(const RayRow &row : rows) {
		F32 distance = 0;
		const Bool hit = oxc::RayF32(row.origin, row.direction).intersectSphere(center, 2, distance);
		Test_assert(t, row.name, hit == row.hit);
		Test_assert(t, row.name, isClose(distance, row.t));
	}

	//The ray passes just beside a small sphere that is far away

	F32 distance = 0;
	const oxc::RayF32 farRay(oxc::F32x4(0.11f, 0, 0), oxc::F32x4(0, 0, 1));
	const Bool farHit = farRay.intersectSphere(oxc::F32x4(0, 0, 10000), 0.1f, distance);
	Test_assert(t, "sphereFarMiss", !farHit);
}

static void Test_rayViewport(Test *t) {

	const F32 infinity = F32_fromU32Bits(0x7F800000);
	const oxc::F32x4x4 view = oxc::F32x4x4::translate(0, 0, 5);
	const oxc::F32x4x4 viewProjection = view * oxc::F32x4x4::perspective(F32_PI / 2, 1, 1, 100);
	const oxc::F32x4x4 viewInfinite = view * oxc::F32x4x4::perspective(F32_PI / 2, 1, 1, infinity);

	struct ViewportRow {
		const C8 *name;
		oxc::F32x4x4 viewProjection;
		F32 x, y;
		oxc::F32x4 origin, direction;
	};

	const ViewportRow rows[] = {
		{ "viewportCenter", viewProjection, 0, 0, { 0, 0, -4 }, { 0, 0, 1 } },
		{ "viewportOffset", viewProjection, -0.5f, 0.25f, { -0.5f, 0.25f, -4 }, { -0.436436f, 0.218218f, 0.872872f } },
		{ "viewportInfinite", viewInfinite, -0.5f, 0.25f, { -0.5f, 0.25f, -4 }, { -0.436436f, 0.218218f, 0.872872f } },
		{ "viewportOrtho", oxc::F32x4x4::ortho(-2, 2, -1, 1, 0, 10), 0.5f, -1, { 1, -1, 0 }, { 0, 0, 1 } }
	};

	for(const ViewportRow &row : rows) {

		oxc::F32x4x4 inverse;
		const Bool inverted = row.viewProjection.inverse(inverse);
		Test_assert(t, row.name, inverted);

		oxc::RayF32 ray;
		const Bool created = oxc::RayF32::fromViewport(inverse, row.x, row.y, ray);
		Test_assert(t, row.name, created);
		Test_assert(t, row.name, isClose(ray.origin(), row.origin));
		Test_assert(t, row.name, isClose(ray.direction(), row.direction));
	}

	oxc::RayF32 ray;
	const Bool singular = oxc::RayF32::fromViewport(oxc::F32x4x4::zero(), 0, 0, ray);
	Test_assert(t, "viewportSingular", !singular);
}

extern "C" void Test_ray(Test *t) {
	Test_setModule(t, "ray");
	Test_rayTriangle(t);
	Test_rayBox(t);
	Test_raySphere(t);
	Test_rayViewport(t);
}
