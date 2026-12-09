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

//types/math/vec2i.hpp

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
// the typedef), unlike vec4i.hpp's, which reaches the intrinsics through the 4-wide swizzles.

namespace oxc { namespace c {
	#include "types/base/platform_types.h"
} }

//Operator sugar over the C I32x2; see vec2f.hpp for the rationale.
//Conversions to and from F32x2 live in vec_cvt.hpp, mirroring vec_cvt.h.

namespace oxc {

	namespace c {
		#include "types/math/vec2i.h"
	}

	class I32x2 {

		c::I32x2 v;

	public:

		I32x2() noexcept : v(c::I32x2_zero) {}
		I32x2(const c::I32x2 &raw) noexcept : v(raw) {}
		explicit I32x2(c::I32 all) noexcept : v(c::I32x2_xx2(all)) {}
		I32x2(c::I32 x, c::I32 y) noexcept : v(c::I32x2_create2(x, y)) {}

		//The 2-wide constants are plain variables, not the 4-wide's zero()/one() functions

		[[nodiscard]] static I32x2 zero() noexcept { return c::I32x2_zero; }
		[[nodiscard]] static I32x2 one() noexcept { return c::I32x2_one; }

		[[nodiscard]] static I32x2 load(const void *ptr) noexcept { return c::I32x2_load2(ptr); }
		void store(void *ptr) const noexcept { c::I32x2_store2(ptr, v); }

		//Components

		[[nodiscard]] c::I32 x() const noexcept { return c::I32x2_x(v); }
		[[nodiscard]] c::I32 y() const noexcept { return c::I32x2_y(v); }
		[[nodiscard]] c::I32 operator[](c::U8 i) const noexcept { return c::I32x2_get(v, i); }

		void setX(c::I32 i) noexcept { c::I32x2_setRefX(&v, i); }
		void setY(c::I32 i) noexcept { c::I32x2_setRefY(&v, i); }
		void set(c::U8 i, c::I32 val) noexcept { c::I32x2_setRef(&v, i, val); }
		//Arithmetic

		[[nodiscard]] I32x2 operator+(const I32x2 &o) const noexcept { return c::I32x2_add(v, o.v); }
		[[nodiscard]] I32x2 operator-(const I32x2 &o) const noexcept { return c::I32x2_sub(v, o.v); }
		[[nodiscard]] I32x2 operator*(const I32x2 &o) const noexcept { return c::I32x2_mul(v, o.v); }
		[[nodiscard]] I32x2 operator/(const I32x2 &o) const noexcept { return c::I32x2_div(v, o.v); }
		//Floor modulo, the divisor's sign; see I32x2_mod
		[[nodiscard]] I32x2 operator%(const I32x2 &o) const noexcept { return c::I32x2_mod(v, o.v); }
		[[nodiscard]] I32x2 operator-() const noexcept { return c::I32x2_negate(v); }

		I32x2 &operator+=(const I32x2 &o) noexcept { v = c::I32x2_add(v, o.v); return *this; }
		I32x2 &operator-=(const I32x2 &o) noexcept { v = c::I32x2_sub(v, o.v); return *this; }
		I32x2 &operator*=(const I32x2 &o) noexcept { v = c::I32x2_mul(v, o.v); return *this; }
		I32x2 &operator/=(const I32x2 &o) noexcept { v = c::I32x2_div(v, o.v); return *this; }

		//Bitwise

		[[nodiscard]] I32x2 operator&(const I32x2 &o) const noexcept { return c::I32x2_and(v, o.v); }
		[[nodiscard]] I32x2 operator|(const I32x2 &o) const noexcept { return c::I32x2_or(v, o.v); }
		[[nodiscard]] I32x2 operator^(const I32x2 &o) const noexcept { return c::I32x2_xor(v, o.v); }

		I32x2 &operator&=(const I32x2 &o) noexcept { v = c::I32x2_and(v, o.v); return *this; }
		I32x2 &operator|=(const I32x2 &o) noexcept { v = c::I32x2_or(v, o.v); return *this; }
		I32x2 &operator^=(const I32x2 &o) noexcept { v = c::I32x2_xor(v, o.v); return *this; }

		//Per-lane shifts, matching I32x2_lsh32 / I32x2_rsh32; not the 4-wide's whole-vector lsh128/rsh128

		[[nodiscard]] I32x2 lsh32(c::U8 bits) const noexcept { return c::I32x2_lsh32(v, bits); }
		[[nodiscard]] I32x2 rsh32(c::U8 bits) const noexcept { return c::I32x2_rsh32(v, bits); }

		//Component-wise helpers

		[[nodiscard]] I32x2 abs() const noexcept { return c::I32x2_abs(v); }
		[[nodiscard]] I32x2 sign() const noexcept { return c::I32x2_sign(v); }
		[[nodiscard]] I32x2 min(const I32x2 &o) const noexcept { return c::I32x2_min(v, o.v); }
		[[nodiscard]] I32x2 max(const I32x2 &o) const noexcept { return c::I32x2_max(v, o.v); }

		[[nodiscard]] I32x2 clamp(const I32x2 &lo, const I32x2 &hi) const noexcept {
			return c::I32x2_clamp(v, lo.v, hi.v);
		}

		//The swizzles that actually come up; xy is the identity, so it stays reachable through handle()

		[[nodiscard]] I32x2 xx() const noexcept { return c::I32x2_xx(v); }
		[[nodiscard]] I32x2 yx() const noexcept { return c::I32x2_yx(v); }
		[[nodiscard]] I32x2 yy() const noexcept { return c::I32x2_yy(v); }

		//Comparison

		[[nodiscard]] bool operator==(const I32x2 &o) const noexcept { return c::I32x2_eq2(v, o.v); }
		[[nodiscard]] bool operator!=(const I32x2 &o) const noexcept { return c::I32x2_neq2(v, o.v); }

		[[nodiscard]] bool all() const noexcept { return c::I32x2_all(v); }
		[[nodiscard]] bool any() const noexcept { return c::I32x2_any(v); }

		//Interop

		[[nodiscard]] c::I32x2 &handle() noexcept { return v; }
		[[nodiscard]] const c::I32x2 &handle() const noexcept { return v; }
	};

	static_assert(sizeof(I32x2) == sizeof(c::I32x2), "oxc::I32x2 must stay layout compatible with c::I32x2");
	static_assert(std::is_trivially_copyable<I32x2>::value, "oxc::I32x2 must stay trivially copyable");
}
