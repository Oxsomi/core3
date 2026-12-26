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

//platforms/test/functional/test_platforms_functional_drop.c
//F22. File drop: an injected WM_DROPFILES (Windows only) and a real drag by the operator.

#include "test_platforms_functional_shared.h"
#include "platforms/window_manager.h"
#include "platforms/file.h"
#include "platforms/platform.h"
#include "types/test/test.h"
#include "types/base/thread.h"

#if _PLATFORM_TYPE == PLATFORM_WINDOWS
	#define WIN32_LEAN_AND_MEAN
	#define NOMINMAX
	#include <Windows.h>
	#include <shellapi.h>
	#include <shlobj.h>
#endif

//What the drop callback counts; it lives in the window's extendedData, so no mutable static.

typedef struct F22Drop {
	U64 drops;        //onDropFiles invocations
	U64 files;        //paths the callback was handed
	U64 opened;       //Window_openDroppedFile successes
	U64 readBytes;    //bytes read through the handles it gave back
	U64 pathRefused;  //File_open refusals on the same paths
} F22Drop;

static void F22_onDropFiles(Window *w, ListCharString paths) {

	F22Drop *d = (F22Drop*) w->extendedData.ptrNonConst;

	++d->drops;
	d->files += paths.length;

	for(U64 i = 0; i < paths.length; ++i) {

		Error err = Error_none();
		FileHandleRef *handle = NULL;

		if(Window_openDroppedFile(w, i, 1 * SECOND, &handle, &err)) {

			++d->opened;

			Buffer buf = Buffer_createNull();

			if(FileHandleRef_read(handle, 0, 32, &buf, &err))
				d->readBytes += Buffer_length(buf);

			Buffer_free(&buf, Platform_instance->alloc);
			RefPtr_dec(&handle);
		}

		//File_open keeps refusing paths outside the working directory; the drop is the only way in.

		FileHandleRef *plain = NULL;
		err = Error_none();

		if(!File_open(&paths.ptr[i], 1 * SECOND, EFileOpenType_Read, false, NULL, &plain, &err))
			++d->pathRefused;

		else RefPtr_dec(&plain);
	}
}

#if _PLATFORM_TYPE == PLATFORM_WINDOWS

	//Posts a WM_DROPFILES with one path to the window and pumps until the callback ran; the window proc's
	// DragFinish frees the block.
	static void F22_injectDrop(Test *t, Window *w, const wchar_t *path, U64 pathChars) {

		F22Drop *d = (F22Drop*) w->extendedData.ptrNonConst;
		const U64 size = sizeof(DROPFILES) + (pathChars + 2) * sizeof(wchar_t);

		DROPFILES *block = (DROPFILES*) GlobalAlloc(GHND, size);

		if(!block) {
			Test_print(t, "WARN: GlobalAlloc for the DROPFILES block failed, injected drop skipped");
			return;
		}

		block->pFiles = sizeof(DROPFILES);
		block->fWide = TRUE;

		wchar_t *files = (wchar_t*) ((C8*) block + sizeof(DROPFILES));

		for(U64 i = 0; i <= pathChars; ++i)
			files[i] = path[i];

		PostMessageW((HWND) w->nativeHandle, WM_DROPFILES, (WPARAM) block, 0);

		Ns waited = 0;

		while(!d->drops && waited < 2 * SECOND) {

			WindowManager_step(&windowManager, NULL, NULL);

			if(!windowManager.windows.length)
				break;

			Thread_sleep(16 * MS);
			waited += 16 * MS;
		}

		Test_assert(t, "injectedDrop", d->drops == 1);
		Test_assert(t, "injectedOpened", d->opened == 1);
		Test_assert(t, "injectedRead", d->readBytes == 5);
		Test_assert(t, "injectedPathRefused", d->pathRefused == 1);

		//Outside the callback the drop is gone: index 0 is out of bounds, paramId 1.

		FileHandleRef *after = NULL;
		Error err = Error_none();

		const Bool refused = !Window_openDroppedFile(w, 0, 1 * SECOND, &after, &err);
		Test_assert(t, "injectedRefusedAfter", refused);

		const Bool injectedRefusedAfterError =
			err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && err.errorSubId == 0;
		Test_assert(t, "injectedRefusedAfterError", injectedRefusedAfterError);
	}

#endif

void Test_functionalDrop(Test *t) {

	Test_setModule(t, "F22/FileDrop");

	WindowCallbacks cbs = (WindowCallbacks) { 0 };
	cbs.onDropFiles = F22_onDropFiles;

	CharString title = CharString_createRefCStrConst("F22: Drag one or more files onto the window");
	I32x2 pos = I32x2_create2(200, 200);
	I32x2 sz = I32x2_create2(640, 400);
	I32x2 minSize = EResolution_get(EResolution_SD);
	I32x2 maxSize = I32x2_create2(4096, 4096);

	WindowRef *wRef = NULL;

	Bool s_uccess = WindowManager_createWindow(
		&windowManager, EWindowType_Physical, pos, sz, minSize, maxSize,
		EWindowHint_ProvideCPUBuffer, title, cbs, EWindowFormat_AutoRGBA8, sizeof(F22Drop), &wRef, &t->err
	);

	if(!s_uccess) {
		Test_print(t, "File drop test requires a physical window, skipped");
		goto clean;
	}

	Window *w = RefPtr_data(wRef, Window);

	present(t, w);
	pump(300 * MS);

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		{
			wchar_t path[MAX_OXC_PATH + 1];
			const DWORD tempChars = GetTempPathW(MAX_OXC_PATH + 1, path);

			if(tempChars && tempChars <= MAX_OXC_PATH - 20) {

				const C8 *name = "oxc3_f22_drop.txt";
				U64 chars = tempChars;

				for(U64 i = 0; name[i]; ++i)
					path[chars++] = (wchar_t) name[i];

				path[chars] = 0;

				const HANDLE file = CreateFileW(
					path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL
				);

				if(file != INVALID_HANDLE_VALUE) {

					DWORD written = 0;
					WriteFile(file, "hello", 5, &written, NULL);
					CloseHandle(file);

					F22_injectDrop(t, w, path, chars);
					DeleteFileW(path);
				}

				else Test_print(t, "WARN: couldn't write the temp file, injected drop skipped");
			}
		}

	#endif

	//Every platform that has dragging: ask for a real drop. Android has no file drag onto a window.
	//A fresh count, so the operator rows say nothing about the injected one on Windows.

	#if _PLATFORM_TYPE != PLATFORM_ANDROID

		F22Drop *d = (F22Drop*) w->extendedData.ptrNonConst;
		*d = (F22Drop) { 0 };

		Test_print(t, ">>> INTERACTIVE: Drag one or more files onto the window (30s) <<<");

		Ns waited = 0;

		while(!d->drops && waited < 30 * SECOND) {

			WindowManager_step(&windowManager, NULL, NULL);

			if(!windowManager.windows.length)
				break;

			Thread_sleep(16 * MS);
			waited += 16 * MS;
		}

		if(!d->drops)
			Test_print(t, "WARN: no drop received within 30s");

		Test_assert(t, "operatorDrop", d->drops);
		const Bool operatorFiles = d->files > 0;
		Test_assert(t, "operatorFiles", operatorFiles);

		const Bool operatorOpened = d->opened == d->files;
		Test_assert(t, "operatorOpened", operatorOpened);

		pump(VISUAL_HOLD_NS);

	#endif

clean:
	RefPtr_dec(&wRef);
}
