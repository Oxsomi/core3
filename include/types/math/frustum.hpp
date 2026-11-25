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

//The six planes of a clip volume and the conservative tests against them, over the C FrustumF32.
//The planes' layout and the tests' rules are documented with frustum.h.

namespace oxc {

	namespace c {
		#include "types/math/frustum.h"
	}

	class FrustumF32 {

		c::FrustumF32 f;

	public:

		FrustumF32(const c::FrustumF32 &raw) noexcept : f(raw) {}

		//The planes of the volume m maps to clip space, as documented by F32x4x4_frustumPlanes
		explicit FrustumF32(const F32x4x4 &m) noexcept : f(c::F32x4x4_frustumPlanes(m.handle())) {}

		[[nodiscard]] F32x4 plane(c::U8 i) const noexcept { return f.planes[i]; }

		[[nodiscard]] bool intersectAABB(const F32x4 &aabbMin, const F32x4 &aabbMax) const noexcept {
			return c::FrustumF32_intersectAABB(f, aabbMin.handle(), aabbMax.handle());
		}

		[[nodiscard]] bool intersectSphere(const F32x4 &sphere) const noexcept {
			return c::FrustumF32_intersectSphere(f, sphere.handle());
		}

		//Interop

		[[nodiscard]] c::FrustumF32 &handle() noexcept { return f; }
		[[nodiscard]] const c::FrustumF32 &handle() const noexcept { return f; }
	};

	//Has to stay a pure value so it can sit inside a C struct or an upload buffer unchanged
	static_assert(sizeof(FrustumF32) == sizeof(c::FrustumF32), "oxc::FrustumF32 must stay layout compatible");
	static_assert(std::is_trivially_copyable<FrustumF32>::value, "oxc::FrustumF32 must stay trivially copyable");
}
