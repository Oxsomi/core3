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

//types/math/intersect.h

//Ray triangle intersection and the ray origin offset in F32, the same steps in the same order as the HLSL twins.
//
//Ray triangle, Moller and Trumbore 1997:
//
//  Ray          the direction needn't be normalized: t is in units of its length, and w is ignored.
//  t range      a hit needs tMin <= t < tMax, so passing the nearest t so far as tMax keeps the first of two equal hits.
//  Faces        both faces hit. frontFace is the side the ray meets travelling against cross(v1 - v0, v2 - v0).
//  Edges        a point on an edge or vertex hits when the bounds' products are exact.
//               Not watertight: a ray within rounding of an edge two triangles share can miss both.
//  Misses       a zero determinant (coinciding vertices, a parallel ray where its products are exact) and NaN in any input.
//  Garbage t    a ray in the plane, within rounding of parallel or of collinear vertices' line, can hit at a t that means
//               nothing.
//  Hit          the barycentrics of v1 and v2 (v0's is 1 - x - y), written whatever the result; a zero may be -0.
//
//Against the HLSL twin the bounds agree wherever their products and sums are exact.
//t and the barycentrics go through a reciprocal and products a GPU may round or fuse, so they agree to 8 ulp,
// and a hit within that of tMin or tMax can be decided differently.
//
//Ray origin offset (Waechter and Binder, Ray Tracing Gems chapter 6): moves a hit point p along the geometric normal n,
// or -n for the other side, with n finite and about unit length, p finite and w copied.
//A coordinate at least 1/32 from zero moves by trunc(256 n) ulps; nearer zero it moves by n 2^-16 times the largest of
// p's magnitudes, at least 1 and rounded down to a power of two.
//Every step is an integer or exact, so the HLSL twin returns the same bits.

#pragma once
#include "types/math/vec2f.h"
#include "types/math/vec4f.h"
#include "types/math/vec4f_swizzle.h"
#include "types/math/vec4i.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Field order mirrors the HLSL RayTriangleHit, where the barycentrics lead so the struct needs no padding.

typedef struct RayTriangleHit {
	F32x2 barycentrics;
	F32 t;
	Bool frontFace;
} RayTriangleHit;

//The triangle as v0, v0 + e1 and v0 + e2, the form a traversal keeps. hit is required.

static inline Bool F32x4_intersectRayTriangleEdges(
	F32x4 origin,
	F32x4 dir,
	F32x4 v0,
	F32x4 e1,
	F32x4 e2,
	F32 tMin,
	F32 tMax,
	RayTriangleHit *hit
) {

	const F32x4 pvec = F32x4_cross3(dir, e2);
	const F32 det = F32x4_dot3(e1, pvec);

	const F32x4 tvec = F32x4_sub(origin, v0);
	const F32x4 qvec = F32x4_cross3(tvec, e1);

	//Scaling by det's sign is exact, so the bounds below see the products as they are.

	const F32 flip = det < 0 ? -1.f : 1.f;
	const F32 absDet = det * flip;
	const F32 u = F32x4_dot3(tvec, pvec) * flip;
	const F32 v = F32x4_dot3(dir, qvec) * flip;

	//A zero det is already a miss; skipping its reciprocal avoids the division.

	const F32 invDet = det != 0 ? 1 / det : 0;
	const F32 absInvDet = F32_abs(invDet);

	hit->t = F32x4_dot3(e2, qvec) * invDet;
	hit->barycentrics = F32x2_create2(u * absInvDet, v * absInvDet);
	hit->frontFace = det > 0;

	return absDet > 0 && u >= 0 && v >= 0 && u + v <= absDet && hit->t >= tMin && hit->t < tMax;
}

static inline Bool F32x4_intersectRayTriangle(
	F32x4 origin,
	F32x4 dir,
	F32x4 v0,
	F32x4 v1,
	F32x4 v2,
	F32 tMin,
	F32 tMax,
	RayTriangleHit *hit
) {
	return F32x4_intersectRayTriangleEdges(origin, dir, v0, F32x4_sub(v1, v0), F32x4_sub(v2, v0), tMin, tMax, hit);
}

static inline F32x4 F32x4_offsetRayOrigin(F32x4 p, F32x4 n) {

	const F32x4 magnitude = F32x4_abs(p);

	const F32x4 largest = F32x4_max(
		F32x4_xxxx4(1), F32x4_max(F32x4_xxxx(magnitude), F32x4_max(F32x4_yyyy(magnitude), F32x4_zzzz(magnitude)))
	);

	const I32x4 exponent = I32x4_and(I32x4_bitsF32x4(largest), I32x4_xxxx4(0x7F800000));
	const F32x4 nearScale = F32x4_mul(F32x4_xxxx4(1.f / 65536), F32x4_bitsI32x4(exponent));
	const F32x4 nearMoved = F32x4_add(p, F32x4_mul(n, nearScale));

	const I32x4 steps = I32x4_fromF32x4(F32x4_mul(F32x4_xxxx4(256), n));
	const I32x4 signedSteps = I32x4_select(I32x4_fromF32x4(F32x4_lt(p, F32x4_zero())), I32x4_negate(steps), steps);
	const F32x4 farMoved = F32x4_bitsI32x4(I32x4_add(I32x4_bitsF32x4(p), signedSteps));

	const F32x4 moved = F32x4_select(F32x4_lt(magnitude, F32x4_xxxx4(1.f / 32)), nearMoved, farMoved);
	return F32x4_setWCopy(moved, F32x4_w(p));
}

#ifdef __cplusplus
	}
#endif
