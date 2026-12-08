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

//types/base/test/test_types_base_main.c

#include "types/test/test.h"
#include "test_types_base_shared.h"
#include <stdlib.h>

OXC3_TEST_MAIN(types_base) {

	//The guard allocator's fatal path ends the process, so its own ctest entry runs the suite in this mode.
	//It is read before any module, which keeps the test library's crash report out of the way.

	const C8 *guardFatal = getenv("OXC3_TEST_GUARD_FATAL");

	if(guardFatal && guardFatal[0] == '1')
		return Test_guardAllocFatal();

	Test t = (Test) { 0 };

	Test_time(&t);
	Test_typeId(&t);
	Test_endianness(&t);
	Test_cpuFeatures(&t);

	Test_fixedPoint(&t);
	Test_mathi(&t);
	Test_mathu(&t);
	Test_mathf(&t);
	Test_mathd(&t);

	Test_buffer(&t);
	Test_unicode(&t);
	Test_error(&t);
	Test_log(&t);
	Test_guardAlloc(&t);
	Test_guardProtect(&t);
	Test_lockHpp(&t);
	Test_thread(&t);

	Test_baseString(&t);
	Test_stringFormat(&t);
	Test_stringMut(&t);
	Test_stringRead(&t);
	Test_stringToken(&t);
	Test_stringLine(&t);

	return Test_end(&t);
}
