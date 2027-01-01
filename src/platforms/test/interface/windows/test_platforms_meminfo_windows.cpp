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
//The platform memory row for Windows: Platform_getAvailableRAM against GlobalMemoryStatusEx's available physical memory.

#include <stdlib.h>

#include "platforms/platform.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace oxc { namespace c {
	extern "C" {
		#include "platforms/dynamic_library.h"
	}

	#include "platforms/file.h"
	#include "types/base/string_read.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_platformMemoryPlatformRows(Test *t) {

	using namespace oxc;

	MEMORYSTATUSEX status = { 0 };
	status.dwLength = sizeof(status);

	if(!GlobalMemoryStatusEx(&status)) {
		Test_print(t, "GlobalMemoryStatusEx failed, skipping the available physical memory comparison");
		return;
	}

	const U64 available = Platform_getAvailableRAM();
	const U64 availPhys = status.ullAvailPhys;

	//The two reads happen moments apart while the page cache shifts, so the row allows the same 10 % slack and
	// 256 MiB floor the unix meminfo row allows.

	const U64 slack = available > availPhys ? available - availPhys : availPhys - available;
	const U64 tolerance = availPhys / 10;

	Test_assert(t, "availableWithinAvailPhysTolerance",
		slack <= tolerance || slack <= 256 * 1024 * 1024
	);

	//DynamicLibrary guards: virtual path refusal, bare system name refusal, and empty/NULL symbol refusal.

	{
		DynamicLibrary dl = NULL;
		Error err = Error_none();

		const CharString virt = CharString_createRefCStrConst("//virtual/test.dll");

		Test_assert(
			t, "dylibLoadVirtualRefused",
			!DynamicLibrary_load(virt, false, &dl, &err) && err.genericError == EGenericError_InvalidParameter && !dl
		);

		err = Error_none();
		const CharString empty = CharString_createRefCStrConst("");

		Test_assert(
			t, "dylibLoadSystemEmptyRefused",
			!DynamicLibrary_loadSystem(empty, &dl, &err) && err.genericError == EGenericError_InvalidParameter && !dl
		);

		err = Error_none();
		const CharString driveRel = CharString_createRefCStrConst("C:kernel32.dll");

		Test_assert(
			t, "dylibLoadSystemDriveRefused",
			!DynamicLibrary_loadSystem(driveRel, &dl, &err) && err.genericError == EGenericError_InvalidParameter && !dl
		);

		const CharString rtLib = CharString_createRefCStrConst("OxC3_platforms_interface_dylib_test.dll");

		if(Test_assert(t, "dylibLoadForSymGuard", DynamicLibrary_load(rtLib, true, &dl, &t->err))) {
			void *sym = NULL;
			err = Error_none();

			Test_assert(
				t, "dylibLoadSymbolNullRefused",
				!DynamicLibrary_loadSymbol(dl, CharString_createNull(), &sym, &err) &&
				err.genericError == EGenericError_InvalidParameter && !sym
			);

			err = Error_none();

			Test_assert(
				t, "dylibLoadSymbolEmptyRefused",
				!DynamicLibrary_loadSymbol(dl, empty, &sym, &err) &&
				err.genericError == EGenericError_InvalidParameter && !sym
			);

			DynamicLibrary_free(dl);
		}
	}

	//Drive-root CWD must produce "X:/" rather than "X://".

	{
		wchar_t origCwd[MAX_OXC_PATH + 1];
		const DWORD cwdLen = GetCurrentDirectoryW(MAX_OXC_PATH + 1, origCwd);

		if(cwdLen >= 3 && cwdLen <= MAX_OXC_PATH && origCwd[1] == L':') {
			wchar_t rootDir[4] = { origCwd[0], L':', L'\\', L'\0' };

			if(SetCurrentDirectoryW(rootDir)) {
				Platform *saved = Platform_instance;
				Platform tmp = { 0 };
				tmp.alloc = saved->alloc;
				Platform_instance = &tmp;

				Error initErr = Error_none();
				const Bool ok = Platform_initExt(&initErr);

				Platform_instance = saved;
				SetCurrentDirectoryW(origCwd);

				Test_assert(t, "rootCwdInitOk", ok);

				if(ok) {
					const CharString dblSlash = CharString_createRefCStrConst("//");

					Test_assert(t, "rootCwdLength", CharString_length(tmp.workDirectory) == 3);

					Test_assert(t, "rootCwdNoDoubleSlash", !CharString_endsWithStringSensitive(
						&tmp.workDirectory, &dblSlash, 0
					));

					Test_assert(t, "rootCwdValidPath", CharString_isValidFilePath(tmp.workDirectory));
				}

				CharString_free(&tmp.appDirectory, saved->alloc);
				CharString_free(&tmp.workDirectory, saved->alloc);

				for(U64 i = 0; i < tmp.virtualSections.length; ++i)
					CharString_free(&tmp.virtualSections.ptrNonConst[i].path, saved->alloc);

				ListVirtualSection_free(&tmp.virtualSections, saved->alloc);
			}
		}
	}
}
