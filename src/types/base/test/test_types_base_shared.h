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

//types/base/test/test_types_base_shared.h

#pragma once
#include "types/test/test.h"

void Test_time(Test *test);
void Test_timeCalendar(Test *test); //Defined in the C++ TU test_types_base_time_calendar.cpp
void Test_typeId(Test *test);
void Test_endianness(Test *test);
void Test_fixedPoint(Test *test);
void Test_baseString(Test *test);
void Test_stringMut(Test *test);
void Test_stringMutErase(Test *test);           //Defined in the C++ TU test_types_base_string_mut_erase.cpp
void Test_stringRead(Test *test);
void Test_stringReadFind(Test *test);           //Defined in the C++ TU test_types_base_string_read_find.cpp
void Test_stringReadCountCut(Test *test);       //Defined in the C++ TU test_types_base_string_read_count_cut.cpp
void Test_stringReadCompareEquals(Test *test);  //Defined in the C++ TU test_types_base_string_read_compare_equals.cpp
void Test_stringToken(Test *test);
void Test_unicode(Test *test);
void Test_buffer(Test *test);
void Test_bufferBaseAppend(Test *test);         //Defined in the C++ TU test_types_base_buffer_base_append.cpp
void Test_mathi(Test *test);
void Test_mathu(Test *test);
void Test_mathf(Test *test);
void Test_mathd(Test *test);
void Test_lockHpp(Test *test);       //Defined in the C++ TU test_types_base_lock_hpp.cpp
void Test_thread(Test *test);
