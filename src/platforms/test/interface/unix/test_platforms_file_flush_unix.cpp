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
//The unix half of the File/Flush platform rows: a read-only path has no write-open step, so there is no row here.

#include "platforms/file.hpp"

//The C test framework is included inside oxc::c after the wrapper: on macOS assert.h pulls in stdlib.h,
// which must not be first seen inside a namespace.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_fileFlushPlatformRows(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_print(t, "File/Flush: read-only-path assert is Windows-only (no write-open step on unix), skipped");
}
