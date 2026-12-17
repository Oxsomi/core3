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

//platforms/controller.h

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;
typedef struct Allocator Allocator;

//A window receives controllers through onDeviceAdd with type EInputDeviceType_Controller.
typedef struct InputDevice Controller;

typedef enum EControllerActions {

	//Controller axes
	// LeftX/LeftY and RightX/RightY are the two sticks. Up is positive on Y.
	// Both sticks report [-1, 1] on each axis.
	// The triggers report [0, 1] over the range the pad gives them.
	// Each axis advertises a dead zone. The application decides whether to apply it.

	EControllerAxis_Begin,

	EControllerAxis_LeftX = EControllerAxis_Begin,
	EControllerAxis_LeftY,
	EControllerAxis_RightX,
	EControllerAxis_RightY,
	EControllerAxis_LeftTrigger,
	EControllerAxis_RightTrigger,

	EControllerAxis_End,
	EControllerAxis_Count = EControllerAxis_End - EControllerAxis_Begin,

	//Controller buttons

	EControllerButton_Begin = EControllerAxis_End,

	EControllerButton_South = EControllerButton_Begin,
	EControllerButton_East,
	EControllerButton_West,
	EControllerButton_North,
	EControllerButton_LeftShoulder,
	EControllerButton_RightShoulder,
	EControllerButton_Select,
	EControllerButton_Start,
	EControllerButton_Home,
	EControllerButton_LeftStick,
	EControllerButton_RightStick,
	EControllerButton_DpadUp,
	EControllerButton_DpadDown,
	EControllerButton_DpadLeft,
	EControllerButton_DpadRight,

	EControllerButton_End,
	EControllerButton_Count = EControllerButton_End - EControllerButton_Begin,

} EControllerActions;

Bool Controller_create(Controller *result, const Allocator *alloc, Error *e_rr);

#ifdef __cplusplus
	}
#endif
