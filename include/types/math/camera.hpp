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

//types/math/camera.hpp
//
//Forwarders over the C camera and projection matrices, returning oxc::F32x4x4. Conventions are documented with camera.h.

#pragma once
#include "types/math/mat.hpp"

namespace oxc {

	namespace c {
		#include "types/math/camera.h"
	}

	namespace camera {

		[[nodiscard]] inline F32x4x4 view(const F32x4 &position, const F32x4 &eulerRad) noexcept {
			return c::F32x4x4_view(position.handle(), eulerRad.handle());
		}

		[[nodiscard]] inline F32x4x4 construct(const F32x4 &x, const F32x4 &y, const F32x4 &z, const F32x4 &eye) noexcept {
			return c::F32x4x4_construct(x.handle(), y.handle(), z.handle(), eye.handle());
		}

		[[nodiscard]] inline F32x4x4 lookDir(const F32x4 &eye, const F32x4 &dir, const F32x4 &up) noexcept {
			return c::F32x4x4_lookDir(eye.handle(), dir.handle(), up.handle());
		}

		[[nodiscard]] inline F32x4x4 lookAt(const F32x4 &eye, const F32x4 &center, const F32x4 &up) noexcept {
			return c::F32x4x4_lookAt(eye.handle(), center.handle(), up.handle());
		}

		[[nodiscard]] inline F32x4x4 perspective(c::F32 fovYRad, c::F32 aspect, c::F32 near, c::F32 far) noexcept {
			return c::F32x4x4_perspective(fovYRad, aspect, near, far);
		}

		[[nodiscard]] inline F32x4x4 ortho(
			c::F32 left, c::F32 right, c::F32 bottom, c::F32 top, c::F32 near, c::F32 far
		) noexcept {
			return c::F32x4x4_ortho(left, right, bottom, top, near, far);
		}

		[[nodiscard]] inline F32x4x4 orthoSize(c::F32 width, c::F32 height, c::F32 near, c::F32 far) noexcept {
			return c::F32x4x4_orthoSize(width, height, near, far);
		}

		//A perspective or orthographic matrix, or a view projection, moved by an offset in NDC or in pixels of a target

		[[nodiscard]] inline F32x4x4 jitter(const F32x4x4 &m, c::F32 ndcX, c::F32 ndcY) noexcept {
			return c::F32x4x4_jitter(m.handle(), ndcX, ndcY);
		}

		[[nodiscard]] inline F32x4x4 jitterPixels(
			const F32x4x4 &m, c::F32 pixelX, c::F32 pixelY, c::F32 width, c::F32 height
		) noexcept {
			return c::F32x4x4_jitterPixels(m.handle(), pixelX, pixelY, width, height);
		}
	}
}
