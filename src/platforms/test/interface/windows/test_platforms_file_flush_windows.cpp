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
//test_platforms_file_flush.cpp): Windows needs write access to sync, so a path the process cannot
//open for writing (a read-only file) refuses the by-path flush with the platform error, and a
//by-path flush of a file an OxC3 handle holds open hits a sharing violation, because the handle
//shares read-only or nothing. CMake compiles this folder on Windows and the unix folder on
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

	c::Error err = c::Error_none();

	c::CharString roPath = c::CharString_createRefCStrConst("platform_test_flush_tmp/readonly.bin");

	if(Test_assert(t, "roCreate", c::File_add(&roPath, c::EFileType_File, false, t->alloc, &t->err))) {

		c::Bool roSet = SetFileAttributesW(L"platform_test_flush_tmp/readonly.bin", FILE_ATTRIBUTE_READONLY) != 0;

		//A read-only path refuses the write open, so the by-path flush fails with the platform error
		//instead of claiming a sync that cannot happen: its cached data cannot be synced from here.
		if(Test_assert(t, "roSet", roSet)) {

			err = c::Error_none();

			Test_assert(t, "flushReadOnlyFileByPathRefused", !c::File_flush(&roPath, 50 * c::MS, t->alloc, &err));
		}

		//Undo so the cleanup can remove it.
		SetFileAttributesW(L"platform_test_flush_tmp/readonly.bin", FILE_ATTRIBUTE_NORMAL);
		c::File_remove(&roPath, 50 * c::MS, t->alloc, nullptr);
	}

	//File_flush opens the path for writing itself, but an OxC3 handle on the same file is open with
	//read-only-or-nothing sharing, so the by-path flush hits a sharing violation while the handle
	//flushes fine: flush the handle instead.
	c::CharString sharedPath = c::CharString_createRefCStrConst("platform_test_flush_tmp/shared.bin");

	if(Test_assert(t, "sharedCreate", c::File_add(&sharedPath, c::EFileType_File, false, t->alloc, &t->err))) {

		c::RefPtrType fhType = c::FileHandle_makeType(t->alloc);
		c::FileHandleRef *sharedHandle = nullptr;

		if(Test_assert(t, "sharedOpen", c::File_open(&sharedPath, 50 * c::MS, c::EFileOpenType_Write, false,
			&fhType, &sharedHandle, &t->err
		))) {

			err = c::Error_none();

			Test_assert(t, "flushOpenFileByPathRefused", !c::File_flush(&sharedPath, 50 * c::MS, t->alloc, &err));

			Test_assert(t, "flushOpenHandleSucceeds", c::FileHandleRef_flush(sharedHandle, &t->err));

			c::RefPtr_dec(&sharedHandle);
		}

		c::File_remove(&sharedPath, 50 * c::MS, t->alloc, nullptr);
	}
}
