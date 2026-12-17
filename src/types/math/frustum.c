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

#define FRUSTUM_IMPL(T)                                                                                                 \
																														\
/* The clip coordinate j of a point is dot4(p, c_j) with c_j the matrix column j, so the six */                         \
/* frustum planes are the sign combinations of those columns. Reverse Z puts the near plane at */                       \
/* z <= w and the far plane at z >= 0. */                                                                               \
																														\
Frustum##T Frustum##T##_fromViewProjection(T##x4x4 viewProjection) {                                                    \
																														\
	const T##x4 c0 = T##x4x4_column(viewProjection, 0);                                                                 \
	const T##x4 c1 = T##x4x4_column(viewProjection, 1);                                                                 \
	const T##x4 c2 = T##x4x4_column(viewProjection, 2);                                                                 \
	const T##x4 c3 = T##x4x4_column(viewProjection, 3);                                                                 \
																														\
	const T##x4 raw[EFrustumPlane_Count] = {                                                                            \
		T##x4_add(c3, c0), T##x4_sub(c3, c0),                                                                           \
		T##x4_add(c3, c1), T##x4_sub(c3, c1),                                                                           \
		T##x4_sub(c3, c2), c2                                                                                           \
	};                                                                                                                  \
																														\
	Frustum##T frustum;                                                                                                 \
																														\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                                       \
																														\
		const T len = T##x4_len3(raw[i]);                                                                               \
		frustum.planes[i] = len > 0 ? T##x4_div(raw[i], T##x4_xxxx4(len)) : raw[i];                                     \
	}                                                                                                                   \
																														\
	return frustum;                                                                                                     \
}                                                                                                                       \
																														\
Bool Frustum##T##_containsPoint(Frustum##T frustum, T##x4 point) {                                                      \
																														\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                                       \
																														\
		const T##x4 plane = frustum.planes[i];                                                                          \
																														\
		if(T##x4_dot3(plane, point) + T##x4_w(plane) < 0)                                                               \
			return false;                                                                                               \
	}                                                                                                                   \
																														\
	return true;                                                                                                        \
}                                                                                                                       \
																														\
Bool Frustum##T##_intersectsSphere(Frustum##T frustum, T##x4 center, T radius) {                                        \
																														\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                                       \
																														\
		const T##x4 plane = frustum.planes[i];                                                                          \
																														\
		if(T##x4_dot3(plane, center) + T##x4_w(plane) < -radius)                                                        \
			return false;                                                                                               \
	}                                                                                                                   \
																														\
	return true;                                                                                                        \
}                                                                                                                       \
																														\
Bool Frustum##T##_intersectsAabb(Frustum##T frustum, T##x4 aabbMin, T##x4 aabbMax) {                                    \
																														\
	const T##x4 center = T##x4_mul(T##x4_add(aabbMin, aabbMax), T##x4_xxxx4(0.5));                                      \
	const T##x4 extent = T##x4_mul(T##x4_sub(aabbMax, aabbMin), T##x4_xxxx4(0.5));                                      \
																														\
	for(U8 i = 0; i < EFrustumPlane_Count; ++i) {                                                                       \
																														\
		const T##x4 plane = frustum.planes[i];                                                                          \
		const T dist = T##x4_dot3(plane, center) + T##x4_w(plane);                                                      \
																														\
		if(dist + T##x4_dot3(T##x4_abs(plane), extent) < 0)                                                             \
			return false;                                                                                               \
	}                                                                                                                   \
																														\
	return true;                                                                                                        \
}                                                                                                                       \

FRUSTUM_IMPL(F32);
