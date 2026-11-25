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

//types/math/mat.h

#pragma once
#include "types/math/vec4f_swizzle.h"

#ifdef __cplusplus
	extern "C" {
#endif

//4x4 matrix over a four lane float vector, so every operation is SIMD through the vector dispatch.
//
//CONVENTIONS, these match the HLSL F32x4x4 helpers:
//
//  Storage      row major. v[i] is row i; v[3] of a translation is (x, y, z, 1).
//               Copied as is into a cbuffer, a struct or a structured buffer it is the same matrix in HLSL.
//
//  Vectors      row vectors on the left: p' = p * M, i.e. HLSL's mul(float4, float4x4).
//
//  Composition  F32x4x4_mul(a, b) applies a first, then b: p * F32x4x4_mul(a, b) == (p * a) * b
//
//  Rotations    rotateX/Y/Z use the opposite angle sense to QuatF32_angleAxis; +Z pi/2 maps +X to +Y here.
//               rotateQuat(q) preserves QuatF32_applyToNormal(q)'s rotation, including its angle sense.
//
//  HLSL twin    the HLSL helpers agree with these to 2^-16 of the larger of 1 and the magnitude of the CPU's result,
//               as GPU sin and cos are not bit identical to the CPU's.

//The prototypes name every function of the instantiation below, so each can be found by search.
//The compiler rejects any that disagrees with it.

typedef struct F32x4x4 {
	F32x4 v[4];
} F32x4x4;

static inline F32x4x4 F32x4x4_zero();
static inline F32x4x4 F32x4x4_identity();

static inline F32x4 F32x4x4_row(F32x4x4 m, U8 i);
static inline F32x4 F32x4x4_column(F32x4x4 m, U8 j);
static inline F32 F32x4x4_get(F32x4x4 m, U8 row, U8 col);
static inline void F32x4x4_setRow(F32x4x4 *m, U8 i, F32x4 v);
static inline void F32x4x4_set(F32x4x4 *m, U8 row, U8 col, F32 f);
static inline void F32x4x4_setColumn(F32x4x4 *m, U8 j, F32x4 v);

static inline Bool F32x4x4_eq(F32x4x4 a, F32x4x4 b);
static inline Bool F32x4x4_neq(F32x4x4 a, F32x4x4 b);
static inline Bool F32x4x4_eqApproxAdv(F32x4x4 a, F32x4x4 b, F32 relEpsilon, F32 absEpsilon);
static inline Bool F32x4x4_eqApprox(F32x4x4 a, F32x4x4 b);

static inline F32x4x4 F32x4x4_add(F32x4x4 a, F32x4x4 b);
static inline F32x4x4 F32x4x4_sub(F32x4x4 a, F32x4x4 b);
static inline F32x4x4 F32x4x4_mulScalar(F32x4x4 a, F32 s);
static inline F32x4x4 F32x4x4_transpose(F32x4x4 a);

static inline F32x4 F32x4x4_transform(F32x4x4 m, F32x4 v);
static inline F32x4 F32x4x4_transformPoint(F32x4x4 m, F32x4 p);
static inline F32x4 F32x4x4_transformDirection(F32x4x4 m, F32x4 d);
static inline F32x4x4 F32x4x4_mul(F32x4x4 a, F32x4x4 b);

static inline F32x4x4 F32x4x4_scale(F32x4 scale);
static inline F32x4x4 F32x4x4_scale3(F32 x, F32 y, F32 z);
static inline F32x4x4 F32x4x4_translate(F32x4 translate);
static inline F32x4x4 F32x4x4_translate3(F32 x, F32 y, F32 z);

F32x4x4 F32x4x4_rotateX(F32 rad);
F32x4x4 F32x4x4_rotateY(F32 rad);
F32x4x4 F32x4x4_rotateZ(F32 rad);
F32x4x4 F32x4x4_rotate(F32x4 eulerRad);
F32x4x4 F32x4x4_rotateQuat(F32x4 q);
F32x4x4 F32x4x4_transformSRT(F32x4 scale, F32x4 eulerRad, F32x4 translate);

F32 F32x4x4_determinant(F32x4x4 m);
Bool F32x4x4_inverse(F32x4x4 m, F32x4x4 *result);

#define MAT_T F32
#define MAT_VEC F32x4
#define MAT_TYPE F32x4x4
#define MAT_QUAT F32x4
#define MAT_NAME(x) F32x4x4_##x
#define MAT_VEC_NAME(x) F32x4_##x
#define MAT_REL_ERR 1e-5f
#define MAT_ABS_ERR 1e-6f
#include "types/math/mat.inc.h"

//TODO: an F64x4x4 instantiation once F64x4 and QuatF64 exist

#ifdef __cplusplus
	}
#endif
