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

//graphics/test/interface/windows/test_graphics_interface_env_windows.cpp

//The Windows half of Test_graphicsSetEnv (declared extern "C" in test_graphics_interface.cpp): SetEnvironmentVariableW
//writes the process block Platform_getEnv reads, and a NULL value removes the variable. CMake compiles this folder
//on Windows and the unix folder on every UNIX platform (src/graphics/CMakeLists.txt), so the shared test file
//carries no platform #if.

#include "../test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/string_unicode.h"
} }

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

extern "C" oxc::c::Bool Test_graphicsSetEnv(const oxc::c::Test *t, const oxc::c::C8 *name, const oxc::c::C8 *value) {

	oxc::c::ListU16 nameW {}, valueW {};
	oxc::c::Bool ok = oxc::c::CharString_toUTF16(oxc::c::CharString_createRefCStrConst(name), t->alloc, &nameW, NULL);

	if(ok && value)
		ok = oxc::c::CharString_toUTF16(oxc::c::CharString_createRefCStrConst(value), t->alloc, &valueW, NULL);

	ok = ok && SetEnvironmentVariableW((const wchar_t*) nameW.ptr, value ? (const wchar_t*) valueW.ptr : NULL);

	oxc::c::ListU16_free(&nameW, t->alloc);
	oxc::c::ListU16_free(&valueW, t->alloc);
	return ok;
}
