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
#include "types/math/mat.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef enum EFrustumPlane {
	EFrustumPlane_Left,
	EFrustumPlane_Right,
	EFrustumPlane_Bottom,
	EFrustumPlane_Top,
	EFrustumPlane_Near,
	EFrustumPlane_Far,
	EFrustumPlane_Count
} EFrustumPlane;

//viewProjection is mul(view, projection). The xyz of a plane is its normal, which points inside of the frustum:
// a point is inside if dot3(plane, point) + plane.w >= 0 for every plane.
//The far plane of an infinite projection has no normal and never culls.
//The sphere and box tests can return true for something just outside of a corner, but never false for something visible.

#define FRUSTUM_FUNC(T)                                                                                         \
																												\
typedef struct Frustum##T { T##x4 planes[EFrustumPlane_Count]; } Frustum##T;                                    \
																												\
Frustum##T Frustum##T##_fromViewProjection(T##x4x4 viewProjection);                                             \
																												\
Bool Frustum##T##_containsPoint(Frustum##T frustum, T##x4 point);                                               \
																												\
Bool Frustum##T##_intersectsSphere(Frustum##T frustum, T##x4 center, T radius);                                 \
																												\
Bool Frustum##T##_intersectsAabb(Frustum##T frustum, T##x4 aabbMin, T##x4 aabbMax);

FRUSTUM_FUNC(F32);

#ifdef __cplusplus
	}
#endif
