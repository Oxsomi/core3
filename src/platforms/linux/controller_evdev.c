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

//The Y sticks flip so up is positive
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

static Bool ControllerEvdev_validate(
	const ControllerEvdev *state,
	const Controller *controller,
	const Window *window,
	U64 bytes,
	U32 byteArg,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!state)
		retError(clean, Error_nullPointer(0, "ControllerEvdev_validate()::state is required"));

	if(!controller)
		retError(clean, Error_nullPointer(1, "ControllerEvdev_validate()::controller is required"));

	if(byteArg == 3 && !window)
		retError(clean, Error_nullPointer(2, "ControllerEvdev_apply()::window is required"));

	if (
		controller->type != EInputDeviceType_Controller || controller->axes != EControllerAxis_Count ||
		controller->buttons != EControllerButton_Count
	)
		retError(clean, Error_invalidParameter(
			1, 0, "ControllerEvdev_validate()::controller isn't from Controller_create()"
		));

	if(bytes % EVENT_BYTES != 0)
		retError(clean, Error_invalidParameter(
			byteArg, 1, "ControllerEvdev_validate()::events isn't a multiple of 24 bytes"
		));

	for(U16 i = 0; i < EControllerAxis_Count; ++i) {
		const ControllerEvdevRange *range = &state->ranges[i];

		if(range->min > range->max)
			retError(clean, Error_invalidParameter(
				0, 2, "ControllerEvdev_validate()::state has a range with min > max"
			));
	}

clean:
	return s_uccess;
}

//Some pads report a direction both as a key and through a hat.
static void ControllerEvdev_direction(ControllerEvdev *state, Controller *controller, U16 local, Bool hat, Bool down) {

	const U16 index = local - (EControllerButton_DpadUp - EControllerButton_Begin);

	if(hat)
		state->dpadHats[index] = down;

	else state->dpadKeys[index] = down;

	ControllerEvdev_setButton(controller, local, state->dpadHats[index] || state->dpadKeys[index]);
}

//One event record onto the controller. Every other type and code is ignored.
static void ControllerEvdev_step(
	ControllerEvdev *state, Controller *controller, U16 type, U16 code, I32 value
) {

	//While dropping, every event up to and including the next report marker is skipped
	if(state->dropping) {
		if(type == EV_SYN && code == SYN_REPORT)
			state->dropping = false;
		return;
	}

	if(type == EV_SYN) {
		if(code == SYN_DROPPED)
			state->dropping = true;
	}

	else if(type == EV_KEY) {

		if(value != 0 && value != 1)
			return;

		const Bool down = value == 1;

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

			if(buttonCodes[j] != code)
				continue;

			if(j >= EControllerButton_DpadUp - EControllerButton_Begin)
				ControllerEvdev_direction(state, controller, j, false, down);

			else ControllerEvdev_setButton(controller, j, down);

			break;
		}
	}

	else if(type == EV_ABS) {

		if(code == hatCodes[0] || code == hatCodes[1]) {

			if(value < -1 || value > 1)
				return;

			const U16 first = (code == hatCodes[0] ? EControllerButton_DpadLeft : EControllerButton_DpadUp)
				- EControllerButton_Begin;

			ControllerEvdev_direction(state, controller, first, true, value == -1);
			ControllerEvdev_direction(state, controller, first + 1, true, value == 1);
			return;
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

static void ControllerEvdev_record(ControllerEvdev *state, Controller *controller, Buffer events, U64 off) {

	const U16 type = Buffer_readU16(events, off + 16, NULL, NULL);
	const U16 code = Buffer_readU16(events, off + 18, NULL, NULL);
	const I32 value = Buffer_readI32(events, off + 20, NULL, NULL);

	ControllerEvdev_step(state, controller, type, code, value);
}

Bool ControllerEvdev_decode(ControllerEvdev *state, Controller *controller, Buffer events, Error *e_rr) {

	const U64 length = Buffer_length(events);

	if(!ControllerEvdev_validate(state, controller, NULL, length, 2, e_rr))
		return false;

	for(U64 off = 0; off < length; off += EVENT_BYTES)
		ControllerEvdev_record(state, controller, events, off);

	return true;
}

typedef struct ControllerEvdevValues {
	Bool buttons[EControllerButton_Count];
	F32 axes[EControllerAxis_Count];
} ControllerEvdevValues;

static void ControllerEvdev_capture(Controller *controller, ControllerEvdevValues *values) {

	for(U16 i = 0; i < EControllerButton_Count; ++i)
		values->buttons[i] = InputDevice_getCurrentState(
			controller, InputDevice_createHandle(controller, i, EInputType_Button)
		);

	for(U16 i = 0; i < EControllerAxis_Count; ++i)
		values->axes[i] = InputDevice_getCurrentAxis(
			controller, InputDevice_createHandle(controller, i, EInputType_Axis)
		);
}

static Controller *ControllerEvdev_notify(Window *w, LWindowDeviceRef ref, const ControllerEvdevValues *before) {

	Controller *dev = LWindow_resolveDevice(w, ref);

	for(U16 i = 0; dev && w->callbacks.onDeviceButton && i < EControllerButton_Count; ++i) {

		const InputHandle handle = InputDevice_createHandle(dev, i, EInputType_Button);
		const Bool down = InputDevice_getCurrentState(dev, handle);

		if(down != before->buttons[i]) {
			w->callbacks.onDeviceButton(w, dev, handle, down);
			dev = LWindow_resolveDevice(w, ref);
		}
	}

	for(U16 i = 0; dev && w->callbacks.onDeviceAxis && i < EControllerAxis_Count; ++i) {

		const InputHandle handle = InputDevice_createHandle(dev, i, EInputType_Axis);
		const F32 value = InputDevice_getCurrentAxis(dev, handle);

		if(value != before->axes[i]) {
			w->callbacks.onDeviceAxis(w, dev, handle, value);
			dev = LWindow_resolveDevice(w, ref);
		}
	}

	return dev;
}

Bool ControllerEvdev_apply(ControllerEvdev *state, Controller *controller, Window *window, Buffer events, Error *e_rr) {

	const U64 length = Buffer_length(events);

	if(!ControllerEvdev_validate(state, controller, window, length, 3, e_rr))
		return false;

	const LWindowDeviceRef ref = LWindow_trackDevice(window, controller);

	for(U64 off = 0; off < length && !state->resnapshot && controller; off += EVENT_BYTES) {

		if(state->dropping) {
			ControllerEvdev_record(state, controller, events, off);
			state->resnapshot = !state->dropping;
			continue;
		}

		ControllerEvdevValues before;
		ControllerEvdev_capture(controller, &before);
		ControllerEvdev_record(state, controller, events, off);
		controller = ControllerEvdev_notify(window, ref, &before);
	}

	return true;
}

//The pad node directory and the reader's budgets.

static const C8 *ControllerEvdev_directory(const LWindow *lwin) {
	return lwin->padReader ? lwin->padReader->directory : "/dev/input";
}

static const U64 PAD_READ_LIMIT = 4;         //reads per attached device per step
static const U64 WATCH_READ_LIMIT = 4;       //watch reads per step
static const U64 WATCH_RETRY_STEPS = 120;    //eligible steps between setup and scan retries while unwatched

enum {
	PAD_RECORD_BYTES = 64 * 24,          //64 event records
	WATCH_RECORD_BYTES = 4096            //one aligned watch read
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

static Bool ControllerEvdev_hasCode(const U8 *bits, U16 code) {
	return (bits[code / 8] & (1u << (code % 8))) != 0;
}

static I32 ControllerEvdev_query(const LWindow *lwin, I32 fd, U64 request, void *result) {
	return lwin->padReader ? lwin->padReader->query(fd, request, result) : ioctl(fd, request, result);
}

//On acquisition the capability bitmap tells us which ranges to query. A later failed query of a supported
// axis means the snapshot is incomplete, so the caller drops this pad.
static Bool ControllerEvdev_readSnapshot(
	const LWindow *lwin, I32 fd, ControllerEvdev *state, const U8 *supported, ControllerEvdevSnapshot *sample
) {

	U8 keyBits[(KEY_CNT + 7) / 8] = { 0 };

	if(ControllerEvdev_query(lwin, fd, EVIOCGKEY(sizeof(keyBits)), keyBits) < 0)
		return false;

	for(U16 i = 0; i < EControllerButton_Count; ++i)
		sample->buttons[i] = ControllerEvdev_hasCode(keyBits, buttonCodes[i]);

	for(U16 i = 0; i < 2; ++i)
		sample->triggers[i] = ControllerEvdev_hasCode(keyBits, triggerCodes[i]);

	for(U16 i = 0; i < EControllerAxis_Count; ++i) {

		ControllerEvdevRange *range = &state->ranges[i];

		if(supported ? !ControllerEvdev_hasCode(supported, absCodes[i]) : range->min == range->max)
			continue;

		struct input_absinfo info;

		if(ControllerEvdev_query(lwin, fd, EVIOCGABS(absCodes[i]), &info) < 0 || info.minimum > info.maximum)
			return false;

		*range = (ControllerEvdevRange) { info.minimum, info.maximum };
		sample->axes[i] = info.value;
	}

	for(U16 i = 0; i < 2; ++i) {

		if(supported)
			state->hasHat[i] = ControllerEvdev_hasCode(supported, hatCodes[i]);

		if(!state->hasHat[i])
			continue;

		struct input_absinfo info;

		if(ControllerEvdev_query(lwin, fd, EVIOCGABS(hatCodes[i]), &info) < 0 || info.minimum > info.maximum)
			return false;

		sample->hats[i] = info.value;
	}

	return true;
}

//Reconcile the entire sample before notifying. A direction can change source without changing value.
void ControllerEvdev_applySnapshot(
	ControllerEvdev *state, Controller *controller, Window *window, const ControllerEvdevSnapshot *sample
) {

	ControllerEvdevValues before;

	if(window)
		ControllerEvdev_capture(controller, &before);

	state->dropping = false;
	state->resnapshot = false;

	for(U16 i = 0; i < EControllerButton_Count; ++i)
		ControllerEvdev_step(state, controller, EV_KEY, buttonCodes[i], sample->buttons[i]);

	for(U16 i = 0; i < 2; ++i)
		ControllerEvdev_step(state, controller, EV_KEY, triggerCodes[i], sample->triggers[i]);

	for(U16 i = 0; i < 2; ++i)
		if(state->hasHat[i])
			ControllerEvdev_step(state, controller, EV_ABS, hatCodes[i], sample->hats[i]);

	for(U16 i = 0; i < EControllerAxis_Count; ++i)
		ControllerEvdev_step(state, controller, EV_ABS, absCodes[i], sample->axes[i]);

	if(window)
		ControllerEvdev_notify(window, LWindow_trackDevice(window, controller), &before);
}

typedef enum EControllerEvdevProbe {
	EControllerEvdevProbe_Ignore,
	EControllerEvdevProbe_Denied,
	EControllerEvdevProbe_Failed,
	EControllerEvdevProbe_Pad
} EControllerEvdevProbe;

static EControllerEvdevProbe ControllerEvdev_failure() {
	return errno == EACCES || errno == EPERM ? EControllerEvdevProbe_Denied : EControllerEvdevProbe_Failed;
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

static Controller *ControllerEvdev_device(Window *w, const ControllerEvdevSlot *slot) {
	const LWindowDeviceRef ref = { .index = slot->deviceIndex, .stateId = slot->stateId };
	Controller *dev = LWindow_resolveDevice(w, ref);
	return dev && dev->type == EInputDeviceType_Controller ? dev : NULL;
}

//Publishes an opened pad in a free slot: the controller moves into the window's device list, the pad's current
// values go through the decoder, and only then does the window hear about the device. Nothing is published when
// the controller or its list entry cannot be made.
static Bool ControllerEvdev_attach(
	Window *w, ControllerEvdevSlot *slot, ControllerEvdevSlot candidate, const ControllerEvdevSnapshot *sample
) {

	Controller controller = { 0 };
	Error err = Error_none();

	if(!Controller_create(&controller, Platform_instance->alloc, &err))
		return false;

	ControllerEvdev_applySnapshot(&candidate.state, &controller, NULL, sample);
	U64 deviceIndex = w->devices.length;

	for(U64 i = 0; i < w->devices.length; ++i) {

		if(w->devices.ptr[i].type == EInputDeviceType_Undefined) {
			deviceIndex = i;
			break;
		}
	}

	if(deviceIndex == w->devices.length) {

		if(!ListInputDevice_pushBack(&w->devices, controller, Platform_instance->alloc, &err)) {
			InputDevice_free(&controller, Platform_instance->alloc);
			return false;
		}
	}

	else w->devices.ptrNonConst[deviceIndex] = controller;

	candidate.live = true;
	candidate.deviceIndex = (U32) deviceIndex;
	candidate.stateId = (U64) controller.states.ptr;
	controller = (Controller) { 0 };    //The list owns the controller now
	*slot = candidate;

	if(w->callbacks.onDeviceAdd)
		w->callbacks.onDeviceAdd(w, &w->devices.ptrNonConst[deviceIndex]);

	return true;
}

static EControllerEvdevProbe ControllerEvdev_probe(Window *w, LWindow *lwin, U64 slotIndex, I32 fd) {

	struct stat st;

	if(fstat(fd, &st) < 0)
		return ControllerEvdev_failure();

	if(!S_ISCHR(st.st_mode) || ControllerEvdev_holdsNode(lwin, (U64) st.st_dev, (U64) st.st_ino))
		return EControllerEvdevProbe_Ignore;

	U8 keys[(KEY_CNT + 7) / 8] = { 0 };
	U8 axes[(ABS_CNT + 7) / 8] = { 0 };

	if(ControllerEvdev_query(lwin, fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0)
		return ControllerEvdev_failure();

	if(!ControllerEvdev_hasCode(keys, BTN_GAMEPAD))
		return EControllerEvdevProbe_Ignore;

	if(ControllerEvdev_query(lwin, fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes) < 0)
		return ControllerEvdev_failure();

	ControllerEvdevSlot candidate = (ControllerEvdevSlot) {
		.fd = fd, .deviceId = (U64) st.st_dev, .inode = (U64) st.st_ino
	};

	ControllerEvdevSnapshot sample = { 0 };
	errno = 0;

	if(!ControllerEvdev_readSnapshot(lwin, fd, &candidate.state, axes, &sample))
		return ControllerEvdev_failure();

	return ControllerEvdev_attach(w, &lwin->padSlots[slotIndex], candidate, &sample) ?
		EControllerEvdevProbe_Pad : EControllerEvdevProbe_Failed;
}

//The one reasoned access notice a window gets; the reader keeps working where it can.
static void ControllerEvdev_warnAccess(LWindow *lwin, const C8 *path) {

	if(lwin->padAccessWarned)
		return;

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i)
		if(lwin->padSlots[i].live)
			return;

	lwin->padAccessWarned = true;
	Log_warnLnx("ControllerEvdev_scan() access denied to %s, some gamepads may be unavailable.", path);
}

//Fills free slots from the qualifying nodes of the pad directory that no slot reads yet, in directory order.
//A missing directory is normal; access denied is reported once per window; other failed candidates share one line.
static void ControllerEvdev_scan(Window *w, LWindow *lwin) {

	U64 slotIndex = ControllerEvdev_freeSlot(lwin);

	if(slotIndex == CONTROLLER_EVDEV_MAX_PADS)
		return;

	const C8 *path = ControllerEvdev_directory(lwin);
	DIR *dir = opendir(path);

	if(!dir) {
		if(errno == EACCES || errno == EPERM)
			ControllerEvdev_warnAccess(lwin, path);
		return;
	}

	Bool setupFailedSeen = false, denied = false;

	for(const struct dirent *entry = readdir(dir); entry; entry = readdir(dir)) {

		if(slotIndex == CONTROLLER_EVDEV_MAX_PADS)
			break;

		if(!ControllerEvdev_isPadNode(entry->d_name))
			continue;

		const I32 fd = lwin->padReader ? lwin->padReader->openNode(dirfd(dir), entry->d_name) :
			openat(dirfd(dir), entry->d_name, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);

		if(fd < 0 && (errno == ENOENT || errno == ENODEV || errno == ENXIO))
			continue;

		const EControllerEvdevProbe result = fd < 0 ?
			ControllerEvdev_failure() : ControllerEvdev_probe(w, lwin, slotIndex, fd);

		if(result == EControllerEvdevProbe_Denied)
			denied = true;

		if(result == EControllerEvdevProbe_Failed)
			setupFailedSeen = true;

		if(fd >= 0 && result != EControllerEvdevProbe_Pad)
			close(fd);

		slotIndex = ControllerEvdev_freeSlot(lwin);
	}

	closedir(dir);

	if(denied)
		ControllerEvdev_warnAccess(lwin, path);

	if(setupFailedSeen)
		Log_warnLnx("ControllerEvdev_scan()::w a gamepad node could not be set up. It is skipped.");
}

//What a node holds now replaces the records that were suppressed, and only the changes reach the callbacks.
//False when the node can no longer be queried, which is how a vanished pad comes off.
static Bool ControllerEvdev_resnapshot(Window *w, const LWindow *lwin, ControllerEvdevSlot *slot, Controller *dev) {

	ControllerEvdevSnapshot sample = { 0 };

	if(!ControllerEvdev_readSnapshot(lwin, slot->fd, &slot->state, NULL, &sample))
		return false;

	ControllerEvdev_applySnapshot(&slot->state, dev, w, &sample);
	return true;
}

//One attached pad's events, applied to its controller. False when the node is gone and only that device comes off.
static Bool ControllerEvdev_readDevice(Window *w, const LWindow *lwin, ControllerEvdevSlot *slot) {

	U8 records[PAD_RECORD_BYTES];

	const U64 stateId = slot->stateId;

	for(U64 attempt = 0; attempt < PAD_READ_LIMIT; ++attempt) {

		if(!slot->live || stateId != slot->stateId)
			return true;

		Controller *dev = ControllerEvdev_device(w, slot);

		if(!dev)
			return false;

		const ssize_t got = read(slot->fd, records, sizeof(records));

		if(got == 0)
			return false;                     //EOF: the node is gone

		if(got < 0) {

			if(errno == EINTR)
				continue;

			if(errno == EAGAIN || errno == EWOULDBLOCK)
				return !slot->state.resnapshot || ControllerEvdev_resnapshot(w, lwin, slot, dev);

			return false;                     //The node is gone or the read can never succeed
		}

		if((U64) got % EVENT_BYTES != 0)
			return false;                     //A torn record means the stream cannot be trusted

		if(slot->state.resnapshot)
			continue;                         //Stale records, dropped until the node drains

		const Buffer buffer = Buffer_createRef(records, (U64) got);

		if(!ControllerEvdev_apply(&slot->state, dev, w, buffer, NULL))
			return false;
	}

	return true;
}

//One pad comes off. Held values are released only when the caller did not do that already; then the window is told
// the device is removed while the entry is still valid, and the slot and the list entry are left undefined.
static void ControllerEvdev_detachDevice(Window *w, LWindow *lwin, U64 slotIndex, Bool release) {

	const ControllerEvdevSlot slot = lwin->padSlots[slotIndex];
	lwin->padSlots[slotIndex] = (ControllerEvdevSlot) { .fd = -1 };

	if(slot.fd >= 0)
		close(slot.fd);

	Controller *dev = ControllerEvdev_device(w, &slot);

	if(release && dev) {
		LWindow_resetDeviceInput(w, dev);
		dev = ControllerEvdev_device(w, &slot);
	}

	if(dev && w->callbacks.onDeviceRemove) {
		w->callbacks.onDeviceRemove(w, dev);
		dev = ControllerEvdev_device(w, &slot);
	}

	if(dev)
		InputDevice_free(dev, Platform_instance->alloc);
}

//The directory watch for this window, best effort. A failure keeps the retry cadence and the scan still runs.
static void ControllerEvdev_openWatch(LWindow *lwin) {

	const I32 fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);

	if(fd < 0) {
		lwin->padRetrySteps = WATCH_RETRY_STEPS;
		return;
	}

	const U32 mask = IN_CREATE | IN_MOVED_TO | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF;

	if(inotify_add_watch(fd, ControllerEvdev_directory(lwin), mask) < 0) {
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

		//Only discovery backs off. A pad already attached still needs its reads every step.
		if(lwin->padRetrySteps)
			--lwin->padRetrySteps;

		if(lwin->padScanDue || !lwin->padRetrySteps) {
			lwin->padScanDue = true;
			ControllerEvdev_openWatch(lwin);
		}
	}

	const Bool watching = lwin->padWatchFd >= 0;

	if(watching)
		ControllerEvdev_drainWatch(lwin);

	Bool disconnected = false;

	for(U64 i = 0; i < CONTROLLER_EVDEV_MAX_PADS; ++i) {

		if(lwin->padSlots[i].live && !ControllerEvdev_readDevice(w, lwin, &lwin->padSlots[i])) {
			ControllerEvdev_detachDevice(w, lwin, i, true);
			disconnected = true;
		}
	}

	//One scan covers everything the watch and the reads asked for, a pad that came off included
	if((lwin->padScanDue || disconnected) && (!watching || lwin->padWatchFd >= 0)) {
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
		lwin->padSlots[i] = (ControllerEvdevSlot) { .fd = -1 };
	}

	if(lwin->padWatchFd >= 0)
		close(lwin->padWatchFd);

	lwin->padWatchFd = -1;
	lwin->padRetrySteps = 0;
	lwin->padScanDue = false;
}
