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

//platforms/linux/controller_evdev.c
//Decodes the gamepad event stream of this platform onto a Controller, and reads the pads a focused window owns.

#include "platforms/linux/controller_evdev.h"
#include "lwindow_internal.h"
#include "platforms/input_device.h"
#include "platforms/logx.h"
#include "platforms/platform.h"
#include "platforms/window.h"
#include "types/base/c8.h"
#include "types/base/error.h"
#include "types/base/mathf.h"
#include "types/base/string_base.h"
#include "types/base/string_read.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <stddef.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

//The event record this decoder reads: a 64-bit kernel's record, a time stamp, then type, code and value.
static const U64 EVENT_BYTES = 24;

_Static_assert(sizeof(struct input_event) == 24, "a 64-bit event record is expected");
_Static_assert(offsetof(struct input_event, type) == 16, "the event type is expected at byte 16");
_Static_assert(offsetof(struct input_event, code) == 18, "the event code is expected at byte 18");
_Static_assert(offsetof(struct input_event, value) == 20, "the event value is expected at byte 20");

//The absolute axis code of each controller axis, in EControllerAxis order
static const U16 absCodes[EControllerAxis_Count] = {
	ABS_X,      //LeftX
	ABS_Y,      //LeftY
	ABS_RX,     //RightX
	ABS_RY,     //RightY
	ABS_Z,      //LeftTrigger
	ABS_RZ      //RightTrigger
};

//The Y sticks flip so up is positive, XInput's convention
static const Bool flipY[EControllerAxis_Count] = { false, true, false, true, false, false };

//The key code of each controller button, in EControllerButton order
static const U16 buttonCodes[EControllerButton_Count] = {
	BTN_SOUTH,
	BTN_EAST,
	BTN_WEST,
	BTN_NORTH,
	BTN_TL,
	BTN_TR,
	BTN_SELECT,
	BTN_START,
	BTN_MODE,
	BTN_THUMBL,
	BTN_THUMBR,
	BTN_DPAD_UP,
	BTN_DPAD_DOWN,
	BTN_DPAD_LEFT,
	BTN_DPAD_RIGHT
};

//The digital trigger buttons, LeftTrigger first then RightTrigger; they set the trigger axes only where the pad
// reports no axis range for them
static const U16 triggerCodes[2] = { BTN_TL2, BTN_TR2 };

//The two hat axes; each pair of Dpad buttons belongs to one
static const U16 hatCodes[2] = { ABS_HAT0X, ABS_HAT0Y };

static void ControllerEvdev_setButton(Controller *controller, U16 local, Bool down) {
	InputDevice_setCurrentState(
		controller, InputDevice_createHandle(controller, local, EInputType_Button), down
	);
}

static void ControllerEvdev_setAxis(Controller *controller, U16 local, F32 value) {
	InputDevice_setCurrentAxis(
		controller, InputDevice_createHandle(controller, local, EInputType_Axis), value
	);
}

//Maps a stick's [min, max] onto [-1, 1], clamped
static F32 ControllerEvdev_mapStick(const ControllerEvdevRange *range, I32 value) {
	const F32 span = (F32) ((I64) range->max - range->min);
	const F32 mapped = 2.f * ((F32) ((I64) value - range->min) / span) - 1.f;
	return F32_clamp(mapped, -1.f, 1.f);
}

//Maps a trigger's [min, max] onto [0, 1], clamped
static F32 ControllerEvdev_mapTrigger(const ControllerEvdevRange *range, I32 value) {
	const F32 span = (F32) ((I64) range->max - range->min);
	const F32 mapped = (F32) ((I64) value - range->min) / span;
	return F32_clamp(mapped, 0.f, 1.f);
}

//The refusals every entry point runs first, in this order: the state, the device, the byte count, the ranges.

static Bool ControllerEvdev_validateDevice(ControllerEvdev *state, Controller *controller, Error *e_rr) {

	Bool s_uccess = true;

	if(!state)
		retError(clean, Error_nullPointer(0, "ControllerEvdev_validateDevice()::state is required"));

	if(!controller)
		retError(clean, Error_nullPointer(1, "ControllerEvdev_validateDevice()::controller is required"));

	if (
		controller->type != EInputDeviceType_Controller || controller->axes != EControllerAxis_Count ||
		controller->buttons != EControllerButton_Count
	)
		retError(clean, Error_invalidParameter(
			1, 0, "ControllerEvdev_validateDevice()::controller isn't from Controller_create()"
		));

clean:
	return s_uccess;
}

//The byte count of an event buffer, validated even when it is empty; byteArg is the argument it came from.
static Bool ControllerEvdev_validateEvents(U64 bytes, U32 byteArg, Error *e_rr) {

	Bool s_uccess = true;

	if(bytes % EVENT_BYTES != 0)
		retError(clean, Error_invalidParameter(
			byteArg, 1, "ControllerEvdev_validateEvents()::events isn't a multiple of 24 bytes"
		));

clean:
	return s_uccess;
}

static Bool ControllerEvdev_validateRanges(const ControllerEvdev *state, Error *e_rr) {

	Bool s_uccess = true;

	for(U16 i = 0; i < EControllerAxis_Count; ++i) {
		const ControllerEvdevRange *range = &state->ranges[i];

		if(range->min > range->max)
			retError(clean, Error_invalidParameter(
				0, 2, "ControllerEvdev_validateRanges()::state has a range with min > max"
			));
	}

clean:
	return s_uccess;
}

//One event record onto the controller. Every other type and code is ignored.
static void ControllerEvdev_step(
	ControllerEvdev *state, Controller *controller, U16 type, U16 code, I32 value
) {

	//While dropping, every event up to and including the next report marker is skipped
	if(state->dropping) {

		if(type == EV_SYN && code == SYN_REPORT) {
			state->dropping = false;
			state->resnapshot = true;    //What the device holds now is unknown until it is read again
		}

		return;
	}

	if(type == EV_SYN) {
		if(code == SYN_DROPPED)
			state->dropping = true;
	}

	else if(type == EV_KEY) {

		const Bool down = value != 0;

		for(U16 j = 0; j < sizeof(triggerCodes) / sizeof(triggerCodes[0]); ++j) {

			if(code != triggerCodes[j])
				continue;

			const U16 trigger = (U16) (EControllerAxis_LeftTrigger - EControllerAxis_Begin + j);
			const ControllerEvdevRange *range = &state->ranges[trigger];

			//Only where the pad has no trigger axis: a pad with one reports the trigger through absolute events
			if(range->min == range->max)
				ControllerEvdev_setAxis(controller, trigger, down ? 1.f : 0.f);

			break;
		}

		for(U16 j = 0; j < EControllerButton_Count; ++j) {
			if(buttonCodes[j] == code)
				ControllerEvdev_setButton(controller, j, down);
		}
	}

	else if(type == EV_ABS) {

		if(code == hatCodes[0]) {                                   //ABS_HAT0X drives DpadLeft and DpadRight

			//The other one up, so a hat never leaves two directions down
			if(value == -1 || value == 1) {
				ControllerEvdev_setButton(controller, EControllerButton_DpadLeft - EControllerButton_Begin, value == -1);
				ControllerEvdev_setButton(controller, EControllerButton_DpadRight - EControllerButton_Begin, value == 1);
			}

			else if(value == 0) {
				ControllerEvdev_setButton(controller, EControllerButton_DpadLeft - EControllerButton_Begin, false);
				ControllerEvdev_setButton(controller, EControllerButton_DpadRight - EControllerButton_Begin, false);
			}
		}

		else if(code == hatCodes[1]) {                              //ABS_HAT0Y drives DpadUp and DpadDown

			if(value == -1 || value == 1) {
				ControllerEvdev_setButton(controller, EControllerButton_DpadUp - EControllerButton_Begin, value == -1);
				ControllerEvdev_setButton(controller, EControllerButton_DpadDown - EControllerButton_Begin, value == 1);
			}

			else if(value == 0) {
				ControllerEvdev_setButton(controller, EControllerButton_DpadUp - EControllerButton_Begin, false);
				ControllerEvdev_setButton(controller, EControllerButton_DpadDown - EControllerButton_Begin, false);
			}
		}

		for(U16 j = 0; j < EControllerAxis_Count; ++j) {

			if(absCodes[j] != code)
				continue;

			const ControllerEvdevRange *range = &state->ranges[j];

			//min == max means the pad has no such axis
			if(range->min != range->max) {

				if(j >= EControllerAxis_LeftTrigger - EControllerAxis_Begin)
					ControllerEvdev_setAxis(controller, j, ControllerEvdev_mapTrigger(range, value));
				else {
					const F32 mapped = ControllerEvdev_mapStick(range, value);
					ControllerEvdev_setAxis(controller, j, flipY[j] ? -mapped : mapped);
				}
			}

			break;
		}
	}
}

//Every record of the buffer, in order.
static void ControllerEvdev_run(ControllerEvdev *state, Controller *controller, Buffer events) {

	const U64 length = Buffer_length(events);

	for(U64 off = 0; off < length; off += EVENT_BYTES) {

		const U16 type = Buffer_readU16(events, off + 16, NULL, NULL);
		const U16 code = Buffer_readU16(events, off + 18, NULL, NULL);
		const I32 value = Buffer_readI32(events, off + 20, NULL, NULL);

		ControllerEvdev_step(state, controller, type, code, value);
	}
}

Bool ControllerEvdev_decode(ControllerEvdev *state, Controller *controller, Buffer events, Error *e_rr) {

	if(!ControllerEvdev_validateDevice(state, controller, e_rr))
		return false;

	if(!ControllerEvdev_validateEvents(Buffer_length(events), 2, e_rr))
		return false;

	if(!ControllerEvdev_validateRanges(state, e_rr))
		return false;

	ControllerEvdev_run(state, controller, events);
	return true;
}

Bool ControllerEvdev_apply(ControllerEvdev *state, Controller *controller, Window *window, Buffer events, Error *e_rr) {

	Bool s_uccess = true;

	if(!ControllerEvdev_validateDevice(state, controller, e_rr))
		return false;

	if(!window)
		retError(clean, Error_nullPointer(2, "ControllerEvdev_apply()::window is required"));

	if(!ControllerEvdev_validateEvents(Buffer_length(events), 3, e_rr))
		return false;

	if(!ControllerEvdev_validateRanges(state, e_rr))
		return false;

	const U64 length = Buffer_length(events);

	Bool buttons[EControllerButton_Count];
	F32 axes[EControllerAxis_Count];

	for(U64 off = 0; off < length; off += EVENT_BYTES) {

		//What this record changed is what gets reported, so the values before it are taken first
		for(U16 j = 0; j < EControllerButton_Count; ++j)
			buttons[j] = InputDevice_getCurrentState(
				controller, InputDevice_createHandle(controller, j, EInputType_Button)
			);

		for(U16 j = 0; j < EControllerAxis_Count; ++j)
			axes[j] = InputDevice_getCurrentAxis(
				controller, InputDevice_createHandle(controller, j, EInputType_Axis)
			);

		const U16 type = Buffer_readU16(events, off + 16, NULL, NULL);
		const U16 code = Buffer_readU16(events, off + 18, NULL, NULL);
		const I32 value = Buffer_readI32(events, off + 20, NULL, NULL);

		ControllerEvdev_step(state, controller, type, code, value);

		if(window->callbacks.onDeviceButton) {

			for(U16 j = 0; j < EControllerButton_Count; ++j) {

				const InputHandle handle = InputDevice_createHandle(controller, j, EInputType_Button);
				const Bool down = InputDevice_getCurrentState(controller, handle);

				if(down != buttons[j])
					window->callbacks.onDeviceButton(window, controller, handle, down);
			}
		}

		if(window->callbacks.onDeviceAxis) {

			for(U16 j = 0; j < EControllerAxis_Count; ++j) {

				const InputHandle handle = InputDevice_createHandle(controller, j, EInputType_Axis);
				const F32 current = InputDevice_getCurrentAxis(controller, handle);

				if(current != axes[j])
					window->callbacks.onDeviceAxis(window, controller, handle, current);
			}
		}
	}

clean:
	return s_uccess;
}

//The pad node directory and the reader's budgets.

static const C8 *const PAD_DIRECTORY = "/dev/input";
static const U64 PAD_READ_LIMIT = 4;         //reads per attached device per step
static const U64 WATCH_READ_LIMIT = 4;       //watch reads per step
static const U64 WATCH_RETRY_STEPS = 120;    //eligible steps between setup and scan retries while unwatched

enum {
	PAD_RECORD_BYTES = 64 * 24,          //64 event records
	WATCH_RECORD_BYTES = 4096,           //one aligned watch read
	SNAPSHOT_BYTES = (EControllerButton_Count + 2 + EControllerAxis_Count + 2) * 24
};

//A pad node reads "event" followed by one or more decimal digits.
static Bool ControllerEvdev_isPadNode(const C8 *name) {

	const CharString node = CharString_createRefCStrConst(name);
	const CharString prefix = CharString_createRefCStrConst("event");
	const CharStringSensOff nodeOff = { &node, EStringCase_Sensitive, 0 };
	const U64 prefixLength = CharString_length(prefix);

	if(!CharString_startsWithString(&nodeOff, &prefix) || CharString_length(node) == prefixLength)
		return false;

	for(U64 i = prefixLength; i < CharString_length(node); ++i)
		if(!C8_isDec(node.ptr[i]))
			return false;

	return true;
}

//BTN_GAMEPAD is BTN_SOUTH: the one key that makes a node a gamepad rather than some other device.
static Bool ControllerEvdev_isGamepad(I32 fd) {

	U8 keyBits[(KEY_MAX + 7) / 8];

	if(ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) < 0)
		return false;

	return (keyBits[BTN_GAMEPAD / 8] & (1u << (BTN_GAMEPAD % 8))) != 0;
}

//The range one absolute code advertises. A code the pad lacks comes back with min == max; a reversed range fails.
static Bool ControllerEvdev_queryRange(I32 fd, U16 code, ControllerEvdevRange *rangeOut) {

	struct input_absinfo info;

	rangeOut->min = 0;
	rangeOut->max = 0;

	if(ioctl(fd, EVIOCGABS(code), &info) < 0)
		return true;

	rangeOut->min = info.minimum;
	rangeOut->max = info.maximum;

	return rangeOut->min <= rangeOut->max;
}

//One event record as the reader reads it, so a snapshot and a real read go through the same bytes.
static void ControllerEvdev_writeRecord(U8 *at, U16 type, U16 code, I32 value) {

	const Buffer record = Buffer_createRef(at, EVENT_BYTES);

	Buffer_writeU16(record, 16, type, NULL);
	Buffer_writeU16(record, 18, code, NULL);
	Buffer_writeI32(record, 20, value, NULL);
}

//The keys held and the axis values a node reports now, as records; the caller feeds them through the decoder.
//lengthOut counts the records written; ranges says which axes the pad has at all.
static Bool ControllerEvdev_snapshotRecords(
	I32 fd, const ControllerEvdev *state, U8 *records, U64 capacity, U64 *lengthOut
) {

	U8 keyBits[(KEY_MAX + 7) / 8];

	if(ioctl(fd, EVIOCGKEY(sizeof(keyBits)), keyBits) < 0)
		return false;

	U64 length = 0;

	for(U16 i = 0; i < EControllerButton_Count; ++i) {

		const U16 code = buttonCodes[i];

		if(keyBits[code / 8] & (1u << (code % 8))) {

			if(length + EVENT_BYTES > capacity)
				return false;

			ControllerEvdev_writeRecord(records + length, EV_KEY, code, 1);
			length += EVENT_BYTES;
		}
	}

	for(U16 i = 0; i < 2; ++i) {

		const U16 code = triggerCodes[i];

		if(keyBits[code / 8] & (1u << (code % 8))) {

			if(length + EVENT_BYTES > capacity)
				return false;

			ControllerEvdev_writeRecord(records + length, EV_KEY, code, 1);
			length += EVENT_BYTES;
		}
	}

	for(U16 i = 0; i < EControllerAxis_Count; ++i) {

		if(state->ranges[i].min == state->ranges[i].max)
			continue;

		struct input_absinfo info;

		if(ioctl(fd, EVIOCGABS(absCodes[i]), &info) < 0)
			continue;

		if(length + EVENT_BYTES > capacity)
			return false;

		ControllerEvdev_writeRecord(records + length, EV_ABS, absCodes[i], info.value);
		length += EVENT_BYTES;
	}

	for(U16 i = 0; i < 2; ++i) {

		struct input_absinfo info;

		if(ioctl(fd, EVIOCGABS(hatCodes[i]), &info) < 0)
			continue;

		if(length + EVENT_BYTES > capacity)
			return false;

		ControllerEvdev_writeRecord(records + length, EV_ABS, hatCodes[i], info.value);
		length += EVENT_BYTES;
	}

	*lengthOut = length;
	return true;
}

//Opens one node of an open directory and qualifies it. Only a character device advertising BTN_GAMEPAD with usable
// ranges comes back open; every other candidate is closed. deviceId and inode identify the node it came from.
//*setupFailed marks a node that looked like a pad but could not be set up, unlike the ordinary non-gamepads.
static I32 ControllerEvdev_openPad(
	I32 dirFd, const C8 *name, ControllerEvdev *stateOut, U64 *deviceId, U64 *inode, Bool *setupFailed
) {

	const I32 fd = openat(dirFd, name, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);

	if(fd < 0)
		return -1;

	struct stat st;

	if(fstat(fd, &st) < 0 || !S_ISCHR(st.st_mode) || !ControllerEvdev_isGamepad(fd)) {
		close(fd);
		return -1;
	}

	for(U16 i = 0; i < EControllerAxis_Count; ++i) {

		if(!ControllerEvdev_queryRange(fd, absCodes[i], &stateOut->ranges[i])) {
			close(fd);
			*setupFailed = true;
			return -1;
		}
	}

	*deviceId = (U64) st.st_dev;
	*inode = (U64) st.st_ino;
	return fd;
}

//The first free slot of the window, or CONTROLLER_EVDEV_MAX_PADS when all four are taken.
static U64 ControllerEvdev_freeSlot(const LWindow *lwin) {

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i)
		if(!lwin->padSlots[i].live)
			return i;

	return CONTROLLER_EVDEV_MAX_PADS;
}

//Whether a slot already reads this node.
static Bool ControllerEvdev_holdsNode(const LWindow *lwin, U64 deviceId, U64 inode) {

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i) {
		if(lwin->padSlots[i].live && lwin->padSlots[i].deviceId == deviceId && lwin->padSlots[i].inode == inode)
			return true;
	}

	return false;
}

//Takes a device out of the window's list without moving any other entry; the slot reads undefined afterwards.
static void ControllerEvdev_clearDevice(Window *w, U32 deviceIndex) {

	InputDevice *dev = &w->devices.ptrNonConst[deviceIndex];

	if(dev->type != EInputDeviceType_Undefined)
		InputDevice_free(dev, Platform_instance->alloc);

	w->devices.ptrNonConst[deviceIndex] = (InputDevice) { 0 };
}

//Publishes an opened pad in a free slot: the controller moves into the window's device list, the pad's current
// values go through the decoder, and only then does the window hear about the device. Nothing is published when
// the controller or its list entry cannot be made.
static void ControllerEvdev_attach(
	Window *w, LWindow *lwin, U64 slotIndex, I32 fd, U64 deviceId, U64 inode, const ControllerEvdev *state
) {

	Controller controller = { 0 };

	if(!Controller_create(&controller, Platform_instance->alloc, NULL)) {
		close(fd);
		return;
	}

	U64 deviceIndex = w->devices.length;

	for(U64 i = 0; i < w->devices.length; ++i) {

		if(w->devices.ptr[i].type == EInputDeviceType_Undefined) {
			deviceIndex = i;
			break;
		}
	}

	if(deviceIndex == w->devices.length) {

		if(!ListInputDevice_pushBack(&w->devices, controller, Platform_instance->alloc, NULL)) {
			InputDevice_free(&controller, Platform_instance->alloc);
			close(fd);
			return;
		}
	}

	else w->devices.ptrNonConst[deviceIndex] = controller;

	controller = (Controller) { 0 };    //The list owns the controller now

	ControllerEvdevSlot *slot = &lwin->padSlots[slotIndex];
	slot->state = *state;

	Controller *dev = &w->devices.ptrNonConst[deviceIndex];
	U8 records[SNAPSHOT_BYTES];
	U64 length = 0;

	Bool s_uccess = ControllerEvdev_snapshotRecords(fd, &slot->state, records, sizeof(records), &length);
	s_uccess = s_uccess && ControllerEvdev_decode(&slot->state, dev, Buffer_createRefConst(records, length), NULL);

	if(!s_uccess) {
		ControllerEvdev_clearDevice(w, (U32) deviceIndex);
		close(fd);
		return;
	}

	slot->live = true;
	slot->fd = fd;
	slot->deviceId = deviceId;
	slot->inode = inode;
	slot->deviceIndex = (U32) deviceIndex;

	if(w->callbacks.onDeviceAdd)
		w->callbacks.onDeviceAdd(w, dev);
}

//The one reasoned access notice a window gets; the reader keeps working where it can.
static void ControllerEvdev_warnAccess(LWindow *lwin) {

	if(lwin->padAccessWarned)
		return;

	lwin->padAccessWarned = true;
	Log_warnLnx("ControllerEvdev_scan()::w no access to the pad device directory, pads stay unavailable.");
}

//Fills free slots from the qualifying nodes of the pad directory that no slot reads yet, in directory order.
//A missing directory is normal; access denied is reported once per window; other failed candidates share one line.
static void ControllerEvdev_scan(Window *w, LWindow *lwin) {

	U64 slotIndex = ControllerEvdev_freeSlot(lwin);

	if(slotIndex == CONTROLLER_EVDEV_MAX_PADS)
		return;

	DIR *dir = opendir(PAD_DIRECTORY);

	if(!dir) {
		if(errno == EACCES || errno == EPERM)
			ControllerEvdev_warnAccess(lwin);
		return;
	}

	Bool setupFailedSeen = false;

	for(const struct dirent *entry = readdir(dir); entry; entry = readdir(dir)) {

		if(slotIndex == CONTROLLER_EVDEV_MAX_PADS)
			break;

		if(!ControllerEvdev_isPadNode(entry->d_name))
			continue;

		ControllerEvdev state = { 0 };
		U64 deviceId = 0, inode = 0;
		Bool setupFailed = false;

		const I32 fd = ControllerEvdev_openPad(dirfd(dir), entry->d_name, &state, &deviceId, &inode, &setupFailed);

		if(fd < 0) {
			setupFailedSeen = setupFailedSeen || setupFailed;
			continue;
		}

		if(ControllerEvdev_holdsNode(lwin, deviceId, inode)) {
			close(fd);
			continue;
		}

		ControllerEvdev_attach(w, lwin, slotIndex, fd, deviceId, inode, &state);
		slotIndex = ControllerEvdev_freeSlot(lwin);
	}

	closedir(dir);

	if(setupFailedSeen)
		Log_warnLnx("ControllerEvdev_scan()::w a gamepad node could not be set up. It is skipped.");
}

//What a node holds now replaces the records that were suppressed, and only the changes reach the callbacks.
//False when the node can no longer be queried, which is how a vanished pad comes off.
static Bool ControllerEvdev_resnapshot(Window *w, ControllerEvdevSlot *slot, Controller *dev) {

	U8 records[SNAPSHOT_BYTES];
	U64 length = 0;

	if(!ControllerEvdev_snapshotRecords(slot->fd, &slot->state, records, sizeof(records), &length))
		return false;

	slot->state.dropping = false;    //Suppression ends before the snapshot, so its changes are delivered
	slot->state.resnapshot = false;

	return ControllerEvdev_apply(&slot->state, dev, w, Buffer_createRefConst(records, length), NULL);
}

//One attached pad's events, applied to its controller. False when the node is gone and only that device comes off.
static Bool ControllerEvdev_readDevice(Window *w, ControllerEvdevSlot *slot) {

	U8 records[PAD_RECORD_BYTES];

	for(U64 attempt = 0; attempt < PAD_READ_LIMIT; ++attempt) {

		const ssize_t got = read(slot->fd, records, sizeof(records));

		if(got == 0)
			return false;                     //EOF: the node is gone

		if(got < 0) {

			if(errno == EINTR)
				continue;

			if(errno == EAGAIN || errno == EWOULDBLOCK) {

				if(!slot->state.resnapshot)
					return true;

				Controller *dev = &w->devices.ptrNonConst[slot->deviceIndex];
				return ControllerEvdev_resnapshot(w, slot, dev);
			}

			return false;                     //The node is gone or the read can never succeed
		}

		if((U64) got % EVENT_BYTES != 0)
			return false;                     //A torn record means the stream cannot be trusted

		if(slot->state.resnapshot)
			continue;                         //Stale records, dropped until the node drains

		Controller *dev = &w->devices.ptrNonConst[slot->deviceIndex];
		const Buffer buffer = Buffer_createRef(records, (U64) got);

		if(!ControllerEvdev_apply(&slot->state, dev, w, buffer, NULL))
			return false;
	}

	return true;
}

//One pad comes off. Held values are released only when the caller did not do that already; then the window is told
// the device is removed while the entry is still valid, and the slot and the list entry are left undefined.
static void ControllerEvdev_detachDevice(Window *w, LWindow *lwin, U64 slotIndex, Bool release) {

	ControllerEvdevSlot *slot = &lwin->padSlots[slotIndex];
	const U32 deviceIndex = slot->deviceIndex;
	InputDevice *dev = &w->devices.ptrNonConst[deviceIndex];

	if(dev->type != EInputDeviceType_Undefined) {

		if(release)
			LWindow_resetDeviceInput(w, dev);

		if(w->callbacks.onDeviceRemove)
			w->callbacks.onDeviceRemove(w, dev);
	}

	if(slot->fd >= 0)
		close(slot->fd);

	*slot = (ControllerEvdevSlot) { 0 };
	ControllerEvdev_clearDevice(w, deviceIndex);
}

//The directory watch for this window, best effort. A failure keeps the retry cadence and the scan still runs.
static void ControllerEvdev_openWatch(LWindow *lwin) {

	const I32 fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);

	if(fd < 0) {
		lwin->padRetrySteps = WATCH_RETRY_STEPS;
		return;
	}

	const U32 mask = IN_CREATE | IN_MOVED_TO | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF;

	if(inotify_add_watch(fd, PAD_DIRECTORY, mask) < 0) {
		close(fd);
		lwin->padRetrySteps = WATCH_RETRY_STEPS;
		return;
	}

	lwin->padWatchFd = fd;
	lwin->padRetrySteps = 0;
}

//Stops watching the directory; a fresh watch and a scan follow on the next eligible step.
static void ControllerEvdev_closeWatch(LWindow *lwin) {

	if(lwin->padWatchFd >= 0)
		close(lwin->padWatchFd);

	lwin->padWatchFd = -1;
	lwin->padRetrySteps = 0;
	lwin->padScanDue = true;
}

//Drains the watch, at most four nonblocking reads, and leaves what it means in the window's flags.
static void ControllerEvdev_drainWatch(LWindow *lwin) {

	_Alignas(struct inotify_event) U8 records[WATCH_RECORD_BYTES];

	for(U64 attempt = 0; attempt < WATCH_READ_LIMIT; ++attempt) {

		const ssize_t got = read(lwin->padWatchFd, records, sizeof(records));

		if(got == 0) {
			ControllerEvdev_closeWatch(lwin);   //EOF: the watch is gone
			return;
		}

		if(got < 0) {

			if(errno == EINTR)
				continue;

			if(errno == EAGAIN || errno == EWOULDBLOCK)
				return;

			ControllerEvdev_closeWatch(lwin);   //A hard failure; the next step opens a new watch
			return;
		}

		Bool rearm = false;
		ControllerEvdev_parseWatch(Buffer_createRef(records, (U64) got), &lwin->padScanDue, &rearm);

		if(rearm) {
			ControllerEvdev_closeWatch(lwin);
			return;
		}
	}
}

void ControllerEvdev_parseWatch(Buffer records, Bool *scanDue, Bool *rearm) {

	if(!scanDue || !rearm)
		return;

	const U64 length = Buffer_length(records);
	const U64 headerBytes = (U64) sizeof(struct inotify_event);
	U64 offset = 0;

	while(offset + headerBytes <= length) {

		const U32 mask = Buffer_readU32(records, offset + 4, NULL, NULL);
		const U64 recordBytes = headerBytes + Buffer_readU32(records, offset + 12, NULL, NULL);

		if(recordBytes > length - offset) {
			*rearm = true;      //A name that runs past the buffer is not a record we can trust
			return;
		}

		*scanDue = true;

		if(mask & (IN_IGNORED | IN_DELETE_SELF | IN_MOVE_SELF)) {
			*rearm = true;      //The watch itself is gone; a new one is wanted
			return;
		}

		offset += recordBytes;
	}

	if(offset != length)
		*rearm = true;          //A header that does not fit
}

void ControllerEvdev_service(Window *w, LWindow *lwin) {

	if(lwin->padWatchFd < 0) {

		//Unwatched: setup and a scan are retried every 120 eligible steps; a scan due from acquisition comes first
		if(!lwin->padScanDue) {

			if(lwin->padRetrySteps) {
				--lwin->padRetrySteps;
				return;
			}

			lwin->padScanDue = true;
		}

		ControllerEvdev_openWatch(lwin);
	}

	if(lwin->padWatchFd >= 0)
		ControllerEvdev_drainWatch(lwin);

	Bool disconnected = false;

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i) {

		if(lwin->padSlots[i].live && !ControllerEvdev_readDevice(w, &lwin->padSlots[i])) {
			ControllerEvdev_detachDevice(w, lwin, i, true);
			disconnected = true;
		}
	}

	//One scan covers everything the watch and the reads asked for, a pad that came off included
	if(lwin->padScanDue || disconnected) {
		lwin->padScanDue = false;
		ControllerEvdev_scan(w, lwin);
	}
}

void ControllerEvdev_detach(Window *w, LWindow *lwin) {

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i) {
		if(lwin->padSlots[i].live)
			ControllerEvdev_detachDevice(w, lwin, i, false);    //The focus loss released the values itself
	}

	ControllerEvdev_closeWatch(lwin);

	lwin->padScanDue = false;
	lwin->padRetrySteps = 0;
}

void ControllerEvdev_closeFds(LWindow *lwin) {

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i) {
		if(lwin->padSlots[i].live && lwin->padSlots[i].fd >= 0)
			close(lwin->padSlots[i].fd);
		lwin->padSlots[i] = (ControllerEvdevSlot) { 0 };
	}

	if(lwin->padWatchFd >= 0)
		close(lwin->padWatchFd);

	lwin->padWatchFd = -1;
	lwin->padRetrySteps = 0;
	lwin->padScanDue = false;
}
