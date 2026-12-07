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

//types/math/vec2f.hpp

#pragma once
#include <type_traits>

#include <stdbool.h>
#include <stdint.h>
#include <stdalign.h>        //vec2.h's alignas, the one system header the 2-wide chain adds over the 4-wide's

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see lock.hpp
#endif
#include <assert.h>

#ifdef __APPLE__
	#include <TargetConditionals.h>            //platform_types.h reaches for this on apple
#endif

//platform_types.h is what decides _SIMD, so pull it into oxc::c first - its *types* belong there
// like every other C header's.
//There are no intrinsic includes to pick after it: vec2.h keeps this width scalar (its comment above
// the typedef), so the chain stays scalar, and <math.h> isn't pulled in either - mathf.h only
// declares the F32_* that the .c files define.

namespace oxc { namespace c {
	#include "types/base/platform_types.h"
} }

//Operator sugar over the C F32x2, with the 4-wide F32x4's value semantics: no allocator, no ownership,
// trivially copyable. F32x2_add(F32x2_mul(a, b), c) reads as a * b + c.
//
//Split from I32x2 the same way vec2f.h is split from vec2i.h: neither needs the other, and the
// conversions between them live in vec_cvt.hpp, mirroring vec_cvt.h.
//
//Everything the C API has stays reachable through handle(); this deliberately doesn't mirror every
// helper, only the ones that come up constantly.

namespace oxc {

	namespace c {
		#include "types/math/vec2f.h"
	}

	class F32x2 {

		c::F32x2 v;

	public:

		F32x2() noexcept : v(c::F32x2_zero) {}
		F32x2(const c::F32x2 &raw) noexcept : v(raw) {}
		explicit F32x2(c::F32 all) noexcept : v(c::F32x2_xx2(all)) {}
		F32x2(c::F32 x, c::F32 y) noexcept : v(c::F32x2_create2(x, y)) {}

		//The 2-wide constants are plain variables, not the 4-wide's zero()/one() functions

		[[nodiscard]] static F32x2 zero() noexcept { return c::F32x2_zero; }
		[[nodiscard]] static F32x2 one() noexcept { return c::F32x2_one; }

		//Reads 2 contiguous floats
		[[nodiscard]] static F32x2 load(const void *ptr) noexcept { return c::F32x2_load2(ptr); }

		//Writes 2 contiguous floats
		void store(void *ptr) const noexcept { c::F32x2_store2(ptr, v); }
		//Components

		[[nodiscard]] c::F32 x() const noexcept { return c::F32x2_x(v); }
		[[nodiscard]] c::F32 y() const noexcept { return c::F32x2_y(v); }
		[[nodiscard]] c::F32 operator[](c::U8 i) const noexcept { return c::F32x2_get(v, i); }

		void setX(c::F32 f) noexcept { c::F32x2_setRefX(&v, f); }
		void setY(c::F32 f) noexcept { c::F32x2_setRefY(&v, f); }
		void set(c::U8 i, c::F32 f) noexcept { c::F32x2_setRef(&v, i, f); }

		//Arithmetic

		[[nodiscard]] F32x2 operator+(const F32x2 &o) const noexcept { return c::F32x2_add(v, o.v); }
		[[nodiscard]] F32x2 operator-(const F32x2 &o) const noexcept { return c::F32x2_sub(v, o.v); }
		[[nodiscard]] F32x2 operator*(const F32x2 &o) const noexcept { return c::F32x2_mul(v, o.v); }
		[[nodiscard]] F32x2 operator/(const F32x2 &o) const noexcept { return c::F32x2_div(v, o.v); }
		[[nodiscard]] F32x2 operator-() const noexcept { return c::F32x2_negate(v); }

		F32x2 &operator+=(const F32x2 &o) noexcept { v = c::F32x2_add(v, o.v); return *this; }
		F32x2 &operator-=(const F32x2 &o) noexcept { v = c::F32x2_sub(v, o.v); return *this; }
		F32x2 &operator*=(const F32x2 &o) noexcept { v = c::F32x2_mul(v, o.v); return *this; }
		F32x2 &operator/=(const F32x2 &o) noexcept { v = c::F32x2_div(v, o.v); return *this; }

		//Scalar forms, so `a * 2` doesn't need an explicit broadcast

		[[nodiscard]] F32x2 operator*(c::F32 s) const noexcept { return c::F32x2_mul(v, c::F32x2_xx2(s)); }
		[[nodiscard]] F32x2 operator/(c::F32 s) const noexcept { return c::F32x2_div(v, c::F32x2_xx2(s)); }
		F32x2 &operator*=(c::F32 s) noexcept { v = c::F32x2_mul(v, c::F32x2_xx2(s)); return *this; }
		F32x2 &operator/=(c::F32 s) noexcept { v = c::F32x2_div(v, c::F32x2_xx2(s)); return *this; }

		//Geometry. The 2-wide C names carry no suffix, unlike the 4-wide's dot2/dot3/dot4.

		[[nodiscard]] c::F32 dot(const F32x2 &o) const noexcept { return c::F32x2_dot(v, o.v); }
		[[nodiscard]] c::F32 sqLen() const noexcept { return c::F32x2_sqLen(v); }
		[[nodiscard]] c::F32 len() const noexcept { return c::F32x2_len(v); }
		[[nodiscard]] F32x2 normalize() const noexcept { return c::F32x2_normalize(v); }

		//Component-wise helpers

		[[nodiscard]] F32x2 abs() const noexcept { return c::F32x2_abs(v); }
		[[nodiscard]] F32x2 sign() const noexcept { return c::F32x2_sign(v); }
		[[nodiscard]] F32x2 floor() const noexcept { return c::F32x2_floor(v); }
		[[nodiscard]] F32x2 ceil() const noexcept { return c::F32x2_ceil(v); }
		[[nodiscard]] F32x2 round() const noexcept { return c::F32x2_round(v); }
		[[nodiscard]] F32x2 sqrt() const noexcept { return c::F32x2_sqrt(v); }
		[[nodiscard]] F32x2 rsqrt() const noexcept { return c::F32x2_rsqrt(v); }
		[[nodiscard]] F32x2 saturate() const noexcept { return c::F32x2_saturate(v); }

		[[nodiscard]] F32x2 min(const F32x2 &o) const noexcept { return c::F32x2_min(v, o.v); }
		[[nodiscard]] F32x2 max(const F32x2 &o) const noexcept { return c::F32x2_max(v, o.v); }

		[[nodiscard]] F32x2 clamp(const F32x2 &lo, const F32x2 &hi) const noexcept {
			return c::F32x2_clamp(v, lo.v, hi.v);
		}

		//The swizzles that actually come up; xy is the identity, so it stays reachable through handle()

		[[nodiscard]] F32x2 xx() const noexcept { return c::F32x2_xx(v); }
		[[nodiscard]] F32x2 yx() const noexcept { return c::F32x2_yx(v); }
		[[nodiscard]] F32x2 yy() const noexcept { return c::F32x2_yy(v); }

		//Comparison. == is exact on both lanes.

		[[nodiscard]] bool operator==(const F32x2 &o) const noexcept { return c::F32x2_eq2(v, o.v); }
		[[nodiscard]] bool operator!=(const F32x2 &o) const noexcept { return c::F32x2_neq2(v, o.v); }

		//Per-lane compares produce a 0/1 mask vector, matching the C behaviour

		[[nodiscard]] F32x2 lt(const F32x2 &o) const noexcept { return c::F32x2_lt(v, o.v); }
		[[nodiscard]] F32x2 gt(const F32x2 &o) const noexcept { return c::F32x2_gt(v, o.v); }

		[[nodiscard]] bool all() const noexcept { return c::F32x2_all(v); }
		[[nodiscard]] bool any() const noexcept { return c::F32x2_any(v); }

		//Interop

		[[nodiscard]] c::F32x2 &handle() noexcept { return v; }
		[[nodiscard]] const c::F32x2 &handle() const noexcept { return v; }
	};

	[[nodiscard]] inline F32x2 operator*(c::F32 s, const F32x2 &v) noexcept { return v * s; }

	//These have to stay pure values so they can sit inside a struct, a TList or a matrix without the C
	// side ever knowing a wrapper was involved.
	static_assert(sizeof(F32x2) == sizeof(c::F32x2), "oxc::F32x2 must stay layout compatible with c::F32x2");
	static_assert(std::is_trivially_copyable<F32x2>::value, "oxc::F32x2 must stay trivially copyable");
}
