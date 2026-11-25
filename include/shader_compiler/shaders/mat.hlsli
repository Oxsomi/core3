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

//shader_compiler/shaders/mat.hlsli
//
//F32x4x4 transforms and the 4x4 inverse, mirroring the CPU functions, which document the conventions.

#pragma once
#include "@types.hlsli"

F32x4x4 F32x4x4_scale(F32x4 scale) {
	return F32x4x4(
		scale.x, 0, 0, 0,
		0, scale.y, 0, 0,
		0, 0, scale.z, 0,
		0, 0, 0, scale.w
	);
}

F32x4x4 F32x4x4_scale(F32 x, F32 y, F32 z, F32 w = 1) { return F32x4x4_scale(F32x4(x, y, z, w)); }

F32x4x4 F32x4x4_translate(F32x3 translate) {
	return F32x4x4(
		1, 0, 0, 0,
		0, 1, 0, 0,
		0, 0, 1, 0,
		translate.x, translate.y, translate.z, 1
	);
}

F32x4x4 F32x4x4_translate(F32 x, F32 y, F32 z) { return F32x4x4_translate(F32x3(x, y, z)); }

//Rotations take radians; positive angles rotate counter clockwise looking down the axis to the origin.
//rotateX sends Y to +Z, rotateY sends Z to +X and rotateZ sends X to +Y.

F32x4x4 F32x4x4_rotateX(F32 rad) {
	F32x4x4 res = F32x4x4_scale(1.xxxx);
	res[1][1] = cos(rad);   res[2][1] = -sin(rad);
	res[1][2] = sin(rad);   res[2][2] = cos(rad);
	return res;
}

F32x4x4 F32x4x4_rotateY(F32 rad) {
	F32x4x4 res = F32x4x4_scale(1.xxxx);
	res[0][0] = cos(rad);   res[0][2] = -sin(rad);
	res[2][0] = sin(rad);   res[2][2] = cos(rad);
	return res;
}

F32x4x4 F32x4x4_rotateZ(F32 rad) {
	F32x4x4 res = F32x4x4_scale(1.xxxx);
	res[0][0] = cos(rad);   res[0][1] = sin(rad);
	res[1][0] = -sin(rad);  res[1][1] = cos(rad);
	return res;
}

//X applied first, then Y, then Z. The angles are the rotation of the world.
F32x4x4 F32x4x4_rotate(F32x3 rotate) {
	return mul(F32x4x4_rotateX(rotate.x), mul(F32x4x4_rotateY(rotate.y), F32x4x4_rotateZ(rotate.z)));
}

F32x4x4 F32x4x4_rotate(F32 x, F32 y, F32 z) { return F32x4x4_rotate(F32x3(x, y, z)); }

//Scale, then rotate, then translate
F32x4x4 F32x4x4_transformSRT(F32x3 scale, F32x3 rotation, F32x3 translate) {
	return mul(F32x4x4_scale(F32x4(scale, 1)), mul(F32x4x4_rotate(rotation), F32x4x4_translate(translate)));
}

//Included here rather than at the top: its constants' position decides the generated SPIR-V ids, which the compiler
// corpus pins.

#include "@math.hlsli"

//Inverse in F32 with the C F32x4x4_inverse's minors and order of terms.
//False with result untouched for a determinant that is 0 or not finite, or an element of the inverse that is not finite.
//The C one computes in F64, so the results agree to its documented tolerance, not bit for bit.

Bool F32x4x4_inverse(F32x4x4 m, inout F32x4x4 result) {

	const F32 a00 = m[0][0], a01 = m[0][1], a02 = m[0][2], a03 = m[0][3];
	const F32 a10 = m[1][0], a11 = m[1][1], a12 = m[1][2], a13 = m[1][3];
	const F32 a20 = m[2][0], a21 = m[2][1], a22 = m[2][2], a23 = m[2][3];
	const F32 a30 = m[3][0], a31 = m[3][1], a32 = m[3][2], a33 = m[3][3];

	const F32 s0 = a00 * a11 - a01 * a10;
	const F32 s1 = a00 * a12 - a02 * a10;
	const F32 s2 = a00 * a13 - a03 * a10;
	const F32 s3 = a01 * a12 - a02 * a11;
	const F32 s4 = a01 * a13 - a03 * a11;
	const F32 s5 = a02 * a13 - a03 * a12;

	const F32 c5 = a22 * a33 - a23 * a32;
	const F32 c4 = a21 * a33 - a23 * a31;
	const F32 c3 = a21 * a32 - a22 * a31;
	const F32 c2 = a20 * a33 - a23 * a30;
	const F32 c1 = a20 * a32 - a22 * a30;
	const F32 c0 = a20 * a31 - a21 * a30;

	const F32 det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;

	if(!isfinite(det) || det == 0)
		return false;

	const F32 id = 1 / det;

	const F32x4x4 r = F32x4x4(
		( a11 * c5 - a12 * c4 + a13 * c3) * id, (-a01 * c5 + a02 * c4 - a03 * c3) * id,
		( a31 * s5 - a32 * s4 + a33 * s3) * id, (-a21 * s5 + a22 * s4 - a23 * s3) * id,
		(-a10 * c5 + a12 * c2 - a13 * c1) * id, ( a00 * c5 - a02 * c2 + a03 * c1) * id,
		(-a30 * s5 + a32 * s2 - a33 * s1) * id, ( a20 * s5 - a22 * s2 + a23 * s1) * id,
		( a10 * c4 - a11 * c2 + a13 * c0) * id, (-a00 * c4 + a01 * c2 - a03 * c0) * id,
		( a30 * s4 - a31 * s2 + a33 * s0) * id, (-a20 * s4 + a21 * s2 - a23 * s0) * id,
		(-a10 * c3 + a11 * c1 - a12 * c0) * id, ( a00 * c3 - a01 * c1 + a02 * c0) * id,
		(-a30 * s3 + a31 * s1 - a32 * s0) * id, ( a20 * s3 - a21 * s1 + a22 * s0) * id
	);

	//Bitwise and keeps the four rows' checks branch free
	if(!(all(isfinite(r[0])) & all(isfinite(r[1])) & all(isfinite(r[2])) & all(isfinite(r[3]))))
		return false;

	result = r;
	return true;
}
