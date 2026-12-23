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

//platforms/android/awindow_manager.c

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "platforms/window_manager.h"
#include "platforms/window.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "platforms/monitor.h"
#include "types/container/buffer.h"
#include "types/base/error.h"
#include "types/base/thread.h"
#include "types/base/time.h"
#include "../generic/window_manager_internal.h"

#include <android_native_app_glue.h>
#include <android/configuration.h>
#include <android/native_window.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

void *Platform_getDataImpl(void *ptr) { (void) ptr; return (struct android_app*) Platform_instance->data; }

//Android keeps no per manager native state of its own, everything hangs off Platform_instance->data.
//The generic layer still uses platformData.ptr as its "there's a real windowing system here" test though, and refuses
// physical windows as headless without it (see window_manager.c), so the app pointer lives here the way linux keeps
// its display in LWindowManager.
//Freeing is the generic WindowManager_free's job, same as the other backends.

typedef struct AWindowManager {
	struct android_app *app;
	I32 wakeupPipe[2];    //read end registered on the looper, write end used by WindowManager_wakeup
	Bool wakeupPending;   //Set when a wakeup is read, cleared by the wait it ends
} AWindowManager;

//Drains the wakeup pipe; returning 1 keeps the fd registration alive.
static int AWindowManager_onWakeup(int fd, int events, void *data) {

	(void) events;

	C8 buf[32];

	//Any poll can run this, also the one in WindowManager_updateExt, so the wakeup is latched for the next wait.

	while(read(fd, buf, sizeof(buf)) > 0)
		((AWindowManager*) data)->wakeupPending = true;

	return 1;
}

Bool WindowManager_createNative(WindowManager *w, Error *e_rr) {

	Bool s_uccess = true;

	gotoIfError3(clean, Buffer_createEmptyBytes(sizeof(AWindowManager), Platform_instance->alloc, &w->platformData, e_rr));

	AWindowManager *amanager = (AWindowManager*) w->platformData.ptrNonConst;
	amanager->app = (struct android_app*) Platform_instance->data;
	amanager->wakeupPipe[0] = amanager->wakeupPipe[1] = -1;
	amanager->wakeupPending = false;

	//Without the pipe WindowManager_wakeup refuses, and the wait caps at 16 ms like the headless path.

	if(pipe2(amanager->wakeupPipe, O_CLOEXEC | O_NONBLOCK) == 0) {

		if (
			!(amanager->app && amanager->app->looper) ||
			ALooper_addFd(
				amanager->app->looper, amanager->wakeupPipe[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT,
				AWindowManager_onWakeup, amanager
			) < 0
		) {
			close(amanager->wakeupPipe[0]);
			close(amanager->wakeupPipe[1]);
			amanager->wakeupPipe[0] = amanager->wakeupPipe[1] = -1;
		}
	}

	w->isSingleWindow = true;

clean:
	return s_uccess;
}

Bool WindowManager_freeNative(WindowManager *w) {

	AWindowManager *amanager = w ? (AWindowManager*) w->platformData.ptr : NULL;

	if(amanager) {

		//Remove the read fd from the looper before closing it.
		if(amanager->wakeupPipe[0] >= 0 && amanager->app && amanager->app->looper)
			ALooper_removeFd(amanager->app->looper, amanager->wakeupPipe[0]);

		if(amanager->wakeupPipe[0] >= 0)
			close(amanager->wakeupPipe[0]);

		if(amanager->wakeupPipe[1] >= 0)
			close(amanager->wakeupPipe[1]);
	}

	return true;
}

I32 APlatform_getDeviceOrientation();
F32 APlatform_getRefreshRate();
void AWindow_onUpdateSize(Window *w);
void AWindow_flushTypeChar(Window *w);

//Android shows the app on exactly one display and the NDK has no enumeration API,
// so there's a single monitor to report.
//The surface only exists after APP_CMD_INIT_WINDOW; until then there's nothing to
// measure, and WindowManager_step calls us again once it's up.

//The one display, or false when the surface isn't up yet and there's nothing to measure.
//A window here always covers the whole display, so its monitor list is the same single entry.

Bool AWindowManager_getMonitor(Monitor *monitor) {

	struct android_app *app = (struct android_app*) Platform_instance->data;

	if(!monitor || !app || !app->window)
		return false;

	const I32 width = ANativeWindow_getWidth(app->window);
	const I32 height = ANativeWindow_getHeight(app->window);

	if(width <= 0 || height <= 0)
		return false;

	//AConfiguration density is already in dpi (the ACONFIGURATION_DENSITY_* values are dpi buckets),
	// so physical size is px / dpi * 25.4.
	//Fall back to mdpi, android's reference density.

	I32 density = app->config ? (I32) AConfiguration_getDensity(app->config) : 0;

	if(density <= 0 || density == ACONFIGURATION_DENSITY_NONE || density == ACONFIGURATION_DENSITY_ANY)
		density = 160;

	const I32 orientation = APlatform_getDeviceOrientation();

	*monitor = (Monitor) {
		.offsetPixels = I32x2_zero,
		.sizePixels   = I32x2_create2(width, height),
		.sizeMm       = I32x2_create2(
			(I32) (width * 25.4f / (F32) density), (I32) (height * 25.4f / (F32) density)
		),
		.orientation  = (EMonitorOrientation)(orientation < 0 ? 0 : orientation),
		.refreshRate  = APlatform_getRefreshRate()
	};

	return true;
}

Bool WindowManager_updateMonitors(WindowManager *wm, Error *e_rr) {

	Bool s_uccess = true;
	Monitor monitor = (Monitor) { 0 };

	if(!wm)
		retError(clean, Error_nullPointer(0, "WindowManager_updateMonitors()::wm is required"));

	ListMonitor_clear(&wm->monitors, NULL);

	if(!AWindowManager_getMonitor(&monitor))
		goto clean;

	gotoIfError3(clean, ListMonitor_pushBack(&wm->monitors, monitor, Platform_instance->alloc, e_rr));

clean:
	return s_uccess;
}

void WindowManager_updateExt(WindowManager *manager) {

	(void) manager;

	int ident, events;
	struct android_poll_source *source;
	struct android_app *app = (struct android_app*) Platform_instance->data;
	Window *w = (Window*)app->userData;

repeat:
	while((ident = ALooper_pollOnce(0, NULL, &events, (void**) &source)) >= 0) {
		if(source)
			source->process(app, source);
	}

	//Soft keyboard text queued from the UI thread;
	// run it here so onTypeChar sees the app thread like every other callback.
	//Flushed before the !w early out so the queue can't grow without a window.

	AWindow_flushTypeChar(w);

	//WindowManager_step runs even when no physical window was created
	// (userData is only set by WindowManager_createWindowPhysical), so everything below this point is window dependent.

	if(!w)
		return;

	//It's possible our last update was successful but suboptimal.
	//This happens when the device is rotated in landscape mode which won't trigger any config change or resize.
	//In this case, the compositor will happily rotate for us, but we should still resize to ensure optimal performance.

	if(w->requireResize) {

		I32 orientation = APlatform_getDeviceOrientation();
		
		if(orientation >= 0)
			w->orientation = (U16) orientation;

		AWindow_onUpdateSize(w);
	}

	//In case of initialization, we have to wait until the surface is ready.
	//Afterwards, we can continue

	//ShouldTerminate is checked too: APP_CMD_TERM_WINDOW clears IsFinalized, and without this a window on its way out
	// would spin here forever waiting for a surface that isn't coming back.

	if (
		ident == ALOOPER_POLL_TIMEOUT &&
		!(w->flags & EWindowFlags_IsFinalized) &&
		!(w->flags & EWindowFlags_ShouldTerminate)
	) {
		Thread_sleep(100 * MU);
		goto repeat;
	}
}

//Blocks until an ALooper event, the wakeup pipe or the timeout ends the wait; without a looper or a registered
// pipe it waits at most 16 ms.

Bool WindowManager_waitExt(WindowManager *manager, Ns timeout, Error *e_rr) {

	Bool s_uccess = true;

	(void) manager;
	struct android_app *app = (struct android_app*) Platform_instance->data;

	if(!app || !app->looper) {
		Thread_sleep(WindowManager_waitMs(timeout, true, 16) * MS);
		return true;
	}

	//Without the registered pipe there is no wakeup source, so the poll caps at 16 ms.

	AWindowManager *amanager = (AWindowManager*) manager->platformData.ptrNonConst;
	const Bool pipeRegistered = amanager && amanager->wakeupPipe[0] >= 0;

	const U64 waitMs = pipeRegistered
		? WindowManager_waitMs(timeout, false, I32_MAX - 1)
		: WindowManager_waitMs(timeout, true, 16);

	//A wakeup that another poll already read still ends this wait.

	const Bool woken = amanager && amanager->wakeupPending;
	const I32 ms = woken ? 0 : (waitMs == U64_MAX ? -1 : (I32) waitMs);

	int events;
	struct android_poll_source *source;

	const I32 pollResult = ALooper_pollOnce(ms, NULL, &events, (void**) &source);

	if(pollResult == ALOOPER_POLL_ERROR)
		retError(clean, Error_platformError(0, 0, "WindowManager_waitExt() ALooper_pollOnce() failed"));

	if(amanager)
		amanager->wakeupPending = false;

	if(pollResult >= 0 && source)
		source->process(app, source);

clean:
	return s_uccess;
}

//Thread-safe.

Bool WindowManager_wakeup(WindowManager *manager) {

	if(!manager)
		return false;

	const AWindowManager *amanager = (const AWindowManager*) manager->platformData.ptr;

	if(!amanager || amanager->wakeupPipe[0] < 0 || amanager->wakeupPipe[1] < 0)
		return false;

	const C8 one = 1;

	if(write(amanager->wakeupPipe[1], &one, 1) != 1)
		return errno == EAGAIN;    //Pipe full: already woken

	return true;
}
