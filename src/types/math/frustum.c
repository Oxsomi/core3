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
#include "types/math/mat.h"
#include "types/math/vec4f_swizzle.h"

static inline F32x4 FrustumF32_normalizePlane(F32x4 plane) {

	const F32 len = F32x4_len3(plane);

	if(len > 0)
		return F32x4_div(plane, F32x4_xxxx4(len));

	const F32 d = F32x4_w(plane);
	return F32x4_create4(0, 0, 0, (F32) ((d > 0) - (d < 0)));
}

//With c the columns of m, clip x >= -w is c3 + c0 and x <= w is c3 - c0, the same for y, z >= 0 is c2 and z <= w is c3 - c2.

FrustumF32 F32x4x4_frustumPlanes(F32x4x4 m) {

	const F32x4x4 c = F32x4x4_transpose(m);

	FrustumF32 f;
	f.planes[0] = FrustumF32_normalizePlane(F32x4_add(c.v[3], c.v[0]));
	f.planes[1] = FrustumF32_normalizePlane(F32x4_sub(c.v[3], c.v[0]));
	f.planes[2] = FrustumF32_normalizePlane(F32x4_add(c.v[3], c.v[1]));
	f.planes[3] = FrustumF32_normalizePlane(F32x4_sub(c.v[3], c.v[1]));
	f.planes[4] = FrustumF32_normalizePlane(F32x4_sub(c.v[3], c.v[2]));
	f.planes[5] = FrustumF32_normalizePlane(c.v[2]);
	return f;
}
