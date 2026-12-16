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

//platforms/test/interface/unix/test_platforms_controller_unix.cpp
//The controller rows for this platform: decoding event records, the window callbacks they drive, and the pad watch.

#include "types/container/buffer.hpp"
#include "platforms/window.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "platforms/controller.h"
	#include "platforms/input_device.h"
}}

using namespace oxc::c;

#if _PLATFORM_TYPE == PLATFORM_LINUX

	namespace oxc { namespace c {
		#include "platforms/linux/controller_evdev.h"
		#include "../../../linux/lwindow_internal.h"
	}}

	#include <linux/input.h>
	#include <sys/inotify.h>

	static InputHandle TestCtrl_ax(Controller *c, U16 axis) {
		return InputDevice_createHandle(c, axis - EControllerAxis_Begin, EInputType_Axis);
	}

	static InputHandle TestCtrl_btn(Controller *c, U16 button) {
		return InputDevice_createHandle(c, button - EControllerButton_Begin, EInputType_Button);
	}

	static void TestCtrl_range(ControllerEvdev *s, U16 axis, I32 lo, I32 hi) {
		s->ranges[axis - EControllerAxis_Begin] = ControllerEvdevRange{ lo, hi };
	}

	static void TestCtrl_stickRanges(ControllerEvdev *s) {
		TestCtrl_range(s, EControllerAxis_LeftX, -32768, 32767);
		TestCtrl_range(s, EControllerAxis_LeftY, -32768, 32767);
		TestCtrl_range(s, EControllerAxis_LeftTrigger, 0, 255);
		TestCtrl_range(s, EControllerAxis_RightTrigger, 0, 255);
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

	static Bool TestCtrl_ref(
		ControllerEvdev *st, Controller *c, const U8 *ev, U64 bytes, EGenericError gen, U32 param, U32 sub
	) {
		Error err = Error_none();
		Bool ok = !ControllerEvdev_decode(st, c, Buffer_createRefConst(ev, bytes), &err);
		return ok && err.genericError == gen && err.paramId == param && err.errorSubId == sub;
	}

	//The decoder: mapping, hats, the digital trigger fallback, a dropped interval and the refusals.
	static void TestCtrl_decoderRows(Test *t, Controller *ctl, ControllerEvdev *st) {

		const InputHandle hLx = TestCtrl_ax(ctl, EControllerAxis_LeftX);
		const InputHandle hLy = TestCtrl_ax(ctl, EControllerAxis_LeftY);
		const InputHandle hRt = TestCtrl_ax(ctl, EControllerAxis_RightTrigger);
		const InputHandle hSouth = TestCtrl_btn(ctl, EControllerButton_South);
		const InputHandle hEast = TestCtrl_btn(ctl, EControllerButton_East);
		const InputHandle hDl = TestCtrl_btn(ctl, EControllerButton_DpadLeft);
		const InputHandle hDr = TestCtrl_btn(ctl, EControllerButton_DpadRight);

		TestCtrl_stickRanges(st);

		Test_assert(t, "button", TestCtrl_one(t, st, ctl, EV_KEY, BTN_SOUTH, 1) && InputDevice_isPressed(ctl, hSouth));
		Test_assert(t, "autorepeat", TestCtrl_one(t, st, ctl, EV_KEY, BTN_SOUTH, 2) && InputDevice_isDown(ctl, hSouth));
		Test_assert(t, "release", TestCtrl_one(t, st, ctl, EV_KEY, BTN_SOUTH, 0) && InputDevice_isReleased(ctl, hSouth));

		Test_assert(t, "stickMin", TestCtrl_axVal(t, st, ctl, hLx, EV_ABS, ABS_X, -32768) == -1.f);
		Test_assert(t, "stickMax", TestCtrl_axVal(t, st, ctl, hLx, EV_ABS, ABS_X, 32767) == 1.f);
		Test_assert(t, "stickYFlip", TestCtrl_axVal(t, st, ctl, hLy, EV_ABS, ABS_Y, -32768) == 1.f);

		const InputHandle hLt = TestCtrl_ax(ctl, EControllerAxis_LeftTrigger);

		Test_assert(t, "triggerZero", TestCtrl_axVal(t, st, ctl, hLt, EV_ABS, ABS_Z, 0) == 0.f);
		Test_assert(t, "triggerMax", TestCtrl_axVal(t, st, ctl, hLt, EV_ABS, ABS_Z, 255) == 1.f);
		Test_assert(t, "triggerFiftyOne", F32_approxEq(TestCtrl_axVal(t, st, ctl, hLt, EV_ABS, ABS_Z, 51), 0.2f, 1e-6f));

		Test_assert(t, "hatLeft", TestCtrl_one(t, st, ctl, EV_ABS, ABS_HAT0X, -1) && InputDevice_isPressed(ctl, hDl));
		Test_assert(t, "hatRight", TestCtrl_one(t, st, ctl, EV_ABS, ABS_HAT0X, 1) &&
			InputDevice_isPressed(ctl, hDr) && InputDevice_isReleased(ctl, hDl)
		);

		Test_assert(t, "hatCenter", TestCtrl_one(t, st, ctl, EV_ABS, ABS_HAT0X, 0) &&
			InputDevice_isUp(ctl, hDl) && InputDevice_isReleased(ctl, hDr)
		);

		Test_assert(t, "digitalIgnoredWithRange", TestCtrl_axVal(t, st, ctl, hRt, EV_KEY, BTN_TR2, 1) == 0.f);

		TestCtrl_range(st, EControllerAxis_RightTrigger, 0, 0);
		Test_assert(t, "digitalSets", TestCtrl_axVal(t, st, ctl, hRt, EV_KEY, BTN_TR2, 1) == 1.f);

		U8 ev4[4 * 24];
		TestCtrl_event(ev4, EV_SYN, SYN_DROPPED, 0);
		TestCtrl_event(ev4 + 24, EV_KEY, BTN_SOUTH, 1);
		TestCtrl_event(ev4 + 48, EV_SYN, SYN_REPORT, 0);
		TestCtrl_event(ev4 + 72, EV_KEY, BTN_EAST, 1);

		Test_assert(t, "dropped", ControllerEvdev_decode(st, ctl, Buffer_createRefConst(ev4, sizeof(ev4)), &t->err) &&
			InputDevice_isPressed(ctl, hEast) && InputDevice_isUp(ctl, hSouth)
		);

		Test_assert(t, "refuseState", TestCtrl_ref(NULL, ctl, ev4, sizeof(ev4), EGenericError_NullPointer, 0, 0));
		Test_assert(t, "refuseController", TestCtrl_ref(st, NULL, ev4, sizeof(ev4), EGenericError_NullPointer, 1, 0));

		Controller notCreated{};
		Test_assert(t, "refuseWrongDevice",
			TestCtrl_ref(st, &notCreated, ev4, sizeof(ev4), EGenericError_InvalidParameter, 1, 0)
		);

		Test_assert(t, "refuseLength",
			TestCtrl_ref(st, ctl, ev4, sizeof(ev4) - 1, EGenericError_InvalidParameter, 2, 1)
		);

		ControllerEvdev badRange = *st;
		TestCtrl_range(&badRange, EControllerAxis_LeftX, 100, -100);
		Test_assert(t, "refuseRange",
			TestCtrl_ref(&badRange, ctl, ev4, sizeof(ev4), EGenericError_InvalidParameter, 0, 2)
		);

		Test_assert(t, "refusalsUnchanged", !InputDevice_isDown(ctl, hSouth));
	}

	//What the window callbacks of a row saw, kept on the row's own Window.
	struct TestCtrl_Seen {
		InputHandle buttonHandles[4];
		Bool buttonValues[4];
		InputHandle axisHandles[4];
		F32 axisValues[4];
		U32 buttonCalls;
		U32 axisCalls;
	};

	static void TestCtrl_seenButton(Window *w, InputDevice *dev, InputHandle handle, Bool down) {
		(void) dev;
		TestCtrl_Seen *seen = (TestCtrl_Seen *) w->nativeData;

		if(seen->buttonCalls < 4) {
			seen->buttonHandles[seen->buttonCalls] = handle;
			seen->buttonValues[seen->buttonCalls] = down;
		}

		++seen->buttonCalls;
	}

	static void TestCtrl_seenAxis(Window *w, InputDevice *dev, InputHandle handle, F32 value) {
		(void) dev;
		TestCtrl_Seen *seen = (TestCtrl_Seen *) w->nativeData;

		if(seen->axisCalls < 4) {
			seen->axisHandles[seen->axisCalls] = handle;
			seen->axisValues[seen->axisCalls] = value;
		}

		++seen->axisCalls;
	}

	struct TestCtrl_BadApply {
		const C8 *name;
		ControllerEvdev *state;
		Controller *controller;
		Window *window;
		const U8 *bytes;
		U64 length;
		EGenericError gen;
		U32 param;
		U32 sub;
	};

	static Bool TestCtrl_refApply(const TestCtrl_BadApply &row) {

		Error err = Error_none();

		Bool refused = !ControllerEvdev_apply(
			row.state, row.controller, row.window, Buffer_createRefConst(row.bytes, row.length), &err
		);

		return refused && err.genericError == row.gen && err.paramId == row.param && err.errorSubId == row.sub;
	}

	//Apply: the window callbacks a record changes, and the refusals that raise none of them.
	static void TestCtrl_applyRows(Test *t, Controller *ctl) {

		ControllerEvdev st{};
		TestCtrl_Seen seen{};
		Window w{};

		TestCtrl_stickRanges(&st);
		w.nativeData = &seen;
		w.callbacks.onDeviceButton = TestCtrl_seenButton;
		w.callbacks.onDeviceAxis = TestCtrl_seenAxis;

		U8 ev[24] = { 0 };

		Test_assert(t, "applyEmptyNullSink",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, 0), NULL) &&
			!seen.buttonCalls && !seen.axisCalls
		);

		const InputHandle hLx = TestCtrl_ax(ctl, EControllerAxis_LeftX);

		TestCtrl_event(ev, EV_ABS, ABS_X, 16384);

		Test_assert(t, "applyAxisChange",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, sizeof(ev)), &t->err) &&
			seen.axisCalls == 1 && seen.axisHandles[0] == hLx && F32_approxEq(seen.axisValues[0], 0.5f, 1e-4f)
		);

		seen.axisCalls = 0;

		Test_assert(t, "applyAxisSame",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, sizeof(ev)), &t->err) && !seen.axisCalls
		);

		seen.axisCalls = 0;
		TestCtrl_event(ev, EV_KEY, BTN_SOUTH, 1);

		Test_assert(t, "applyButtonDown",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, sizeof(ev)), &t->err) &&
			seen.buttonCalls == 1 && seen.buttonValues[0]
		);

		seen.buttonCalls = 0;
		InputDevice_markUpdate(ctl);    //the frame that turns the press above into a held button

		TestCtrl_event(ev, EV_SYN, SYN_DROPPED, 0);

		//The drop is still open when the read ends, so nothing of it is applied and the button keeps holding
		Bool ok = ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, 24), &t->err);
		ok = ok && !seen.buttonCalls && InputDevice_isDown(ctl, TestCtrl_btn(ctl, EControllerButton_South));

		TestCtrl_event(ev, EV_SYN, SYN_REPORT, 0);
		TestCtrl_event(ev + 24, EV_KEY, BTN_SOUTH, 0);

		//The report that closes the drop lets what follows it through again
		ok = ok && ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, 48), &t->err) &&
			seen.buttonCalls == 1 && !seen.buttonValues[0];

		InputDevice_markUpdate(ctl);
		ok = ok && InputDevice_isUp(ctl, TestCtrl_btn(ctl, EControllerButton_South));

		Test_assert(t, "applyDroppedSplit", ok);
	}

	//One incorrect input per row, the rest of the fixture valid.
	static void TestCtrl_applyRefusalRows(Test *t, Controller *ctl) {

		ControllerEvdev st{};
		Window w{};
		U8 ev[24] = { 0 };

		TestCtrl_stickRanges(&st);
		w.nativeData = NULL;
		w.callbacks.onDeviceButton = NULL;
		w.callbacks.onDeviceAxis = NULL;

		ControllerEvdev reversed = st;
		TestCtrl_range(&reversed, EControllerAxis_LeftY, 100, -100);

		Controller notCreated{};

		const TestCtrl_BadApply rows[] = {
			{ "applyRefuseState", NULL, ctl, &w, ev, sizeof(ev), EGenericError_NullPointer, 0, 0 },
			{ "applyRefuseController", &st, NULL, &w, ev, sizeof(ev), EGenericError_NullPointer, 1, 0 },
			{ "applyRefuseWindow", &st, ctl, NULL, ev, sizeof(ev), EGenericError_NullPointer, 2, 0 },
			{ "applyRefuseWrongDevice", &st, &notCreated, &w, ev, sizeof(ev), EGenericError_InvalidParameter, 1, 0 },
			{ "applyRefuseLength", &st, ctl, &w, ev, sizeof(ev) + 1, EGenericError_InvalidParameter, 3, 1 },
			{ "applyRefuseRange", &reversed, ctl, &w, ev, sizeof(ev), EGenericError_InvalidParameter, 0, 2 },
		};

		for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
			Test_assert(t, rows[i].name, TestCtrl_refApply(rows[i]));

		Test_assert(t, "applyRefusalsQuiet", !InputDevice_isDown(ctl, TestCtrl_btn(ctl, EControllerButton_South)));
	}

	//Press, autorepeat and release of one button inside a single read.
	static void TestCtrl_padPressReleaseSameRead(Test *t, Controller *ctl) {

		ControllerEvdev st{};
		TestCtrl_Seen seen{};
		Window w{};

		TestCtrl_stickRanges(&st);
		w.nativeData = &seen;
		w.callbacks.onDeviceButton = TestCtrl_seenButton;

		U8 ev[3 * 24];
		TestCtrl_event(ev, EV_KEY, BTN_SOUTH, 1);
		TestCtrl_event(ev + 24, EV_KEY, BTN_SOUTH, 2);
		TestCtrl_event(ev + 48, EV_KEY, BTN_SOUTH, 0);

		const InputHandle hSouth = TestCtrl_btn(ctl, EControllerButton_South);

		Bool ok = ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, sizeof(ev)), &t->err);
		ok = ok && seen.buttonCalls == 2 && seen.buttonValues[0] && !seen.buttonValues[1];
		ok = ok && seen.buttonHandles[0] == hSouth && seen.buttonHandles[1] == hSouth;
		ok = ok && InputDevice_isUp(ctl, hSouth);

		Test_assert(t, "padPressReleaseSameRead", ok);
	}

	//What the reset of focus loss runs, on a Window and Controller nothing else touches.
	static void TestCtrl_focusRows(Test *t) {

		Controller ctl{};
		TestCtrl_Seen seen{};
		Window w{};

		if(!Test_assert(t, "focusDevice", Controller_create(&ctl, t->alloc, &t->err)))
			return;

		w.nativeData = &seen;
		w.callbacks.onDeviceButton = TestCtrl_seenButton;
		w.callbacks.onDeviceAxis = TestCtrl_seenAxis;

		const InputHandle hSouth = TestCtrl_btn(&ctl, EControllerButton_South);
		const InputHandle hLx = TestCtrl_ax(&ctl, EControllerAxis_LeftX);

		InputDevice_setCurrentState(&ctl, hSouth, true);
		InputDevice_setCurrentAxis(&ctl, hLx, 0.75f);

		LWindow_resetDeviceInput(&w, &ctl);
		InputDevice_markUpdate(&ctl);    //the frame after the reset, when a released button reads up

		Test_assert(t, "focusReset", seen.buttonCalls == 1 && !seen.buttonValues[0] &&
			seen.axisCalls == 1 && seen.axisValues[0] == 0.f && InputDevice_isUp(&ctl, hSouth)
		);

		seen.buttonCalls = 0;
		seen.axisCalls = 0;

		LWindow_resetDeviceInput(&w, &ctl);
		Test_assert(t, "focusResetTwice", !seen.buttonCalls && !seen.axisCalls);

		InputDevice_free(&ctl, t->alloc);
	}

	//One inotify record with the name padded to a 4 byte boundary like the kernel writes them.
	static U64 TestCtrl_watchRecord(U8 *at, U32 mask, const C8 *name, U32 nameLen) {

		const U32 padded = (nameLen + 3u) & ~3u;

		Buffer_writeI32(Buffer_createRef(at, 16), 0, 7, NULL);
		Buffer_writeU32(Buffer_createRef(at, 16), 4, mask, NULL);
		Buffer_writeU32(Buffer_createRef(at, 16), 8, 0, NULL);
		Buffer_writeU32(Buffer_createRef(at, 16), 12, padded, NULL);
		Buffer_setAllToU8(Buffer_createRef(at + 16, padded), 0, NULL);
		Buffer_memcpy(Buffer_createRef(at + 16, nameLen), Buffer_createRef((void *) name, nameLen));

		return 16 + padded;
	}

	//What the watch records mean to the step: scan or rearm, nothing else.
	static void TestCtrl_watchRows(Test *t) {

		U8 records[64];
		U64 length = 0;
		Bool scanDue = false, rearm = false;

		length += TestCtrl_watchRecord(records + length, IN_CREATE, "js0", 3);
		length += TestCtrl_watchRecord(records + length, IN_ATTRIB, "event3", 6);

		ControllerEvdev_parseWatch(Buffer_createRefConst(records, length), &scanDue, &rearm);
		Test_assert(t, "padWatchCreateAttrib", scanDue && !rearm);

		length = TestCtrl_watchRecord(records, IN_IGNORED, "", 0);
		scanDue = false;
		rearm = false;

		ControllerEvdev_parseWatch(Buffer_createRefConst(records, length), &scanDue, &rearm);
		Test_assert(t, "padWatchLost", rearm && scanDue);

		length = TestCtrl_watchRecord(records, IN_CREATE, "js1", 3);
		Buffer_writeU32(Buffer_createRef(records, 16), 12, 40, NULL);
		scanDue = false;
		rearm = false;

		ControllerEvdev_parseWatch(Buffer_createRefConst(records, length), &scanDue, &rearm);
		Test_assert(t, "padWatchTruncated", rearm && !scanDue);
	}

	extern "C" void Test_platformsControllerPlatformRows(Test *t, Controller *ctl) {

		ControllerEvdev st{};

		TestCtrl_decoderRows(t, ctl, &st);
		TestCtrl_applyRows(t, ctl);
		TestCtrl_applyRefusalRows(t, ctl);
		TestCtrl_padPressReleaseSameRead(t, ctl);
		TestCtrl_focusRows(t);
		TestCtrl_watchRows(t);
	}

#else

	extern "C" void Test_platformsControllerPlatformRows(Test *t, Controller *ctl) {
		(void) t;
		(void) ctl;
	}

#endif
