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

//types/math/test/test_types_math_pack_nan.cpp

#include "types/math/vec_cvt.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/math/pack.h"
}}

using namespace oxc::c;

extern "C" void Test_packNaN(Test *t) {

	Test_setModule(t, "Pack NaN");

	const F32 nan = F32_fromU32Bits(0x7FC00000);

	const U32 rgbNaN = U32_packRGB9E5(F32x4_create4(1, 1, nan, 0));
	const U32 rgbZero = U32_packRGB9E5(F32x4_create4(1, 1, 0, 0));
	Test_assert(t, "RGB9E5 NaN channel packs as zero", rgbNaN == rgbZero);

	const F32x4 normalNaN = F32x4_create4(nan, 0, 1, 0);
	const F32x4 normalZ = F32x4_create4(0, 0, 1, 0);

	Test_assert(t, "Oct18 NaN normal packs as +z", U32_packOct18(normalNaN) == U32_packOct18(normalZ));
	Test_assert(t, "Oct32 NaN normal packs as +z", U32_packOct32(normalNaN) == U32_packOct32(normalZ));
	Test_assert(t, "packRoundEven maps NaN to zero", I32_packRoundEven(nan) == 0);
}
