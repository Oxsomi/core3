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

//types/math/ray.hpp

#pragma once
#include "types/math/mat.hpp"

namespace oxc {

	namespace c {
		#include "types/math/ray.h"
	}

	class RayF32 {

		c::RayF32 r;

	public:

		RayF32() noexcept {
			r.origin = c::F32x4_zero();
			r.direction = c::F32x4_zero();
		}

		RayF32(const F32x4 &origin, const F32x4 &direction) noexcept {
			r.origin = origin.handle();
			r.direction = direction.handle();
		}

		[[nodiscard]] F32x4 origin() const noexcept { return r.origin; }
		[[nodiscard]] F32x4 direction() const noexcept { return r.direction; }

		//The ray under a viewport point; the conventions are on the C side in ray.h
		[[nodiscard]] static bool fromViewport(
			const F32x4x4 &inverseViewProjection, c::F32 x, c::F32 y, RayF32 &ray
		) noexcept {
			return c::RayF32_fromViewport(inverseViewProjection.handle(), x, y, &ray.r);
		}

		[[nodiscard]] bool intersectAabb(const F32x4 &min, const F32x4 &max, c::F32 &t) const noexcept {
			return c::RayF32_intersectAabb(r, min.handle(), max.handle(), &t);
		}

		[[nodiscard]] bool intersectSphere(const F32x4 &center, c::F32 radius, c::F32 &t) const noexcept {
			return c::RayF32_intersectSphere(r, center.handle(), radius, &t);
		}

		[[nodiscard]] bool intersectTriangle(
			const F32x4 &p0, const F32x4 &p1, const F32x4 &p2, c::F32 &t, F32x4 &barycentrics
		) const noexcept {
			return c::RayF32_intersectTriangle(r, p0.handle(), p1.handle(), p2.handle(), &t, &barycentrics.handle());
		}

		//Interop

		[[nodiscard]] c::RayF32 &handle() noexcept { return r; }
		[[nodiscard]] const c::RayF32 &handle() const noexcept { return r; }
	};

	//Has to stay a pure value so it can sit inside a C struct or an upload buffer unchanged
	static_assert(sizeof(RayF32) == sizeof(c::RayF32), "oxc::RayF32 must stay layout compatible");
	static_assert(std::is_trivially_copyable<RayF32>::value, "oxc::RayF32 must stay trivially copyable");
}
