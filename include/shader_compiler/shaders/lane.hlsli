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

//shader_compiler/shaders/lane.hlsli
//
//The operations a lane kernel's HLSL form calls, as templates over a float or a float vector.
//laneFast_ is the plain operator, which the GPU may fuse with its neighbour, and max, min and sqrt are the intrinsics.
//lt gives 1 or 0 as a float, and select takes its first argument as not 0.
//
//sinTurn and cosTurn take a turn per unit, any t: laneFast_ are the GPU's sin and cos, as accurate as the device makes them.
//lane_ is F32_sinTurn and F32_cosTurn evaluated operation for operation, each result a precise local, so it matches the
// CPU's to 4 ulps, which a CPU compiler fusing their multiplies and adds can move.
//lane_max and lane_min give b for a NaN, like the CPU's.

#pragma once
#include "@types.hlsli"
#include "@f32_const.h"
#include "@sin_turn_const.h"

template<typename T> T laneFast_add(T a, T b) { return a + b; }
template<typename T> T laneFast_sub(T a, T b) { return a - b; }
template<typename T> T laneFast_mul(T a, T b) { return a * b; }
template<typename T> T laneFast_div(T a, T b) { return a / b; }
template<typename T> T laneFast_negate(T a) { return -a; }
template<typename T> T laneFast_pow2(T a) { return a * a; }
template<typename T> T laneFast_max(T a, T b) { return max(a, b); }
template<typename T> T laneFast_min(T a, T b) { return min(a, b); }
template<typename T> T laneFast_sqrt(T a) { return sqrt(a); }
template<typename T> T laneFast_lt(T a, T b) { return select(a < b, (T)1, (T)0); }
template<typename T> T laneFast_select(T cond, T a, T b) { return select(cond != 0, a, b); }
template<typename T> T laneFast_sinTurn(T t) { return sin(t * (T)F32_TWO_PI); }
template<typename T> T laneFast_cosTurn(T t) { return cos(t * (T)F32_TWO_PI); }
template<typename V, typename T> V laneFast_scale(V a, T b) { return a * b; }

template<typename T> T lane_add(T a, T b) { precise T r = a + b; return r; }
template<typename T> T lane_sub(T a, T b) { precise T r = a - b; return r; }
template<typename T> T lane_mul(T a, T b) { precise T r = a * b; return r; }
template<typename T> T lane_max(T a, T b) { return select(a >= b, a, b); }
template<typename T> T lane_min(T a, T b) { return select(a <= b, a, b); }

//sin(2 pi f) for f in [-1/4, 1/4], as F32_sinPoly

template<typename T> T lane_sinPoly(T f) {
	const T z = lane_mul(f, f);
	T r = lane_mul((T)F32_SIN_TURN_C9, z);
	r = lane_add(r, (T)F32_SIN_TURN_C7);
	r = lane_mul(r, z);
	r = lane_add(r, (T)F32_SIN_TURN_C5);
	r = lane_mul(r, z);
	r = lane_add(r, (T)F32_SIN_TURN_C3);
	r = lane_mul(r, z);
	r = lane_add(r, (T)F32_SIN_TURN_C1);
	return lane_min((T)1, lane_max((T)-1, lane_mul(f, r)));
}

template<typename T> T lane_sinTurn(T t) {
	const T r = lane_sub(t, round(t));
	const T c = clamp(r, (T)-0.25, (T)0.25);
	return lane_sinPoly(lane_sub(lane_add(c, c), r));
}

template<typename T> T lane_cosTurn(T t) {
	const T r = lane_sub(t, round(t));
	return lane_sinPoly(lane_sub((T)0.25, lane_max(r, -r)));
}
