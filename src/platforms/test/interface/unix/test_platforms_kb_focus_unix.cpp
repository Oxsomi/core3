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

//platforms/test/interface/unix/test_platforms_kb_focus_unix.cpp

#include <assert.h>

#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_LINUX

	#include "platforms/linux/lwindow_structs.h"
	#include "platforms/window.h"
	#include <linux/input-event-codes.h>
	#include <xkbcommon/xkbcommon.h>

#endif

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#if _PLATFORM_TYPE == PLATFORM_LINUX

	extern "C" const struct wl_keyboard_listener LWindow_kbListener;

	static void Test_countFocus(Window *w) {
		++*w->extendedData.ptrNonConst;
	}

	extern "C" void Test_platformsKbFocusRows(Test *t) {

		Test_setModule(t, "Keyboard/Focus");

		struct {
			Window window;
			LWindow native;
		} fixture = {};

		Window a = {}, &b = fixture.window;
		b.type = EWindowType_Physical;
		U8 countA = 0, countB = 0;
		a.extendedData = Buffer_createRef(&countA, sizeof(countA));
		b.extendedData = Buffer_createRef(&countB, sizeof(countB));
		a.callbacks.onUpdateFocus = b.callbacks.onUpdateFocus = Test_countFocus;

		//The listener only compares the two surface identities.

		a.nativeHandle = &a;
		b.nativeHandle = &b;
		auto *surfaceA = (wl_surface*) a.nativeHandle;
		auto *surfaceB = (wl_surface*) b.nativeHandle;

		LWindow_kbListener.enter(&a, nullptr, 1, surfaceB, nullptr);
		Test_assert(t, "foreignEnter", !(a.flags & EWindowFlags_IsFocussed) && !countA);

		LWindow_kbListener.enter(&b, nullptr, 2, surfaceB, nullptr);
		Test_assert(t, "matchingEnter", (b.flags & EWindowFlags_IsFocussed) && countB == 1);

		LWindow_kbListener.leave(&b, nullptr, 3, surfaceA);
		Test_assert(t, "foreignLeave", (b.flags & EWindowFlags_IsFocussed) && countB == 1);

		LWindow_kbListener.leave(&b, nullptr, 4, surfaceB);
		Test_assert(t, "matchingLeave", !(b.flags & EWindowFlags_IsFocussed) && countB == 2);

		xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		xkb_keymap *map = ctx ? xkb_keymap_new_from_names(ctx, nullptr, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
		xkb_state *state = map ? xkb_state_new(map) : nullptr;

		if(map)
			xkb_keymap_unref(map);

		if(ctx)
			xkb_context_unref(ctx);

		if(!Test_assert(t, "keymap", state))
			return;

		fixture.native.xkbState = state;
		LWindow_kbListener.key(&b, nullptr, 5, 0, KEY_LEFTSHIFT, WL_KEYBOARD_KEY_STATE_PRESSED);
		Test_assert(t, "unfocusedKey", !xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_DEPRESSED));

		LWindow_kbListener.enter(&b, nullptr, 6, surfaceB, nullptr);
		LWindow_kbListener.key(&b, nullptr, 7, 0, KEY_LEFTSHIFT, WL_KEYBOARD_KEY_STATE_PRESSED);
		Test_assert(t, "focusedKey", xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_DEPRESSED) == 1);

		xkb_state_unref(state);
	}

#else

	extern "C" void Test_platformsKbFocusRows(Test *t) {
		Test_print(t, "Skipping keyboard focus without Wayland");
	}

#endif
