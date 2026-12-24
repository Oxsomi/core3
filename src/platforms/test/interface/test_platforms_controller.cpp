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

//platforms/test/interface/test_platforms_controller.cpp
//The Controller module's generic rows: creation, handle counts and dead zones.

#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "platforms/controller.h"
	#include "platforms/input_device.h"
}}

using namespace oxc::c;

#if _PLATFORM_TYPE == PLATFORM_LINUX
	//The rows that feed events to a controller live in test/interface/<platform>/, like the memory rows do.
	extern "C" void Test_platformsControllerPlatformRows(Test *t, Controller *ctl);
#endif

extern "C" void Test_platformsController(Test *t) {

	Test_setModule(t, "InputDevice/Controller");
	Controller ctl{};

	if(!Test_assert(t, "create", Controller_create(&ctl, t->alloc, &t->err) && ctl.type == EInputDeviceType_Controller)) {
		InputDevice_free(&ctl, t->alloc);
		return;
	}

	Test_assert(t, "counts", ctl.axes == EControllerAxis_Count && ctl.buttons == EControllerButton_Count);

	const InputHandle hLx = InputDevice_createHandle(&ctl, EControllerAxis_LeftX - EControllerAxis_Begin, EInputType_Axis);
	const InputHandle hLt =
		InputDevice_createHandle(&ctl, EControllerAxis_LeftTrigger - EControllerAxis_Begin, EInputType_Axis);

	Test_assert(t, "deadZones", InputDevice_getDeadZone(&ctl, hLx) == 0.1f && InputDevice_getDeadZone(&ctl, hLt) == 0.f);

	#if _PLATFORM_TYPE == PLATFORM_LINUX
		Test_platformsControllerPlatformRows(t, &ctl);
	#endif

	InputDevice_free(&ctl, t->alloc);
}
