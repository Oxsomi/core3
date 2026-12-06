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

//platforms/test/interface/unix/test_platforms_file_flush_unix.cpp
//
//The unix half of the File/Flush rows (Test_fileFlushPlatformRows, declared extern "C" in
//test_platforms_file_flush.cpp): File_flushPhysical syncs through an O_RDONLY fd, so a read-only path
//flushes by path like any other file and there is no write-open step to refuse: no row to add here.
//CMake compiles this folder on every UNIX platform and the windows folder on Windows
//(src/platforms/CMakeLists.txt), so the shared test file carries no platform #if.

#include "platforms/file.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in at global scope (macOS's assert.h pulls in libc++'s stdlib.h, which must not
// be seen for the first time inside a namespace; the windows half does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_fileFlushPlatformRows(oxc::c::Test *t) {

	Test_print(t, "File/Flush: read-only-path assert is Windows-only (no write-open step on unix), skipped");
}
