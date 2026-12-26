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

//types/math/ray.h

#pragma once
#include "types/math/mat.h"

#ifdef __cplusplus
	extern "C" {
#endif

//t is in units of direction, which doesn't have to be normalized.
//The intersect functions only report hits with t >= 0, with t = 0 if the ray starts inside of a box or sphere.
//t and barycentrics can be NULL and aren't written without a hit.

#define RAY_FUNC(T)                                                                                             \
																												\
typedef struct Ray##T { T##x4 origin, direction; } Ray##T;                                                      \
																												\
/* ndcX and ndcY are in [-1, 1] with +y up, the matrix is the inverse of mul(view, projection). */              \
/* The ray starts on the near plane with a normalized direction. False if the matrix is singular. */            \
Bool Ray##T##_fromViewport(T##x4x4 inverseViewProjection, T ndcX, T ndcY, Ray##T *ray);                         \
																												\
Bool Ray##T##_intersectAabb(Ray##T ray, T##x4 aabbMin, T##x4 aabbMax, T *t);                                    \
																												\
Bool Ray##T##_intersectSphere(Ray##T ray, T##x4 center, T radius, T *t);                                        \
																												\
/* Hits both sides of the triangle. barycentrics.xyz are the weights of p0, p1 and p2. */                       \
Bool Ray##T##_intersectTriangle(Ray##T ray, T##x4 p0, T##x4 p1, T##x4 p2, T *t, T##x4 *barycentrics);

RAY_FUNC(F32);

//RAY_FUNC(F64);        TODO: needs F64x4 first, same blocker as MAT_FUNC(F64)

#ifdef __cplusplus
	}
#endif
