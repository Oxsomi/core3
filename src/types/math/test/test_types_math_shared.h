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

//types/math/test/test_types_math_shared.h

#pragma once
#include "types/test/test.h"

void Test_flpF16(Test *test);
void Test_flpF32(Test *test);
void Test_flpF64(Test *test);
void Test_flpRoundTrip(Test *test);
void Test_flpConvert(Test *test);   //Defined in the C++ TU test_types_math_flp_convert.cpp
void Test_floatType(Test *test);
void Test_pack(Test *test);
void Test_rand(Test *test);
void Test_quat(Test *test);
void Test_typeCast(Test *test);
void Test_typeCastSafeIntRows(Test *test);   //Defined in the C++ TU test_types_math_type_cast_safe_int.cpp
void Test_typeCastSafeFloat(Test *test);   //Defined in the C++ TU test_types_math_type_cast_safe_float.cpp
void Test_mathU128(Test *test);
void Test_vec4i(Test *test);
void Test_vec8i(Test *test);        //Defined in the C++ TU test_types_math_vec8i.cpp
void Test_vec8iAVX2(Test *test);    //x64: the same rows built for AVX2, test_types_math_vec8i_avx2.cpp
void Test_vec4f(Test *test);
void Test_hppVec(Test *test);       //Defined in the C++ TU test_types_math_hpp.cpp
void Test_hppVec2(Test *test);      //Defined in the C++ TU test_types_math_hpp_vec2.cpp
void Test_mat(Test *test);
void Test_vec2i(Test *test);
void Test_vec2f(Test *test);
void Test_vecAny(Test *test);        //Defined in the C++ TU test_types_math_vec_any.cpp
