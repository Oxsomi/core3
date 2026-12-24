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

//platforms/test/functional/test_platforms_functional_cursor.cpp
//F23. Cursor shapes: every ECursorShape on a physical window, the operator watches the pointer.

#include "platforms/window.hpp"

namespace oxc { namespace c {
	#include "test_platforms_functional_shared.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Android and macOS have no cursor shapes and refuse every one of them.

static Bool F23_set(oxc::win::Window window, ECursorShape shape) {

	Error err = Error_none();

	#if _PLATFORM_TYPE == PLATFORM_ANDROID || _PLATFORM_TYPE == PLATFORM_OSX

		return !window.setCursorShape(shape, &err) &&
			err.genericError == EGenericError_UnsupportedOperation && err.errorSubId == 1 && err.paramId == 0;

	#else
		return window.setCursorShape(shape, &err);
	#endif
}

extern "C" void Test_functionalCursor(Test *t) {

	Test_setModule(t, "F23/CursorShapes");

	static const C8 *const names[ECursorShape_Count] = {
		"Default", "Text", "Pointer", "Wait", "Crosshair", "Move", "ResizeNS", "ResizeWE",
		"ResizeNWSE", "ResizeNESW", "Forbidden", "Help", "Hidden"
	};

	const oxc::RefPtr<Window> ref = oxc::RefPtr<Window>::adopt(createWindow(
		t, "F23: Cursor shapes, keep the pointer over the window",
		I32x2_create2(640, 400), I32x2_create2(200, 200),
		EWindowHint_ProvideCPUBuffer, EWindowFormat_AutoRGBA8
	));

	if(!ref.valid() || ref.data()->type != EWindowType_Physical) {
		Test_print(t, "Cursor shape test requires a physical window, skipped");
		return;
	}

	const oxc::win::Window window(ref.data());

	present(t, ref.data());
	pump(300 * MS);

	Test_print(t, ">>> VISUAL: keep the pointer over the window, the shape changes every second <<<");

	for(U64 i = 0; i < ECursorShape_Count; ++i) {
		Test_print(t, names[i]);
		Test_assert(t, names[i], F23_set(window, (ECursorShape) i));
		pump(1 * SECOND);
	}

	Test_assert(t, "set", F23_set(window, ECursorShape_Text));
	Test_assert(t, "sameShapeAgain", F23_set(window, ECursorShape_Text));
	Test_assert(t, "restoreDefault", F23_set(window, ECursorShape_Default));
}
