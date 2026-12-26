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

//platforms/generic/controller.c

#include "platforms/controller.h"
#include "platforms/input_device.h"
#include "types/base/error.h"

#define BUTTON(name) gotoIfError3(clean, InputDevice_createButton(                                                     \
		result, EControllerButton_##name - EControllerButton_Begin, "EControllerButton_" #name, &res, e_rr             \
	))

#define AXIS(name, deadZone) gotoIfError3(clean, InputDevice_createAxis(                                               \
		result, EControllerAxis_##name - EControllerAxis_Begin, "EControllerAxis_" #name, deadZone, true, &res, e_rr   \
	))

Bool Controller_create(Controller *result, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = InputDevice_create(
		EControllerButton_Count, EControllerAxis_Count, EInputDeviceType_Controller, result, alloc, e_rr
	);

	if(!s_uccess)
		return false;

	InputHandle res = 0;

	BUTTON(South);              BUTTON(East);              BUTTON(West);              BUTTON(North);
	BUTTON(LeftShoulder);       BUTTON(RightShoulder);     BUTTON(Select);            BUTTON(Start);
	BUTTON(Home);               BUTTON(LeftStick);         BUTTON(RightStick);
	BUTTON(DpadUp);             BUTTON(DpadDown);          BUTTON(DpadLeft);          BUTTON(DpadRight);

	AXIS(LeftX, 0.1f);          AXIS(LeftY, 0.1f);         AXIS(RightX, 0.1f);
	AXIS(RightY, 0.1f);         AXIS(LeftTrigger, 0.f);    AXIS(RightTrigger, 0.f);

clean:
	if(!s_uccess)
		InputDevice_free(result, alloc);

	return s_uccess;
}
