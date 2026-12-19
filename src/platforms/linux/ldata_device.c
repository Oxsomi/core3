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

//platforms/linux/ldata_device.c
//Wayland data device listeners and the non-blocking read of a dropped file list.

//glibc declares pipe2 as a GNU extension; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "ldata_device.h"
#include "platforms/generic/uri_list_internal.h"
#include "platforms/generic/window_manager_internal.h"
#include "platforms/logx.h"
#include "platforms/platform.h"
#include "types/base/string_read_helper.h"
#include "types/base/time.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static const Ns dropReadTimeoutNs = 5000000000;    //5 seconds
#define LDATA_DROP_CHUNK 4096

//The one way a drag or a read ends without a callback.
static void LDataDevice_cancel(LWindowManager *manager) {

	if(manager->dropFd != -1)
		close(manager->dropFd);

	if(manager->dragOffer)
		wl_data_offer_destroy(manager->dragOffer);

	CharString_free(&manager->dropText, Platform_instance->alloc);

	manager->dragOffer = NULL;
	manager->dropWindow = NULL;
	manager->dropText = CharString_createNull();
	manager->dropDeadline = 0;
	manager->dropFd = -1;
	manager->offerIsFiles = false;
	manager->dragHasAction = false;
}

//data_offer.offer, one per offered mime type right after the offer is made.
static void LDataDevice_offerType(void *dataVoid, struct wl_data_offer *offer, const C8 *mime_type) {
	(void) offer;
	LWindowManager *manager = (LWindowManager*) dataVoid;

	CharString mime = CharString_createRefCStrConst(mime_type);

	if(CharString_equalsCStringSensitive(&mime, "text/uri-list"))
		manager->offerIsFiles = true;
}

static void LDataDevice_offerSourceActions(void *dataVoid, struct wl_data_offer *offer, U32 sourceActions) {
	(void) dataVoid; (void) offer; (void) sourceActions;
}

//data_offer.action, version 3: what the compositor selected; a non-none action is what lets us finish later.
static void LDataDevice_offerAction(void *dataVoid, struct wl_data_offer *offer, U32 action) {
	LWindowManager *manager = (LWindowManager*) dataVoid;

	if(offer == manager->dragOffer)
		manager->dragHasAction = action != WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
}

static const struct wl_data_offer_listener LDataDevice_offerListener = {
	.offer          = LDataDevice_offerType,
	.source_actions = LDataDevice_offerSourceActions,
	.action         = LDataDevice_offerAction,
};

//data_device.data_offer: a new offer; its mime types follow on the offer itself.
static void LDataDevice_dataOffer(void *dataVoid, struct wl_data_device *device, struct wl_data_offer *offer) {
	(void) device;
	LWindowManager *manager = (LWindowManager*) dataVoid;

	manager->offerIsFiles = false;
	wl_data_offer_add_listener(offer, &LDataDevice_offerListener, manager);
}

//data_device.enter: a drag crossed onto one of our surfaces; the title bar subsurface carries no user
// data, so only a window's main surface is ever a target.
static void LDataDevice_enter(
	void *dataVoid,
	struct wl_data_device *device,
	U32 serial,
	struct wl_surface *surface,
	wl_fixed_t x,
	wl_fixed_t y,
	struct wl_data_offer *offer
) {
	(void) device; (void) x; (void) y;

	LWindowManager *manager = (LWindowManager*) dataVoid;

	//An older drag or a drop that is still being read ends here.
	LDataDevice_cancel(manager);

	if(!offer || !surface)
		return;

	Window *window = (Window*) wl_surface_get_user_data(surface);

	if(!window)
		return;

	Bool accepted = manager->offerIsFiles && window->callbacks.onDropFiles != NULL;

	manager->dragOffer = offer;
	manager->dropWindow = accepted ? window : NULL;

	wl_data_offer_accept(offer, serial, accepted ? "text/uri-list" : NULL);

	if(accepted && manager->dataDeviceManagerVersion >= 3)
		wl_data_offer_set_actions(offer, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
}

static void LDataDevice_motion(void *dataVoid, struct wl_data_device *device, U32 time, wl_fixed_t x, wl_fixed_t y) {
	(void) dataVoid; (void) device; (void) time; (void) x; (void) y;
}

//data_device.leave: the drag session ended. Some compositors send leave after drop and the read still
// needs the offer, so a read in progress is kept.
static void LDataDevice_leave(void *dataVoid, struct wl_data_device *device) {
	(void) device;
	LWindowManager *manager = (LWindowManager*) dataVoid;

	if(manager->dropFd == -1)
		LDataDevice_cancel(manager);
}

//data_device.drop: the source released over an accepted target; pull the list over a pipe.
static void LDataDevice_drop(void *dataVoid, struct wl_data_device *device) {
	(void) device;
	LWindowManager *manager = (LWindowManager*) dataVoid;

	if(!manager->dropWindow) {
		LDataDevice_cancel(manager);
		return;
	}

	I32 fds[2] = { -1, -1 };

	if(pipe2(fds, O_CLOEXEC) != 0) {
		Log_warnLnx("LDataDevice_drop(): pipe creation failed, the drop is refused");
		LDataDevice_cancel(manager);
		return;
	}

	if(fcntl(fds[0], F_SETFL, O_NONBLOCK) == -1) {
		close(fds[0]);
		close(fds[1]);
		Log_warnLnx("LDataDevice_drop(): the drop transfer could not start, the drop is refused");
		LDataDevice_cancel(manager);
		return;
	}

	//Returns void: a failure here surfaces later as an event loop error, which ends the read.
	wl_data_offer_receive(manager->dragOffer, "text/uri-list", fds[1]);

	close(fds[1]);
	wl_display_flush(manager->display);

	manager->dropFd = fds[0];
	manager->dropDeadline = Time_now() + dropReadTimeoutNs;
}

//data_device.selection: the clipboard is never a drop, so its offer is dropped right away.
static void LDataDevice_selection(void *dataVoid, struct wl_data_device *device, struct wl_data_offer *offer) {
	(void) dataVoid; (void) device;

	if(offer)
		wl_data_offer_destroy(offer);
}

static const struct wl_data_device_listener LDataDevice_deviceListener = {
	.data_offer = LDataDevice_dataOffer,
	.enter      = LDataDevice_enter,
	.motion     = LDataDevice_motion,
	.leave      = LDataDevice_leave,
	.drop       = LDataDevice_drop,
	.selection  = LDataDevice_selection,
};

void LDataDevice_create(LWindowManager *manager) {

	if(!manager->seat || !manager->dataDeviceManager)
		return;

	manager->dataDevice = wl_data_device_manager_get_data_device(manager->dataDeviceManager, manager->seat);

	if(!manager->dataDevice) {
		Log_warnLnx("LDataDevice_create(): no data device, file drops will be unavailable");
		return;
	}

	wl_data_device_add_listener(manager->dataDevice, &LDataDevice_deviceListener, manager);
}

void LDataDevice_destroy(LWindowManager *manager) {

	LDataDevice_cancel(manager);

	if(manager->dataDevice) {

		if(manager->dataDeviceManagerVersion >= 2)
			wl_data_device_release(manager->dataDevice);
		else wl_data_device_destroy(manager->dataDevice);

		manager->dataDevice = NULL;
	}

	if(manager->dataDeviceManager)
		wl_data_device_manager_destroy(manager->dataDeviceManager);

	manager->dataDeviceManager = NULL;
	manager->dataDeviceManagerId = 0;
	manager->dataDeviceManagerVersion = 0;
}

void LDataDevice_forgetWindow(LWindowManager *manager, const Window *w) {
	if((const Window*) manager->dropWindow == w)
		LDataDevice_cancel(manager);
}

//Reads a drop that is in progress without ever blocking: the source can be this same process, which
// needs the loop to run before it can write.
void LDataDevice_update(LWindowManager *manager) {

	if(manager->dropFd == -1)
		return;

	C8 chunk[LDATA_DROP_CHUNK];

	for(;;) {

		I64 got = read(manager->dropFd, chunk, sizeof(chunk));

		if(got > 0) {

			CharString text = CharString_createRefSizedConst(chunk, (U64) got, false);

			if (
				!CharString_appendString(&manager->dropText, &text, Platform_instance->alloc, NULL) ||
				CharString_length(manager->dropText) > uriListMaxTextBytes
			) {
				Log_warnLnx("LDataDevice_update(): the dropped text is over the cap, the drop is refused");
				LDataDevice_cancel(manager);
				return;
			}

			continue;
		}

		if(got < 0 && errno == EINTR)
			continue;

		if(got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {

			if(Time_now() > manager->dropDeadline) {
				Log_warnLnx("LDataDevice_update(): the drop source stopped writing, the drop is refused");
				LDataDevice_cancel(manager);
			}

			return;
		}

		if(got < 0) {
			Log_warnLnx("LDataDevice_update(): the drop source failed, the drop is refused");
			LDataDevice_cancel(manager);
			return;
		}

		break;    //EOF: the whole list is in
	}

	//Move the offer, the window, the text and the action into locals and reset the manager's fields
	// before the callback runs, because the callback may step the window manager.
	struct wl_data_offer *offer = manager->dragOffer;
	Window *window = manager->dropWindow;
	CharString text = manager->dropText;
	Bool hasAction = manager->dragHasAction;

	manager->dragOffer = NULL;
	manager->dropWindow = NULL;
	manager->dropText = CharString_createNull();
	manager->dragHasAction = false;
	manager->offerIsFiles = false;
	close(manager->dropFd);
	manager->dropFd = -1;

	ListCharString paths = (ListCharString) { 0 };

	if(UriList_parse(text, Platform_instance->alloc, &paths, NULL)) {

		U64 kept = 0;

		for(U64 i = 0; i < paths.length; ++i) {

			struct stat info;

			if(stat(paths.ptr[i].ptr, &info) == 0 && S_ISREG(info.st_mode)) {
				if(kept != i)
					paths.ptrNonConst[kept] = paths.ptrNonConst[i];
				++kept;
			}
			else CharString_free(&paths.ptrNonConst[i], Platform_instance->alloc);
		}

		paths.length = kept;

		if(kept)
			Window_dispatchDropFiles(window, paths);
	}

	else Log_warnLnx("LDataDevice_update(): the dropped uri list was refused");

	//A source may delete its files once it hears finish, so finish and destroy only run after the callback.
	if(hasAction && manager->dataDeviceManagerVersion >= 3)
		wl_data_offer_finish(offer);

	wl_data_offer_destroy(offer);

	CharString_free(&text, Platform_instance->alloc);
	ListCharString_freeUnderlying(&paths, Platform_instance->alloc);
}
