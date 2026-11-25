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

//shader_compiler/shaders/intersect.hlsli
//
//Ray primitive intersection in F32, without ray tracing hardware, and the ray origin offset.
//The CPU twin of the same names states the rules and how closely the two agree.

#pragma once
#include "@types.hlsli"

//The F32x2 leads so the struct needs no padding under any layout rule, std430's 8 byte F32x2 alignment included.

struct RayTriangleHit {
	F32x2 barycentrics;        //Of v1 and v2
	F32 t;
	Bool frontFace;
};

//The triangle as its first vertex and two edges, v0, v0 + e1 and v0 + e2.

Bool intersectRayTriangleEdges(
	F32x3 origin,
	F32x3 dir,
	F32x3 v0,
	F32x3 e1,
	F32x3 e2,
	F32 tMin,
	F32 tMax,
	out RayTriangleHit hit
) {

	const F32x3 pvec = cross(dir, e2);
	const F32 det = dot(e1, pvec);

	const F32x3 tvec = origin - v0;
	const F32x3 qvec = cross(tvec, e1);

	//Scaling by det's sign is exact, so the bounds below see the products as they are.

	const F32 flip = det < 0 ? -1.f : 1.f;
	const F32 absDet = det * flip;
	const F32 u = dot(tvec, pvec) * flip;
	const F32 v = dot(dir, qvec) * flip;

	const F32 invDet = rcp(det);

	hit.t = dot(e2, qvec) * invDet;
	hit.barycentrics = F32x2(u, v) * abs(invDet);
	hit.frontFace = det > 0;

	return absDet > 0 && u >= 0 && v >= 0 && u + v <= absDet && hit.t >= tMin && hit.t < tMax;
}

//The same test against the triangle v0, v1, v2.

Bool intersectRayTriangle(
	F32x3 origin,
	F32x3 dir,
	F32x3 v0,
	F32x3 v1,
	F32x3 v2,
	F32 tMin,
	F32 tMax,
	out RayTriangleHit hit
) {
	return intersectRayTriangleEdges(origin, dir, v0, v1 - v0, v2 - v0, tMin, tMax, hit);
}

//The hit point p offset along the geometric normal n, bit for bit as F32x4_offsetRayOrigin.

F32x3 offsetRayOrigin(F32x3 p, F32x3 n) {

	const F32x3 magnitude = abs(p);
	const F32 largest = max(1, max(magnitude.x, max(magnitude.y, magnitude.z)));
	const F32 nearScale = (1.f / 65536) * asfloat(asuint(largest) & 0x7F800000u);
	const I32x3 steps = (I32x3) (256 * n);

	return select(magnitude < 1.f / 32, p + n * nearScale, asfloat(asuint(p) + (U32x3) select(p < 0, -steps, steps)));
}
