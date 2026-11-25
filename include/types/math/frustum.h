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

//types/math/frustum.h

#pragma once
#include "types/math/vec4f.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct F32x4x4 F32x4x4;

//Left, right, bottom, top, near and far, each an inward unit normal in xyz and the offset in w.

typedef struct FrustumF32 {
	F32x4 planes[6];
} FrustumF32;

//The planes of the volume p * m maps into clip space, in the space p is in (world for a view projection).
//p is inside a plane when dot3(plane, p) + plane.w >= 0. An infinite far plane comes back as (0, 0, 0, 1), inside always.
FrustumF32 F32x4x4_frustumPlanes(F32x4x4 m);

//Conservative: false only for a shape wholly behind one plane, so one past an edge or corner is true and one touching a
// plane is inside. A box is aabbMin <= aabbMax, finite, w ignored; a sphere is the xyz center and w radius. The HLSL
// twins agree except for a shape within rounding of a plane.

static inline Bool FrustumF32_intersectAABB(FrustumF32 frustum, F32x4 aabbMin, F32x4 aabbMax) {

	const F32x4 center = F32x4_mul(F32x4_add(aabbMin, aabbMax), F32x4_xxxx4(0.5f));
	const F32x4 half = F32x4_mul(F32x4_sub(aabbMax, aabbMin), F32x4_xxxx4(0.5f));

	for(U8 i = 0; i < 6; ++i) {

		const F32x4 plane = frustum.planes[i];

		if(F32x4_dot3(plane, center) + F32x4_w(plane) + F32x4_dot3(F32x4_abs(plane), half) < 0)
			return false;
	}

	return true;
}

static inline Bool FrustumF32_intersectSphere(FrustumF32 frustum, F32x4 sphere) {

	const F32 radius = F32x4_w(sphere);

	for(U8 i = 0; i < 6; ++i) {

		const F32x4 plane = frustum.planes[i];

		if(F32x4_dot3(plane, sphere) + F32x4_w(plane) + radius < 0)
			return false;
	}

	return true;
}

#ifdef __cplusplus
	}
#endif
