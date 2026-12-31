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

//platforms/test/interface/linux/test_platforms_keyboard_linux.cpp

#include "types/container/string.hpp"
#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#include <xkbcommon/xkbcommon.h>
#include "platforms/linux/lwindow_structs.h"

namespace oxc { namespace c {
	#include "platforms/input_device.h"
	#include "platforms/keyboard.h"
}}

//XKB keycodes are the Linux scan codes for A and F1 plus eight.
//Older xkbcommon versions refuse a keymap without a compatibility section.
static const C8 testKeymap[] =
	"xkb_keymap {"
	" xkb_keycodes \"test\" { <AC01> = 38; <FK01> = 67; };"
	" xkb_types \"test\" { type \"ONE_LEVEL\" { modifiers = None; }; };"
	" xkb_compatibility \"test\" { };"
	" xkb_symbols \"test\" { key <AC01> { [ a ] }; key <FK01> { [ F1 ] }; };"
	"};";

extern "C" void Test_platformKeyboardPlatformRows(Test *t) {

	using namespace oxc;

	Test_setModule(t, "Keyboard/Remap");

	Keyboard kb = {};
	LWindow owner = {}, empty = {};
	xkb_keymap *keymap = nullptr;

	if(!Test_assert(t, "create", Keyboard_create(&kb, t->alloc, &t->err)))
		return;

	xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);

	if(!Test_assert(t, "xkbContext", context != nullptr))
		goto clean;

	keymap = xkb_keymap_new_from_string(context, testKeymap, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);

	if(!Test_assert(t, "xkbKeymap", keymap != nullptr))
		goto clean;

	owner.xkbState = xkb_state_new(keymap);

	if(!Test_assert(t, "xkbState", owner.xkbState != nullptr))
		goto clean;

	{
		const struct {
			const C8 *name;
			const LWindow *window;
			EKey key;
			const C8 *label;
			EGenericError expected;
		} rows[] = {
			{ "placeholderName",   &owner,  EKey_F1,    "EKey_F1", EGenericError_None },
			{ "mappedLetter",      &owner,  EKey_A,     "a",       EGenericError_None },
			{ "outOfRangeRefused", &owner,  EKey_Count, nullptr,   EGenericError_OutOfBounds },
			{ "noOwnerRefused",    nullptr, EKey_F1,    nullptr,   EGenericError_InvalidOperation },
			{ "noXkbStateRefused", &empty,  EKey_F1,    nullptr,   EGenericError_InvalidOperation }
		};

		for(const auto &row : rows) {

			kb.dataExt = Buffer_createRefConst(row.window, sizeof(LWindow));

			String result(*t->alloc);
			auto err = oxc::Error::none();
			const Bool ok = Keyboard_remap(&kb, row.key, t->alloc, &result.handle(), &err);

			if(row.label)
				Test_assert(t, row.name, ok && result == StringView(row.label) && result.capacity() > result.length() &&
					!result.data()[result.length()]
				);

			else Test_assert(t, row.name, !ok && err.genericError == row.expected && !err.paramId && !err.errorSubId);
		}

		String nullOut(*t->alloc);
		auto nullErr = oxc::Error::none();
		Test_assert(
			t, "nullKeyboardRefused",
			!Keyboard_remap(nullptr, EKey_A, t->alloc, &nullOut.handle(), &nullErr) &&
			nullErr.genericError == EGenericError_NullPointer && !nullErr.paramId
		);

		nullErr = oxc::Error::none();
		Test_assert(
			t, "nullResultRefused",
			!Keyboard_remap(&kb, EKey_A, t->alloc, nullptr, &nullErr) &&
			nullErr.genericError == EGenericError_NullPointer && nullErr.paramId == 3
		);
	}

clean:
	if(owner.xkbState)
		xkb_state_unref(owner.xkbState);

	if(keymap)
		xkb_keymap_unref(keymap);

	if(context)
		xkb_context_unref(context);

	InputDevice_free(&kb, t->alloc);
}
