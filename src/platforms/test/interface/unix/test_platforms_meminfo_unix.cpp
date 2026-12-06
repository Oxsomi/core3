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
//
//The platform memory rows that read the machine's own memory report, for the unix like platforms (owner rule: no
//platform #if in a shared test file; CMake picks this folder the way src/platforms/CMakeLists.txt picks the
//library sources). The shared test calls Test_platformMemoryPlatformRows. The android and web bundles compile
//this file too (they keep the unix folder); macOS and web find /proc/meminfo unreadable and the row skips.

//Pre-include <stdlib.h> at global scope: platform.hpp includes platform.h inside its oxc::c namespace block,
//and platform.h's SIMD chain (ca_file.h -> vec4.h -> emmintrin.h -> mm_malloc.h) reaches <stdlib.h> for the
//first time there, which fails (COMMON.md's ldiv rule). file.hpp pre-includes the same way for its own chain;
//platform.hpp's own pre-include list does not cover this one.

#include <stdlib.h>

//The C++ wrappers of the C headers the rows use, at global scope before any namespace block (macOS: a C header
//reached for the first time inside the namespace fails against libc++).

#include "types/container/string.hpp"
#include "platforms/platform.hpp"

//The POSIX headers the meminfo read needs; check_style allows them inside a unix/ folder (rule 14).

#include <fcntl.h>
#include <unistd.h>

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrappers, which
//already pulled their C header dependencies in there (test_platforms_file_hpp.cpp does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_platformMemoryPlatformRows(oxc::c::Test *t) {

	using namespace oxc;

	const c::U64 available = c::Platform_getAvailableRAM();

	//The platform reports the kernel's MemAvailable, which counts the reclaimable page cache; the sysconf path
	//reports MemFree. The row reads the same number from the kernel itself, so the two can only agree when the
	//meminfo source is the one actually used. The 10 % slack covers the page cache shifting between the two
	//reads, the 256 MiB floor covers machines where that shift is larger than 10 %.

	{
		c::C8 text[4096];
		const int file = open("/proc/meminfo", O_RDONLY);
		const ssize_t got = file < 0 ? -1 : read(file, text, sizeof(text) - 1);

		if(file >= 0)
			close(file);

		//A chroot, a sandbox, macOS and web have no /proc/meminfo, and the implementation falls back there, so
		//the row skips instead of failing (there is no meminfoReadable assert).

		if(got <= 0) {
			Test_print(t, "/proc/meminfo is unreadable here, skipping the meminfo comparison");
			return;
		}

		text[got] = 0;

		const c::CharString info = c::CharString_createRefCStrConst(text);
		const c::CharString key = c::CharString_createRefCStrConst("MemAvailable:");
		const c::U64 at = c::CharString_findFirstStringSensitive(&info, &key, 0, 0);

		Test_assert(t, "meminfoHasMemAvailable", at != c::U64_MAX);

		if(at != c::U64_MAX) {

			//A /proc/meminfo line reads "MemAvailable:   12345678 kB": the key, spaces, the value in KiB.

			const c::C8 *digits = text + at + c::CharString_length(key);

			while(*digits == ' ')
				++digits;

			c::U64 kib = 0;

			while(*digits >= '0' && *digits <= '9')
				kib = kib * 10 + (c::U64) (*digits++ - '0');

			Test_assert(t, "meminfoParsed", kib != 0);

			if(kib) {

				const c::U64 memAvailable = kib * 1024;
				const c::U64 slack = available > memAvailable ? available - memAvailable : memAvailable - available;
				const c::U64 tolerance = memAvailable / 10;

				Test_assert(t, "availableWithinMeminfoTolerance",
					slack <= tolerance || slack <= 256 * 1024 * 1024
				);
			}
		}
	}
}
