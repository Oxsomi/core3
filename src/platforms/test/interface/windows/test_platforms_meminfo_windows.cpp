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

//platforms/test/interface/windows/test_platforms_meminfo_windows.cpp
//
//The platform memory row for Windows (owner rule: no platform #if in a shared test file; CMake picks this
//folder the way src/platforms/CMakeLists.txt picks the library sources). The shared test calls
//Test_platformMemoryPlatformRows. Windows has no meminfo file, so the row reads the number the platform reports
//from GlobalMemoryStatusEx itself and compares the two: it checks the wrapper reads the available physical
//memory field, not the commit limit or the total.

//Pre-include <stdlib.h> at global scope: platform.hpp includes platform.h inside its oxc::c namespace block,
//and a C++ library header first reached inside a namespace fails (COMMON.md's ldiv rule; the unix twin of this
//file hits exactly that through platform.h's SIMD chain). file.hpp pre-includes the same way for its own chain.

#include <stdlib.h>

//The C++ wrapper of the C header the row uses, at global scope before any namespace block.

#include "platforms/platform.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>    //check_style allows it inside a windows/ folder (rule 13)

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which
//already pulled its C header dependencies in there (test_platforms_file_hpp.cpp does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_platformMemoryPlatformRows(oxc::c::Test *t) {

	using namespace oxc;

	MEMORYSTATUSEX status = { 0 };
	status.dwLength = sizeof(status);

	if(!GlobalMemoryStatusEx(&status)) {
		Test_print(t, "GlobalMemoryStatusEx failed, skipping the available physical memory comparison");
		return;
	}

	const c::U64 available = c::Platform_getAvailableRAM();
	const c::U64 availPhys = status.ullAvailPhys;

	//The two reads happen moments apart while the page cache shifts, so the row allows the same 10 % slack and
	//256 MiB floor the unix meminfo row allows.

	const c::U64 slack = available > availPhys ? available - availPhys : availPhys - available;
	const c::U64 tolerance = availPhys / 10;

	Test_assert(t, "availableWithinAvailPhysTolerance",
		slack <= tolerance || slack <= 256 * 1024 * 1024
	);
}
