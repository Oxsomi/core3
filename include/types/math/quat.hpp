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

//types/math/quat.hpp

#pragma once
#include "types/math/vec4f.hpp"

//Operator sugar over the C QuatF32; same deal as mat.hpp and vec4f.hpp, a value with no ownership that
// compiles away to the same calls. Every member is a one-line forward; the C owns the math.
//
//The angle convention (applyToNormal = conj(q) * p * q, +90 degrees around +Z maps +X to -Y) and the
// radian/degree split of angleAxis and fromEuler/toEuler are documented on the C side in quat.h and are
// not restated here so they can't drift.

namespace oxc {

	namespace c {
		#include "types/math/quat.h"
	}

	class QuatF32 {

		c::QuatF32 q;

	public:

		QuatF32() noexcept : q(c::QuatF32_identity()) {}

		//explicit: the C quaternion is a plain vector, and every vector converts to it
		explicit QuatF32(const c::QuatF32 &raw) noexcept : q(raw) {}

		QuatF32(c::F32 x, c::F32 y, c::F32 z, c::F32 w) noexcept : q(c::QuatF32_create(x, y, z, w)) {}

		//Builders

		[[nodiscard]] static QuatF32 identity() noexcept { return QuatF32(c::QuatF32_identity()); }

		[[nodiscard]] static QuatF32 angleAxis(const F32x4 &axis, c::F32 rad) noexcept {
			return QuatF32(c::QuatF32_angleAxis(axis.handle(), rad));
		}

		[[nodiscard]] static QuatF32 fromEuler(const F32x4 &eulerXYZDeg) noexcept {
			return QuatF32(c::QuatF32_fromEuler(eulerXYZDeg.handle()));
		}

		[[nodiscard]] static QuatF32 targetDirection(
			const F32x4 &origin, const F32x4 &target, const F32x4 &up
		) noexcept {
			return QuatF32(c::QuatF32_targetDirection(origin.handle(), target.handle(), up.handle()));
		}

		[[nodiscard]] static QuatF32 fromOrientation(
			const F32x4 &right, const F32x4 &up, const F32x4 &forward
		) noexcept {
			return QuatF32(c::QuatF32_fromOrientation(right.handle(), up.handle(), forward.handle()));
		}

		[[nodiscard]] static QuatF32 slerp(const QuatF32 &a, const QuatF32 &b, c::F32 perc) noexcept {
			return QuatF32(c::QuatF32_slerp(a.q, b.q, perc));
		}

		//Straight component-wise interpolation; unlike slerp it does not normalize the result
		[[nodiscard]] static QuatF32 lerp(const QuatF32 &a, const QuatF32 &b, c::F32 perc) noexcept {
			return QuatF32(c::QuatF32_lerp(a.q, b.q, perc));
		}

		//Access

		[[nodiscard]] c::F32 x() const noexcept { return c::QuatF32_x(q); }
		[[nodiscard]] c::F32 y() const noexcept { return c::QuatF32_y(q); }
		[[nodiscard]] c::F32 z() const noexcept { return c::QuatF32_z(q); }
		[[nodiscard]] c::F32 w() const noexcept { return c::QuatF32_w(q); }

		[[nodiscard]] c::F32 operator[](c::U8 i) const noexcept { return c::QuatF32_get(q, i); }

		void setX(c::F32 v) noexcept { c::QuatF32_setX(&q, v); }
		void setY(c::F32 v) noexcept { c::QuatF32_setY(&q, v); }
		void setZ(c::F32 v) noexcept { c::QuatF32_setZ(&q, v); }
		void setW(c::F32 v) noexcept { c::QuatF32_setW(&q, v); }
		void set(c::U8 i, c::F32 v) noexcept { c::QuatF32_set(&q, i, v); }

		//The four components as a vector, for uploads
		[[nodiscard]] F32x4 vector() const noexcept { return q; }

		//Conjugate, inverses and normalization

		[[nodiscard]] QuatF32 conj() const noexcept { return QuatF32(c::QuatF32_conj(q)); }
		[[nodiscard]] QuatF32 normalize() const noexcept { return QuatF32(c::QuatF32_normalize(q)); }
		[[nodiscard]] QuatF32 inverse() const noexcept { return QuatF32(c::QuatF32_inverse(q)); }
		[[nodiscard]] QuatF32 inverseNormalized() const noexcept { return QuatF32(c::QuatF32_inverseNormalized(q)); }

		//Degrees, XYZ order, as on the C side
		[[nodiscard]] F32x4 toEuler() const noexcept { return c::QuatF32_toEuler(q); }

		//Arithmetic. * is the Hamilton product, this * o applies this first then o, as the C mul does

		[[nodiscard]] QuatF32 operator*(const QuatF32 &o) const noexcept { return QuatF32(c::QuatF32_mul(q, o.q)); }
		QuatF32 &operator*=(const QuatF32 &o) noexcept { q = c::QuatF32_mul(q, o.q); return *this; }

		//Orientation helpers, all through applyToNormal with quat.h's convention

		[[nodiscard]] F32x4 applyToNormal(const F32x4 &n) const noexcept {
			return c::QuatF32_applyToNormal(q, n.handle());
		}

		[[nodiscard]] F32x4 forward() const noexcept { return c::QuatF32_forward(q); }
		[[nodiscard]] F32x4 up() const noexcept { return c::QuatF32_up(q); }
		[[nodiscard]] F32x4 right() const noexcept { return c::QuatF32_right(q); }

		//Comparison; == is the C default, tolerant (relErr 2e-4, absErr 2e-2), not an exact match

		[[nodiscard]] bool operator==(const QuatF32 &o) const noexcept { return c::QuatF32_eq(q, o.q); }
		[[nodiscard]] bool operator!=(const QuatF32 &o) const noexcept { return c::QuatF32_neq(q, o.q); }

		[[nodiscard]] bool eqPrecise(const QuatF32 &o) const noexcept { return c::QuatF32_eqPrecise(q, o.q); }
		[[nodiscard]] bool neqPrecise(const QuatF32 &o) const noexcept { return c::QuatF32_neqPrecise(q, o.q); }

		//Interop

		[[nodiscard]] c::QuatF32 &handle() noexcept { return q; }
		[[nodiscard]] const c::QuatF32 &handle() const noexcept { return q; }
	};

	//Has to stay a pure value so it can sit inside a C struct or an upload buffer unchanged
	static_assert(sizeof(QuatF32) == sizeof(c::QuatF32), "oxc::QuatF32 must stay layout compatible");
	static_assert(std::is_trivially_copyable<QuatF32>::value, "oxc::QuatF32 must stay trivially copyable");
}
