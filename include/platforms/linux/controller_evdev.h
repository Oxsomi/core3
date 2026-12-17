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

//platforms/linux/controller_evdev.h
//The gamepad event decoder and the reader that feeds it for this platform.

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"
#include "platforms/controller.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;
typedef struct Window Window;
typedef struct LWindow LWindow;

//One axis range as the kernel reports it for that axis. min == max means the pad has no such axis.
typedef struct ControllerEvdevRange { I32 min, max; } ControllerEvdevRange;

typedef struct ControllerEvdev {
	ControllerEvdevRange ranges[EControllerAxis_Count];   //Indexed by EControllerAxis_LeftX - EControllerAxis_Begin
	Bool dropping;      //Set by a dropped marker until the next report marker
	Bool resnapshot;    //Set when a dropped interval ends; the next drained read re-reads the device
	Bool hasHat[2];
	Bool dpadKeys[4], dpadHats[4];
} ControllerEvdev;

//events: whole event records of a 64-bit kernel, 24 bytes each: 16 time bytes, U16 type, U16 code, I32 value,
// native byte order. Applied in order; the caller calls InputDevice_markUpdate per frame, not this.
//A refused call leaves the controller and the state untouched.
Bool ControllerEvdev_decode(ControllerEvdev *state, Controller *controller, Buffer events, Error *e_rr);

//The same decode, and after every record the buttons and axes that changed raise the window's device callbacks,
// buttons first, each kind in local index order. A refused call leaves both untouched and raises nothing.
Bool ControllerEvdev_apply(ControllerEvdev *state, Controller *controller, Window *window, Buffer events, Error *e_rr);

//The pads one window reads, at most this many of them.
enum { CONTROLLER_EVDEV_MAX_PADS = 4 };

//One open pad node: the identity of the node it was opened from, the device it feeds and the state decoding it.
typedef struct ControllerEvdevSlot {
	Bool live;
	I32 fd;                 //-1 when not live
	U64 deviceId, inode;    //The node's identity, so an attached node is never opened twice
	U32 deviceIndex;        //Index into Window.devices, never a pointer into a list that can move
	U64 stateId;            //Identifies the input storage across a move of the list
	ControllerEvdev state;
} ControllerEvdevSlot;

//Services one eligible window: opens the directory watch when it has none, scans for pads when a scan is due,
// and drains the watch and every attached pad. Nothing here waits, and nothing runs when the window is gone.
void ControllerEvdev_service(Window *w, LWindow *lwin);

//Releases the pads of a window that lost focus: held values are released once, the devices are removed and the
// fds and the watch are closed.
void ControllerEvdev_detach(Window *w, LWindow *lwin);

//Closes the fds of a window that is going away, without callbacks and without touching the device list.
void ControllerEvdev_closeFds(LWindow *lwin);

//Reads one drained buffer of directory watch records: *scanDue when the directory changed, *rearm when the watch
// is gone or the records don't hold together and a new watch is wanted. Only sets flags; closing and reopening is
// the step's work.
void ControllerEvdev_parseWatch(Buffer records, Bool *scanDue, Bool *rearm);

#ifdef __cplusplus
	}
#endif
