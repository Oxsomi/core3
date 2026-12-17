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

//types/math/frustum.hpp

#pragma once
#include "types/math/mat.hpp"

//Value sugar over the C F32x4 frustum, same deal as mat.hpp: no ownership, compiles away
// to the same calls. The conventions live on the C side in frustum.h and are not restated
// here so they can't drift.

namespace oxc {

	namespace c {
		#include "types/math/frustum.h"
	}

	class FrustumF32 {

		c::FrustumF32 f;

	public:

		FrustumF32() noexcept {
			for(c::U8 i = 0; i < c::EFrustumPlane_Count; ++i) f.planes[i] = c::F32x4_zero();
		}

		explicit FrustumF32(const c::FrustumF32 &raw) noexcept : f(raw) {}

		[[nodiscard]] static FrustumF32 fromViewProjection(const F32x4x4 &viewProjection) noexcept {
			return FrustumF32(c::FrustumF32_fromViewProjection(viewProjection.handle()));
		}

		//Zero for p >= EFrustumPlane_Count
		[[nodiscard]] F32x4 plane(c::EFrustumPlane p) const noexcept {
			return p < c::EFrustumPlane_Count ? F32x4(f.planes[p]) : F32x4::zero();
		}

		[[nodiscard]] bool contains(const F32x4 &point) const noexcept {
			return c::FrustumF32_containsPoint(f, point.handle());
		}

		[[nodiscard]] bool intersectsSphere(const F32x4 &center, c::F32 radius) const noexcept {
			return c::FrustumF32_intersectsSphere(f, center.handle(), radius);
		}

		[[nodiscard]] bool intersectsAabb(const F32x4 &min, const F32x4 &max) const noexcept {
			return c::FrustumF32_intersectsAabb(f, min.handle(), max.handle());
		}

		//Interop

		[[nodiscard]] c::FrustumF32 &handle() noexcept { return f; }
		[[nodiscard]] const c::FrustumF32 &handle() const noexcept { return f; }
	};

	//Has to stay a pure value so it can sit inside a C struct or an upload buffer unchanged
	static_assert(sizeof(FrustumF32) == sizeof(c::FrustumF32), "oxc::FrustumF32 must stay layout compatible");
	static_assert(std::is_trivially_copyable<FrustumF32>::value, "oxc::FrustumF32 must stay trivially copyable");
}
