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

//platforms/test/interface/windows/test_platforms_file_flush_windows.cpp
//
//The Windows half of the File/Flush rows (Test_fileFlushPlatformRows, declared extern "C" in
//test_platforms_file_flush.cpp): Windows needs write access to sync, so flushing a read-only path by
//path is a no-op that reports success (FlushFileBuffers gets ERROR_ACCESS_DENIED on the write open and
//nothing can be dirty through such a path). CMake compiles this folder on Windows and the unix folder on
//every UNIX platform (src/platforms/CMakeLists.txt), so the shared test file carries no platform #if.

#include "platforms/file.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in there (test_platforms_file_flush.cpp does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

extern "C" void Test_fileFlushPlatformRows(oxc::c::Test *t) {

	using namespace oxc;

	c::CharString roPath = c::CharString_createRefCStrConst("platform_test_flush_tmp/readonly.bin");

	if(Test_assert(t, "roCreate", c::File_add(&roPath, c::EFileType_File, false, t->alloc, &t->err))) {

		c::Bool roSet = SetFileAttributesW(L"platform_test_flush_tmp/readonly.bin", FILE_ATTRIBUTE_READONLY) != 0;

		if(Test_assert(t, "roSet", roSet))
			Test_assert(t, "flushReadOnlyFileByPath", c::File_flush(&roPath, 50 * c::MS, t->alloc, &t->err));

		//Undo so the cleanup can remove it.
		SetFileAttributesW(L"platform_test_flush_tmp/readonly.bin", FILE_ATTRIBUTE_NORMAL);
		c::File_remove(&roPath, 50 * c::MS, t->alloc, nullptr);
	}
}
