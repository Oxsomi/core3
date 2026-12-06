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

//types/math/test/test_types_math_vec_any.cpp

//Coverage for the any() reduce helpers: F32x4_any/any3/any2, F32x2_any, I32x4_any and I32x2_any.

#include "types/math/vec4f.hpp"
#include "types/math/vec4i.hpp"

//No C++ wrapper for these: included here so <stdalign.h> is first pulled in at global scope

#include "types/math/vec2f.h"
#include "types/math/vec2i.h"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_vecAny(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "vecAny");

	//F32x4_any: a non-zero lane in any of the four positions is true, all zero is false.

	Test_assert(t, "F32x4_any: zero", !F32x4_any(F32x4_zero()));
	Test_assert(t, "F32x4_any: x lane", F32x4_any(F32x4_create4(1, 0, 0, 0)));
	Test_assert(t, "F32x4_any: y lane", F32x4_any(F32x4_create4(0, 1, 0, 0)));
	Test_assert(t, "F32x4_any: z lane", F32x4_any(F32x4_create4(0, 0, 1, 0)));
	Test_assert(t, "F32x4_any: w lane", F32x4_any(F32x4_create4(0, 0, 0, 1)));

	//+1 and -1 both count; -0.0 is zero and must not trip any().

	Test_assert(t, "F32x4_any: mixed signs", F32x4_any(F32x4_create4(1, -1, 0, 0)));
	Test_assert(t, "F32x4_any: neg zero is zero", !F32x4_any(F32x4_create4(-0.0f, -0.0f, -0.0f, -0.0f)));

	//F32x4_any3: the same over xyz alone; w is padding and never counts.

	Test_assert(t, "F32x4_any3: zero", !F32x4_any3(F32x4_zero()));
	Test_assert(t, "F32x4_any3: x lane", F32x4_any3(F32x4_create4(1, 0, 0, 0)));
	Test_assert(t, "F32x4_any3: y lane", F32x4_any3(F32x4_create4(0, 1, 0, 0)));
	Test_assert(t, "F32x4_any3: z lane", F32x4_any3(F32x4_create4(0, 0, 1, 0)));
	Test_assert(t, "F32x4_any3: w outside mask", !F32x4_any3(F32x4_create4(0, 0, 0, 1)));

	//F32x4_any2: the same over xy alone; z and w are padding and never count.

	Test_assert(t, "F32x4_any2: zero", !F32x4_any2(F32x4_zero()));
	Test_assert(t, "F32x4_any2: x lane", F32x4_any2(F32x4_create4(1, 0, 0, 0)));
	Test_assert(t, "F32x4_any2: y lane", F32x4_any2(F32x4_create4(0, 1, 0, 0)));
	Test_assert(t, "F32x4_any2: z outside mask", !F32x4_any2(F32x4_create4(0, 0, 1, 0)));
	Test_assert(t, "F32x4_any2: w outside mask", !F32x4_any2(F32x4_create4(0, 0, 0, 1)));

	//F32x2_any: the same semantics over the scalar two-lane type.

	Test_assert(t, "F32x2_any: zero", !F32x2_any(F32x2_zero));
	Test_assert(t, "F32x2_any: x lane", F32x2_any(F32x2_create2(1, 0)));
	Test_assert(t, "F32x2_any: y lane", F32x2_any(F32x2_create2(0, 1)));
	Test_assert(t, "F32x2_any: mixed signs", F32x2_any(F32x2_create2(1, -1)));
	Test_assert(t, "F32x2_any: neg zero is zero", !F32x2_any(F32x2_create2(-0.0f, -0.0f)));

	//I32x4_any: any non-zero lane counts, sign does not matter.

	Test_assert(t, "I32x4_any: zero", !I32x4_any(I32x4_zero()));
	Test_assert(t, "I32x4_any: x lane", I32x4_any(I32x4_create4(1, 0, 0, 0)));
	Test_assert(t, "I32x4_any: y lane", I32x4_any(I32x4_create4(0, 1, 0, 0)));
	Test_assert(t, "I32x4_any: z lane", I32x4_any(I32x4_create4(0, 0, 1, 0)));
	Test_assert(t, "I32x4_any: w lane", I32x4_any(I32x4_create4(0, 0, 0, 1)));
	Test_assert(t, "I32x4_any: negative lane", I32x4_any(I32x4_create4(-1, 0, 0, 0)));
	Test_assert(t, "I32x4_any: mixed signs", I32x4_any(I32x4_create4(1, -1, 0, 0)));

	//I32x2_any: the same over the scalar two-lane integer type.

	Test_assert(t, "I32x2_any: zero", !I32x2_any(I32x2_zero));
	Test_assert(t, "I32x2_any: x lane", I32x2_any(I32x2_create2(1, 0)));
	Test_assert(t, "I32x2_any: y lane", I32x2_any(I32x2_create2(0, 1)));
	Test_assert(t, "I32x2_any: mixed signs", I32x2_any(I32x2_create2(1, -1)));
}
