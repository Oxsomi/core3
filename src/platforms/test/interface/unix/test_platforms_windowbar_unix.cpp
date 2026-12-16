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

//platforms/test/interface/unix/test_platforms_windowbar_unix.cpp
//The linux window bar rows: the reuse decision of LWindow_initBar is pure state, inspected without a compositor.

#include <assert.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//The Linux window layer is built only on linux; android and web use their own windowing, so the rows skip there.
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__wasm__)

	#include "platforms/linux/lwindow_structs.h"

	//The reuse decision extracted from lwindow_decor.c; only this test and lwindow_decor.c use it, so the
	// test harness declares it itself. The decision creates or calls no Wayland object.
	extern "C" Bool LWindow_barReusable(const LWindow *lwin, U32 width);

	extern "C" void Test_platformWindowBarPlatformRows(Test *t) {

		using namespace oxc;

		Test_setModule(t, "Window/Bar");

		LWindow lwin = {};
		const U32 width = 1280;
		U32 pixel = 0;

		lwin.barWidth = width;
		lwin.barBuffer = reinterpret_cast<wl_buffer*>(&pixel);
		lwin.barPixels = &pixel;

		Test_assert(t, "sameWidthIntactBarStaysReusable", LWindow_barReusable(&lwin, width));
		Test_assert(t, "differentWidthRebuilds", !LWindow_barReusable(&lwin, width + 1));

		lwin.barPixels = nullptr;
		Test_assert(t, "missingPixelsRebuild", !LWindow_barReusable(&lwin, width));

		lwin.barBuffer = nullptr;
		Test_assert(t, "releasedResourcesRebuildAtSameWidth", !LWindow_barReusable(&lwin, width));

		lwin.barPixels = &pixel;
		Test_assert(t, "missingBufferRebuilds", !LWindow_barReusable(&lwin, width));
	}

#else

	extern "C" void Test_platformWindowBarPlatformRows(Test *t) {
		Test_setModule(t, "Window/Bar");
		Test_print(t, "The Linux window layer is not built here, skipping the bar reuse rows");
	}

#endif
