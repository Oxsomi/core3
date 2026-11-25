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

//types/math/test/test_types_math_intersect.c

#include "test_types_math_shared.h"
#include "types/math/intersect.h"
#include "types/math/rand.h"

//The triangle (0, 0, 2), (1, 0, 2), (0, 1, 2), whose normal cross(v1 - v0, v2 - v0) is +Z.
//Its determinant is -1 for a ray along +Z and 1 along -Z, so every value below is exact and compared as such.

static Bool Test_unitTriangle(F32x4 origin, F32x4 dir, F32 tMin, F32 tMax, RayTriangleHit *hit) {
	return F32x4_intersectRayTriangle(
		origin, dir, F32x4_create3(0, 0, 2), F32x4_create3(1, 0, 2), F32x4_create3(0, 1, 2), tMin, tMax, hit
	);
}

static Bool Test_unitTriangleUp(F32 x, F32 y, RayTriangleHit *hit) {
	return Test_unitTriangle(F32x4_create3(x, y, 0), F32x4_create3(0, 0, 1), 0, 1e30f, hit);
}

static void Test_intersectHits(Test *test) {

	RayTriangleHit hit = (RayTriangleHit) { 0 };

	//Along the normal is the back face, against it the front.

	Test_assert(test, "inside hits", Test_unitTriangleUp(0.25f, 0.5f, &hit));
	Test_assert(test, "inside t", hit.t == 2);
	Test_assert(test, "inside barycentrics", F32x2_x(hit.barycentrics) == 0.25f && F32x2_y(hit.barycentrics) == 0.5f);
	Test_assert(test, "along the normal is the back face", !hit.frontFace);

	Test_assert(test, "front hits", Test_unitTriangle(
		F32x4_create3(0.25f, 0.5f, 4), F32x4_create3(0, 0, -1), 0, 1e30f, &hit
	));

	Test_assert(test, "front t", hit.t == 2);
	Test_assert(test, "front barycentrics", F32x2_x(hit.barycentrics) == 0.25f && F32x2_y(hit.barycentrics) == 0.5f);
	Test_assert(test, "against the normal is the front face", hit.frontFace);

	//t is in units of the direction's length, and the w lanes are ignored.

	Test_assert(test, "long direction hits", Test_unitTriangle(
		F32x4_create4(0.25f, 0.25f, 0, 123), F32x4_create4(0, 0, 4, -7), 0, 1e30f, &hit
	));

	Test_assert(test, "long direction t", hit.t == 0.5f);

	//A slanted ray: from the origin along (0.5, 0.25, 2) it meets z = 2 at t = 1, at (0.5, 0.25).

	Test_assert(test, "slanted hits", Test_unitTriangle(
		F32x4_create3(0, 0, 0), F32x4_create3(0.5f, 0.25f, 2), 0, 1e30f, &hit
	));

	Test_assert(test, "slanted t", hit.t == 1);
	Test_assert(test, "slanted barycentrics", F32x2_x(hit.barycentrics) == 0.5f && F32x2_y(hit.barycentrics) == 0.25f);

	//The edges form takes the same triangle as its first vertex and two edges.

	RayTriangleHit edges = (RayTriangleHit) { 0 };

	Test_assert(test, "edges form hits", F32x4_intersectRayTriangleEdges(
		F32x4_create3(0, 0, 0), F32x4_create3(0.5f, 0.25f, 2),
		F32x4_create3(0, 0, 2), F32x4_create3(1, 0, 0), F32x4_create3(0, 1, 0), 0, 1e30f, &edges
	));

	Test_assert(test, "edges form agrees", edges.t == hit.t && edges.frontFace == hit.frontFace);

	Test_assert(
		test, "edges form barycentrics",
		F32x2_x(edges.barycentrics) == F32x2_x(hit.barycentrics) && F32x2_y(edges.barycentrics) == F32x2_y(hit.barycentrics)
	);
}

static void Test_intersectEdges(Test *test) {

	RayTriangleHit hit = (RayTriangleHit) { 0 };
	const F32 ulp = 1.f / (1 << 20);

	//Edges and vertices are inside, whichever edge.

	Test_assert(test, "hypotenuse hits", Test_unitTriangleUp(0.5f, 0.5f, &hit));
	Test_assert(test, "hypotenuse barycentrics", F32x2_x(hit.barycentrics) == 0.5f && F32x2_y(hit.barycentrics) == 0.5f);
	Test_assert(test, "edge x = 0 hits", Test_unitTriangleUp(0, 0.5f, &hit));
	Test_assert(test, "edge y = 0 hits", Test_unitTriangleUp(0.5f, 0, &hit));

	Test_assert(test, "vertex 0 hits", Test_unitTriangleUp(0, 0, &hit));
	Test_assert(test, "vertex 1 hits", Test_unitTriangleUp(1, 0, &hit));
	Test_assert(test, "vertex 1 barycentrics", F32x2_x(hit.barycentrics) == 1 && F32x2_y(hit.barycentrics) == 0);
	Test_assert(test, "vertex 2 hits", Test_unitTriangleUp(0, 1, &hit));

	//And just past each edge is outside.

	Test_assert(test, "past hypotenuse misses", !Test_unitTriangleUp(0.5f, 0.5f + ulp, &hit));
	Test_assert(test, "past x = 0 misses", !Test_unitTriangleUp(-ulp, 0.5f, &hit));
	Test_assert(test, "past y = 0 misses", !Test_unitTriangleUp(0.5f, -ulp, &hit));
	Test_assert(test, "far outside misses", !Test_unitTriangleUp(3, -2, &hit));
}

static void Test_intersectDegenerate(Test *test) {

	RayTriangleHit hit = (RayTriangleHit) { 0 };

	//Parallel to the triangle, in its plane and beside it.

	Test_assert(test, "parallel in plane misses", !Test_unitTriangle(
		F32x4_create3(-1, 0.25f, 2), F32x4_create3(1, 0, 0), 0, 1e30f, &hit
	));

	Test_assert(test, "parallel diagonal in plane misses", !Test_unitTriangle(
		F32x4_create3(-1, -1, 2), F32x4_create3(1, 1, 0), 0, 1e30f, &hit
	));

	Test_assert(test, "parallel off plane misses", !Test_unitTriangle(
		F32x4_create3(-1, 0.25f, 1), F32x4_create3(1, 0, 0), 0, 1e30f, &hit
	));

	//Without area: two coinciding vertices, or three on one line, with the ray through them.

	const F32x4 up = F32x4_create3(0, 0, 1);

	Test_assert(test, "coinciding vertices miss", !F32x4_intersectRayTriangle(
		F32x4_create3(0, 0, 0), up, F32x4_create3(0, 0, 2), F32x4_create3(0, 0, 2), F32x4_create3(0, 1, 2), 0, 1e30f, &hit
	));

	Test_assert(test, "collinear vertices miss", !F32x4_intersectRayTriangle(
		F32x4_create3(0.5f, 0, 0), up, F32x4_create3(0, 0, 2), F32x4_create3(1, 0, 2), F32x4_create3(2, 0, 2), 0, 1e30f, &hit
	));

	Test_assert(test, "zero direction misses", !Test_unitTriangle(
		F32x4_create3(0.25f, 0.25f, 0), F32x4_zero(), 0, 1e30f, &hit
	));

	//NaN anywhere is a miss.

	const F32 nan = F32_fromU32Bits(0x7FC00000);

	Test_assert(test, "NaN origin misses", !Test_unitTriangle(F32x4_create3(nan, 0.25f, 0), up, 0, 1e30f, &hit));
	Test_assert(test, "NaN direction misses", !Test_unitTriangle(
		F32x4_create3(0.25f, 0.25f, 0), F32x4_create3(0, nan, 1), 0, 1e30f, &hit
	));

	Test_assert(test, "NaN tMax misses", !Test_unitTriangle(F32x4_create3(0.25f, 0.25f, 0), up, 0, nan, &hit));
}

static void Test_intersectRange(Test *test) {

	RayTriangleHit hit = (RayTriangleHit) { 0 };

	const F32x4 origin = F32x4_create3(0.25f, 0.25f, 0), up = F32x4_create3(0, 0, 1);
	const F32 above = F32_fromU32Bits(U32_fromF32Bits(2) + 1), below = F32_fromU32Bits(U32_fromF32Bits(2) - 1);
	const F32 inf = F32_fromU32Bits(0x7F800000);

	//The hit is at t = 2: tMin includes it and tMax excludes it.

	Test_assert(test, "tMax at t misses", !Test_unitTriangle(origin, up, 0, 2, &hit));
	Test_assert(test, "tMax past t hits", Test_unitTriangle(origin, up, 0, above, &hit));
	Test_assert(test, "tMin at t hits", Test_unitTriangle(origin, up, 2, inf, &hit));
	Test_assert(test, "tMin past t misses", !Test_unitTriangle(origin, up, above, inf, &hit));
	Test_assert(test, "range before t misses", !Test_unitTriangle(origin, up, 0, below, &hit));

	//Behind the origin is a negative t, outside [0, tMax) but inside a range reaching back.

	const F32x4 behind = F32x4_create3(0.25f, 0.25f, 4);

	Test_assert(test, "behind misses", !Test_unitTriangle(behind, up, 0, inf, &hit));
	Test_assert(test, "behind hits a range reaching back", Test_unitTriangle(behind, up, -3, inf, &hit));
	Test_assert(test, "behind t", hit.t == -2);

	//An origin on the triangle hits at t = 0 when tMin is 0, from either side and whatever the sign of that zero.

	const F32x4 onTriangle = F32x4_create3(0.25f, 0.25f, 2), down = F32x4_create3(0, 0, -1);

	Test_assert(test, "origin on the back face hits", Test_unitTriangle(onTriangle, up, 0, inf, &hit));
	Test_assert(test, "origin on the back face t", hit.t == 0 && !hit.frontFace);
	Test_assert(test, "origin on the front face hits", Test_unitTriangle(onTriangle, down, 0, inf, &hit));
	Test_assert(test, "origin on the front face t", hit.t == 0 && hit.frontFace);

	//A closest hit search alternating the triangle at z = 2 and the same one at z = 1: the nearer one wins, and its
	// second hit at the same t doesn't replace the first.

	const F32x4 v0 = F32x4_create3(0, 0, 2), e1 = F32x4_create3(1, 0, 0), e2 = F32x4_create3(0, 1, 0);
	const F32x4 nearV0 = F32x4_create3(0, 0, 1);

	F32 closest = inf;
	U32 closestId = U32_MAX;

	for (U32 i = 0; i < 4; ++i) {

		if(!F32x4_intersectRayTriangleEdges(origin, up, (i & 1) ? nearV0 : v0, e1, e2, 0, closest, &hit))
			continue;

		closest = hit.t;
		closestId = i;
	}

	Test_assert(test, "closest hit", closest == 1 && closestId == 1);
}

//Rays aimed at a chosen point of random triangles have to find it, and rays aimed past an edge have to miss.
//Grazing rays and slivers are left out, since their answer is as uncertain as their input is rounded.

static void Test_intersectRandom(Test *test) {

	U32 seed = Random_seed(0x1234, 0x5678);
	Bool found = true, missed = true, facing = true, located = true, forms = true;
	U32 tested = 0;

	for (U32 i = 0; i < 4096; ++i) {

		F32 c[12];

		for(U32 j = 0; j < 12; ++j)
			c[j] = Random_nextFloat(&seed) * 8 - 4;

		const F32x4 v0 = F32x4_create3(c[0], c[1], c[2]);
		const F32x4 e1 = F32x4_sub(F32x4_create3(c[3], c[4], c[5]), v0);
		const F32x4 e2 = F32x4_sub(F32x4_create3(c[6], c[7], c[8]), v0);
		const F32x4 dir = F32x4_create3(c[9], c[10], c[11]);
		const F32x4 normal = F32x4_cross3(e1, e2);

		const F32 area = F32x4_len3(normal), dirLen = F32x4_len3(dir);

		if(area < 0.5f || dirLen < 0.5f || F32_abs(F32x4_dot3(normal, dir)) < 0.25f * area * dirLen)
			continue;

		if(F32x4_len3(e1) * F32x4_len3(e2) > 8 * area)
			continue;

		//Inside, both barycentrics are at least 0.05 and their sum at most 0.95; every fourth ray aims past the edge
		// opposite v2 instead.

		const Bool outside = !(i & 3);
		const F32 b0 = 0.05f + Random_nextFloat(&seed) * 0.4f;
		const F32 b1Inside = 0.05f + Random_nextFloat(&seed) * 0.45f;
		const F32 b1 = outside ? -b1Inside : b1Inside;

		const F32 distance = 1 + Random_nextFloat(&seed) * 8;
		const F32x4 target = F32x4_add(v0, F32x4_add(F32x4_mul(e1, F32x4_xxxx4(b0)), F32x4_mul(e2, F32x4_xxxx4(b1))));
		const F32x4 origin = F32x4_sub(target, F32x4_mul(dir, F32x4_xxxx4(distance)));

		RayTriangleHit hit = (RayTriangleHit) { 0 }, viaVertices = (RayTriangleHit) { 0 };

		const Bool isHit = F32x4_intersectRayTriangleEdges(origin, dir, v0, e1, e2, 0, 1e30f, &hit);

		const Bool isHitVertices = F32x4_intersectRayTriangle(
			origin, dir, v0, F32x4_add(v0, e1), F32x4_add(v0, e2), 0, 1e30f, &viaVertices
		);

		++tested;
		forms &= isHit == isHitVertices && hit.frontFace == viaVertices.frontFace;

		if (outside) {
			missed &= !isHit;
			continue;
		}

		found &= isHit;
		facing &= hit.frontFace == (F32x4_dot3(dir, normal) < 0);

		located &=
			F32_abs(hit.t - distance) <= 1e-4f * distance &&
			F32_abs(F32x2_x(hit.barycentrics) - b0) <= 1e-4f &&
			F32_abs(F32x2_y(hit.barycentrics) - b1) <= 1e-4f;
	}

	Test_assert(test, "random cases are enough", tested >= 512);
	Test_assert(test, "random rays find their point", found);
	Test_assert(test, "random rays past an edge miss", missed);
	Test_assert(test, "random front face is against the normal", facing);
	Test_assert(test, "random t and barycentrics", located);
	Test_assert(test, "random vertex and edge forms agree", forms);
}

void Test_intersect(Test *test) {

	Test_setModule(test, "F32x4_intersectRayTriangle");

	Test_intersectHits(test);
	Test_intersectEdges(test);
	Test_intersectDegenerate(test);
	Test_intersectRange(test);
	Test_intersectRandom(test);
}
