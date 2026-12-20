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

//test/web/page/wpage_main.c
//A page to check web windows by hand: two windows, each on its own canvas, whose colours follow the last key pressed.

#include "platforms/platform.h"
#include "platforms/window_manager.h"
#include "platforms/window.h"
#include "platforms/logx.h"
#include "types/base/error.h"
#include "types/base/string_read_helper.h"
#include "types/container/string.h"

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

//The colour of each window for a key, by KeyboardEvent.code; index.html lists the same table.

typedef struct PageKeyColour {
	const C8 *code;
	U8 rgb[2][3];
} PageKeyColour;

static const PageKeyColour Page_keyColours[] = {
	{ "KeyR", { { 255, 0, 0 }, { 0, 255, 255 } } },
	{ "KeyG", { { 0, 255, 0 }, { 255, 0, 255 } } },
	{ "KeyB", { { 0, 0, 255 }, { 255, 255, 0 } } },
	{ "KeyW", { { 255, 255, 255 }, { 0, 0, 0 } } }
};

static const U8 Page_grey[3] = { 128, 128, 128 };

typedef struct PageState {
	Window *windows[2];
	U8 rgb[2][3];
} PageState;

//The frame loop outlives main, so the manager can't live on its stack.

static WindowManager Page_manager;

static void Page_onDraw(Window *w) {

	const PageState *state = (const PageState*) w->owner->extendedData.ptr;
	const U8 *rgb = state->rgb[w == state->windows[0] ? 0 : 1];
	U8 *pixels = w->cpuVisibleBuffer.ptrNonConst;
	const U64 count = Buffer_length(w->cpuVisibleBuffer) / 4;

	for(U64 i = 0; i < count; ++i) {
		pixels[i * 4 + 0] = rgb[0];
		pixels[i * 4 + 1] = rgb[1];
		pixels[i * 4 + 2] = rgb[2];
		pixels[i * 4 + 3] = 255;
	}
}

//The web backend doesn't deliver key events to a window, so the page listens on the browser window itself.
//Only a listed key is consumed; every other key keeps its browser shortcut and turns both windows grey.

static EM_BOOL Page_onKey(int eventType, const EmscriptenKeyboardEvent *e, void *userData) {

	(void) eventType;
	PageState *state = (PageState*) userData;
	const CharString code = CharString_createRefCStrConst(e->code);
	const PageKeyColour *found = NULL;

	for(U64 i = 0; i < sizeof(Page_keyColours) / sizeof(Page_keyColours[0]) && !found; ++i)
		if(CharString_equalsCStringSensitive(&code, Page_keyColours[i].code))
			found = &Page_keyColours[i];

	for(U8 i = 0; i < 2; ++i)
		for(U8 j = 0; j < 3; ++j)
			state->rgb[i][j] = found ? found->rgb[i][j] : Page_grey[j];

	Log_debugLnx("Key %s: #canvas %u %u %u, #canvas1 %u %u %u", e->code,
		state->rgb[0][0], state->rgb[0][1], state->rgb[0][2], state->rgb[1][0], state->rgb[1][1], state->rgb[1][2]
	);

	return found ? EM_TRUE : EM_FALSE;
}

static void Page_frame(void *userData) {

	Error err = Error_none();

	if(!WindowManager_step((WindowManager*) userData, NULL, &err)) {
		Error_print(Platform_instance->alloc, &err, ELogLevel_Error, ELogOptions_NewLine);
		emscripten_cancel_main_loop();
	}
}

Platform_defineEntrypoint() {

	if(!Platform_create(Platform_argc, Platform_argv, Platform_getData(), NULL, true, NULL))    //Nothing to log with yet
		Platform_return(1);

	Bool s_uccess = true;
	Error err = Error_none();
	WindowCallbacks callbacks = (WindowCallbacks) { 0 };
	callbacks.onDraw = Page_onDraw;

	gotoIfError3(clean, WindowManager_create((WindowManagerCallbacks) { 0 }, sizeof(PageState), &Page_manager, &err));

	PageState *state = (PageState*) Page_manager.extendedData.ptrNonConst;

	for(U8 i = 0; i < 2; ++i)
		for(U8 j = 0; j < 3; ++j)
			state->rgb[i][j] = Page_grey[j];

	//The first window takes #canvas and the second #canvas1.

	for(U8 i = 0; i < 2; ++i) {

		WindowRef *ref = NULL;

		gotoIfError3(clean, WindowManager_createWindow(
			&Page_manager, EWindowType_Physical, I32x2_zero, EResolution_get(EResolution_SD),
			EResolution_get(EResolution_SD), I32x2_xx2(4096), EWindowHint_ProvideCPUBuffer,
			CharString_createRefCStrConst("OxC3 web windows"), callbacks, EWindowFormat_AutoRGBA8, 0, &ref, &err
		));

		state->windows[i] = RefPtr_data(ref, Window);
	}

	emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, state, true, Page_onKey);

	//Hands the thread back to the browser and draws once per animation frame; main doesn't return from here.

	emscripten_set_main_loop_arg(Page_frame, &Page_manager, 0, true);

clean:
	Error_print(Platform_instance->alloc, &err, ELogLevel_Error, ELogOptions_NewLine);
	WindowManager_free(&Page_manager);
	Platform_cleanup();
	Platform_return(s_uccess ? 0 : 1);
}
