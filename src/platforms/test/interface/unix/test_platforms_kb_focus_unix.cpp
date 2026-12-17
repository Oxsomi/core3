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

#include "platforms/window.hpp"

#if _PLATFORM_TYPE == PLATFORM_LINUX
	#include <wayland-client.h>
	#include <linux/input-event-codes.h>
	#include <xkbcommon/xkbcommon.h>
	#include <xdg_shell_client_protocol.h>
	#include <xdg_decoration_client_protocol.h>
#endif

namespace oxc { namespace c {

	#include "types/test/test.h"

	#if _PLATFORM_TYPE == PLATFORM_LINUX
		#include "platforms/linux/lwindow_structs.h"
	#endif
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
		} first = {}, fixture = {};

		Window &a = first.window, &b = fixture.window;
		a.type = EWindowType_Physical;
		b.type = EWindowType_Physical;
		U8 countA = 0, countB = 0;
		a.extendedData = Buffer_createRef(&countA, sizeof(countA));
		b.extendedData = Buffer_createRef(&countB, sizeof(countB));
		a.callbacks.onUpdateFocus = b.callbacks.onUpdateFocus = Test_countFocus;

		//The listener only compares surface identities.

		a.nativeHandle = &a;
		b.nativeHandle = &b;
		auto *surfaceA = (wl_surface*) a.nativeHandle;
		auto *surfaceB = (wl_surface*) b.nativeHandle;

		LWindow_kbListener.enter(&a, nullptr, 1, surfaceB, nullptr);
		Test_assert(t, "foreignEnter", !(a.flags & EWindowFlags_IsFocussed));
		Test_assert(t, "foreignEnterCount", !countA);

		LWindow_kbListener.enter(&b, nullptr, 2, surfaceB, nullptr);
		Test_assert(t, "matchingEnter", (b.flags & EWindowFlags_IsFocussed));
		Test_assert(t, "matchingEnterCount", countB == 1);

		LWindow_kbListener.leave(&b, nullptr, 3, surfaceA);
		Test_assert(t, "foreignLeave", (b.flags & EWindowFlags_IsFocussed));
		Test_assert(t, "foreignLeaveCount", countB == 1);

		LWindow_kbListener.leave(&b, nullptr, 4, surfaceB);
		Test_assert(t, "matchingLeave", !(b.flags & EWindowFlags_IsFocussed));
		Test_assert(t, "matchingLeaveCount", countB == 2);

		auto *bar = (wl_surface*) &fixture.native;
		fixture.native.barSurface = bar;
		LWindow_kbListener.enter(&b, nullptr, 5, bar, nullptr);
		Test_assert(t, "barEnter", b.flags & EWindowFlags_IsFocussed);
		Test_assert(t, "barEnterCount", countB == 3);

		LWindow_kbListener.leave(&b, nullptr, 6, bar);
		Test_assert(t, "barLeave", !(b.flags & EWindowFlags_IsFocussed));
		Test_assert(t, "barLeaveCount", countB == 4);

		static const C8 keymap[] =
			"xkb_keymap {"
			" xkb_keycodes \"test\" { <LFSH> = 50; };"
			" xkb_types \"test\" { type \"ONE_LEVEL\" { modifiers = None; }; };"
			" xkb_compatibility \"test\" { interpret Shift_L { action = SetMods(modifiers=Shift); }; };"
			" xkb_symbols \"test\" { key <LFSH> { [ Shift_L ] }; modifier_map Shift { <LFSH> }; };"
			"};";

		xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES);
		xkb_keymap *map = ctx ? xkb_keymap_new_from_string(
			ctx, keymap, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS
		) : nullptr;
		xkb_state *state = map ? xkb_state_new(map) : nullptr;

		if(map)
			xkb_keymap_unref(map);

		if(ctx)
			xkb_context_unref(ctx);

		if(!Test_assert(t, "keymap", state))
			return;

		fixture.native.xkbState = state;
		LWindow_kbListener.key(&b, nullptr, 7, 0, KEY_LEFTSHIFT, WL_KEYBOARD_KEY_STATE_PRESSED);
		Test_assert(t, "unfocusedKey", !xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_DEPRESSED));

		LWindow_kbListener.enter(&b, nullptr, 8, bar, nullptr);
		LWindow_kbListener.key(&b, nullptr, 9, 0, KEY_LEFTSHIFT, WL_KEYBOARD_KEY_STATE_PRESSED);
		Test_assert(t, "focusedKey", xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_DEPRESSED) == 1);

		xkb_state_unref(state);
	}

#else

	extern "C" void Test_platformsKbFocusRows(Test *t) {
		Test_print(t, "Skipping keyboard focus without Wayland");
	}

#endif
