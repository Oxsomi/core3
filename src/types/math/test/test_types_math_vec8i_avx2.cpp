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

//types/math/test/test_types_math_vec8i_avx2.cpp
//The I32x8 rows again on x64, built for AVX2 so vec8i.h gives the AVX2 register; they run where the CPU has AVX2.

#include "types/math/vec4i.hpp"        //For _SIMD; it puts the C headers in oxc::c, where the rows expect them

#ifdef OXC3_TEST_VEC8I_AVX2

	#define TEST_VEC8I_FUNCTION Test_vec8iAVX2
	#define TEST_VEC8I_MODULE "I32x8 (AVX2)"
	#include "test_types_math_vec8i.cpp"

	static_assert(sizeof(I32x8) == 32 && alignof(I32x8) == 32, "This file has to be built for AVX2");

#elif _SIMD == SIMD_SSE        //Android's x64 test app builds this file again without its AVX2 flag

	namespace oxc { namespace c {
		#include "types/test/test.h"
	}}

	using namespace oxc::c;

	extern "C" void Test_vec8iAVX2(Test *t) {
		Test_print(t, "I32x8 (AVX2): skipped, this test app builds the rows without AVX2");
	}

#endif
