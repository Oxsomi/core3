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

//types/math/quat.inc.h

//The quaternion functions over one float type: the static inline bodies and the declarations of the out of line ones.
//The quaternion header includes this once per float type, after binding the QUAT_ names, and they are undefined at the end.
//QUAT_TYPE is a typedef of QUAT_VEC, and QUAT_NAME(x) and QUAT_VEC_NAME(x) give e.g. QuatF32_##x and F32x4_##x.

#ifndef QUAT_T
	#error Define QUAT_T, the scalar type, e.g. F32
#endif

#ifndef QUAT_VEC
	#error Define QUAT_VEC, the vector type, e.g. F32x4
#endif

#ifndef QUAT_TYPE
	#error Define QUAT_TYPE, the quaternion type, e.g. QuatF32
#endif

#ifndef QUAT_NAME
	#error Define QUAT_NAME(x), e.g. #define QUAT_NAME(x) QuatF32_##x
#endif

#ifndef QUAT_VEC_NAME
	#error Define QUAT_VEC_NAME(x), e.g. #define QUAT_VEC_NAME(x) F32x4_##x
#endif

#ifndef QUAT_REL_ERR
	#error Define QUAT_REL_ERR, the relative tolerance of _eq and _neq
#endif

#ifndef QUAT_ABS_ERR
	#error Define QUAT_ABS_ERR, the absolute tolerance of _eq and _neq
#endif

static inline QUAT_TYPE QUAT_NAME(create)(QUAT_T x, QUAT_T y, QUAT_T z, QUAT_T w) {
	return QUAT_VEC_NAME(create4)(x, y, z, w);
}

static inline QUAT_TYPE QUAT_NAME(identity)() { return QUAT_NAME(create)(0, 0, 0, 1); }

static inline QUAT_TYPE QUAT_NAME(conj)(QUAT_TYPE q) { return QUAT_VEC_NAME(mul)(q, QUAT_VEC_NAME(create4)(-1, -1, -1, 1)); }
static inline QUAT_TYPE QUAT_NAME(normalize)(QUAT_TYPE q) { return QUAT_VEC_NAME(normalize4)(q); }

//conj(q) / |q|^2, the inverse of any quaternion.

static inline QUAT_TYPE QUAT_NAME(inverse)(QUAT_TYPE q) {
	return QUAT_VEC_NAME(div)(QUAT_NAME(conj)(q), QUAT_VEC_NAME(xxxx4)(QUAT_VEC_NAME(sqLen4)(q)));
}

//The inverse of a unit quaternion, which is its conjugate.
//Named for its precondition rather than Fast, since it is wrong where that does not hold, unlike normalizeFast and rsqrtFast.

static inline QUAT_TYPE QUAT_NAME(inverseNormalized)(QUAT_TYPE q) { return QUAT_NAME(conj)(q); }

static inline Bool QUAT_NAME(eqPrecise)(QUAT_TYPE a, QUAT_TYPE b) { return QUAT_VEC_NAME(eqApprox4)(a, b); }
static inline Bool QUAT_NAME(neqPrecise)(QUAT_TYPE a, QUAT_TYPE b) { return QUAT_VEC_NAME(neqApprox4)(a, b); }

static inline Bool QUAT_NAME(eq)(QUAT_TYPE a, QUAT_TYPE b) {
	return QUAT_VEC_NAME(eqApproxAdv4)(a, b, QUAT_REL_ERR, QUAT_ABS_ERR);
}

static inline Bool QUAT_NAME(neq)(QUAT_TYPE a, QUAT_TYPE b) {
	return QUAT_VEC_NAME(neqApproxAdv4)(a, b, QUAT_REL_ERR, QUAT_ABS_ERR);
}

static inline QUAT_T QUAT_NAME(x)(QUAT_TYPE a) { return QUAT_VEC_NAME(x)(a); }
static inline QUAT_T QUAT_NAME(y)(QUAT_TYPE a) { return QUAT_VEC_NAME(y)(a); }
static inline QUAT_T QUAT_NAME(z)(QUAT_TYPE a) { return QUAT_VEC_NAME(z)(a); }
static inline QUAT_T QUAT_NAME(w)(QUAT_TYPE a) { return QUAT_VEC_NAME(w)(a); }
static inline QUAT_T QUAT_NAME(get)(QUAT_TYPE a, U8 i) { return QUAT_VEC_NAME(get)(a, i); }

static inline void QUAT_NAME(setX)(QUAT_TYPE *a, QUAT_T v) { QUAT_VEC_NAME(setXRef)(a, v); }
static inline void QUAT_NAME(setY)(QUAT_TYPE *a, QUAT_T v) { QUAT_VEC_NAME(setYRef)(a, v); }
static inline void QUAT_NAME(setZ)(QUAT_TYPE *a, QUAT_T v) { QUAT_VEC_NAME(setZRef)(a, v); }
static inline void QUAT_NAME(setW)(QUAT_TYPE *a, QUAT_T v) { QUAT_VEC_NAME(setWRef)(a, v); }
static inline void QUAT_NAME(set)(QUAT_TYPE *a, U8 i, QUAT_T v) { QUAT_VEC_NAME(setRef)(a, i, v); }

//Component wise, so the result is not normalized; slerp is the rotation preserving interpolation.

static inline QUAT_TYPE QUAT_NAME(lerp)(QUAT_TYPE a, QUAT_TYPE b, QUAT_T perc) { return QUAT_VEC_NAME(lerp)(a, b, perc); }

//Applies the unit quaternion using the convention P + w * t + t x q with t = 2 * (P x q). P's w is returned as is.

static inline QUAT_VEC QUAT_NAME(applyToNormal)(QUAT_TYPE Q, QUAT_VEC P) {

	//Lane 3 of the swizzles is a don't care that setWCopy replaces.
	const QUAT_VEC t = QUAT_VEC_NAME(mul)(
		QUAT_VEC_NAME(fma)(
			QUAT_VEC_NAME(negate)(QUAT_VEC_NAME(zxyy)(P)), QUAT_VEC_NAME(yzxx)(Q),
			QUAT_VEC_NAME(mul)(QUAT_VEC_NAME(yzxx)(P), QUAT_VEC_NAME(zxyy)(Q))
		),
		QUAT_VEC_NAME(xxxx4)(2)
	);

	const QUAT_VEC r = QUAT_VEC_NAME(fma)(
		QUAT_VEC_NAME(yzxx)(t), QUAT_VEC_NAME(zxyy)(Q),
		QUAT_VEC_NAME(fma)(
			QUAT_VEC_NAME(negate)(QUAT_VEC_NAME(zxyy)(t)), QUAT_VEC_NAME(yzxx)(Q),
			QUAT_VEC_NAME(fma)(t, QUAT_VEC_NAME(wwww)(Q), P)
		)
	);

	return QUAT_VEC_NAME(setWCopy)(r, QUAT_VEC_NAME(w)(P));
}

//Helper funcs
//For euler angle functions, we use XYZ rotation order

QUAT_TYPE QUAT_NAME(angleAxis)(QUAT_VEC axis, QUAT_T angle);
QUAT_TYPE QUAT_NAME(fromEuler)(QUAT_VEC eulerXYZDeg);
QUAT_VEC QUAT_NAME(toEuler)(QUAT_TYPE q);
QUAT_TYPE QUAT_NAME(mul)(QUAT_TYPE a, QUAT_TYPE b);
QUAT_TYPE QUAT_NAME(targetDirection)(QUAT_VEC origin, QUAT_VEC target, QUAT_VEC up);
QUAT_TYPE QUAT_NAME(fromOrientation)(QUAT_VEC right, QUAT_VEC up, QUAT_VEC fwd);

QUAT_TYPE QUAT_NAME(slerp)(QUAT_TYPE a, QUAT_TYPE b, QUAT_T perc);

static inline QUAT_VEC QUAT_NAME(forward)(QUAT_TYPE q) {
	return QUAT_NAME(applyToNormal)(q, QUAT_VEC_NAME(create3)(0, 0, 1));
}

static inline QUAT_VEC QUAT_NAME(up)(QUAT_TYPE q) {
	return QUAT_NAME(applyToNormal)(q, QUAT_VEC_NAME(create3)(0, 1, 0));
}

static inline QUAT_VEC QUAT_NAME(right)(QUAT_TYPE q) {
	return QUAT_NAME(applyToNormal)(q, QUAT_VEC_NAME(create3)(1, 0, 0));
}

static inline void QUAT_NAME(toOrientation)(QUAT_TYPE q, QUAT_VEC *fwd, QUAT_VEC *up, QUAT_VEC *right) {
	if (fwd) *fwd = QUAT_NAME(forward)(q);
	if (up) *up = QUAT_NAME(up)(q);
	if (right) *right = QUAT_NAME(right)(q);
}

#undef QUAT_T
#undef QUAT_VEC
#undef QUAT_TYPE
#undef QUAT_NAME
#undef QUAT_VEC_NAME
#undef QUAT_REL_ERR
#undef QUAT_ABS_ERR
