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

//platforms/test/interface/unix/test_platforms_wait_unix.cpp
//The platform rows for the blocking wait; emscripten refuses it, the other unix builds run the native rows.

#include "platforms/window.hpp"
#include "types/base/platform_types.h"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/time.h"
}}

using namespace oxc::c;

extern "C" void Test_platformsWaitNativeCommon(Test *t, WindowManager *manager);
extern "C" void Test_platformsWaitWakeNative(Test *t, WindowManager *manager);

extern "C" void Test_platformsWaitPlatform(Test *t, WindowManager *manager) {

	using namespace oxc;

	#if _PLATFORM_TYPE == PLATFORM_WEB
		Error err = Error_none();
		const Bool refused = !WindowManager_waitEvents(manager, 0, &err);
		Test_assert(
			t, "waitEventsWebRefuses",
			refused && err.genericError == EGenericError_UnsupportedOperation && err.paramId == 0 && err.errorSubId == 0
		);
	#else
		Test_platformsWaitNativeCommon(t, manager);

		//A NULL platformData means the manager has no wake source.

		if(manager->platformData.ptr) {
			Test_platformsWaitWakeNative(t, manager);
			return;
		}

		//No wake source: check the successful no-op wake and the finite fallback wait.

		const Ns wakeStart = Time_now();
		Test_assert(
			t, "wakeupNoSource", WindowManager_wakeup(manager) &&
			WindowManager_waitEvents(manager, 3 * SECOND, &t->err) && Time_now() - wakeStart < SECOND
		);

		Test_print(t, "wakeupPending skipped: the manager has no wake source");
		Test_print(t, "wakeupOtherThread skipped: the manager has no wake source");
	#endif
}
