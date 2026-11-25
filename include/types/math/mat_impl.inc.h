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

//types/math/mat_impl.inc.h

//The out of line 4x4 matrix functions declared by the inline half, for one float type.
//The matrix source includes this once per float type, after defining the bindings checked below.
//Every binding is undefined again at the end of this file.

#ifndef MAT_T
	#error Define MAT_T, the scalar type, e.g. F32
#endif

#ifndef MAT_VEC
	#error Define MAT_VEC, the vector type, e.g. F32x4
#endif

#ifndef MAT_TYPE
	#error Define MAT_TYPE, the matrix type, e.g. F32x4x4
#endif

#ifndef MAT_QUAT
	#error Define MAT_QUAT, the quaternion type, e.g. QuatF32
#endif

#ifndef MAT_NAME
	#error Define MAT_NAME(x), e.g. #define MAT_NAME(x) F32x4x4_##x
#endif

#ifndef MAT_VEC_NAME
	#error Define MAT_VEC_NAME(x), e.g. #define MAT_VEC_NAME(x) F32x4_##x
#endif

#ifndef MAT_T_NAME
	#error Define MAT_T_NAME(x), e.g. #define MAT_T_NAME(x) F32_##x
#endif

#ifndef MAT_QUAT_NAME
	#error Define MAT_QUAT_NAME(x), e.g. #define MAT_QUAT_NAME(x) QuatF32_##x
#endif

static inline MAT_TYPE MAT_NAME(rotateXInternal)(MAT_T s, MAT_T c) {
	MAT_TYPE m = MAT_NAME(identity)();
	m.v[1] = MAT_VEC_NAME(create4)(0,  c, s, 0);
	m.v[2] = MAT_VEC_NAME(create4)(0, -s, c, 0);
	return m;
}

static inline MAT_TYPE MAT_NAME(rotateYInternal)(MAT_T s, MAT_T c) {
	MAT_TYPE m = MAT_NAME(identity)();
	m.v[0] = MAT_VEC_NAME(create4)(c, 0, -s, 0);
	m.v[2] = MAT_VEC_NAME(create4)(s, 0,  c, 0);
	return m;
}

static inline MAT_TYPE MAT_NAME(rotateZInternal)(MAT_T s, MAT_T c) {
	MAT_TYPE m = MAT_NAME(identity)();
	m.v[0] = MAT_VEC_NAME(create4)( c, s, 0, 0);
	m.v[1] = MAT_VEC_NAME(create4)(-s, c, 0, 0);
	return m;
}

MAT_TYPE MAT_NAME(rotateX)(MAT_T rad) {
	MAT_T s, c;
	MAT_T_NAME(sincos)(rad, &s, &c);
	return MAT_NAME(rotateXInternal)(s, c);
}

MAT_TYPE MAT_NAME(rotateY)(MAT_T rad) {
	MAT_T s, c;
	MAT_T_NAME(sincos)(rad, &s, &c);
	return MAT_NAME(rotateYInternal)(s, c);
}

MAT_TYPE MAT_NAME(rotateZ)(MAT_T rad) {
	MAT_T s, c;
	MAT_T_NAME(sincos)(rad, &s, &c);
	return MAT_NAME(rotateZInternal)(s, c);
}

MAT_TYPE MAT_NAME(rotate)(MAT_VEC eulerRad) {

	MAT_VEC s, c;
	MAT_VEC_NAME(sincos)(MAT_VEC_NAME(trunc3)(eulerRad), &s, &c);

	return MAT_NAME(mul)(
		MAT_NAME(rotateXInternal)(MAT_VEC_NAME(x)(s), MAT_VEC_NAME(x)(c)),
		MAT_NAME(mul)(
			MAT_NAME(rotateYInternal)(MAT_VEC_NAME(y)(s), MAT_VEC_NAME(y)(c)),
			MAT_NAME(rotateZInternal)(MAT_VEC_NAME(z)(s), MAT_VEC_NAME(z)(c))
		)
	);
}

MAT_TYPE MAT_NAME(rotateQuat)(MAT_QUAT q) {

	MAT_TYPE m = MAT_NAME(identity)();

	m.v[0] = MAT_VEC_NAME(setWCopy)(MAT_QUAT_NAME(applyToNormal)(q, MAT_VEC_NAME(create4)(1, 0, 0, 0)), 0);
	m.v[1] = MAT_VEC_NAME(setWCopy)(MAT_QUAT_NAME(applyToNormal)(q, MAT_VEC_NAME(create4)(0, 1, 0, 0)), 0);
	m.v[2] = MAT_VEC_NAME(setWCopy)(MAT_QUAT_NAME(applyToNormal)(q, MAT_VEC_NAME(create4)(0, 0, 1, 0)), 0);
	return m;
}

MAT_TYPE MAT_NAME(transformSRT)(MAT_VEC scale, MAT_VEC eulerRad, MAT_VEC translate) {
	return MAT_NAME(mul)(
		MAT_NAME(scale)(scale),
		MAT_NAME(mul)(MAT_NAME(rotate)(eulerRad), MAT_NAME(translate)(translate))
	);
}

//a * b - c * d as fma(-c, d, a * b)

static inline MAT_VEC MAT_NAME(mulSubInternal)(MAT_VEC a, MAT_VEC b, MAT_VEC c, MAT_VEC d) {
	return MAT_VEC_NAME(fma)(MAT_VEC_NAME(negate)(c), d, MAT_VEC_NAME(mul)(a, b));
}

//Laplace expansion over the row pairs (a, b) and (c, d): dot3(b x a, c.w * d - d.w * c) + dot3(b.w * a - a.w * b, c x d).
//A dot3 is unchanged when both factors rotate a lane, so the cross products stay rotated and only the w terms rotate back.

MAT_T MAT_NAME(determinant)(MAT_TYPE m) {

	const MAT_VEC a = m.v[0], b = m.v[1], c = m.v[2], d = m.v[3];

	const MAT_VEC bxa = MAT_NAME(mulSubInternal)(b, MAT_VEC_NAME(yzxx)(a), MAT_VEC_NAME(yzxx)(b), a);
	const MAT_VEC cxd = MAT_NAME(mulSubInternal)(c, MAT_VEC_NAME(yzxx)(d), MAT_VEC_NAME(yzxx)(c), d);
	const MAT_VEC wba = MAT_NAME(mulSubInternal)(MAT_VEC_NAME(wwww)(b), a, MAT_VEC_NAME(wwww)(a), b);
	const MAT_VEC wcd = MAT_NAME(mulSubInternal)(MAT_VEC_NAME(wwww)(c), d, MAT_VEC_NAME(wwww)(d), c);

	return MAT_VEC_NAME(reduce)(MAT_VEC_NAME(trunc3)(MAT_VEC_NAME(fma)(
		bxa, MAT_VEC_NAME(zxyy)(wcd), MAT_VEC_NAME(mul)(MAT_VEC_NAME(zxyy)(wba), cxd)
	)));
}

Bool MAT_NAME(inverse)(MAT_TYPE m, MAT_TYPE *result) {

	if(!result)
		return false;

	const F64 a00 = MAT_VEC_NAME(x)(m.v[0]), a01 = MAT_VEC_NAME(y)(m.v[0]);
	const F64 a02 = MAT_VEC_NAME(z)(m.v[0]), a03 = MAT_VEC_NAME(w)(m.v[0]);
	const F64 a10 = MAT_VEC_NAME(x)(m.v[1]), a11 = MAT_VEC_NAME(y)(m.v[1]);
	const F64 a12 = MAT_VEC_NAME(z)(m.v[1]), a13 = MAT_VEC_NAME(w)(m.v[1]);
	const F64 a20 = MAT_VEC_NAME(x)(m.v[2]), a21 = MAT_VEC_NAME(y)(m.v[2]);
	const F64 a22 = MAT_VEC_NAME(z)(m.v[2]), a23 = MAT_VEC_NAME(w)(m.v[2]);
	const F64 a30 = MAT_VEC_NAME(x)(m.v[3]), a31 = MAT_VEC_NAME(y)(m.v[3]);
	const F64 a32 = MAT_VEC_NAME(z)(m.v[3]), a33 = MAT_VEC_NAME(w)(m.v[3]);

	const F64 s0 = a00 * a11 - a01 * a10;
	const F64 s1 = a00 * a12 - a02 * a10;
	const F64 s2 = a00 * a13 - a03 * a10;
	const F64 s3 = a01 * a12 - a02 * a11;
	const F64 s4 = a01 * a13 - a03 * a11;
	const F64 s5 = a02 * a13 - a03 * a12;

	const F64 c5 = a22 * a33 - a23 * a32;
	const F64 c4 = a21 * a33 - a23 * a31;
	const F64 c3 = a21 * a32 - a22 * a31;
	const F64 c2 = a20 * a33 - a23 * a30;
	const F64 c1 = a20 * a32 - a22 * a30;
	const F64 c0 = a20 * a31 - a21 * a30;

	const F64 det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;

	if(!F64_isValid(det) || det == 0)
		return false;

	const F64 id = 1 / det;

	//F64 intermediates keep every product of finite F32 components within range.
	const F64 values[16] = {
		( a11 * c5 - a12 * c4 + a13 * c3) * id, (-a01 * c5 + a02 * c4 - a03 * c3) * id,
		( a31 * s5 - a32 * s4 + a33 * s3) * id, (-a21 * s5 + a22 * s4 - a23 * s3) * id,
		(-a10 * c5 + a12 * c2 - a13 * c1) * id, ( a00 * c5 - a02 * c2 + a03 * c1) * id,
		(-a30 * s5 + a32 * s2 - a33 * s1) * id, ( a20 * s5 - a22 * s2 + a23 * s1) * id,
		( a10 * c4 - a11 * c2 + a13 * c0) * id, (-a00 * c4 + a01 * c2 - a03 * c0) * id,
		( a30 * s4 - a31 * s2 + a33 * s0) * id, (-a20 * s4 + a21 * s2 - a23 * s0) * id,
		(-a10 * c3 + a11 * c1 - a12 * c0) * id, ( a00 * c3 - a01 * c1 + a02 * c0) * id,
		(-a30 * s3 + a31 * s1 - a32 * s0) * id, ( a20 * s3 - a21 * s1 + a22 * s0) * id
	};

	MAT_TYPE r = MAT_NAME(zero)();

	for(U8 i = 0; i < 16; ++i) {

		if(!F64_isValid(values[i]) || F64_abs(values[i]) > MAT_T_NAME(MAX))
			return false;

		MAT_VEC_NAME(setRef)(&r.v[i >> 2], i & 3, (MAT_T) values[i]);
	}

	*result = r;
	return true;
}

#undef MAT_T
#undef MAT_VEC
#undef MAT_TYPE
#undef MAT_QUAT
#undef MAT_NAME
#undef MAT_VEC_NAME
#undef MAT_T_NAME
#undef MAT_QUAT_NAME
