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

//The Windows half of Test_graphicsSetEnv (SetEnvironmentVariableW); a NULL value removes the variable.

#include "../test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/string_unicode.h"
} }

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

using namespace oxc::c;

extern "C" Bool Test_graphicsSetEnv(const Test *t, const C8 *name, const C8 *value) {

	ListU16 nameW{}, valueW{};
	Bool ok = CharString_toUTF16(CharString_createRefCStrConst(name), t->alloc, &nameW, NULL);

	if(ok && value)
		ok = CharString_toUTF16(CharString_createRefCStrConst(value), t->alloc, &valueW, NULL);

	ok = ok && SetEnvironmentVariableW((const wchar_t*) nameW.ptr, value ? (const wchar_t*) valueW.ptr : NULL);

	ListU16_free(&nameW, t->alloc);
	ListU16_free(&valueW, t->alloc);
	return ok;
}

namespace oxc { namespace gfxtest {

	Bool changeWindowSize(Window *window, I32 delta) noexcept {

		const HWND handle = (HWND) window->nativeHandle;
		RECT rect = {};

		return GetWindowRect(handle, &rect) && SetWindowPos(
			handle, nullptr, 0, 0, rect.right - rect.left + delta, rect.bottom - rect.top + delta,
			SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE
		);
	}
}}
