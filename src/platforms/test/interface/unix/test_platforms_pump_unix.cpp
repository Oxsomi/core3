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

//platforms/test/interface/unix/test_platforms_pump_unix.cpp
//The window event pump row: a failed pump must propagate its error, not return success on a dead display.

#include "platforms/window.hpp"
#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_LINUX

	#include <errno.h>
	#include <poll.h>
	#include <sys/socket.h>
	#include <unistd.h>
	#include <wayland-client.h>
	#include <xdg_shell_client_protocol.h>
	#include <xdg_decoration_client_protocol.h>

	namespace oxc { namespace c {
		#include "platforms/linux/lwindow_structs.h"
	}}

#endif

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#if _PLATFORM_TYPE == PLATFORM_LINUX

extern "C" void Test_platformsPump(Test *t, WindowManager *mgr) {

	//The caller (Test_platformsWindowManager) owns the module, like Test_platformMemoryPlatformRows; the rows
	// below are attributed to it.

	//A socketpair stands in for the compositor connection, and wl_display_connect_to_fd takes ownership of
	// pair[0] even when it fails, so pair[1] is the only fd this function closes.
	int pair[2];

	if(!Test_assert(t, "socketpair", !socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair)))
		return;

	struct wl_display *display = wl_display_connect_to_fd(pair[0]);

	if(!Test_assert(t, "displayConnect", display != NULL)) {
		close(pair[1]);
		return;
	}

	//The pump only sees platformData, so the fixture swaps in a zeroed stack LWindowManager (never freed).

	LWindowManager lmanager = {};
	lmanager.display = display;

	const Buffer originalPlatformData = mgr->platformData;
	mgr->platformData = Buffer_createRef(&lmanager, sizeof(lmanager));

	Error err = Error_none();
	Bool stepped = WindowManager_step(mgr, NULL, &err);

	if(!Test_assert(t, "pumpWithPeerOpen", stepped)) {

		mgr->platformData = originalPlatformData;
		wl_display_disconnect(display);
		close(pair[1]);
		return;
	}

	//The peer closes under a prepared pump: the closed socket polls readable, HUP included, and the read
	// that follows fails. The pump must report that failure instead of returning success.

	close(pair[1]);
	err = Error_none();

	const Bool failed = !WindowManager_step(mgr, NULL, &err);

	Test_assert(t, "closedPeer",
		failed && err.genericError == EGenericError_PlatformError && err.paramId == 0 &&
		err.errorSubId == 4 && err.paramValue0 != 0
	);

	mgr->platformData = originalPlatformData;
	wl_display_disconnect(display);
}

#else

extern "C" void Test_platformsPump(Test *t, WindowManager *mgr) {
	(void) t; (void) mgr;
}

#endif
