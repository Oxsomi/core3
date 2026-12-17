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
//The physical window present row that needs no compositor: a refused present keeps the frame eligible for a retry.

#include "platforms/window.hpp"
#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_LINUX
	#include <stddef.h>
	#include <wayland-client.h>
	#include <xdg_shell_client_protocol.h>
	#include <xdg_decoration_client_protocol.h>
#endif

namespace oxc { namespace c {
	#if _PLATFORM_TYPE == PLATFORM_LINUX
		#include "platforms/linux/lwindow_structs.h"
	#endif
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_platformsWindowPresentPhysical(Test *t) {

	#if _PLATFORM_TYPE == PLATFORM_LINUX
		Test_setModule(t, "Window/PresentPhysical");

		struct PhysicalWindow {
			Window window;
			LWindow extension;
		};

		static_assert(offsetof(PhysicalWindow, extension) == sizeof(Window));

		PhysicalWindow frame{};
		Window *w = &frame.window;
		LWindow *lwin = &frame.extension;

		w->type = EWindowType_Physical;
		w->size = I32x2_create2(64, 64);
		w->flags = EWindowFlags_IsActive;
		w->hint = EWindowHint_ProvideCPUBuffer;

		constexpr U8 initial = LWINDOW_BUFFER_COUNT - 1;
		lwin->backBufferId = initial;
		lwin->frameReady = true;

		for(auto &busy : lwin->bufferBusy)
			busy = true;

		Error err1 = Error_none();
		const Bool ok1 = Window_presentPhysical(w, &err1);

		Error err2 = Error_none();
		const Bool ok2 = Window_presentPhysical(w, &err2);

		Test_assert(t, "firstPresentRefused", !ok1 &&
			err1.genericError == EGenericError_InvalidState && err1.errorSubId == 0 && err1.paramId == 0
		);

		Test_assert(t, "secondPresentRefused", !ok2 &&
			err2.genericError == EGenericError_InvalidState && err2.errorSubId == 0 && err2.paramId == 0
		);

		Test_assert(t, "frameReadyUnchanged", lwin->frameReady);
		Test_assert(t, "backBufferIdUnchanged", lwin->backBufferId == initial);
	#else
		Test_print(t, "The Wayland present retry check runs on Linux only");
	#endif
}
