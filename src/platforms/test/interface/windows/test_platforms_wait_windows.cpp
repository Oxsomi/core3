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

//platforms/test/interface/windows/test_platforms_wait_windows.cpp
//The platform rows for the blocking wait; Windows runs the shared native rows.

#include "platforms/window.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_platformsWaitNativeCommon(Test *t, WindowManager *manager);
extern "C" void Test_platformsWaitWakeNative(Test *t, WindowManager *manager);

extern "C" void Test_platformsWaitPlatform(Test *t, WindowManager *manager) {
	Test_platformsWaitNativeCommon(t, manager);

	if(manager->platformData.ptr)
		Test_platformsWaitWakeNative(t, manager);

	else {
		Test_print(t, "wakeupPending skipped: the manager has no wake source");
		Test_print(t, "wakeupOtherThread skipped: the manager has no wake source");
	}
}
