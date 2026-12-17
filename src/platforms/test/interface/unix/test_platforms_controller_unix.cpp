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

#include "types/base/bool_arg.hpp"
#include "types/base/platform_types.h"

#include "platforms/controller.h"
#include "platforms/input_device.h"
#include "types/test/test.h"

#if _PLATFORM_TYPE == PLATFORM_LINUX

	#include "platforms/keyboard.h"
	#include "platforms/linux/controller_evdev.h"
	#include "platforms/window.h"
	#include "platforms/window_manager.h"
	#include "types/base/mathf.h"
	#include "../../../linux/lwindow_internal.h"

	#include <errno.h>
	#include <fcntl.h>
	#include <initializer_list>
	#include <stdlib.h>
	#include <sys/socket.h>
	#include <sys/stat.h>
	#include <sys/wait.h>
	#include <unistd.h>
	#include <linux/input.h>
	#include <sys/inotify.h>
	#include <xkbcommon/xkbcommon.h>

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
	static void TestCtrl_applyRows(Test *t) {

		Controller device{};

		if(!Test_assert(t, "applyDevice", Controller_create(&device, t->alloc, &t->err)))
			return;

		Controller *ctl = &device;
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

		U8 pair[48]{};
		TestCtrl_event(pair, EV_SYN, SYN_REPORT, 0);
		TestCtrl_event(pair + 24, EV_KEY, BTN_SOUTH, 0);

		ok = ok && ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(pair, sizeof(pair)), &t->err);
		Test_assert(t, "applyDroppedSplit", ok && st.resnapshot && !seen.buttonCalls &&
			InputDevice_isDown(ctl, TestCtrl_btn(ctl, EControllerButton_South))
		);

		Test_assert(t, "applyDrainPending",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(pair + 24, 24), &t->err) &&
			st.resnapshot && !seen.buttonCalls && InputDevice_isDown(ctl, TestCtrl_btn(ctl, EControllerButton_South))
		);

		ControllerEvdevSnapshot sample{};
		sample.axes[EControllerAxis_LeftX - EControllerAxis_Begin] = 16384;
		ControllerEvdev_applySnapshot(&st, ctl, &w, &sample);

		Test_assert(t, "snapshotReleasedButton", !st.resnapshot && !st.dropping && seen.buttonCalls == 1 &&
			!seen.buttonValues[0] && !InputDevice_getCurrentState(ctl, TestCtrl_btn(ctl, EControllerButton_South))
		);

		const InputHandle trigger = TestCtrl_ax(ctl, EControllerAxis_LeftTrigger);
		TestCtrl_range(&st, EControllerAxis_LeftTrigger, 0, 0);
		InputDevice_setCurrentAxis(ctl, trigger, 1.f);
		seen = {};
		st.resnapshot = true;
		ControllerEvdev_applySnapshot(&st, ctl, &w, &sample);

		Test_assert(t, "snapshotReleasedTrigger", !InputDevice_getCurrentAxis(ctl, trigger) && !seen.buttonCalls &&
			seen.axisCalls == 1 && seen.axisHandles[0] == trigger && !seen.axisValues[0]
		);

		st.hasHat[0] = true;
		sample.hats[0] = -1;
		ControllerEvdev_applySnapshot(&st, ctl, &w, &sample);
		seen = {};
		sample.hats[0] = 0;
		sample.buttons[EControllerButton_DpadLeft - EControllerButton_Begin] = true;
		ControllerEvdev_applySnapshot(&st, ctl, &w, &sample);

		const InputHandle left = TestCtrl_btn(ctl, EControllerButton_DpadLeft);
		Test_assert(t, "snapshotDpadSource", InputDevice_getCurrentState(ctl, left) && !seen.buttonCalls);

		TestCtrl_event(ev, EV_KEY, BTN_DPAD_LEFT, 0);
		Test_assert(t, "snapshotDpadRelease",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev, sizeof(ev)), &t->err) &&
			!InputDevice_getCurrentState(ctl, left) && seen.buttonCalls == 1 && !seen.buttonValues[0]
		);

		InputDevice_free(ctl, t->alloc);
	}

	static void TestCtrl_applyRefusalRows(Test *t) {

		ControllerEvdev st{}, reversed{};
		Controller device{}, notCreated{};
		Controller *ctl = &device;
		TestCtrl_Seen seen{};
		Window w{};
		U8 ev[24]{};
		U8 extra[25]{};

		TestCtrl_event(ev, EV_KEY, BTN_SOUTH, 1);
		TestCtrl_event(extra, EV_KEY, BTN_SOUTH, 1);
		w.nativeData = &seen;
		w.callbacks.onDeviceButton = TestCtrl_seenButton;
		w.callbacks.onDeviceAxis = TestCtrl_seenAxis;

		const TestCtrl_BadApply rows[] = {
			{ "applyRefuseState", NULL, ctl, &w, ev, sizeof(ev), EGenericError_NullPointer, 0, 0 },
			{ "applyRefuseController", &st, NULL, &w, ev, sizeof(ev), EGenericError_NullPointer, 1, 0 },
			{ "applyRefuseWindow", &st, ctl, NULL, ev, sizeof(ev), EGenericError_NullPointer, 2, 0 },
			{ "applyRefuseWrongDevice", &st, &notCreated, &w, ev, sizeof(ev), EGenericError_InvalidParameter, 1, 0 },
			{ "applyRefuseLength", &st, ctl, &w, extra, sizeof(extra), EGenericError_InvalidParameter, 3, 1 },
			{ "applyRefuseRange", &reversed, ctl, &w, ev, sizeof(ev), EGenericError_InvalidParameter, 0, 2 },
		};

		Bool quiet = true;

		for(const auto &row : rows) {

			if(!Test_assert(t, "refusalDevice", Controller_create(ctl, t->alloc, &t->err)))
				return;

			seen = {};
			st = {};
			TestCtrl_stickRanges(&st);
			reversed = st;
			TestCtrl_range(&reversed, EControllerAxis_LeftY, 100, -100);

			const ControllerEvdev *state = row.state ? row.state : &st;
			const ControllerEvdev before = *state;
			const Bool refused = TestCtrl_refApply(row);
			const Bool unchanged = !seen.buttonCalls && !seen.axisCalls && Buffer_isZero(ctl->states) &&
				Buffer_eq(Buffer_createRefConst(&before, sizeof(before)), Buffer_createRefConst(state, sizeof(*state)));

			Test_assert(t, row.name, refused && unchanged);
			quiet &= unchanged;
			InputDevice_free(ctl, t->alloc);
		}

		Test_assert(t, "applyRefusalsQuiet", quiet);
	}

	//Press, autorepeat and release of one button inside a single read.
	static void TestCtrl_padPressReleaseSameRead(Test *t) {

		Controller device{};

		if(!Test_assert(t, "sameReadDevice", Controller_create(&device, t->alloc, &t->err)))
			return;

		Controller *ctl = &device;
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

		seen = {};
		Test_assert(t, "ignoreStandaloneRepeat",
			ControllerEvdev_apply(&st, ctl, &w, Buffer_createRefConst(ev + 24, 24), &t->err) &&
			!seen.buttonCalls && InputDevice_isUp(ctl, hSouth)
		);

		InputDevice_free(ctl, t->alloc);
	}

	static void TestCtrl_moveRows(Test *t) {

		struct Move {
			Controller moved;
			U32 calls;
			Bool current;
		} move{};

		Controller device{};

		if(!Test_assert(t, "moveDevice", Controller_create(&device, t->alloc, &t->err)))
			return;

		Window w{};
		w.devices.ptrNonConst = &device;
		w.devices.length = 1;
		w.nativeData = &move;

		w.callbacks.onDeviceButton = [](Window *window, InputDevice *item, InputHandle, Bool) {

			auto *context = (Move*) window->nativeData;

			++context->calls;

			if(context->calls == 1) {
				context->moved = *item;
				window->devices.ptrNonConst = &context->moved;
			}

			else context->current = item == &window->devices.ptr[0];
		};

		U8 pair[48]{};
		ControllerEvdev state{};
		TestCtrl_event(pair, EV_KEY, BTN_SOUTH, 1);
		TestCtrl_event(pair + 24, EV_KEY, BTN_SOUTH, 0);

		Test_assert(t, "reacquireAfterDeviceListMove",
			ControllerEvdev_apply(&state, &device, &w, Buffer_createRefConst(pair, sizeof(pair)), &t->err) &&
			move.calls == 2 && move.current
		);

		move.calls = 0;
		move.current = false;
		w.devices.ptrNonConst = &device;
		InputDevice_setCurrentState(&device, TestCtrl_btn(&device, EControllerButton_South), true);
		InputDevice_setCurrentState(&device, TestCtrl_btn(&device, EControllerButton_East), true);
		LWindow_resetDeviceInput(&w, &device);
		Test_assert(t, "resetAfterDeviceListMove", move.calls == 2 && move.current);

		move.calls = 0;
		w.devices.ptrNonConst = &device;

		w.callbacks.onDeviceButton = [](Window *window, InputDevice*, InputHandle, Bool) {
			++((Move*) window->nativeData)->calls;
			window->devices.length = 0;
		};

		Test_assert(t, "stopAfterDeviceRemoval",
			ControllerEvdev_apply(&state, &device, &w, Buffer_createRefConst(pair, sizeof(pair)), &t->err) &&
			move.calls == 1
		);

		InputDevice_free(&device, t->alloc);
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

	static void TestCtrl_twoWindows(Test *t) {

		struct Physical {
			Window window;
			LWindow ext;
			Keyboard keyboard;
			U32 buttons, chars;
		} a{}, b{};

		static_assert(offsetof(Physical, ext) == sizeof(Window));

		const C8 keys[] =
			"xkb_keymap { xkb_keycodes { minimum = 8; maximum = 255; <AC01> = 38; };"
			"xkb_types { type \"ONE_LEVEL\" { modifiers = None; map[None] = Level1; }; };"
			"xkb_compatibility{}; xkb_symbols { key <AC01> { [ a ] }; }; };";

		auto *context = xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES);
		auto *map = context ? xkb_keymap_new_from_string(
			context, keys, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS
		) : nullptr;

		for(auto *p : { &a, &b }) {

			p->window.type = EWindowType_Physical;
			p->window.nativeHandle = p;
			p->window.nativeData = p;
			p->ext.padWatchFd = -1;
			p->ext.xkbState = map ? xkb_state_new(map) : nullptr;

			if(!Test_assert(t, "seatKeyboard", p->ext.xkbState && Keyboard_create(&p->keyboard, t->alloc, &t->err)))
				break;

			p->window.devices.ptrNonConst = &p->keyboard;
			p->window.devices.length = 1;

			p->window.callbacks.onDeviceButton = [](Window *w, InputDevice*, InputHandle, Bool) {
				++((Physical*) w->nativeData)->buttons;
			};

			p->window.callbacks.onTypeChar = [](Window *w, CharString) {
				++((Physical*) w->nativeData)->chars;
			};
		}

		if(b.window.devices.length) {

			auto *surface = (wl_surface*) a.window.nativeHandle;

			for(auto *p : { &a, &b }) {
				LWindow_kbListener.enter(&p->window, nullptr, 0, surface, nullptr);
				LWindow_kbListener.key(&p->window, nullptr, 0, 0, KEY_A, WL_KEYBOARD_KEY_STATE_PRESSED);
			}

			Test_assert(t, "seatFocused", a.buttons == 1 && a.chars == 1 && a.ext.padScanDue);
			Test_assert(t, "seatBackground", !b.buttons && !b.chars && !b.ext.padScanDue && Buffer_isZero(b.keyboard.states));

			LWindow_kbListener.leave(&b.window, nullptr, 0, surface);
			LWindow_kbListener.leave(&a.window, nullptr, 0, surface);
			Test_assert(t, "seatLeave", a.buttons == 2 && !b.buttons && !a.ext.padScanDue && !Window_isFocussed(&a.window));
		}

		for(auto *p : { &a, &b }) {
			InputDevice_free(&p->keyboard, t->alloc);
			xkb_state_unref(p->ext.xkbState);
		}

		xkb_keymap_unref(map);
		xkb_context_unref(context);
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

	//The socket carries real records. The query supplies the kernel's state only once the socket has drained.
	static I32 TestCtrl_query(I32 fd, U64 request, void *result) {

		U8 byte = 0;

		if(recv(fd, &byte, 1, MSG_PEEK) >= 0 || errno != EAGAIN)
			return -1;

		if(request == EVIOCGKEY((KEY_CNT + 7) / 8))
			return 0;

		if(request != EVIOCGABS(ABS_X))
			return -1;

		*(input_absinfo*) result = input_absinfo{ .value = 100, .minimum = -100, .maximum = 100 };
		return 0;
	}

	static I32 TestCtrl_denied(I32, const C8*) {
		errno = EACCES;
		return -1;
	}

	static void TestCtrl_live(Test *t, const C8 *directory, I32 input, I32 output) {

		Controller pad{};

		if(!Test_assert(t, "readerController", Controller_create(&pad, t->alloc, &t->err))) {
			close(input);
			return;
		}

		Window w{};
		w.devices.ptrNonConst = &pad;
		w.devices.length = 1;

		const ControllerEvdevReader reader = { directory, TestCtrl_denied, TestCtrl_query };
		LWindow ext{ .padReader = &reader, .padWatchFd = -1, .padRetrySteps = 120 };

		auto &slot = ext.padSlots[0];
		slot = ControllerEvdevSlot{ .live = true, .fd = input, .stateId = (U64) pad.states.ptr };
		TestCtrl_range(&slot.state, EControllerAxis_LeftX, -100, 100);

		const InputHandle south = TestCtrl_btn(&pad, EControllerButton_South);
		const InputHandle x = TestCtrl_ax(&pad, EControllerAxis_LeftX);

		auto sendEvent = [output](U16 type, U16 code, I32 value) {
			U8 bytes[24] = {};
			TestCtrl_event(bytes, type, code, value);
			return send(output, bytes, sizeof(bytes), MSG_NOSIGNAL) == (ssize_t) sizeof(bytes);
		};

		auto step = [&]() {
			if(slot.live)
				InputDevice_markUpdate(&pad);
			ControllerEvdev_service(&w, &ext);
		};

		if(Test_assert(t, "readerPress", sendEvent(EV_KEY, BTN_SOUTH, 1))) {
			step();
			Test_assert(t, "readDuringBackoff", ext.padRetrySteps == 119 && InputDevice_isPressed(&pad, south));
		}

		if(Test_assert(t, "readerRelease", sendEvent(EV_KEY, BTN_SOUTH, 0))) {
			step();
			Test_assert(t, "readNextStep", ext.padRetrySteps == 118 && InputDevice_isReleased(&pad, south));
		}

		//A report followed by enough stale packets to outlast one step's read budget.
		const auto drop = [&]() { return sendEvent(EV_SYN, SYN_DROPPED, 0) && sendEvent(EV_SYN, SYN_REPORT, 0); };

		if(Test_assert(t, "readerDrop", drop() && sendEvent(EV_KEY, BTN_SOUTH, 1) &&
			sendEvent(EV_ABS, ABS_X, -100) && sendEvent(EV_KEY, BTN_SOUTH, 1)
		)) {
			step();
			Test_assert(t, "waitForDrain", slot.live && slot.state.resnapshot && !InputDevice_getCurrentState(&pad, south));
			step();
			Test_assert(t, "snapshotAfterDrain", slot.live && !slot.state.resnapshot);
			Test_assert(t, "restoredAxis", InputDevice_getCurrentAxis(&pad, x) == 1.f);
			Test_assert(t, "stalePressDiscarded", !InputDevice_getCurrentState(&pad, south));
		}

		ext.padScanDue = true;
		step();
		Test_assert(t, "quietWithLivePad", !ext.padScanDue && !ext.padAccessWarned);

		TestCtrl_range(&slot.state, EControllerAxis_LeftY, -100, 100);

		if(Test_assert(t, "readerDropAgain", drop())) {
			step();
			Test_assert(t, "supportedAxisFailed", !slot.live && slot.fd == -1 && pad.type == EInputDeviceType_Undefined);
			Test_assert(t, "deniedWithoutPad", ext.padAccessWarned);
		}

		ControllerEvdev_detach(&w, &ext);
	}

	extern "C" Bool WindowManager_createWindowPhysical(Window *w, Error *e_rr);

	//Use a child so replacing descriptor zero cannot affect the runner or another suite.
	static void TestCtrl_failedCreate(Test *t, I32 input) {

		enum { CreateRefused = 1, ZeroKept = 2, AllClosed = 4, ZeroReleased = 8 };

		const pid_t child = fork();

		if(!Test_assert(t, "readerChild", child >= 0))
			return;

		if(!child) {

			struct Physical {
				Window window;
				LWindow ext;
			} p{};

			static_assert(offsetof(Physical, ext) == sizeof(Window));

			LWindowManager native{};
			WindowManager owner{};
			Error err = Error_none();

			owner.platformData = Buffer_createRef(&native, sizeof(native));
			p.window.owner = &owner;
			p.window.type = EWindowType_Physical;

			if(dup2(input, 0) < 0)
				_exit(0);

			if(WindowManager_createWindowPhysical(&p.window, &err) || err.genericError != EGenericError_InvalidState)
				_exit(0);

			U8 checks = CreateRefused;

			if(fcntl(0, F_GETFD) >= 0)
				checks |= ZeroKept;

			Bool closed = p.ext.fileDescriptor == -1 && p.ext.padWatchFd == -1;

			for(const auto &slot : p.ext.padSlots)
				closed &= !slot.live && slot.fd == -1;

			if(closed)
				checks |= AllClosed;

			p.ext.padSlots[0].live = true;
			p.ext.padSlots[0].fd = 0;
			ControllerEvdev_closeFds(&p.ext);

			if(fcntl(0, F_GETFD) < 0 && errno == EBADF)
				checks |= ZeroReleased;

			_exit(checks);
		}

		I32 status = 0;
		pid_t waited;

		do {
			waited = waitpid(child, &status, 0);
		} while(waited < 0 && errno == EINTR);

		if(!Test_assert(t, "readerChildExit", waited == child && WIFEXITED(status)))
			return;

		const I32 code = WEXITSTATUS(status);

		if(!Test_assert(t, "noCompositor", code & CreateRefused))
			return;

		Test_assert(t, "preserveDescriptorZero", code & ZeroKept);
		Test_assert(t, "closedAfterFailure", code & AllClosed);
		Test_assert(t, "closeOwnedZero", code & ZeroReleased);
	}

	static void TestCtrl_readerRows(Test *t) {

		C8 directory[] = "pad-reader-XXXXXX";

		if(!Test_assert(t, "readerDirectory", mkdtemp(directory) != nullptr))
			return;

		struct ReaderDirectory {

			Test *test;
			const C8 *path;
			I32 dir;
			Bool nodeCreated;

			~ReaderDirectory() {

				if(nodeCreated)
					Test_assert(test, "readerNodeRemoved", !unlinkat(dir, "event0", AT_REMOVEDIR));

				if(dir >= 0)
					close(dir);

				Test_assert(test, "readerDirectoryRemoved", !rmdir(path));
			}

		} cleanup{ t, directory, open(directory, O_DIRECTORY | O_RDONLY | O_CLOEXEC), false };

		if(!Test_assert(t, "readerOpen", cleanup.dir >= 0))
			return;

		cleanup.nodeCreated = !mkdirat(cleanup.dir, "event0", 0700);

		if(!Test_assert(t, "readerNode", cleanup.nodeCreated))
			return;

		I32 pair[2];
		const I32 flags = SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC;

		if(!Test_assert(t, "readerSocket", !socketpair(AF_UNIX, flags, 0, pair)))
			return;

		TestCtrl_failedCreate(t, pair[0]);
		TestCtrl_live(t, directory, pair[0], pair[1]);
		close(pair[1]);
	}

	extern "C" void Test_platformsControllerPlatformRows(Test *t, Controller *ctl) {

		ControllerEvdev st{};

		TestCtrl_decoderRows(t, ctl, &st);
		TestCtrl_applyRows(t);
		TestCtrl_applyRefusalRows(t);
		TestCtrl_padPressReleaseSameRead(t);
		TestCtrl_moveRows(t);
		TestCtrl_focusRows(t);
		TestCtrl_twoWindows(t);
		TestCtrl_watchRows(t);
		TestCtrl_readerRows(t);
	}

#else

	extern "C" void Test_platformsControllerPlatformRows(Test *t, Controller *ctl) {
		(void) t;
		(void) ctl;
	}

#endif
