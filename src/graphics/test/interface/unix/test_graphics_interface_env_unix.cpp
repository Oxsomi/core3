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

//graphics/test/interface/unix/test_graphics_interface_env_unix.cpp

//The POSIX half of Test_graphicsSetEnv (setenv/unsetenv); a NULL value removes the variable.

#include <stdlib.h>

#include "../test_graphics_shared.hpp"

using namespace oxc::c;

extern "C" Bool Test_graphicsSetEnv(const Test *t, const C8 *name, const C8 *value) {
	(void) t;
	return value ? !setenv(name, value, 1) : !unsetenv(name);
}

namespace oxc { namespace gfxtest {

	Bool changeWindowSize(Window *window, I32 delta) noexcept {
		window->size = I32x2_add(window->size, I32x2_create2(delta, delta));
		return true;
	}
}}
