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

//types/math/vec4f_neon.inc.h

#ifndef VEC4F_NEON_GUARD
	#error Vec4f NEON guard was undefined, this likely indicates include of vec4f_neon.h was attempted instead of vec4f.h
#endif

static inline F32x4 F32x4_fromI32x4(I32x4 a) { return vcvtq_f32_s32(a); }
static inline F32x4 F32x4_fromI32x4Unsigned(I32x4 a) { return vcvtq_f32_u32(vreinterpretq_u32_s32(a)); }

//Swizzles

static inline F32 F32x4_x(F32x4 a) { return vgetq_lane_f32(a, 0); }
static inline F32 F32x4_y(F32x4 a) { return vgetq_lane_f32(a, 1); }
static inline F32 F32x4_z(F32x4 a) { return vgetq_lane_f32(a, 2); }
static inline F32 F32x4_w(F32x4 a) { return vgetq_lane_f32(a, 3); }

static inline F32x4 F32x4_setXCopy(F32x4 a, F32 v) { return vsetq_lane_f32(v, a, 0); }
static inline F32x4 F32x4_setYCopy(F32x4 a, F32 v) { return vsetq_lane_f32(v, a, 1); }
static inline F32x4 F32x4_setZCopy(F32x4 a, F32 v) { return vsetq_lane_f32(v, a, 2); }
static inline F32x4 F32x4_setWCopy(F32x4 a, F32 v) { return vsetq_lane_f32(v, a, 3); }

//Trunc & reduce

static inline F32x4 F32x4_trunc3(F32x4 a) { return F32x4_setWCopy(a, 0); }
static inline F32x4 F32x4_trunc2(F32x4 a) { return F32x4_setZCopy(F32x4_trunc3(a), 0); }

static inline F32 F32x4_reduce(F32x4 a) {
	const float32x4_t pairs = vpaddq_f32(a, a);
	return vgetq_lane_f32(vpaddq_f32(pairs, pairs), 0);
}

//Arithmetic

static inline F32x4 F32x4_add(F32x4 a, F32x4 b) { return vaddq_f32(a, b); }
static inline F32x4 F32x4_sub(F32x4 a, F32x4 b) { return vsubq_f32(a, b); }
static inline F32x4 F32x4_mul(F32x4 a, F32x4 b) { return vmulq_f32(a, b); }
static inline F32x4 F32x4_div(F32x4 a, F32x4 b) { return vdivq_f32(a, b); }
static inline F32x4 F32x4_fma(F32x4 a, F32x4 b, F32x4 c) { return vfmaq_f32(c, a, b); }        //a * b + c (baseline on ARMv8)

static inline F32 F32x4_dot2(F32x4 a, F32x4 b) { return F32x4_reduce(F32x4_trunc2(F32x4_mul(a, b))); }
static inline F32 F32x4_dot3(F32x4 a, F32x4 b) { return F32x4_reduce(F32x4_trunc3(F32x4_mul(a, b))); }
static inline F32 F32x4_dot4(F32x4 a, F32x4 b) { return F32x4_reduce(F32x4_mul(a, b)); }

static inline F32x4 F32x4_negate(F32x4 a) { return vnegq_f32(a); }

//Clamps

static inline F32x4 F32x4_min(F32x4 a, F32x4 b) { return vbslq_f32(vcltq_f32(a, b), a, b); }
static inline F32x4 F32x4_max(F32x4 a, F32x4 b) { return vbslq_f32(vcgtq_f32(a, b), a, b); }

//Rounding

static inline F32x4 F32x4_ceil(F32x4 a) { return vrndpq_f32(a); }
static inline F32x4 F32x4_floor(F32x4 a) { return vrndmq_f32(a); }
static inline F32x4 F32x4_round(F32x4 a) { return vrndnq_f32(a); }

//Transcendentals

static inline F32x4 F32x4_sqrt(F32x4 a) { return vsqrtq_f32(a); }
static inline F32x4 F32x4_abs(F32x4 a) { return vabsq_f32(a); }

static inline F32x4 F32x4_rsqrt(F32x4 a) { return vdivq_f32(vdupq_n_f32(1), vsqrtq_f32(a)); }

//vrsqrteq_f32 on its own is only an ~8 bit estimate, so this refines it: vrsqrtsq_f32(x, y) computes
//(3 - x * y) / 2, which is one Newton-Raphson step (r *= (3 - a*r*r) / 2) and takes it to ~16 bits.
//Still not correctly rounded, so it agrees with no other backend to the bit. a == 0 yields NaN here where the
// bare estimate yields +inf, and normalizing a zero vector is NaN either way.

static inline F32x4 F32x4_rsqrtFast(F32x4 a) {
	const F32x4 estimate = vrsqrteq_f32(a);
	return vmulq_f32(estimate, vrsqrtsq_f32(vmulq_f32(a, estimate), estimate));
}

//The FULL width only, where the caller's sixteen bytes are in bounds by the contract and the instruction is
//the explicitly unaligned one, so nothing here assumes an alignment the interface does not promise. The
// partial widths stay a byte copy in vec4f.h: there is no partial load that is both in bounds and unaligned.

static inline F32x4 F32x4_load4(const void *arr) { return arr ? vld1q_f32((const F32*) arr) : vdupq_n_f32(0); }
static inline void F32x4_store4(void *arr, F32x4 a) { if(arr) vst1q_f32((F32*) arr, a); }

//Boolean
		
static inline F32x4 F32x4_recastI32x4Internal(uint32x4_t a) { return vcvtq_f32_s32(vnegq_s32(vreinterpretq_s32_u32(a))); }
static inline F32x4 F32x4_eqExact(F32x4 a, F32x4 b) { return F32x4_recastI32x4Internal(vceqq_f32(a, b)); }
static inline F32x4 F32x4_neqExact(F32x4 a, F32x4 b) { return F32x4_recastI32x4Internal(vmvnq_u32(vceqq_f32(a, b))); }
static inline F32x4 F32x4_geq(F32x4 a, F32x4 b) { return F32x4_recastI32x4Internal(vcgeq_f32(a, b)); }
static inline F32x4 F32x4_gt(F32x4 a, F32x4 b) { return F32x4_recastI32x4Internal(vcgtq_f32(a, b)); }
static inline F32x4 F32x4_leq(F32x4 a, F32x4 b) { return F32x4_recastI32x4Internal(vcleq_f32(a, b)); }
static inline F32x4 F32x4_lt(F32x4 a, F32x4 b) { return F32x4_recastI32x4Internal(vcltq_f32(a, b)); }

static inline F32x4 F32x4_select(F32x4 cond, F32x4 a, F32x4 b) {
	return vbslq_f32(vmvnq_u32(vceqq_f32(cond, F32x4_zero())), a, b);
}

//4x4 transpose.
//Sits here rather than in mat.h because it's the one matrix operation with a genuine per-SIMD implementation,
// and per-SIMD code belongs in these files.
//Safe when in == out.

static inline void F32x4_transpose4(const F32x4 *in, F32x4 *out) {

	const float32x4x2_t t0 = vtrnq_f32(in[0], in[1]);
	const float32x4x2_t t1 = vtrnq_f32(in[2], in[3]);

	out[0] = vcombine_f32(vget_low_f32(t0.val[0]), vget_low_f32(t1.val[0]));
	out[1] = vcombine_f32(vget_low_f32(t0.val[1]), vget_low_f32(t1.val[1]));
	out[2] = vcombine_f32(vget_high_f32(t0.val[0]), vget_high_f32(t1.val[0]));
	out[3] = vcombine_f32(vget_high_f32(t0.val[1]), vget_high_f32(t1.val[1]));
}
