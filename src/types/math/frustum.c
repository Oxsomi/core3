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

//types/math/frustum.c

#include "types/math/frustum.h"

#define FRUSTUM_IMPL(T)                                                                                         \
																												\
/* A plane with no length (the far plane of an infinite projection) stays as it is */                           \
																												\
static T##x4 Frustum##T##_normalizePlane(T##x4 plane) {                                                         \
	const T len = T##x4_len3(plane);                                                                            \
	return len > 0 ? T##x4_div(plane, T##x4_xxxx4(len)) : plane;                                                \
}                                                                                                               \
																												\
/* A clip coordinate is the dot of the point and a column. Reverse Z puts the near plane at z <= w. */          \
																												\
Frustum##T Frustum##T##_fromViewProjection(T##x4x4 viewProjection) {                                            \
																												\
	const T##x4 c0 = T##x4x4_column(viewProjection, 0);                                                         \
	const T##x4 c1 = T##x4x4_column(viewProjection, 1);                                                         \
	const T##x4 c2 = T##x4x4_column(viewProjection, 2);                                                         \
	const T##x4 c3 = T##x4x4_column(viewProjection, 3);                                                         \
																												\
	const Frustum##T frustum = { {                                                                              \
		Frustum##T##_normalizePlane(T##x4_add(c3, c0)), Frustum##T##_normalizePlane(T##x4_sub(c3, c0)),         \
		Frustum##T##_normalizePlane(T##x4_add(c3, c1)), Frustum##T##_normalizePlane(T##x4_sub(c3, c1)),         \
		Frustum##T##_normalizePlane(T##x4_sub(c3, c2)), Frustum##T##_normalizePlane(c2)                         \
	} };                                                                                                        \
																												\
	return frustum;                                                                                             \
}                                                                                                               \
																												\
Bool Frustum##T##_containsPoint(Frustum##T frustum, T##x4 point) {                                              \
																												\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                               \
																												\
		const T##x4 plane = frustum.planes[i];                                                                  \
																												\
		if(T##x4_dot3(plane, point) + T##x4_w(plane) < 0)                                                       \
			return false;                                                                                       \
	}                                                                                                           \
																												\
	return true;                                                                                                \
}                                                                                                               \
																												\
Bool Frustum##T##_intersectsSphere(Frustum##T frustum, T##x4 center, T radius) {                                \
																												\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                               \
																												\
		const T##x4 plane = frustum.planes[i];                                                                  \
																												\
		if(T##x4_dot3(plane, center) + T##x4_w(plane) < -radius)                                                \
			return false;                                                                                       \
	}                                                                                                           \
																												\
	return true;                                                                                                \
}                                                                                                               \
																												\
Bool Frustum##T##_intersectsAabb(Frustum##T frustum, T##x4 aabbMin, T##x4 aabbMax) {                            \
																												\
	const T##x4 center = T##x4_mul(T##x4_add(aabbMin, aabbMax), T##x4_xxxx4(0.5));                              \
	const T##x4 extent = T##x4_mul(T##x4_sub(aabbMax, aabbMin), T##x4_xxxx4(0.5));                              \
																												\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                               \
																												\
		const T##x4 plane = frustum.planes[i];                                                                  \
		const T dist = T##x4_dot3(plane, center) + T##x4_w(plane);                                              \
																												\
		if(dist + T##x4_dot3(T##x4_abs(plane), extent) < 0)                                                     \
			return false;                                                                                       \
	}                                                                                                           \
																												\
	return true;                                                                                                \
}

FRUSTUM_IMPL(F32);
