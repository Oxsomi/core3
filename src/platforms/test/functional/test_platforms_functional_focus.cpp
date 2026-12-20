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

//platforms/test/functional/test_platforms_functional_focus.cpp

#include "platforms/window.hpp"

namespace oxc { namespace c {
	#include "platforms/window_manager.h"
	#include "types/base/thread.h"
	#include "test_platforms_functional_shared.h"
	#include "platforms/input_device.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

// -- F20. Keyboard focus between two windows (interactive) -------------------
//
//Opens two windows. The operator clicks (or alt-tabs) between them and presses keys; every key goes to the focused
// window only, so each window reports just the keys it received. Passes once both windows got a key.

struct F20State {
	Window *windows[2];
	U32 keys[2];
	Test *t;
};

static F20State f20;

static void onFocusKey(Window *w, InputDevice *dev, InputHandle h, Bool down) {

	if(dev->type != EInputDeviceType_Keyboard || !down)
		return;

	const U32 i = w == f20.windows[1];
	++f20.keys[i];

	C8 msg[64] = { 0 };
	const C8 *prefix = i ? "Window B received: " : "Window A received: ";

	U32 len = 0;

	while(prefix[len]) {
		msg[len] = prefix[len];
		++len;
	}

	const CharString name = InputDevice_getName(dev, h);

	for(U64 j = 0; j < CharString_length(name) && len < sizeof(msg) - 1; ++j)
		msg[len++] = name.ptr[j];

	Test_print(f20.t, msg);
}

extern "C" void Test_functionalFocus(Test *t) {

	Test_setModule(t, "F20/FocusTwoWindows");

	f20 = F20State{}; f20.t = t;

	WindowCallbacks wcbs = WindowCallbacks{};
	wcbs.onDeviceButton = onFocusKey;

	WindowRef *wRefs[2] = { 0 };
	Ns waited = 0;

	wRefs[0] = createWindowCallback(
		t, "F20 A: press keys here, then switch to B", I32x2_create2(100, 700), I32x2_create2(480, 120),
		EWindowHint_ProvideCPUBuffer, EWindowFormat_AutoRGBA8, wcbs
	);

	wRefs[1] = createWindowCallback(
		t, "F20 B: press keys here, then switch to A", I32x2_create2(700, 700), I32x2_create2(480, 120),
		EWindowHint_ProvideCPUBuffer, EWindowFormat_AutoRGBA8, wcbs
	);

	if(!Test_assert(t, "windowsCreated", wRefs[0] && wRefs[1]))
		goto clean;

	f20.windows[0] = RefPtr_data(wRefs[0], Window);
	f20.windows[1] = RefPtr_data(wRefs[1], Window);

	if(f20.windows[0]->type != EWindowType_Physical || f20.windows[1]->type != EWindowType_Physical) {
		Test_print(t, "Focus between windows requires physical windows, skipped");
		goto clean;
	}

	present(t, f20.windows[0]);
	present(t, f20.windows[1]);
	pump(300 * MS);

	Test_print(t, ">>> INTERACTIVE: Press keys in window A, switch to window B and press keys there (20s timeout) <<<");

	waited = 0;

	while((!f20.keys[0] || !f20.keys[1]) && waited < 20 * SECOND) {

		WindowManager_step(&windowManager, NULL, NULL);

		if(windowManager.windows.length < 2)
			break;

		Thread_sleep(16 * MS);
		waited += 16 * MS;
	}

	if(!f20.keys[0] || !f20.keys[1])
		Test_print(t, "WARN: not every window received a key within the timeout");

	Test_assert(t, "operatorWindowA", f20.keys[0]);
	Test_assert(t, "operatorWindowB", f20.keys[1]);

clean:
	f20 = F20State{};
	RefPtr_dec(&wRefs[1]);
	RefPtr_dec(&wRefs[0]);
}

