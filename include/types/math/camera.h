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

//types/math/camera.h

#pragma once
#include "types/math/mat.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Camera and projection matrices, left handed (+Z into the screen) with reverse Z: clip depth is [0, 1], near on 1.
//The HLSL twins agree to 2^-16 of max(1, |result|), as a GPU's tan is not the CPU's.

//Moves the world so the camera at position sits at the origin, then orients it.
F32x4x4 F32x4x4_view(F32x4 position, F32x4 eulerRad);

//The view matrix of an orthonormal basis and an eye position, the inverse of the camera's own transform.
F32x4x4 F32x4x4_construct(F32x4 x, F32x4 y, F32x4 z, F32x4 eye);

//A zero direction looks along +Z; an up that is zero or parallel to it falls back to a perpendicular axis.
F32x4x4 F32x4x4_lookDir(F32x4 eye, F32x4 direction, F32x4 up);
F32x4x4 F32x4x4_lookAt(F32x4 eye, F32x4 center, F32x4 up);

//farPlane may be positive infinity.
F32x4x4 F32x4x4_perspective(F32 fovYRad, F32 aspect, F32 nearPlane, F32 farPlane);
F32x4x4 F32x4x4_ortho(F32 left, F32 right, F32 bottom, F32 top, F32 nearPlane, F32 farPlane);

static inline F32x4x4 F32x4x4_orthoSize(F32 width, F32 height, F32 nearPlane, F32 farPlane) {
	return F32x4x4_ortho(-width / 2, width / 2, -height / 2, height / 2, nearPlane, farPlane);
}

//Moves the image by (ndcX, ndcY) in NDC on any projection or view projection, leaving depth alone.
//jitterPixels takes the offset in pixels of a width by height target.
//Cull with the unjittered matrix, so the result doesn't change from frame to frame.

static inline F32x4x4 F32x4x4_jitter(F32x4x4 m, F32 ndcX, F32 ndcY) {

	const F32x4 offset = F32x4_create4(ndcX, ndcY, 0, 0);
	F32x4x4 r = F32x4x4_zero();

	for(U8 i = 0; i < 4; ++i)
		r.v[i] = F32x4_add(m.v[i], F32x4_mul(F32x4_wwww(m.v[i]), offset));

	return r;
}

static inline F32x4x4 F32x4x4_jitterPixels(F32x4x4 m, F32 pixelX, F32 pixelY, F32 width, F32 height) {
	return F32x4x4_jitter(m, 2 * pixelX / width, 2 * pixelY / height);
}

#ifdef __cplusplus
	}
#endif
