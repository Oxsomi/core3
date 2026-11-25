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

//types/math/lane.h
//
//The operations a lane kernel's C forms call at one sample, as F32x1, named like those of F32x4 so a form is a prefix.
//They are plain operations, so a compiler may fuse a product into the add that takes it.
//
//  max, min     the second operand for a NaN
//  lt           1 where a < b, else 0, as the F32x4 compares give
//  select       a where the condition is not 0, else b
//  sinTurn      sin(2 pi t) for any t, a turn per unit, within 4 ulps of the HLSL lane_sinTurn
//  cosTurn      cos(2 pi t), likewise; the HLSL laneFast_ forms use the GPU's sin and cos

#pragma once
#include "types/math/vec4f.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef F32 F32x1;

static inline F32x1 F32x1_add(F32x1 a, F32x1 b) { return a + b; }
static inline F32x1 F32x1_sub(F32x1 a, F32x1 b) { return a - b; }
static inline F32x1 F32x1_mul(F32x1 a, F32x1 b) { return a * b; }
static inline F32x1 F32x1_div(F32x1 a, F32x1 b) { return a / b; }
static inline F32x1 F32x1_negate(F32x1 a) { return -a; }
static inline F32x1 F32x1_pow2(F32x1 a) { return F32_pow2(a); }
static inline F32x1 F32x1_max(F32x1 a, F32x1 b) { return F32_max(a, b); }
static inline F32x1 F32x1_min(F32x1 a, F32x1 b) { return F32_min(a, b); }
static inline F32x1 F32x1_sqrt(F32x1 a) { return F32_sqrt(a); }
static inline F32x1 F32x1_lt(F32x1 a, F32x1 b) { return a < b ? 1.f : 0.f; }
static inline F32x1 F32x1_select(F32x1 cond, F32x1 a, F32x1 b) { return cond != 0 ? a : b; }

static inline F32x1 F32x1_sinTurn(F32x1 t) { return F32_sinTurn(t); }
static inline F32x1 F32x1_cosTurn(F32x1 t) { return F32_cosTurn(t); }

#ifdef __cplusplus
	}
#endif
