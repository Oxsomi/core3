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
//The Controller module and its evdev byte decoder: mapping, Dpad, SYN_DROPPED and the decoder's refusals.

#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "platforms/controller.h"
	#include "platforms/input_device.h"
	#include "types/base/mathf.h"
}}

using namespace oxc::c;

static const U16 EV_SYN = 0;
static const U16 EV_KEY = 1;
static const U16 EV_ABS = 3;
static const U16 SYN_DROPPED = 3;
static const U16 SYN_REPORT = 0;
static const U16 ABS_X = 0x00;
static const U16 ABS_Y = 0x01;
static const U16 ABS_Z = 0x02;
static const U16 ABS_HAT0X = 0x10;
static const U16 BTN_SOUTH = 0x130;
static const U16 BTN_EAST = 0x131;
static const U16 BTN_TR2 = 0x139;

static InputHandle TestCtrl_ax(Controller *c, U16 axis) {
	return InputDevice_createHandle(c, axis, EInputType_Axis);
}

static InputHandle TestCtrl_btn(Controller *c, U16 button) {
	return InputDevice_createHandle(c, button - EControllerButton_Begin, EInputType_Button);
}

static void TestCtrl_range(ControllerEvdev *s, U16 axis, I32 lo, I32 hi) {
	s->ranges[axis - EControllerAxis_Begin] = ControllerEvdevRange{ lo, hi };
}

static void TestCtrl_event(U8 *at, U16 type, U16 code, I32 value) {
	Buffer_writeU16(Buffer_createRef(at, 24), 16, type, NULL);
	Buffer_writeU16(Buffer_createRef(at, 24), 18, code, NULL);
	Buffer_writeI32(Buffer_createRef(at, 24), 20, value, NULL);
}

static Bool TestCtrl_one(Test *t, ControllerEvdev *st, Controller *c, U16 type, U16 code, I32 value) {
	InputDevice_markUpdate(c);
	U8 ev[24];
	TestCtrl_event(ev, type, code, value);
	return ControllerEvdev_decode(st, c, Buffer_createRefConst(ev, sizeof(ev)), &t->err);
}

static F32 TestCtrl_axVal(Test *t, ControllerEvdev *st, Controller *c, InputHandle h, U16 type, U16 code, I32 value) {
	TestCtrl_one(t, st, c, type, code, value);
	return InputDevice_getCurrentAxis(c, h);
}

static Bool TestCtrl_ref(ControllerEvdev *st, Controller *c, const U8 *ev, U64 bytes, EGenericError gen, U32 param, U32 sub) {
	Error err = Error_none();
	Bool ok = !ControllerEvdev_decode(st, c, Buffer_createRefConst(ev, bytes), &err);
	return ok && err.genericError == gen && err.paramId == param && err.errorSubId == sub;
}

extern "C" void Test_platformsController(Test *t) {

	Test_setModule(t, "InputDevice/Controller");
	Controller ctl{};

	if(!Test_assert(t, "create", Controller_create(&ctl, t->alloc, &t->err) && ctl.type == EInputDeviceType_Controller)) {
		InputDevice_free(&ctl, t->alloc);
		return;
	}

	Test_assert(t, "counts", ctl.axes == EControllerAxis_Count && ctl.buttons == EControllerButton_Count);

	InputHandle hLx = TestCtrl_ax(&ctl, EControllerAxis_LeftX);
	InputHandle hLy = TestCtrl_ax(&ctl, EControllerAxis_LeftY);
	InputHandle hLt = TestCtrl_ax(&ctl, EControllerAxis_LeftTrigger);
	InputHandle hRt = TestCtrl_ax(&ctl, EControllerAxis_RightTrigger);
	InputHandle hSouth = TestCtrl_btn(&ctl, EControllerButton_South);
	InputHandle hEast = TestCtrl_btn(&ctl, EControllerButton_East);
	InputHandle hDl = TestCtrl_btn(&ctl, EControllerButton_DpadLeft);
	InputHandle hDr = TestCtrl_btn(&ctl, EControllerButton_DpadRight);

	ControllerEvdev st{};
	TestCtrl_range(&st, EControllerAxis_LeftX, -32768, 32767);
	TestCtrl_range(&st, EControllerAxis_LeftY, -32768, 32767);
	TestCtrl_range(&st, EControllerAxis_LeftTrigger, 0, 255);
	TestCtrl_range(&st, EControllerAxis_RightTrigger, 0, 255);

	Test_assert(t, "deadZones", InputDevice_getDeadZone(&ctl, hLx) == 0.1f && InputDevice_getDeadZone(&ctl, hLt) == 0.f);

	Test_assert(t, "button", TestCtrl_one(t, &st, &ctl, EV_KEY, BTN_SOUTH, 1) && InputDevice_isPressed(&ctl, hSouth));
	Test_assert(t, "autorepeat", TestCtrl_one(t, &st, &ctl, EV_KEY, BTN_SOUTH, 2) && InputDevice_isDown(&ctl, hSouth));
	Test_assert(t, "release", TestCtrl_one(t, &st, &ctl, EV_KEY, BTN_SOUTH, 0) && InputDevice_isReleased(&ctl, hSouth));

	Test_assert(t, "stickMin", TestCtrl_axVal(t, &st, &ctl, hLx, EV_ABS, ABS_X, -32768) == -1.f);
	Test_assert(t, "stickMax", TestCtrl_axVal(t, &st, &ctl, hLx, EV_ABS, ABS_X, 32767) == 1.f);
	Test_assert(t, "stickYFlip", TestCtrl_axVal(t, &st, &ctl, hLy, EV_ABS, ABS_Y, -32768) == 1.f);

	Test_assert(t, "triggerZero", TestCtrl_axVal(t, &st, &ctl, hLt, EV_ABS, ABS_Z, 0) == 0.f);
	Test_assert(t, "triggerMax", TestCtrl_axVal(t, &st, &ctl, hLt, EV_ABS, ABS_Z, 255) == 1.f);
	Test_assert(t, "triggerFiftyOne", F32_approxEq(TestCtrl_axVal(t, &st, &ctl, hLt, EV_ABS, ABS_Z, 51), 0.2f, 1e-6f));

	Test_assert(t, "hatLeft", TestCtrl_one(t, &st, &ctl, EV_ABS, ABS_HAT0X, -1) && InputDevice_isPressed(&ctl, hDl));
	Test_assert(t, "hatRight", TestCtrl_one(t, &st, &ctl, EV_ABS, ABS_HAT0X, 1) &&
		InputDevice_isPressed(&ctl, hDr) && InputDevice_isReleased(&ctl, hDl)
	);

	Test_assert(t, "hatCenter", TestCtrl_one(t, &st, &ctl, EV_ABS, ABS_HAT0X, 0) &&
		InputDevice_isUp(&ctl, hDl) && InputDevice_isReleased(&ctl, hDr)
	);

	Test_assert(t, "digitalIgnoredWithRange", TestCtrl_axVal(t, &st, &ctl, hRt, EV_KEY, BTN_TR2, 1) == 0.f);

	TestCtrl_range(&st, EControllerAxis_RightTrigger, 0, 0);
	Test_assert(t, "digitalSets", TestCtrl_axVal(t, &st, &ctl, hRt, EV_KEY, BTN_TR2, 1) == 1.f);

	U8 ev4[4 * 24];
	TestCtrl_event(ev4, EV_SYN, SYN_DROPPED, 0);
	TestCtrl_event(ev4 + 24, EV_KEY, BTN_SOUTH, 1);
	TestCtrl_event(ev4 + 48, EV_SYN, SYN_REPORT, 0);
	TestCtrl_event(ev4 + 72, EV_KEY, BTN_EAST, 1);

	Test_assert(t, "dropped", ControllerEvdev_decode(&st, &ctl, Buffer_createRefConst(ev4, sizeof(ev4)), &t->err) &&
		InputDevice_isPressed(&ctl, hEast) && InputDevice_isUp(&ctl, hSouth)
	);

	Test_assert(t, "refuseState", TestCtrl_ref(NULL, &ctl, ev4, sizeof(ev4), EGenericError_NullPointer, 0, 0));
	Test_assert(t, "refuseController", TestCtrl_ref(&st, NULL, ev4, sizeof(ev4), EGenericError_NullPointer, 1, 0));

	Controller notCreated{};
	Test_assert(t, "refuseWrongDevice", TestCtrl_ref(&st, &notCreated, ev4, sizeof(ev4), EGenericError_InvalidParameter, 1, 0));
	Test_assert(t, "refuseLength", TestCtrl_ref(&st, &ctl, ev4, sizeof(ev4) - 1, EGenericError_InvalidParameter, 2, 1));

	ControllerEvdev badRange = st;
	TestCtrl_range(&badRange, EControllerAxis_LeftX, 100, -100);
	Test_assert(t, "refuseRange", TestCtrl_ref(&badRange, &ctl, ev4, sizeof(ev4), EGenericError_InvalidParameter, 0, 2));

	Test_assert(t, "refusalsUnchanged", !InputDevice_isDown(&ctl, hSouth));

	InputDevice_free(&ctl, t->alloc);
}
