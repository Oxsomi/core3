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

//shader_compiler/shaders/camera.hlsli

//View and projection matrices and jitter, mirroring the CPU camera functions, which document the conventions.

#pragma once
#include "@mat.hlsli"

//https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dxmatrixperspectivefovlh

//Moves the world so the camera at position sits at the origin, then rotates it
F32x4x4 F32x4x4_view(F32x3 position, F32x3 rotation) {
	return mul(F32x4x4_translate(-position), F32x4x4_rotate(rotation));
}

F32x4x4 F32x4x4_perspective(F32 fovYRad, F32 aspect, F32 near, F32 far) {

	F32 scale = 1 / tan(fovYRad / 2);

	return F32x4x4(
		scale / aspect,     0,      0,                              0,
		0,                  scale,  0,                              0,
		0,                  0,      -near / (far - near),           1,
		0,                  0,      isinf(far) ? near : near * (far / (far - near)),        0
	);
}

F32x4x4 F32x4x4_construct(F32x3 x, F32x3 y, F32x3 z, F32x3 eye) {
	return F32x4x4(
		x.x,               y.x,                z.x,                0,
		x.y,                y.y,                z.y,                0,
		x.z,                y.z,                z.z,                0,
		-dot(x, eye),       -dot(y, eye),       -dot(z, eye),       1
	);
}

F32x4x4 F32x4x4_lookDir(F32x3 eye, F32x3 direction, F32x3 up) {

	const F32 directionLength = length(direction);
	const F32x3 z = directionLength > 0 ? direction / directionLength : F32x3(0, 0, 1);
	const F32 upLength = length(up);

	if(upLength > 0)
		up /= upLength;

	F32x3 x = cross(up, z);

	if(dot(x, x) < 1e-12)
		x = cross(abs(z.y) < 0.9 ? F32x3(0, 1, 0) : F32x3(1, 0, 0), z);

	x /= length(x);

	const F32x3 y = cross(z, x);

	return F32x4x4_construct(x, y, z, eye);
}

F32x4x4 F32x4x4_lookAt(F32x3 eye, F32x3 center, F32x3 up) {
	return F32x4x4_lookDir(eye, center - eye, up);
}

//Moves the image by an NDC offset, adding it times w to the clip x and y; documented with the CPU twin.

F32x4x4 F32x4x4_jitter(F32x4x4 m, F32 ndcX, F32 ndcY) {

	const F32x4 offset = F32x4(ndcX, ndcY, 0, 0);

	[unroll]
	for(U32 i = 0; i < 4; ++i)
		m[i] += m[i].wwww * offset;

	return m;
}

F32x4x4 F32x4x4_jitterPixels(F32x4x4 m, F32 pixelX, F32 pixelY, F32 width, F32 height) {
	return F32x4x4_jitter(m, 2 * pixelX / width, 2 * pixelY / height);
}
