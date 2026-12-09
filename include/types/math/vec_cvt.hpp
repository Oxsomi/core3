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

//types/math/vec_cvt.hpp

#pragma once
#include <type_traits>

//Pre-include system headers used by the C headers below at global scope;
//they must not be pulled in for the first time inside a namespace.

#include <stdbool.h>
#include <stdint.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see lock.hpp
#endif
#include <assert.h>

#ifdef __APPLE__
	#include <TargetConditionals.h>            //platform_types.h reaches for this on apple
#endif

//platform_types.h is what decides _SIMD,
// so pull it into oxc::c first, its *types* belong there like every other C header's.
//The macros it defines are global regardless (macros don't see namespaces),
// which is what lets the intrinsic header be picked below, at the global scope intrinsics require.

namespace oxc { namespace c {
	#include "types/base/platform_types.h"
} }

#if _SIMD == SIMD_SSE
	#include <emmintrin.h>
	#include <smmintrin.h>
	#include <immintrin.h>
#elif _SIMD == SIMD_NEON
	#include <arm_neon.h>
#endif

#if _COMPILER == COMPILER_MSVC || _COMPILER == COMPILER_CLANG_CL
	#include <intrin0.h>        //See lock.hpp
#endif

#include "types/math/vec4f.hpp"
#include "types/math/vec4i.hpp"
#include "types/math/vec2f.hpp"
#include "types/math/vec2i.hpp"

//Conversions between the vector wrappers, mirroring the C vec_cvt.h: F32x4 <-> I32x4,
// F32x2 <-> I32x2, and the width changes between the two widths.

namespace oxc {

	namespace c {
		#include "types/math/vec_cvt.h"
	}

	//Conversions between the vector flavours.
	//Free functions rather than members, so neither the float header nor the integer header has to know
	// about the other - the same reason the C keeps these in vec_cvt.h instead of vec4f.h / vec4i.h.
	//
	//  cast*  reinterprets the bits (F32 1.0f <-> I32 0x3F800000)
	//  to*    converts the value    (F32 1.9f -> I32 1)
	//  from*  changes the width     (F32x4 -> its low two components as an F32x2)

	[[nodiscard]] inline I32x4 castI32x4(const F32x4 &v) noexcept { return c::I32x4_bitsF32x4(v.handle()); }
	[[nodiscard]] inline F32x4 castF32x4(const I32x4 &v) noexcept { return c::F32x4_bitsI32x4(v.handle()); }

	[[nodiscard]] inline I32x4 toI32x4(const F32x4 &v) noexcept { return c::I32x4_fromF32x4(v.handle()); }
	[[nodiscard]] inline F32x4 toF32x4(const I32x4 &v) noexcept { return c::F32x4_fromI32x4(v.handle()); }

	//The 2-wide bits pair is declared in vec2i.h, like the 4-wide bits pair is declared in vec4i.h.

	[[nodiscard]] inline I32x2 castI32x2(const F32x2 &v) noexcept { return c::I32x2_bitsF32x2(v.handle()); }
	[[nodiscard]] inline F32x2 castF32x2(const I32x2 &v) noexcept { return c::F32x2_bitsI32x2(v.handle()); }

	[[nodiscard]] inline I32x2 toI32x2(const F32x2 &v) noexcept { return c::I32x2_fromF32x2(v.handle()); }
	[[nodiscard]] inline F32x2 toF32x2(const I32x2 &v) noexcept { return c::F32x2_fromI32x2(v.handle()); }

	//Width changes, named after the C they wrap; the return type tells you the direction.

	[[nodiscard]] inline F32x2 fromF32x4(const F32x4 &v) noexcept { return c::F32x2_fromF32x4(v.handle()); }
	[[nodiscard]] inline F32x4 fromF32x2(const F32x2 &v) noexcept { return c::F32x4_fromF32x2(v.handle()); }

	[[nodiscard]] inline I32x2 fromI32x4(const I32x4 &v) noexcept { return c::I32x2_fromI32x4(v.handle()); }
	[[nodiscard]] inline I32x4 fromI32x2(const I32x2 &v) noexcept { return c::I32x4_fromI32x2(v.handle()); }
}
