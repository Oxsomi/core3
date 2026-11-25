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

//types/math/camera.c

#include "types/math/camera.h"
#include "types/math/vec4f_swizzle.h"
#include "types/base/mathf.h"

F32x4x4 F32x4x4_view(F32x4 position, F32x4 eulerRad) {
	return F32x4x4_mul(F32x4x4_translate(F32x4_negate(position)), F32x4x4_rotate(eulerRad));
}

F32x4x4 F32x4x4_perspective(F32 fovYRad, F32 aspect, F32 nearPlane, F32 farPlane) {

	const F32 scale = 1 / F32_tan(fovYRad / 2);
	const F32 range = farPlane - nearPlane;

	F32x4x4 m = F32x4x4_zero();
	m.v[0] = F32x4_create4(scale / aspect, 0, 0, 0);
	m.v[1] = F32x4_create4(0, scale, 0, 0);
	m.v[2] = F32x4_create4(0, 0, -nearPlane / range, 1);
	m.v[3] = F32x4_create4(0, 0, F32_isInf(farPlane) ? nearPlane : nearPlane * (farPlane / range), 0);
	return m;
}

F32x4x4 F32x4x4_ortho(F32 left, F32 right, F32 bottom, F32 top, F32 nearPlane, F32 farPlane) {

	const F32 width = right - left;
	const F32 height = top - bottom;
	const F32 range = farPlane - nearPlane;

	F32x4x4 m = F32x4x4_zero();
	m.v[0] = F32x4_create4(2 / width, 0, 0, 0);
	m.v[1] = F32x4_create4(0, 2 / height, 0, 0);
	m.v[2] = F32x4_create4(0, 0, -1 / range, 0);
	m.v[3] = F32x4_create4(-(right + left) / width, -(top + bottom) / height, farPlane / range, 1);
	return m;
}

F32x4x4 F32x4x4_construct(F32x4 x, F32x4 y, F32x4 z, F32x4 eye) {
	F32x4x4 m;
	m.v[0] = F32x4_create4(F32x4_x(x), F32x4_x(y), F32x4_x(z), 0);
	m.v[1] = F32x4_create4(F32x4_y(x), F32x4_y(y), F32x4_y(z), 0);
	m.v[2] = F32x4_create4(F32x4_z(x), F32x4_z(y), F32x4_z(z), 0);
	m.v[3] = F32x4_create4(-F32x4_dot3(x, eye), -F32x4_dot3(y, eye), -F32x4_dot3(z, eye), 1);
	return m;
}

F32x4x4 F32x4x4_lookDir(F32x4 eye, F32x4 direction, F32x4 up) {

	const F32 directionLength = F32x4_len3(direction);
	const F32x4 z = directionLength > 0 ? F32x4_div(direction, F32x4_xxxx4(directionLength)) : F32x4_create3(0, 0, 1);

	const F32 upLength = F32x4_len3(up);

	if(upLength > 0)
		up = F32x4_div(up, F32x4_xxxx4(upLength));

	F32x4 x = F32x4_cross3(up, z);

	if(F32x4_sqLen3(x) < 1e-12f) {

		const F32x4 fallbackUp = F32_abs(F32x4_y(z)) < 0.9f ? F32x4_create3(0, 1, 0) : F32x4_create3(1, 0, 0);

		x = F32x4_cross3(fallbackUp, z);
	}

	x = F32x4_div(x, F32x4_xxxx4(F32x4_len3(x)));

	const F32x4 y = F32x4_cross3(z, x);
	return F32x4x4_construct(x, y, z, eye);
}

F32x4x4 F32x4x4_lookAt(F32x4 eye, F32x4 center, F32x4 up) {
	return F32x4x4_lookDir(eye, F32x4_sub(center, eye), up);
}
