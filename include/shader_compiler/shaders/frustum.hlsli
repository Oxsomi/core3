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

//shader_compiler/shaders/frustum.hlsli

//Frustum planes of an F32x4x4 and the box and sphere tests against them. Mirrors the frustum functions on the CPU side.

#pragma once
#include "@types.hlsli"

//The planes of the volume m maps to clip space, in the order and orientation documented with the CPU twin.

struct FrustumF32 {
	F32x4 planes[6];
};

F32x4 FrustumF32_normalizePlane(F32x4 plane) {
	const F32 len = length(plane.xyz);
	return len > 0 ? plane / len : F32x4(0, 0, 0, (F32) sign(plane.w));
}

FrustumF32 F32x4x4_frustumPlanes(F32x4x4 m) {

	const F32x4x4 c = transpose(m);

	FrustumF32 f;
	f.planes[0] = FrustumF32_normalizePlane(c[3] + c[0]);
	f.planes[1] = FrustumF32_normalizePlane(c[3] - c[0]);
	f.planes[2] = FrustumF32_normalizePlane(c[3] + c[1]);
	f.planes[3] = FrustumF32_normalizePlane(c[3] - c[1]);
	f.planes[4] = FrustumF32_normalizePlane(c[3] - c[2]);
	f.planes[5] = FrustumF32_normalizePlane(c[2]);
	return f;
}

//Frustum tests against the planes of F32x4x4_frustumPlanes; the CPU twin states the rules.

Bool FrustumF32_intersectAABB(FrustumF32 frustum, F32x3 aabbMin, F32x3 aabbMax) {

	const F32x3 center = (aabbMin + aabbMax) * 0.5f;
	const F32x3 half = (aabbMax - aabbMin) * 0.5f;

	[unroll]
	for(U32 i = 0; i < 6; ++i) {

		const F32x4 plane = frustum.planes[i];

		if(dot(plane.xyz, center) + plane.w + dot(abs(plane.xyz), half) < 0)
			return false;
	}

	return true;
}

Bool FrustumF32_intersectSphere(FrustumF32 frustum, F32x4 sphere) {

	[unroll]
	for(U32 i = 0; i < 6; ++i) {

		const F32x4 plane = frustum.planes[i];

		if(dot(plane.xyz, sphere.xyz) + plane.w + sphere.w < 0)
			return false;
	}

	return true;
}
