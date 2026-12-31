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

//platforms/test/interface/unix/test_platforms_meminfo_unix.cpp
//The platform memory rows that read the machine's own memory report; the row skips where /proc/meminfo is unreadable.

#include <stdlib.h>

#include "types/base/error.hpp"
#include "types/container/string.hpp"
#include "platforms/platform.hpp"

#include <fcntl.h>
#include <unistd.h>

namespace oxc { namespace c {
	extern "C" {
		#include "platforms/dynamic_library.h"
	}
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_platformMemoryPlatformRows(Test *t) {

	using namespace oxc;

	#ifdef SUPPORTS_DYNAMIC_LINKING
	{
		DynamicLibrary dl = nullptr;
		auto err = oxc::Error::none();

		const CharString virtualPath = StringView("//pkg/libtest.so").handle();
		Test_assert(
			t, "dylibVirtualRefused",
			!DynamicLibrary_load(virtualPath, false, &dl, &err) && !dl &&
			err.genericError == EGenericError_InvalidParameter
		);

		err = oxc::Error::none();
		const CharString emptyName = StringView("").handle();
		Test_assert(
			t, "dylibSystemEmptyRefused",
			!DynamicLibrary_loadSystem(emptyName, &dl, &err) && !dl &&
			err.genericError == EGenericError_InvalidParameter
		);
	}
	#endif

	const U64 available = Platform_getAvailableRAM();

	//Compares Platform_getAvailableRAM against the kernel's MemAvailable read from /proc/meminfo; the slack and
	// floor cover the page cache shifting between the two reads.

	{
		C8 text[4096];
		const int file = open("/proc/meminfo", O_RDONLY);
		const ssize_t got = file < 0 ? -1 : read(file, text, sizeof(text) - 1);

		if(file >= 0)
			close(file);

		//A chroot, a sandbox, macOS and web have no /proc/meminfo, and the implementation falls back there, so
		// the row skips instead of failing (there is no meminfoReadable assert).

		if(got <= 0) {
			Test_print(t, "/proc/meminfo is unreadable here, skipping the meminfo comparison");
			return;
		}

		text[got] = 0;

		const CharString info = CharString_createRefCStrConst(text);
		const CharString key = CharString_createRefCStrConst("MemAvailable:");
		const U64 at = CharString_findFirstStringSensitive(&info, &key, 0, 0);

		Test_assert(t, "meminfoHasMemAvailable", at != U64_MAX);

		if(at != U64_MAX) {

			//A /proc/meminfo line reads "MemAvailable:   12345678 kB": the key, spaces, the value in KiB.

			const C8 *digits = text + at + CharString_length(key);

			while(*digits == ' ')
				++digits;

			U64 kib = 0;

			while(*digits >= '0' && *digits <= '9')
				kib = kib * 10 + (U64) (*digits++ - '0');

			Test_assert(t, "meminfoParsed", kib != 0);

			if(kib) {

				const U64 memAvailable = kib * 1024;
				const U64 slack = available > memAvailable ? available - memAvailable : memAvailable - available;
				const U64 tolerance = memAvailable / 10;

				Test_assert(t, "availableWithinMeminfoTolerance",
					slack <= tolerance || slack <= 256 * 1024 * 1024
				);
			}
		}
	}
}
