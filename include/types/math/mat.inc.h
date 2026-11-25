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

//types/math/mat.inc.h

//4x4 matrix functions over one float type: the static inline bodies and the declarations of the out of line ones.
//The matrix header includes this once per float type, after defining the bindings checked below.
//Every binding is undefined again at the end of this file.

#ifndef MAT_T
	#error Define MAT_T, the scalar type, e.g. F32
#endif

#ifndef MAT_VEC
	#error Define MAT_VEC, the vector type, e.g. F32x4
#endif

#ifndef MAT_TYPE
	#error Define MAT_TYPE, the matrix struct, e.g. F32x4x4
#endif

#ifndef MAT_QUAT
	#error Define MAT_QUAT, the quaternion type, e.g. F32x4 for QuatF32
#endif

#ifndef MAT_NAME
	#error Define MAT_NAME(x), e.g. #define MAT_NAME(x) F32x4x4_##x
#endif

#ifndef MAT_VEC_NAME
	#error Define MAT_VEC_NAME(x), e.g. #define MAT_VEC_NAME(x) F32x4_##x
#endif

#ifndef MAT_REL_ERR
	#error Define MAT_REL_ERR, the relative tolerance of _eqApprox
#endif

#ifndef MAT_ABS_ERR
	#error Define MAT_ABS_ERR, the absolute tolerance of _eqApprox
#endif

static inline MAT_TYPE MAT_NAME(zero)() {
	MAT_TYPE m;
	m.v[0] = m.v[1] = m.v[2] = m.v[3] = MAT_VEC_NAME(zero)();
	return m;
}

static inline MAT_TYPE MAT_NAME(identity)() {
	MAT_TYPE m;
	m.v[0] = MAT_VEC_NAME(create4)(1, 0, 0, 0);
	m.v[1] = MAT_VEC_NAME(create4)(0, 1, 0, 0);
	m.v[2] = MAT_VEC_NAME(create4)(0, 0, 1, 0);
	m.v[3] = MAT_VEC_NAME(create4)(0, 0, 0, 1);
	return m;
}

static inline MAT_VEC MAT_NAME(row)(MAT_TYPE m, U8 i) { return m.v[i & 3]; }

static inline MAT_VEC MAT_NAME(column)(MAT_TYPE m, U8 j) {
	return MAT_VEC_NAME(create4)(
		MAT_VEC_NAME(get)(m.v[0], j), MAT_VEC_NAME(get)(m.v[1], j), MAT_VEC_NAME(get)(m.v[2], j), MAT_VEC_NAME(get)(m.v[3], j)
	);
}

static inline MAT_T MAT_NAME(get)(MAT_TYPE m, U8 row, U8 col) { return MAT_VEC_NAME(get)(m.v[row & 3], col); }

static inline void MAT_NAME(setRow)(MAT_TYPE *m, U8 i, MAT_VEC v) { if(m) m->v[i & 3] = v; }

static inline void MAT_NAME(set)(MAT_TYPE *m, U8 row, U8 col, MAT_T f) {
	if(m) MAT_VEC_NAME(setRef)(&m->v[row & 3], col, f);
}

static inline void MAT_NAME(setColumn)(MAT_TYPE *m, U8 j, MAT_VEC v) {
	if(!m) return;
	for(U8 i = 0; i < 4; ++i) MAT_VEC_NAME(setRef)(&m->v[i], j, MAT_VEC_NAME(get)(v, i));
}

//Use eqApprox for anything that went through arithmetic

static inline Bool MAT_NAME(eq)(MAT_TYPE a, MAT_TYPE b) {
	return
		MAT_VEC_NAME(eqExact4)(a.v[0], b.v[0]) && MAT_VEC_NAME(eqExact4)(a.v[1], b.v[1]) &&
		MAT_VEC_NAME(eqExact4)(a.v[2], b.v[2]) && MAT_VEC_NAME(eqExact4)(a.v[3], b.v[3]);
}

static inline Bool MAT_NAME(neq)(MAT_TYPE a, MAT_TYPE b) { return !MAT_NAME(eq)(a, b); }

static inline Bool MAT_NAME(eqApproxAdv)(MAT_TYPE a, MAT_TYPE b, MAT_T relEpsilon, MAT_T absEpsilon) {
	return
		MAT_VEC_NAME(eqApproxAdv4)(a.v[0], b.v[0], relEpsilon, absEpsilon) &&
		MAT_VEC_NAME(eqApproxAdv4)(a.v[1], b.v[1], relEpsilon, absEpsilon) &&
		MAT_VEC_NAME(eqApproxAdv4)(a.v[2], b.v[2], relEpsilon, absEpsilon) &&
		MAT_VEC_NAME(eqApproxAdv4)(a.v[3], b.v[3], relEpsilon, absEpsilon);
}

static inline Bool MAT_NAME(eqApprox)(MAT_TYPE a, MAT_TYPE b) {
	return MAT_NAME(eqApproxAdv)(a, b, MAT_REL_ERR, MAT_ABS_ERR);
}

static inline MAT_TYPE MAT_NAME(add)(MAT_TYPE a, MAT_TYPE b) {
	MAT_TYPE m = MAT_NAME(zero)();
	for(U8 i = 0; i < 4; ++i) m.v[i] = MAT_VEC_NAME(add)(a.v[i], b.v[i]);
	return m;
}

static inline MAT_TYPE MAT_NAME(sub)(MAT_TYPE a, MAT_TYPE b) {
	MAT_TYPE m = MAT_NAME(zero)();
	for(U8 i = 0; i < 4; ++i) m.v[i] = MAT_VEC_NAME(sub)(a.v[i], b.v[i]);
	return m;
}

static inline MAT_TYPE MAT_NAME(mulScalar)(MAT_TYPE a, MAT_T s) {
	const MAT_VEC sv = MAT_VEC_NAME(xxxx4)(s);
	MAT_TYPE m = MAT_NAME(zero)();
	for(U8 i = 0; i < 4; ++i) m.v[i] = MAT_VEC_NAME(mul)(a.v[i], sv);
	return m;
}

static inline MAT_TYPE MAT_NAME(transpose)(MAT_TYPE a) {
	MAT_TYPE m = MAT_NAME(zero)();
	MAT_VEC_NAME(transpose4)(a.v, m.v);
	return m;
}

//A point carries w = 1 so it picks up the translation row, a direction carries w = 0 so it doesn't.

static inline MAT_VEC MAT_NAME(transform)(MAT_TYPE m, MAT_VEC v) {
	MAT_VEC r = MAT_VEC_NAME(mul)(MAT_VEC_NAME(xxxx)(v), m.v[0]);
	r = MAT_VEC_NAME(fma)(MAT_VEC_NAME(yyyy)(v), m.v[1], r);
	r = MAT_VEC_NAME(fma)(MAT_VEC_NAME(zzzz)(v), m.v[2], r);
	r = MAT_VEC_NAME(fma)(MAT_VEC_NAME(wwww)(v), m.v[3], r);
	return r;
}

static inline MAT_VEC MAT_NAME(transformPoint)(MAT_TYPE m, MAT_VEC p) {
	return MAT_NAME(transform)(m, MAT_VEC_NAME(setWCopy)(p, 1));
}

static inline MAT_VEC MAT_NAME(transformDirection)(MAT_TYPE m, MAT_VEC d) {
	return MAT_NAME(transform)(m, MAT_VEC_NAME(setWCopy)(d, 0));
}

//mul(a, b) applies a first: p * mul(a, b) == (p * a) * b

static inline MAT_TYPE MAT_NAME(mul)(MAT_TYPE a, MAT_TYPE b) {
	MAT_TYPE m = MAT_NAME(zero)();
	for(U8 i = 0; i < 4; ++i) m.v[i] = MAT_NAME(transform)(b, a.v[i]);
	return m;
}

//w scales w, matching the HLSL F32x4x4_scale; scale3 passes 1 for it, as 0 makes the matrix singular.

static inline MAT_TYPE MAT_NAME(scale)(MAT_VEC scale) {
	MAT_TYPE m = MAT_NAME(zero)();
	m.v[0] = MAT_VEC_NAME(create4)(MAT_VEC_NAME(x)(scale), 0, 0, 0);
	m.v[1] = MAT_VEC_NAME(create4)(0, MAT_VEC_NAME(y)(scale), 0, 0);
	m.v[2] = MAT_VEC_NAME(create4)(0, 0, MAT_VEC_NAME(z)(scale), 0);
	m.v[3] = MAT_VEC_NAME(create4)(0, 0, 0, MAT_VEC_NAME(w)(scale));
	return m;
}

static inline MAT_TYPE MAT_NAME(scale3)(MAT_T x, MAT_T y, MAT_T z) {
	return MAT_NAME(scale)(MAT_VEC_NAME(create4)(x, y, z, 1));
}

static inline MAT_TYPE MAT_NAME(translate)(MAT_VEC translate) {
	MAT_TYPE m = MAT_NAME(identity)();
	m.v[3] = MAT_VEC_NAME(create4)(MAT_VEC_NAME(x)(translate), MAT_VEC_NAME(y)(translate), MAT_VEC_NAME(z)(translate), 1);
	return m;
}

static inline MAT_TYPE MAT_NAME(translate3)(MAT_T x, MAT_T y, MAT_T z) {
	return MAT_NAME(translate)(MAT_VEC_NAME(create4)(x, y, z, 1));
}

//Rotations take radians; positive angles rotate counter clockwise looking down the axis to the origin

MAT_TYPE MAT_NAME(rotateX)(MAT_T rad);
MAT_TYPE MAT_NAME(rotateY)(MAT_T rad);
MAT_TYPE MAT_NAME(rotateZ)(MAT_T rad);

//XYZ order, i.e. X applied first
MAT_TYPE MAT_NAME(rotate)(MAT_VEC eulerRad);
MAT_TYPE MAT_NAME(rotateQuat)(MAT_QUAT q);

//Scale, then rotate, then translate
MAT_TYPE MAT_NAME(transformSRT)(MAT_VEC scale, MAT_VEC eulerRad, MAT_VEC translate);

//The products are fused, so a singular matrix gives about 0, not always exactly 0.
MAT_T MAT_NAME(determinant)(MAT_TYPE m);

//False with *result untouched for a singular matrix or an unrepresentable inverse.
//The HLSL F32x4x4_inverse agrees with this to 2^-20 of the larger of 1 and the magnitude of this result,
// for well conditioned matrices (rotations, scales, views, projections and their products).
Bool MAT_NAME(inverse)(MAT_TYPE m, MAT_TYPE *result);

#undef MAT_T
#undef MAT_VEC
#undef MAT_TYPE
#undef MAT_QUAT
#undef MAT_NAME
#undef MAT_VEC_NAME
#undef MAT_REL_ERR
#undef MAT_ABS_ERR
