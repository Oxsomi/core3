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

//platforms/linux/lwindow_internal.h

#pragma once
#include "platforms/linux/lwindow_structs.h"
#include "types/base/error.h"

//Symbols shared between the lwindow*.c translation units only.
//The Linux controller test includes them from C++, so they are declared with C linkage.

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct InputDevice InputDevice;

//lwindow.c; creates an anonymous shm fd of the requested size.
Bool LWindow_openShmFd(U64 size, I32 *fdOut, Error *e_rr);

//Only standalone devices keep their address across callbacks. List entries move with the window's device list.
typedef struct LWindowDeviceRef {
	InputDevice *local;
	U64 index, stateId;
} LWindowDeviceRef;

LWindowDeviceRef LWindow_trackDevice(Window *w, InputDevice *dev);
InputDevice *LWindow_resolveDevice(Window *w, LWindowDeviceRef ref);

//Optional per-window directory and node operations for exercising the reader without physical input.
typedef struct ControllerEvdevReader {
	const C8 *directory;
	I32 (*openNode)(I32 directory, const C8 *name);
	I32 (*query)(I32 fd, U64 request, void *result);
} ControllerEvdevReader;

typedef struct ControllerEvdevSnapshot {
	Bool buttons[EControllerButton_Count];
	Bool triggers[2];
	I32 axes[EControllerAxis_Count];
	I32 hats[2];
} ControllerEvdevSnapshot;

void ControllerEvdev_applySnapshot(
	ControllerEvdev *state, Controller *controller, Window *window, const ControllerEvdevSnapshot *sample
);

//lwindow_input.c; releases the buttons and reset-on-input-loss axes one device still holds.
void LWindow_resetDeviceInput(Window *w, InputDevice *dev);

//lwindow_decor.c; client-side decoration bar drawing and (re)allocation.
void LWindow_redrawBar(Window *w);
Bool LWindow_initBar(Window *w, U32 width, Error *e_rr);

//lwindow_input.c; seat listeners wired up by WindowManager_createWindowPhysical.
extern const struct wl_keyboard_listener LWindow_kbListener;
extern const struct wl_pointer_listener LWindow_barPointerListener;
extern const struct wl_touch_listener LWindow_touchListener;

//lwindow_monitor.c; tracks which outputs the window is currently on.
extern const struct wl_surface_listener LWindow_surfaceListener;
void LWindow_updateMonitors(Window *w);

#ifdef __cplusplus
	}
#endif
