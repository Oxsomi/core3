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
//Its determinant is -1 for a ray along +Z and 1 along -Z, so every value below is exact.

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

	Test_assert(test, "slanted hits", Test_unitTriangle(
		F32x4_create3(0, 0, 0), F32x4_create3(0.5f, 0.25f, 2), 0, 1e30f, &hit
	));

	Test_assert(test, "slanted t", hit.t == 1);
	Test_assert(test, "slanted barycentrics", F32x2_x(hit.barycentrics) == 0.5f && F32x2_y(hit.barycentrics) == 0.25f);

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

	Test_assert(test, "hypotenuse hits", Test_unitTriangleUp(0.5f, 0.5f, &hit));
	Test_assert(test, "hypotenuse barycentrics", F32x2_x(hit.barycentrics) == 0.5f && F32x2_y(hit.barycentrics) == 0.5f);
	Test_assert(test, "edge x = 0 hits", Test_unitTriangleUp(0, 0.5f, &hit));
	Test_assert(test, "edge y = 0 hits", Test_unitTriangleUp(0.5f, 0, &hit));

	Test_assert(test, "vertex 0 hits", Test_unitTriangleUp(0, 0, &hit));
	Test_assert(test, "vertex 1 hits", Test_unitTriangleUp(1, 0, &hit));
	Test_assert(test, "vertex 1 barycentrics", F32x2_x(hit.barycentrics) == 1 && F32x2_y(hit.barycentrics) == 0);
	Test_assert(test, "vertex 2 hits", Test_unitTriangleUp(0, 1, &hit));

	Test_assert(test, "past hypotenuse misses", !Test_unitTriangleUp(0.5f, 0.5f + ulp, &hit));
	Test_assert(test, "past x = 0 misses", !Test_unitTriangleUp(-ulp, 0.5f, &hit));
	Test_assert(test, "past y = 0 misses", !Test_unitTriangleUp(0.5f, -ulp, &hit));
	Test_assert(test, "far outside misses", !Test_unitTriangleUp(3, -2, &hit));
}

static void Test_intersectDegenerate(Test *test) {

	RayTriangleHit hit = (RayTriangleHit) { 0 };

	Test_assert(test, "parallel in plane misses", !Test_unitTriangle(
		F32x4_create3(-1, 0.25f, 2), F32x4_create3(1, 0, 0), 0, 1e30f, &hit
	));

	Test_assert(test, "parallel diagonal in plane misses", !Test_unitTriangle(
		F32x4_create3(-1, -1, 2), F32x4_create3(1, 1, 0), 0, 1e30f, &hit
	));

	Test_assert(test, "parallel off plane misses", !Test_unitTriangle(
		F32x4_create3(-1, 0.25f, 1), F32x4_create3(1, 0, 0), 0, 1e30f, &hit
	));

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

	//The nearer of two triangles wins, and a second hit at the same t doesn't replace the first.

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

		//Inside keeps the barycentrics clear of the edges; every fourth ray aims past the edge opposite v2.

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

//The ray origin offset against known bits of the three coordinates.

typedef struct OffsetCase {
	F32 p[3], n[3];
	U32 bits[3];
} OffsetCase;

static void Test_offsetKnown(Test *test) {

	const OffsetCase cases[] = {

		{ { 1, 2, 3 }, { 0.5f, -0.25f, 1 }, { 0x3F800080, 0x3FFFFFC0, 0x40400100 } },
		{ { -1, -2, -3 }, { 0.5f, -0.25f, 1 }, { 0xBF7FFF80, 0xC0000040, 0xC03FFF00 } },

		{ { 1, 1, 1 }, { 0.003f, 0.004f, -0.004f }, { 0x3F800000, 0x3F800001, 0x3F7FFFFF } },

		{ { 1.f / 32, F32_fromU32Bits(0x3CFFFFFF), -1.f / 32 }, { 1, 1, 1 }, { 0x3D000100, 0x3D001000, 0xBCFFFF00 } },

		{ { 0, 0, 0 }, { 1, -1, 0.5f }, { 0x37800000, 0xB7800000, 0x37000000 } },

		//Scaled by the largest magnitude rounded down to a power of two
		{ { 0.01f, 1000, 0.02f }, { 1, 0, -1 }, { 0x3C91EB85, 0x447A0000, 0x3C47AE14 } }
	};

	Bool known = true, keepsW = true;

	for (U32 i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {

		const OffsetCase *c = &cases[i];
		const F32x4 p = F32x4_create4(c->p[0], c->p[1], c->p[2], 7);
		const F32x4 r = F32x4_offsetRayOrigin(p, F32x4_create3(c->n[0], c->n[1], c->n[2]));

		for (U8 j = 0; j < 3; ++j)
			known &= U32_fromF32Bits(F32x4_get(r, j)) == c->bits[j];

		keepsW &= F32x4_w(r) == 7;
	}

	Test_assert(test, "offsetRayOrigin known answers", known);
	Test_assert(test, "offsetRayOrigin keeps w", keepsW);
}

//A coordinate from 2^-8 to 2^24 in either sign, or a quarter of the time within 1/64 of zero.

static F32 Test_offsetCoordinate(U32 *seed) {

	const F32 v = Random_nextFloat(seed) * 2 - 1;

	if (!Random_nextInt(seed, 4))
		return v / 64;

	return v * F32_fromU32Bits((127 - 8 + Random_nextInt(seed, 33)) << 23);
}

//The two normals leave p on opposite sides of its plane, and a coordinate beyond 1/32 moves by exactly the steps of its normal.

static void Test_offsetRandom(Test *test) {

	U32 seed = Random_seed(0x1234, 0x5678);

	Bool sides = true, farExact = true, farBound = true, nearBound = true, mirrored = true;
	U32 farCount = 0, nearCount = 0;

	for (U32 i = 0; i < 4096; ++i) {

		F32 coordinates[6];

		for (U8 j = 0; j < 6; ++j)
			coordinates[j] = j < 3 ? Test_offsetCoordinate(&seed) : Random_nextFloat(&seed) * 2 - 1;

		const F32x4 p = F32x4_create4(coordinates[0], coordinates[1], coordinates[2], 1);
		const F32x4 direction = F32x4_create3(coordinates[3], coordinates[4], coordinates[5]);
		const F32x4 n = F32x4_len3(direction) < 0.1f ? F32x4_create3(0, 0, 1) : F32x4_normalize3(direction);

		const F32x4 out = F32x4_offsetRayOrigin(p, n), in = F32x4_offsetRayOrigin(p, F32x4_negate(n));
		const F32x4 magnitude = F32x4_abs(p);
		const F32 largest = F32_max(1, F32_max(F32x4_x(magnitude), F32_max(F32x4_y(magnitude), F32x4_z(magnitude))));

		F64 dotOut = 0, dotIn = 0;

		for (U8 j = 0; j < 3; ++j) {

			const F32 c = F32x4_get(p, j), d = F32x4_get(n, j), o = F32x4_get(out, j), m = F32x4_get(in, j);
			const F64 moveOut = (F64) o - (F64) c, moveIn = (F64) m - (F64) c;

			dotOut += moveOut * d;
			dotIn += moveIn * d;

			if (F32_abs(c) < 1.f / 32) {

				//Between half the intended offset and all of it, give or take the rounding of the sum

				const F64 intended = (F64) F32_abs(d) * largest / 65536, slack = F32_abs(c) * 0x1p-23;

				nearBound &= F64_abs(moveOut) <= intended + slack && F64_abs(moveOut) >= intended / 2 - slack;
				++nearCount;
				continue;
			}

			++farCount;

			const I32 steps = (I32) (256 * d);
			const I32 movedOut = (I32) (U32_fromF32Bits(o) - U32_fromF32Bits(c));
			const I32 movedIn = (I32) (U32_fromF32Bits(m) - U32_fromF32Bits(c));

			//The steps are on the magnitude, so they flip on a negative coordinate
			farExact &= movedOut == (c < 0 ? -steps : steps);
			mirrored &= movedIn == -movedOut;

			farBound &= F64_abs(moveOut) <= F32_abs(c) * 0x1p-15 * 1.0001 && moveOut * d >= 0 && moveIn * d <= 0;
		}

		sides &= dotOut > 0 && dotIn < 0;
	}

	Test_assert(test, "offsetRayOrigin leaves to either side", sides);
	Test_assert(test, "offsetRayOrigin far coordinates move by their steps", farExact);
	Test_assert(test, "offsetRayOrigin far coordinates mirror", mirrored);
	Test_assert(test, "offsetRayOrigin far coordinates stay within 2^-15", farBound);
	Test_assert(test, "offsetRayOrigin near coordinates stay within the near offset", nearBound);
	Test_assert(test, "offsetRayOrigin random cases reach far and near", farCount > 1000 && nearCount > 1000);
}

//The vector form has to match the scalar steps per lane bit for bit.

static F32x4 Test_offsetRayOriginReference(F32x4 p, F32x4 n) {

	const F32x4 magnitude = F32x4_abs(p);
	const F32 largest = F32_max(1, F32_max(F32x4_x(magnitude), F32_max(F32x4_y(magnitude), F32x4_z(magnitude))));
	const F32 nearScale = (1.f / 65536) * F32_fromU32Bits(U32_fromF32Bits(largest) & 0x7F800000);

	F32 moved[3];

	for (U8 i = 0; i < 3; ++i) {

		const F32 c = F32x4_get(p, i), d = F32x4_get(n, i);
		const I32 steps = (I32) (256 * d);

		moved[i] = F32_abs(c) < 1.f / 32 ? c + d * nearScale :
			F32_fromU32Bits(U32_fromF32Bits(c) + (U32) (c < 0 ? -steps : steps));
	}

	return F32x4_create4(moved[0], moved[1], moved[2], F32x4_w(p));
}

#define OFFSET_VALUES 1024

static U32 Test_offsetValues(F32 *values, U32 *seed) {

	U32 count = 0;

	const U32 anchors[] = { 0, 1, 2, 3, 0x7FFFFF, 0x800000, 0x800001, 0x3D000000, 0x3F800000 };

	for (U32 i = 0; i < sizeof(anchors) / sizeof(anchors[0]); ++i)
		for (I32 d = -2; d <= 2; ++d) {

			const U32 bits = anchors[i] + (U32) d;

			if (bits >= 0x80000000u)
				continue;

			values[count++] = F32_fromU32Bits(bits);
			values[count++] = F32_fromU32Bits(bits | 0x80000000u);
		}

	for (U32 e = 127 - 30; e <= 127 + 30; ++e)
		for (I32 d = -1; d <= 1; ++d) {
			values[count++] = F32_fromU32Bits((e << 23) + (U32) d);
			values[count++] = F32_fromU32Bits(((e << 23) + (U32) d) | 0x80000000u);
		}

	while (count < OFFSET_VALUES) {
		const U32 bits = Random_pcgHash((*seed)++);
		values[count++] = F32_fromU32Bits(((bits >> 23) & 0xFF) == 0xFF ? bits & ~0x40000000u : bits);
	}

	return count;
}

#define OFFSET_NORMALS 192

static U32 Test_offsetNormals(F32x4 *normals, U32 *seed) {

	U32 count = 0;

	for (U8 axis = 0; axis < 3; ++axis)
		for (F32 sign = -1; sign <= 1; sign += 2) {
			F32 v[3] = { 0, 0, 0 };
			v[axis] = sign;
			normals[count++] = F32x4_create3(v[0], v[1], v[2]);
		}

	for (U32 i = 0; i < 96; ++i) {

		const F32x4 v = F32x4_create3(
			Random_nextFloat(seed) * 2 - 1, Random_nextFloat(seed) * 2 - 1, Random_nextFloat(seed) * 2 - 1
		);

		normals[count++] = F32x4_len3(v) < 0.1f ? F32x4_create3(0, 0, 1) : F32x4_normalize3(v);
	}

	const U32 edges[] = { 0x3B800000, 0x3F800000 };

	for (U32 i = 0; i < 2; ++i)
		for (I32 d = -2; d <= 2; ++d) {
			const F32 v = F32_fromU32Bits(edges[i] + (U32) d);
			normals[count++] = F32x4_create3(v, -v, v);
			normals[count++] = F32x4_create3(-v, v, -v);
			normals[count++] = F32x4_create3(v, 0.5f, -v);
			normals[count++] = F32x4_create3(0.001f, v, -v);
		}

	while (count < OFFSET_NORMALS) {
		const F32 v = F32_fromU32Bits(0x3B800000 + Random_nextInt(seed, 0x20000));
		normals[count++] = F32x4_create3(Random_nextFloat(seed) < 0.5f ? v : -v, 0.75f, -v);
	}

	return count;
}

static void Test_offsetVsReference(Test *test) {

	U32 seed = Random_seed(0x4321, 0x8765);

	F32 values[OFFSET_VALUES];
	F32x4 normals[OFFSET_NORMALS];

	const U32 valueCount = Test_offsetValues(values, &seed), normalCount = Test_offsetNormals(normals, &seed);

	Bool same = true;
	U32 compared = 0;

	for (U32 i = 0; i < valueCount; ++i)
		for (U32 k = 0; k < 8; ++k) {

			const F32 a = values[i], b = values[(i * 7 + k * 131) % valueCount], c = values[(i * 13 + k * 59 + 1) % valueCount];
			const F32 w = (compared % 7) == 6 ? F32_fromU32Bits(0x7FC00001) : b;
			const U32 rotate = k % 3;

			const F32x4 p = F32x4_create4(
				rotate == 0 ? a : (rotate == 1 ? b : c),
				rotate == 0 ? b : (rotate == 1 ? c : a),
				rotate == 0 ? c : (rotate == 1 ? a : b),
				w
			);

			for (U32 j = 0; j < normalCount; ++j) {

				const F32x4 expected = Test_offsetRayOriginReference(p, normals[j]);
				const F32x4 got = F32x4_offsetRayOrigin(p, normals[j]);

				for (U8 l = 0; l < 4; ++l)
					same &= U32_fromF32Bits(F32x4_get(expected, l)) == U32_fromF32Bits(F32x4_get(got, l));

				++compared;
			}
		}

	Test_assert(test, "offsetRayOrigin is bit exact against the scalar steps", same);
	Test_assert(test, "offsetRayOrigin bit exact cases are enough", compared > 1000000);
}

void Test_intersect(Test *test) {

	Test_setModule(test, "intersect");

	Test_intersectHits(test);
	Test_intersectEdges(test);
	Test_intersectDegenerate(test);
	Test_intersectRange(test);
	Test_intersectRandom(test);
	Test_offsetKnown(test);
	Test_offsetRandom(test);
	Test_offsetVsReference(test);
}
