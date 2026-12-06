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
//The Windows half of the File/Flush platform rows: a read-only path and a by-path flush of an open file are refused.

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

	using namespace oxc::c;

	Error err = Error_none();

	CharString roPath = CharString_createRefCStrConst("platform_test_flush_tmp/readonly.bin");

	if(Test_assert(t, "roCreate", File_add(&roPath, EFileType_File, false, t->alloc, &t->err))) {

		Bool roSet = SetFileAttributesW(L"platform_test_flush_tmp/readonly.bin", FILE_ATTRIBUTE_READONLY) != 0;

		//A read-only path refuses the write open, so the by-path flush fails with the platform error
		// instead of claiming a sync that cannot happen: its cached data cannot be synced from here.
		if(Test_assert(t, "roSet", roSet)) {

			err = Error_none();

			Test_assert(t, "flushReadOnlyFileByPathRefused", !File_flush(&roPath, 50 * MS, t->alloc, &err));
		}

		//Undo so the cleanup can remove it.
		SetFileAttributesW(L"platform_test_flush_tmp/readonly.bin", FILE_ATTRIBUTE_NORMAL);
		File_remove(&roPath, 50 * MS, t->alloc, nullptr);
	}

	//File_flush opens the path for writing itself, but an OxC3 handle on the same file shares read-only or
	// nothing, so the by-path flush hits a sharing violation: flush the handle instead.
	CharString sharedPath = CharString_createRefCStrConst("platform_test_flush_tmp/shared.bin");

	if(Test_assert(t, "sharedCreate", File_add(&sharedPath, EFileType_File, false, t->alloc, &t->err))) {

		RefPtrType fhType = FileHandle_makeType(t->alloc);
		FileHandleRef *sharedHandle = nullptr;

		if(Test_assert(t, "sharedOpen", File_open(&sharedPath, 50 * MS, EFileOpenType_Write, false,
			&fhType, &sharedHandle, &t->err
		))) {

			err = Error_none();

			Test_assert(t, "flushOpenFileByPathRefused", !File_flush(&sharedPath, 50 * MS, t->alloc, &err));

			Test_assert(t, "flushOpenHandleSucceeds", FileHandleRef_flush(sharedHandle, &t->err));

			RefPtr_dec(&sharedHandle);
		}

		File_remove(&sharedPath, 50 * MS, t->alloc, nullptr);
	}
}
