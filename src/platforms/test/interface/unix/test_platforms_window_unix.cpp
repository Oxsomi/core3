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

//platforms/test/interface/unix/test_platforms_window_unix.cpp
//The physical window teardown rows that exercise the LWindow extension; they need the Linux Wayland types.

#include "platforms/window.hpp"
#include "types/base/platform_types.h"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#if _PLATFORM_TYPE == PLATFORM_LINUX

	#include <wayland-client.h>
	#include <xdg_shell_client_protocol.h>
	#include <xdg_decoration_client_protocol.h>

namespace oxc { namespace c {
	#include "platforms/linux/lwindow_structs.h"

	//Declared beside the other WindowManager internals in window_manager.c; no public header carries it.
	extern "C" void WindowManager_freePhysical(Window *w);
}}

//The extension sits at Window + 1 inside the window allocation.

static_assert(sizeof(Window) % alignof(LWindow) == 0, "the extension must sit aligned after the window");
static_assert(alignof(Window) >= alignof(LWindow), "the window allocation alignment must cover the extension");

extern "C" void Test_platformsWindowPhysicalSentinel(Test *t) {

	using namespace oxc;

	Test_setModule(t, "Window/Physical");

	WindowManager manager{};

	//The window allocation arrives zeroed, so the extension starts from zero as well.

	alignas(Window) U8 block[sizeof(Window) + sizeof(LWindow)] = { };
	Window *w = (Window*) block;

	w->owner = &manager;
	w->type  = (WindowType) EWindowType_Physical;

	LWindow *lwin = WindowExt(w, LWindow);
	lwin->fileDescriptor = -1;

	//With no native handle the teardown touches no Wayland object; it must keep the -1 sentinel,
	// because zero can be a descriptor the window does not own.

	WindowManager_freePhysical(w);

	if(!Test_assert(t, "sentinelSurvivesTeardown", lwin->fileDescriptor == -1))
		return;

	//The reset extension owns nothing, so a second teardown keeps the sentinel and closes nothing.

	WindowManager_freePhysical(w);

	Test_assert(t, "secondTeardownKeepsSentinel", lwin->fileDescriptor == -1);
}

#else

extern "C" void Test_platformsWindowPhysicalSentinel(Test *t) {
	(void) t;
}

#endif
