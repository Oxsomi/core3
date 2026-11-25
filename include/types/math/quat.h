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

//types/math/quat.h

#pragma once
#include "types/math/vec4f_swizzle.h"

//For unit q, applyToNormal(q, p) evaluates conjugate(q) * p * q, and the orientation helpers use that same sense.
//A positive 90-degree angleAxis around +Z therefore maps +X to -Y. Matrix rotateZ(+pi/2) maps +X to +Y.
//Use rotateQuat(q) for a matrix with the quaternion's exact rotation, or conjugate q to reverse its rotation.
//angleAxis takes radians; fromEuler and toEuler take and return degrees.

#ifdef __cplusplus
	extern "C" {
#endif

//A quaternion is a four lane float vector holding (x, y, z, w), QuatF32 over F32x4.
//The prototypes below name every function so each can be found by search, and the compiler rejects one that disagrees with
// its definition in the included fragment, which documents them.

typedef F32x4 QuatF32;

static inline QuatF32 QuatF32_create(F32 x, F32 y, F32 z, F32 w);
static inline QuatF32 QuatF32_identity();
static inline QuatF32 QuatF32_conj(QuatF32 q);
static inline QuatF32 QuatF32_normalize(QuatF32 q);
static inline QuatF32 QuatF32_inverse(QuatF32 q);
static inline QuatF32 QuatF32_inverseNormalized(QuatF32 q);

static inline Bool QuatF32_eqPrecise(QuatF32 a, QuatF32 b);
static inline Bool QuatF32_neqPrecise(QuatF32 a, QuatF32 b);
static inline Bool QuatF32_eq(QuatF32 a, QuatF32 b);
static inline Bool QuatF32_neq(QuatF32 a, QuatF32 b);

static inline F32 QuatF32_x(QuatF32 a);
static inline F32 QuatF32_y(QuatF32 a);
static inline F32 QuatF32_z(QuatF32 a);
static inline F32 QuatF32_w(QuatF32 a);
static inline F32 QuatF32_get(QuatF32 a, U8 i);

static inline void QuatF32_setX(QuatF32 *a, F32 v);
static inline void QuatF32_setY(QuatF32 *a, F32 v);
static inline void QuatF32_setZ(QuatF32 *a, F32 v);
static inline void QuatF32_setW(QuatF32 *a, F32 v);
static inline void QuatF32_set(QuatF32 *a, U8 i, F32 v);

static inline QuatF32 QuatF32_lerp(QuatF32 a, QuatF32 b, F32 perc);
static inline F32x4 QuatF32_applyToNormal(QuatF32 Q, F32x4 P);

static inline F32x4 QuatF32_forward(QuatF32 q);
static inline F32x4 QuatF32_up(QuatF32 q);
static inline F32x4 QuatF32_right(QuatF32 q);
static inline void QuatF32_toOrientation(QuatF32 q, F32x4 *fwd, F32x4 *up, F32x4 *right);

QuatF32 QuatF32_angleAxis(F32x4 axis, F32 angle);
QuatF32 QuatF32_fromEuler(F32x4 eulerXYZDeg);
F32x4 QuatF32_toEuler(QuatF32 q);
QuatF32 QuatF32_mul(QuatF32 a, QuatF32 b);
QuatF32 QuatF32_targetDirection(F32x4 origin, F32x4 target, F32x4 up);
QuatF32 QuatF32_fromOrientation(F32x4 right, F32x4 up, F32x4 fwd);
QuatF32 QuatF32_slerp(QuatF32 a, QuatF32 b, F32 perc);

#define QUAT_T F32
#define QUAT_VEC F32x4
#define QUAT_TYPE QuatF32
#define QUAT_NAME(x) QuatF32_##x
#define QUAT_VEC_NAME(x) F32x4_##x
#define QUAT_REL_ERR 2e-4f
#define QUAT_ABS_ERR 2e-2f
#include "types/math/quat.inc.h"

//TODO: a QuatF64 instantiation here and in the quaternion source, once F64x4 exists

//Compressing quaternions

//Three 20 bit components in [-1/sqrt(2), 1/sqrt(2)], the omitted component index in bits 60..61, its sign in bit 62 and a zero
// bit 63. Omitting the largest component avoids loss near a half turn.
//Both directions stay scalar in F64, which the omitted component's 1 - sum needs and no vector type holds.
typedef struct QuatS16 {
	U64 packed;
} QuatS16;

static inline QuatF32 QuatS16_unpack(QuatS16 q) {

	const U8 omitted = (q.packed >> 60) & 3;
	const F64 bound = 0.7071067811865475244;
	F32 values[4] = { 0 };
	F64 sum = 0;

	for(U8 i = 0, slot = 0; i < 4; ++i) {

		if(i == omitted)
			continue;

		const U32 bits = (U32) ((q.packed >> (20 * slot++)) & 0xFFFFF);
		const F64 value = ((F64) bits / 1048575 * 2 - 1) * bound;

		values[i] = (F32) value;
		sum += value * value;
	}

	values[omitted] = (F32) F64_sqrt(F64_max(0, 1 - sum)) * ((q.packed >> 62) & 1 ? -1 : 1);
	return F32x4_load4(values);
}

static inline QuatS16 QuatF32_pack(QuatF32 q) {

	const F32 lengthSquared = F32x4_sqLen4(q);

	q = lengthSquared > 0 && F32_isValid(lengthSquared) ? QuatF32_normalize(q) : QuatF32_identity();

	F32 values[4];

	F32x4_store4(values, q);

	U8 omitted = 0;

	for(U8 i = 1; i < 4; ++i)
		if(F32_abs(values[i]) > F32_abs(values[omitted]))
			omitted = i;

	U64 packed = ((U64) omitted << 60) | ((U64) (values[omitted] < 0) << 62);

	for(U8 i = 0, slot = 0; i < 4; ++i) {

		if(i == omitted)
			continue;

		const F64 unit = F64_clamp((F64) values[i] * 0.7071067811865475244 + 0.5, 0, 1);

		packed |= (U64) F64_floor(unit * 1048575 + 0.5) << (20 * slot++);
	}

	const QuatS16 result = { packed };

	return result;
}

#ifdef __cplusplus
	}
#endif
