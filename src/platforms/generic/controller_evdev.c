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

//platforms/generic/controller_evdev.c
//Decodes the kernel's evdev gamepad event stream onto a Controller. No OS API here: the caller reads the events
// and feeds them in, so every platform can run this.

#include "platforms/controller.h"
#include "platforms/input_device.h"
#include "types/base/error.h"
#include "types/base/mathf.h"

//The kernel's event and SYN codes this decoder knows
static const U16 EV_SYN = 0;
static const U16 EV_KEY = 1;
static const U16 EV_ABS = 3;

static const U16 SYN_REPORT = 0;
static const U16 SYN_DROPPED = 3;

//The kernel's EV_ABS code of each controller axis, in EControllerAxis order
static const U16 absCodes[EControllerAxis_Count] = {
	0x00,     //ABS_X  -> LeftX
	0x01,     //ABS_Y  -> LeftY
	0x03,     //ABS_RX -> RightX
	0x04,     //ABS_RY -> RightY
	0x02,     //ABS_Z  -> LeftTrigger
	0x05      //ABS_RZ -> RightTrigger
};

//The Y sticks flip so up is positive, XInput's convention
static const Bool flipY[EControllerAxis_Count] = { false, true, false, true, false, false };

//The kernel's EV_KEY code of each controller button, in EControllerButton order
static const U16 buttonCodes[EControllerButton_Count] = {
	0x130,    //BTN_SOUTH
	0x131,    //BTN_EAST
	0x134,    //BTN_WEST
	0x133,    //BTN_NORTH
	0x136,    //BTN_TL
	0x137,    //BTN_TR
	0x13a,    //BTN_SELECT
	0x13b,    //BTN_START
	0x13c,    //BTN_MODE
	0x13d,    //BTN_THUMBL
	0x13e,    //BTN_THUMBR
	0x220,    //BTN_DPAD_UP
	0x221,    //BTN_DPAD_DOWN
	0x222,    //BTN_DPAD_LEFT
	0x223     //BTN_DPAD_RIGHT
};

//The digital trigger buttons, LeftTrigger first then RightTrigger; they set the trigger axes only where the pad
// reports no axis range for them
static const U16 triggerCodes[2] = { 0x138, 0x139 };        //BTN_TL2, BTN_TR2

//The two hat axes; each pair of Dpad buttons belongs to one
static const U16 hatCodes[2] = { 0x10, 0x11 };              //ABS_HAT0X, ABS_HAT0Y

static const U16 EVENT_BYTES = 24;                          //64-bit kernel input_event: 16 time bytes, then type, code, value

static void ControllerEvdev_setButton(Controller *controller, U16 local, Bool down) {
	InputDevice_setCurrentState(
		controller, InputDevice_createHandle(controller, local, EInputType_Button), down
	);
}

static void ControllerEvdev_setAxis(Controller *controller, U16 local, F32 value) {
	InputDevice_setCurrentAxis(
		controller, InputDevice_createHandle(controller, local, EInputType_Axis), value
	);
}

//Maps a stick's [min, max] onto [-1, 1], clamped
static F32 ControllerEvdev_mapStick(const ControllerEvdevRange *range, I32 value) {
	const F32 span = (F32) ((I64) range->max - range->min);
	const F32 mapped = 2.f * ((F32) ((I64) value - range->min) / span) - 1.f;
	return F32_clamp(mapped, -1.f, 1.f);
}

//Maps a trigger's [min, max] onto [0, 1], clamped
static F32 ControllerEvdev_mapTrigger(const ControllerEvdevRange *range, I32 value) {
	const F32 span = (F32) ((I64) range->max - range->min);
	const F32 mapped = (F32) ((I64) value - range->min) / span;
	return F32_clamp(mapped, 0.f, 1.f);
}

Bool ControllerEvdev_decode(ControllerEvdev *state, Controller *controller, Buffer events, Error *e_rr) {

	Bool s_uccess = true;

	//Every refusal happens before the first event is applied, so a refused call leaves the device untouched

	if(!state)
		retError(clean, Error_nullPointer(0, "ControllerEvdev_decode()::state is required"));

	if(!controller)
		retError(clean, Error_nullPointer(1, "ControllerEvdev_decode()::controller is required"));

	if (
		controller->type != EInputDeviceType_Controller || controller->axes != EControllerAxis_Count ||
		controller->buttons != EControllerButton_Count
	)
		retError(clean, Error_invalidParameter(1, 0, "ControllerEvdev_decode()::controller isn't from Controller_create()"));

	const U64 length = Buffer_length(events);

	if(length % EVENT_BYTES != 0)
		retError(clean, Error_invalidParameter(2, 1, "ControllerEvdev_decode()::events isn't a multiple of 24 bytes"));

	for(U16 i = 0; i < EControllerAxis_Count; ++i) {
		const ControllerEvdevRange *range = &state->ranges[i];

		if(range->min > range->max)
			retError(clean, Error_invalidParameter(0, 2, "ControllerEvdev_decode()::state has a range with min > max"));
	}

	for(U64 off = 0; off < length; off += EVENT_BYTES) {

		const U16 type = Buffer_readU16(events, off + 16, NULL, NULL);
		const U16 code = Buffer_readU16(events, off + 18, NULL, NULL);
		const I32 value = Buffer_readI32(events, off + 20, NULL, NULL);

		//While dropping, every event up to and including the next SYN_REPORT is skipped
		if(state->dropping) {
			if(type == EV_SYN && code == SYN_REPORT)
				state->dropping = false;
			continue;
		}

		if(type == EV_SYN) {
			if(code == SYN_DROPPED)
				state->dropping = true;
		}

		else if(type == EV_KEY) {

			const Bool down = value != 0;

			for(U16 j = 0; j < sizeof(triggerCodes) / sizeof(triggerCodes[0]); ++j) {

				if(code != triggerCodes[j])
					continue;

				const U16 trigger = (U16) (EControllerAxis_LeftTrigger - EControllerAxis_Begin + j);
				const ControllerEvdevRange *range = &state->ranges[trigger];

				//Only where the pad has no trigger axis: a pad with one reports the trigger through EV_ABS
				if(range->min == range->max)
					ControllerEvdev_setAxis(controller, trigger, down ? 1.f : 0.f);

				break;
			}

			for(U16 j = 0; j < EControllerButton_Count; ++j) {
				if(buttonCodes[j] == code)
					ControllerEvdev_setButton(controller, j, down);
			}
		}

		else if(type == EV_ABS) {

			if(code == hatCodes[0]) {                                   //ABS_HAT0X drives DpadLeft and DpadRight

				//The other one up, so a hat never leaves two directions down
				if(value == -1 || value == 1) {
					ControllerEvdev_setButton(controller, EControllerButton_DpadLeft - EControllerButton_Begin, value == -1);
					ControllerEvdev_setButton(controller, EControllerButton_DpadRight - EControllerButton_Begin, value == 1);
				}

				else if(value == 0) {
					ControllerEvdev_setButton(controller, EControllerButton_DpadLeft - EControllerButton_Begin, false);
					ControllerEvdev_setButton(controller, EControllerButton_DpadRight - EControllerButton_Begin, false);
				}
			}

			else if(code == hatCodes[1]) {                              //ABS_HAT0Y drives DpadUp and DpadDown

				if(value == -1 || value == 1) {
					ControllerEvdev_setButton(controller, EControllerButton_DpadUp - EControllerButton_Begin, value == -1);
					ControllerEvdev_setButton(controller, EControllerButton_DpadDown - EControllerButton_Begin, value == 1);
				}

				else if(value == 0) {
					ControllerEvdev_setButton(controller, EControllerButton_DpadUp - EControllerButton_Begin, false);
					ControllerEvdev_setButton(controller, EControllerButton_DpadDown - EControllerButton_Begin, false);
				}
			}

			for(U16 j = 0; j < EControllerAxis_Count; ++j) {

				if(absCodes[j] != code)
					continue;

				const ControllerEvdevRange *range = &state->ranges[j];

				//min == max means the pad has no such axis
				if(range->min != range->max) {

					if(j >= EControllerAxis_LeftTrigger - EControllerAxis_Begin)
						ControllerEvdev_setAxis(controller, j, ControllerEvdev_mapTrigger(range, value));
					else {
						const F32 mapped = ControllerEvdev_mapStick(range, value);
						ControllerEvdev_setAxis(controller, j, flipY[j] ? -mapped : mapped);
					}
				}

				break;
			}
		}

		//Every other type and code is ignored
	}

clean:
	return s_uccess;
}
