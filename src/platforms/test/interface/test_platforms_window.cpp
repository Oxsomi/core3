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

//platforms/test/interface/test_platforms_window.cpp

//Web canvas rows: a physical window binds to a page canvas element and gives RGBA8.
//Each case installs a document stand-in before its manager and restores it on every exit.

#include "platforms/window.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

#if _PLATFORM_TYPE == PLATFORM_WEB

	#include <emscripten/emscripten.h>

	using namespace oxc::c;

	EM_JS(int, Test_canvasInstall, (int present), {
		const g = globalThis;
		const doc = Object.getOwnPropertyDescriptor(g, 'document');
		const image = Object.getOwnPropertyDescriptor(g, 'ImageData');
		if('__oxcTest' in g || (doc && !doc.configurable) || (image && !image.configurable)) return 0;
		const t = g.__oxcTest = { doc, image, blits: 0 };
		t.el = { width: 0, height: 0, getContext: () => ({ putImageData: () => { t.blits += 1; } }) };
		const page = { querySelector: s => present && s === '#canvas' ? t.el : null };
		const pixels = function(d, w, h) { this.data = d; this.width = w; this.height = h; };
		Object.defineProperty(g, 'document', { configurable: true, value: present < 0 ? undefined : page });
		Object.defineProperty(g, 'ImageData', { configurable: true, value: pixels });
		return 1;
	});

	EM_JS(void, Test_canvasRestore, (), {
		const g = globalThis;
		const t = g.__oxcTest;
		if(t.doc) Object.defineProperty(g, 'document', t.doc);
		else Reflect.deleteProperty(g, 'document');
		if(t.image) Object.defineProperty(g, 'ImageData', t.image);
		else Reflect.deleteProperty(g, 'ImageData');
		Reflect.deleteProperty(g, '__oxcTest');
	});

	EM_JS(int, Test_canvasGet, (int what), {
		const t = globalThis.__oxcTest;
		return what == 0 ? t.el.width : what == 1 ? t.el.height : t.blits;
	});

	enum class CanvasCase { Headless, Missing, Auto, RGBA8, RefuseCreate, RefuseResize };

	struct CanvasEvents {
		CanvasCase row;
		U32 create, resize, destroy, draw;
		Bool sawCreate, hasResources;
	};

	static CanvasEvents &Test_canvasEvents(Window *w) {
		return *(CanvasEvents*) w->owner->extendedData.ptrNonConst;
	}

	extern "C" {

		static Bool Test_canvasOnCreate(Window *w, Error *e_rr) {

			CanvasEvents &events = Test_canvasEvents(w);
			++events.create;

			if(events.row != CanvasCase::RefuseCreate)
				return true;

			*e_rr = Error_invalidParameter(42, 99, "Test_canvasOnCreate refusal");
			return false;
		}

		static Bool Test_canvasOnResize(Window *w, Error *e_rr) {

			CanvasEvents &events = Test_canvasEvents(w);
			++events.resize;
			events.sawCreate = events.create == 1;

			if(events.row != CanvasCase::RefuseResize)
				return true;

			*e_rr = Error_invalidState(43, "Test_canvasOnResize refusal");
			return false;
		}

		static void Test_canvasOnDestroy(Window *w) {
			CanvasEvents &events = Test_canvasEvents(w);
			++events.destroy;
			events.hasResources = w->devices.length == 2 && w->cpuVisibleBuffer.ptr;
		}

		static void Test_canvasOnDraw(Window *w) {
			++Test_canvasEvents(w).draw;
		}
	}

	static void Test_canvasReady(Test *t, Window *w, const CanvasEvents &events, I32x2 size) {

		Test_assert(t, "formatIsRGBA8", w->format == EWindowFormat_RGBA8);
		Test_assert(t, "windowSize", I32x2_eq2(w->size, size));
		Test_assert(t, "canvasSize", I32x2_eq2(I32x2_create2(Test_canvasGet(0), Test_canvasGet(1)), size));
		Test_assert(t, "oneCreate", events.create == 1);
		Test_assert(t, "oneResizeAfterCreate", events.resize == 1 && events.sawCreate);
		Test_assert(t, "active", w->flags & EWindowFlags_IsActive);
		Test_assert(t, "finalized", w->flags & EWindowFlags_IsFinalized);

		if(!Test_assert(t, "step", WindowManager_step(w->owner, nullptr, &t->err)))
			return;

		Test_assert(t, "oneDraw", events.draw == 1);
		Test_assert(t, "oneBlit", Test_canvasGet(2) == 1);
	}

	static void Test_canvasRefused(Test *t, const CanvasEvents &events, const Error &err) {

		const CanvasCase row = events.row;

		if(row == CanvasCase::Headless || row == CanvasCase::Missing) {
			Test_assert(t, "reason", err.genericError == (
				row == CanvasCase::Headless ? EGenericError_UnsupportedOperation : EGenericError_NotFound
			));

			Test_assert(t, "noCreate", !events.create);
			Test_assert(t, "noResize", !events.resize);
			Test_assert(t, "noDestroy", !events.destroy);
			return;
		}

		const Bool create = row == CanvasCase::RefuseCreate;
		Test_assert(t, "errorType", err.genericError == (create ? EGenericError_InvalidParameter : EGenericError_InvalidState));
		Test_assert(t, "originalError", err.errorSubId == (create ? 99U : 43U));
		Test_assert(t, "oneCreate", events.create == 1);
		Test_assert(t, "resizeCount", events.resize == (create ? 0U : 1U));
		Test_assert(t, "oneCleanup", events.destroy == 1);
		Test_assert(t, "resourcesLiveOnDestroy", events.hasResources);
	}

	static void Test_canvasWindow(Test *t, WindowManager *mgr, CanvasCase row) {

		CanvasEvents &events = *(CanvasEvents*) mgr->extendedData.ptrNonConst;
		events = {};
		events.row = row;

		WindowCallbacks callbacks{};
		callbacks.onCreate = Test_canvasOnCreate;
		callbacks.onResize = Test_canvasOnResize;
		callbacks.onDestroy = Test_canvasOnDestroy;
		callbacks.onDraw = Test_canvasOnDraw;

		const oxc::StringView title("Canvas");
		const I32x2 size = EResolution_get(EResolution_SD);
		const EWindowFormat fmt = row == CanvasCase::RGBA8 ? EWindowFormat_RGBA8 : EWindowFormat_AutoRGBA8;
		WindowRef *ref = nullptr;
		Error err = Error_none();

		const Bool created = WindowManager_createWindow(
			mgr, EWindowType_Physical, I32x2_create2(0, 0), size, size, I32x2_xx2(4096),
			EWindowHint_ProvideCPUBuffer, title.handle(), callbacks, fmt, 0, &ref, &err
		);

		auto window = oxc::RefPtr<Window>::adopt(ref);

		if(row == CanvasCase::Auto || row == CanvasCase::RGBA8) {
			if(Test_assert(t, "created", created && !err.genericError) && Test_assert(t, "window", window.valid()))
				Test_canvasReady(t, window.data(), events, size);
		}

		else {
			Test_assert(t, "refused", !created);
			Test_assert(t, "emptyResult", !window.valid());
			Test_canvasRefused(t, events, err);
		}

		window.release();
		Test_assert(t, "managerEmpty", !mgr->windows.length);
	}

	static void Test_canvasCase(Test *t, const C8 *name, CanvasCase row) {

		Test_setModule(t, name);
		const int present = row == CanvasCase::Headless ? -1 : (row == CanvasCase::Missing ? 0 : 1);

		if(!Test_assert(t, "installCanvas", Test_canvasInstall(present)))
			return;

		WindowManager mgr{};

		if(Test_assert(t, "mgrCreate", WindowManager_create({}, sizeof(CanvasEvents), &mgr, &t->err))) {
			Test_canvasWindow(t, &mgr, row);
			WindowManager_free(&mgr);
		}

		Test_canvasRestore();
	}

#endif

//The entry the bundle's suite table calls.
//The rows only mean anything on the web target, so every other platform prints why it skips and returns.

extern "C" void Test_platformsWindowCanvas(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "Window/Canvas");

	if(Platform_instance->platformType != PLATFORM_WEB) {
		Test_print(t, "The canvas rows need a web page; this platform has none");
		return;
	}

	#if _PLATFORM_TYPE == PLATFORM_WEB

		Test_canvasCase(t, "Window/CanvasHeadless", CanvasCase::Headless);
		Test_canvasCase(t, "Window/CanvasAuto", CanvasCase::Auto);
		Test_canvasCase(t, "Window/CanvasRGBA8", CanvasCase::RGBA8);
		Test_canvasCase(t, "Window/CanvasMissing", CanvasCase::Missing);
		Test_canvasCase(t, "Window/CanvasRefuseCreate", CanvasCase::RefuseCreate);
		Test_canvasCase(t, "Window/CanvasRefuseResize", CanvasCase::RefuseResize);

	#endif
}
