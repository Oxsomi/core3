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

//platforms/test/interface/windows/test_platforms_file_identity_windows.cpp
//Windows File/Identity rows: a rename over an open file is refused with EGenericError_Stderr.

#include "platforms/file.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in at global scope (macOS's assert.h must not be first seen inside a namespace).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <Windows.h>

using namespace oxc::c;

extern "C" void Test_fileIdentityPlatformRows(Test *t) {

	//The rows run on the shared fixture folder (platform_test_identity_tmp, created by the shared
	// test before this call) and clean up after themselves.

	//rename over the open file is refused with EGenericError_Stderr: the read handle shares read only.
	{
		CharString ownPath = CharString_createRefCStrConst("platform_test_identity_tmp/win_own.bin");
		CharString movedName = CharString_createRefCStrConst("win_moved.bin");

		StreamRef *stream = nullptr;

		Bool ok = File_add(&ownPath, EFileType_File, false, t->alloc, &t->err);

		Test_assert(t, "winAdd", ok);

		if(ok) {
			ok = File_openStream(
				&ownPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
			);

			Test_assert(t, "winOpenStream", ok);
		}

		if(ok) {
			Error err = Error_none();

			ok = !File_rename(&ownPath, &movedName, 50 * MS, t->alloc, &err);

			Test_assert(t, "winRenameRefusedWhileOpen", ok && err.genericError == EGenericError_Stderr);
		}

		RefPtr_dec(&stream);

		File_remove(&ownPath, 50 * MS, t->alloc, nullptr);
	}
}
