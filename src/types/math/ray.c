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

//types/math/ray.c

#include "types/math/ray.h"
#include "types/math/vec4f_swizzle.h"

#define RAY_IMPL(T, suffix)                                                                                     \
																												\
/* Depth 1 is the near plane. Depth 0 has w = 0 with an infinite far plane, so the second point uses 0.5. */    \
Bool Ray##T##_fromViewport(T##x4x4 inverseViewProjection, T ndcX, T ndcY, Ray##T *ray) {                        \
																												\
	const T##x4 a = T##x4x4_transform(inverseViewProjection, T##x4_create4(ndcX, ndcY, 1, 1));                  \
	const T##x4 b = T##x4x4_transform(inverseViewProjection, T##x4_create4(ndcX, ndcY, 0.5##suffix, 1));        \
																												\
	if(!ray || T##x4_w(a) == 0 || T##x4_w(b) == 0)                                                              \
		return false;                                                                                           \
																												\
	const T##x4 pa = T##x4_div(a, T##x4_xxxx4(T##x4_w(a)));                                                     \
	const T##x4 pb = T##x4_div(b, T##x4_xxxx4(T##x4_w(b)));                                                     \
	const T##x4 delta = T##x4_sub(pb, pa);                                                                      \
																												\
	if(!(T##x4_sqLen3(delta) > 0))                                                                              \
		return false;                                                                                           \
																												\
	ray->origin = T##x4_setWCopy(pa, 0);                                                                        \
	ray->direction = T##x4_normalize3(delta);                                                                   \
	return true;                                                                                                \
}                                                                                                               \
																												\
/* An axis the ray doesn't move along only checks the origin, 0 / 0 would be NaN. */                            \
Bool Ray##T##_intersectAabb(Ray##T ray, T##x4 aabbMin, T##x4 aabbMax, T *t) {                                   \
																												\
	T tMin = T##_fromU32Bits(0xFF800000u);                                                                      \
	T tMax = T##_fromU32Bits(0x7F800000u);                                                                      \
																												\
	for(U8 i = 0; i < 3; ++i) {                                                                                 \
																												\
		const T o = T##x4_get(ray.origin, i);                                                                   \
		const T d = T##x4_get(ray.direction, i);                                                                \
		const T mi = T##x4_get(aabbMin, i);                                                                     \
		const T ma = T##x4_get(aabbMax, i);                                                                     \
																												\
		if(d == 0) {                                                                                            \
			if(o < mi || o > ma)                                                                                \
				return false;                                                                                   \
		}                                                                                                       \
																												\
		else {                                                                                                  \
			const T t1 = (mi - o) / d;                                                                          \
			const T t2 = (ma - o) / d;                                                                          \
																												\
			if(T##_isNaN(t1) || T##_isNaN(t2))                                                                  \
				return false;                                                                                   \
																												\
			tMin = T##_max(tMin, T##_min(t1, t2));                                                              \
			tMax = T##_min(tMax, T##_max(t1, t2));                                                              \
		}                                                                                                       \
	}                                                                                                           \
																												\
	if(tMax < T##_max(tMin, 0))                                                                                 \
		return false;                                                                                           \
																												\
	if(t)                                                                                                       \
		*t = T##_max(tMin, 0);                                                                                  \
																												\
	return true;                                                                                                \
}                                                                                                               \
																												\
/* Measured from the ray point closest to the center, which stays accurate for small spheres far away. */       \
Bool Ray##T##_intersectSphere(Ray##T ray, T##x4 center, T radius, T *t) {                                       \
																												\
	const T dirSq = T##x4_sqLen3(ray.direction);                                                                \
																												\
	if(dirSq == 0)                                                                                              \
		return false;                                                                                           \
																												\
	const T##x4 toCenter = T##x4_sub(center, ray.origin);                                                       \
	const T closest = T##x4_dot3(toCenter, ray.direction) / dirSq;                                              \
	const T##x4 offset = T##x4_sub(toCenter, T##x4_mul(ray.direction, T##x4_xxxx4(closest)));                   \
	const T halfChordSq = radius * radius - T##x4_sqLen3(offset);                                               \
																												\
	if(!(halfChordSq >= 0))                                                                                     \
		return false;                                                                                           \
																												\
	const T halfChord = T##_sqrt(halfChordSq / dirSq);                                                          \
																												\
	if(closest + halfChord < 0)                                                                                 \
		return false;                                                                                           \
																												\
	if(t)                                                                                                       \
		*t = T##_max(closest - halfChord, 0);                                                                   \
																												\
	return true;                                                                                                \
}                                                                                                               \
																												\
/* Moller-Trumbore */                                                                                           \
Bool Ray##T##_intersectTriangle(                                                                                \
	Ray##T ray, T##x4 p0, T##x4 p1, T##x4 p2, T *t, T##x4 *barycentrics                                         \
) {                                                                                                             \
																												\
	const T##x4 e1 = T##x4_sub(p1, p0);                                                                         \
	const T##x4 e2 = T##x4_sub(p2, p0);                                                                         \
	const T##x4 pv = T##x4_cross3(ray.direction, e2);                                                           \
	const T det = T##x4_dot3(e1, pv);                                                                           \
																												\
	if(det == 0)                                                                                                \
		return false;                                                                                           \
																												\
	const T inv = 1 / det;                                                                                      \
	const T##x4 tv = T##x4_sub(ray.origin, p0);                                                                 \
	const T u = T##x4_dot3(tv, pv) * inv;                                                                       \
																												\
	if(!(u >= 0 && u <= 1))                                                                                     \
		return false;                                                                                           \
																												\
	const T##x4 qv = T##x4_cross3(tv, e1);                                                                      \
	const T v = T##x4_dot3(ray.direction, qv) * inv;                                                            \
																												\
	if(!(v >= 0 && u + v <= 1))                                                                                 \
		return false;                                                                                           \
																												\
	const T hit = T##x4_dot3(e2, qv) * inv;                                                                     \
																												\
	if(!(hit >= 0))                                                                                             \
		return false;                                                                                           \
																												\
	if(t)                                                                                                       \
		*t = hit;                                                                                               \
																												\
	if(barycentrics)                                                                                            \
		*barycentrics = T##x4_create4(1 - u - v, u, v, 0);                                                      \
																												\
	return true;                                                                                                \
}

RAY_IMPL(F32, f);

//RAY_IMPL(F64, );        TODO: see MAT_FUNC(F64) in mat.h
