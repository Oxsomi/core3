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

//platforms/osx/owindow.c

#include "types/container/list_impl.h"
#include "types/container/buffer.h"
#include "platforms/window.h"
#include "platforms/window_manager.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "platforms/input_device.h"
#include "platforms/keyboard.h"
#include "platforms/mouse.h"
#include "platforms/monitor.h"
#include "types/base/time.h"

U32 Window_extSize = 0;

Bool OWindow_initSize(Window *w, I32x2 size, Error *e_rr) {
	(void) w; (void) size; (void) e_rr;
	Bool s_uccess = true;
	retError(clean, Error_unimplemented(0, "OWindow_initSize() is unimplemented"));        //TODO:
clean:
	return s_uccess;
}

/*
void OWindow_updateMonitors(Window *w) {

	//TODO: Query monitors

	if(w->callbacks.onMonitorChange)
		w->callbacks.onMonitorChange(w);
}

Error WWindow_initSize(Window *w, I32x2 size) {

	if(w->nativeData) {
		DeleteObject((HGDIOBJ) w->nativeData);
		w->nativeData = NULL;
	}

	HDC screen = NULL;
	Error err = Error_none();

	if(w->hint & EWindowHint_ProvideCPUBuffer) {

		screen = GetDC(w->nativeHandle);

		if(!screen)
			gotoIfError(clean, Error_platformError(2, GetLastError(), "WWindow_initSize() GetDC failed"));

		//TODO: Support something other than RGBA8

		BITMAPINFO bmi = (BITMAPINFO) {
			.bmiHeader = {
				.biSize = sizeof(BITMAPINFOHEADER),
				.biWidth = (DWORD) I32x2_x(size),
				.biHeight = (DWORD) I32x2_y(size),
				.biPlanes = 1,
				.biBitCount = 32,
				.biCompression = BI_RGB
			}
		};

		w->nativeData = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, (void**) &w->cpuVisibleBuffer.ptr, NULL, 0);

		if(!screen)
			gotoIfError(clean, Error_platformError(3, GetLastError(), "WWindow_initSize() CreateDIBSection failed"));

		//Manually set it to be a reference
		//This makes it so we don't free it, because we don't own the memory

		w->cpuVisibleBuffer = Buffer_createRef(
			w->cpuVisibleBuffer.ptrNonConst, (U64)bmi.bmiHeader.biWidth * bmi.bmiHeader.biHeight * 4
		);

		ReleaseDC(w->nativeHandle, screen);
		screen = NULL;
	}

clean:

	if(screen)
		ReleaseDC(w->nativeHandle, screen);

	return err;
}

LRESULT CALLBACK WWindow_onCallback(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {

	Window *w = (Window*) GetWindowLongPtrW(hwnd, 0);

	if(!w)
		return DefWindowProc(hwnd, message, wParam, lParam);

	switch (message) {

		case WM_QUIT:
		case WM_CLOSE:
			w->flags |= EWindowFlags_ShouldTerminate;
			return 0;

		case WM_CREATE:
			break;

		//Setting focus

		case WM_SETFOCUS:
		case WM_KILLFOCUS:

			if(message == WM_SETFOCUS)
				w->flags |= EWindowFlags_IsFocussed;

			else {

				//Reset keys to avoid them hanging.

				for (U64 i = 0; i < w->devices.length; ++i) {

					InputDevice *dev = &w->devices.ptrNonConst[i];

					//Reset buttons

					for (U16 j = 0; j < dev->buttons; ++j) {

						InputHandle handle = InputDevice_createHandle(*dev, j, EInputType_Button);

						EInputState prevState = InputDevice_getState(*dev, handle);

						if(prevState & EInputState_Curr) {

							InputDevice_setCurrentState(*dev, handle, false);
							EInputState newState = InputDevice_getState(*dev, handle);

							if(prevState != newState && w->callbacks.onDeviceButton)
								w->callbacks.onDeviceButton(w, dev, handle, false);
						}
					}

					//Reset axes

					for (U16 j = 0; j < dev->axes; ++j) {

						InputAxis axis = *InputDevice_getAxis(*dev, j);

						if(!axis.resetOnInputLoss)
							continue;

						InputHandle handle = InputDevice_createHandle(*dev, j, EInputType_Axis);

						F32 prevStatef = InputDevice_getCurrentAxis(*dev, handle);

						if (prevStatef) {

							InputDevice_setCurrentAxis(*dev, handle, 0);

							if(w->callbacks.onDeviceAxis)
								w->callbacks.onDeviceAxis(w, dev, handle, 0);
						}
					}

					//Reset flags that might've been set

					dev->flags = 0;
				}

				w->flags &= ~EWindowFlags_IsFocussed;
			}

			if(w->callbacks.onUpdateFocus)
				w->callbacks.onUpdateFocus(w);

			break;

		case WM_DISPLAYCHANGE:
			WWindow_updateMonitors(w);
			break;

		//Input handling

		case WM_CHAR: {

			Buffer buf = Buffer_createRef(w->buffer, sizeof(w->buffer));
			UnicodeCodePoint typed = 0;
			Bool clearBuffer = true;

			//Single char

			if (wParam <= 0xD7FF)
				typed = (UnicodeCodePoint) wParam;

			//First char

			else if (wParam < 0xDC00) {                //Cache for final char
				((U16*)buf.ptr)[0] = (U16)wParam;
				clearBuffer = false;
			}

			//Second char

			else if(wParam < 0xE000 && buf.ptr[0]) {

				((U16*)buf.ptr)[1] = (U16)wParam;

				//Now it's time to translate this from UTF16

				UnicodeCodePointInfo codepoint = (UnicodeCodePointInfo) { 0 };
				if (!Buffer_readAsUTF16(buf, 0, &codepoint).genericError)
					typed = codepoint.index;
			}

			if(typed && w->callbacks.onTypeChar) {

				//Translate to UTF8

				U8 bytes = 0;
				Error err = Buffer_writeAsUTF8(buf, 0, typed, &bytes);
				((C8*)buf.ptr)[bytes] = '\0';

				if(!err.genericError)
					w->callbacks.onTypeChar(w, CharString_createRefSizedConst((const C8*)buf.ptr, bytes, true));
			}

			if(clearBuffer)
				((C8*)buf.ptr)[0] = '\0';        //Clear buffer

			break;
		}

		case WM_INPUT: {

			RAWINPUT raw;
			U32 rawSiz = (U32) sizeof(raw);
			if (!GetRawInputData((HRAWINPUT)lParam, RID_INPUT, (U8*) &raw, &rawSiz, sizeof(RAWINPUTHEADER))) {

				Error_printx(
					Error_platformError(0, GetLastError(), "WWindow_onCallback() GetRawInputData failed"),
					ELogLevel_Error, ELogOptions_Default
				);

				Log_errorx(ELogOptions_Default, "Couldn't get raw input");
				break;
			}

			RAWINPUT *data = &raw;

			//Grab device from the list

			InputDevice *dev = w->devices.ptrNonConst;
			InputDevice *end = ListInputDevice_end(w->devices);

			for(; dev != end; ++dev)
				if(*(HANDLE*) dev->dataExt.ptr == data->header.hDevice)
					break;

			if(!data->header.hDevice || dev == end)
				goto cleanup;

			if (dev->type == EInputDeviceType_Keyboard) {

				RAWKEYBOARD keyboardDat = data->data.keyboard;

				Bool isKeyDown = !(keyboardDat.Flags & 1);

				//Ensure the key state is up to date
				//It's a shame we have to get the state, but we can't rely on our program to know the exact state
				//Because locks can be toggled from a different program

				U32 flags =
					((GetKeyState(VK_CAPITAL) & 1) << EKeyboardFlags_Caps) |
					((GetKeyState(VK_NUMLOCK) & 1) << EKeyboardFlags_NumLock) |
					((GetKeyState(VK_SCROLL) & 1) << EKeyboardFlags_ScrollLock) |
					((GetKeyState(VK_SHIFT) & 1) << EKeyboardFlags_Shift) |
					((GetKeyState(VK_CONTROL) & 1) << EKeyboardFlags_Control) |
					((GetKeyState(VK_MENU) & 1) << EKeyboardFlags_Alt);

				dev->flags = flags;

				//Translate scan code to our system and set corresponding device flags.
				//In case of special keys, we don't want to use scan codes.
				//Only if it's about our main keyboard or numpad

				InputHandle handle = InputDevice_invalidHandle();

				switch (keyboardDat.VKey) {

					case VK_SNAPSHOT:              handle = EKey_PrintScreen;       break;
					case VK_SCROLL:                handle = EKey_ScrollLock;        break;
					case VK_NUMLOCK:               handle = EKey_NumLock;           break;
					case VK_PAUSE:                 handle = EKey_Pause;             break;
					case VK_INSERT:                handle = EKey_Insert;            break;
					case VK_HOME:                  handle = EKey_Home;              break;
					case VK_PRIOR:                 handle = EKey_PageUp;            break;
					case VK_NEXT:                  handle = EKey_PageDown;          break;
					case VK_DELETE:                handle = EKey_Delete;            break;
					case VK_END:                   handle = EKey_End;               break;

					case VK_UP:                    handle = EKey_Up;                break;
					case VK_LEFT:                  handle = EKey_Left;              break;
					case VK_DOWN:                  handle = EKey_Down;              break;
					case VK_RIGHT:                 handle = EKey_Right;             break;

					case VK_BROWSER_BACK:          handle = EKey_Back;               break;
					case VK_BROWSER_FORWARD:       handle = EKey_Forward;            break;
					case VK_SLEEP:                 handle = EKey_Sleep;              break;
					case VK_BROWSER_REFRESH:       handle = EKey_Refresh;            break;
					case VK_BROWSER_SEARCH:        handle = EKey_Search;             break;
					case VK_VOLUME_MUTE:           handle = EKey_Mute;               break;
					case VK_VOLUME_DOWN:           handle = EKey_VolumeDown;         break;
					case VK_VOLUME_UP:             handle = EKey_VolumeUp;           break;
					case VK_MEDIA_NEXT_TRACK:      handle = EKey_Skip;               break;
					case VK_MEDIA_PREV_TRACK:      handle = EKey_Previous;           break;
					case VK_CLEAR:                 handle = EKey_Clear;              break;
					case VK_RETURN:                handle = EKey_Enter;              break;
					case VK_HELP:                  handle = EKey_Help;               break;

					case VK_MULTIPLY:              handle = EKey_NumpadMul;        break;
					case VK_ADD:                   handle = EKey_NumpadAdd;        break;
					case VK_DECIMAL:               handle = EKey_NumpadDot;        break;
					case VK_DIVIDE:                handle = EKey_NumpadDiv;        break;
					case VK_SUBTRACT:              handle = EKey_NumpadSub;        break;

					default:

						if(keyboardDat.VKey >= VK_NUMPAD0 && keyboardDat.VKey <= VK_NUMPAD9) {
							handle = EKey_Numpad0 + (keyboardDat.VKey - VK_NUMPAD0);
							break;
						}

						switch (keyboardDat.MakeCode) {

							//Row 0

							case 0x01:                    handle = EKey_Escape;        break;

							case 0x3B:                    handle = EKey_F1;             break;
							case 0x3C:                    handle = EKey_F2;             break;
							case 0x3D:                    handle = EKey_F3;             break;
							case 0x3E:                    handle = EKey_F4;             break;
							case 0x3F:                    handle = EKey_F5;             break;
							case 0x40:                    handle = EKey_F6;             break;
							case 0x41:                    handle = EKey_F7;             break;
							case 0x42:                    handle = EKey_F8;             break;
							case 0x43:                    handle = EKey_F9;             break;
							case 0x44:                    handle = EKey_F10;            break;
							case 0x57:                    handle = EKey_F11;            break;
							case 0x58:                    handle = EKey_F12;            break;

							//Row 1

							case 0x29:                    handle = EKey_Backtick;        break;

							case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0A:
								handle = EKey_1 + (keyboardDat.MakeCode - 2);
								break;

							case 0xB:                    handle = EKey_0;             break;
							case 0xC:                    handle = EKey_Minus;         break;
							case 0xD:                    handle = EKey_Equals;        break;
							case 0xE:                    handle = EKey_Backspace;     break;

							//Row 2

							case 0x0F:                    handle = EKey_Tab;             break;
							case 0x10:                    handle = EKey_Q;               break;
							case 0x11:                    handle = EKey_W;               break;
							case 0x12:                    handle = EKey_E;               break;
							case 0x13:                    handle = EKey_R;               break;
							case 0x14:                    handle = EKey_T;               break;
							case 0x15:                    handle = EKey_Y;               break;
							case 0x16:                    handle = EKey_U;               break;
							case 0x17:                    handle = EKey_I;               break;
							case 0x18:                    handle = EKey_O;               break;
							case 0x19:                    handle = EKey_P;               break;
							case 0x1A:                    handle = EKey_LBracket;        break;
							case 0x1B:                    handle = EKey_RBracket;        break;

							//Row 3

							case 0x3A:                    handle = EKey_Caps;            break;
							case 0x1E:                    handle = EKey_A;               break;
							case 0x1F:                    handle = EKey_S;               break;
							case 0x20:                    handle = EKey_D;               break;
							case 0x21:                    handle = EKey_F;               break;
							case 0x22:                    handle = EKey_G;               break;
							case 0x23:                    handle = EKey_H;               break;
							case 0x24:                    handle = EKey_J;               break;
							case 0x25:                    handle = EKey_K;               break;
							case 0x26:                    handle = EKey_L;               break;
							case 0x27:                    handle = EKey_Semicolon;       break;
							case 0x28:                    handle = EKey_Quote;           break;
							case 0x2B:                    handle = EKey_Backslash;       break;

							//Row 4

							case 0x2A:                    handle = EKey_LShift;         break;
							case 0x56:                    handle = EKey_Bar;            break;
							case 0x2C:                    handle = EKey_Z;              break;
							case 0x2D:                    handle = EKey_X;              break;
							case 0x2E:                    handle = EKey_C;              break;
							case 0x2F:                    handle = EKey_V;              break;
							case 0x30:                    handle = EKey_B;              break;
							case 0x31:                    handle = EKey_N;              break;
							case 0x32:                    handle = EKey_M;              break;
							case 0x33:                    handle = EKey_Comma;          break;
							case 0x34:                    handle = EKey_Period;         break;
							case 0x35:                    handle = EKey_Slash;          break;
							case 0x36:                    handle = EKey_RShift;         break;

							//Row 5

							case 0x1D:                    handle = EKey_LCtrl;           break;
							case 0xE05B:                  handle = EKey_LMenu;           break;
							case 0x38:                    handle = EKey_LAlt;            break;
							case 0x39:                    handle = EKey_Space;           break;
							case 0xE038:                  handle = EKey_RAlt;            break;
							case 0xE05C:                  handle = EKey_RMenu;           break;
							case 0xE05D:                  handle = EKey_Options;         break;
							case 0xE01D:                  handle = EKey_RCtrl;           break;

							//Unknown key

							default:
								goto cleanup;
						}

						break;
				}

				//Send keys through interface and update input device

				EInputState prevState = InputDevice_getState(*dev, handle);

				InputDevice_setCurrentState(*dev, handle, isKeyDown);
				EInputState newState = InputDevice_getState(*dev, handle);

				if(prevState != newState && w->callbacks.onDeviceButton)
					w->callbacks.onDeviceButton(w, dev, handle, isKeyDown);

				return 0;

			} else if (dev->type == EInputDeviceType_Mouse) {

				RAWMOUSE mouseDat = data->data.mouse;

				for (U64 i = 0; i < 5; ++i) {

					Bool isDown = mouseDat.usButtonFlags & (1 << (i << 1));
					Bool isUp = mouseDat.usButtonFlags & (2 << (i << 1));

					if(!isDown && !isUp)
						continue;

					InputHandle handle = (InputHandle) (EMouseButton_Left + i);
					InputDevice_setCurrentState(*dev, handle, isDown);

					if (w->callbacks.onDeviceButton)
						w->callbacks.onDeviceButton(w, dev, handle, isDown);
				}

				if (mouseDat.usButtonFlags & RI_MOUSE_WHEEL) {

					F32 delta = (F32)mouseDat.usButtonData / WHEEL_DELTA;
					InputDevice_setCurrentAxis(*dev, EMouseAxis_ScrollWheel_X, delta);

					if (w->callbacks.onDeviceAxis)
						w->callbacks.onDeviceAxis(w, dev, EMouseAxis_ScrollWheel_X, delta);
				}

				if (mouseDat.usButtonFlags & RI_MOUSE_HWHEEL) {

					F32 delta = (F32)mouseDat.usButtonData / WHEEL_DELTA;
					InputDevice_setCurrentAxis(*dev, EMouseAxis_ScrollWheel_Y, delta);

					if (w->callbacks.onDeviceAxis)
						w->callbacks.onDeviceAxis(w, dev, EMouseAxis_ScrollWheel_Y, delta);
				}

				F32 prevX = InputDevice_getCurrentAxis(*dev, EMouseAxis_Temp0);
				F32 prevY = InputDevice_getCurrentAxis(*dev, EMouseAxis_Temp1);

				F32 nextX, nextY;

				if (mouseDat.usFlags & MOUSE_MOVE_ABSOLUTE) {

					RECT rect;
					GetClientRect(hwnd, &rect);

					InputDevice_resetFlag(dev, EMouseFlag_IsRelative);

					nextX = (F32) (mouseDat.lLastX - rect.left);
					nextY = (F32) (mouseDat.lLastY - rect.top);

				} else {
					InputDevice_setFlag(dev, EMouseFlag_IsRelative);
					nextX = prevX + (F32) mouseDat.lLastX;
					nextY = prevY + (F32) mouseDat.lLastY;
				}

				if (nextX != prevX) {

					InputDevice_setCurrentAxis(*dev, EMouseAxis_Temp0, nextX);

					if (w->callbacks.onDeviceAxis)
						w->callbacks.onDeviceAxis(w, dev, EMouseAxis_Temp0, nextX);
				}

				if (nextY != prevY) {

					InputDevice_setCurrentAxis(*dev, EMouseAxis_Temp1, nextY);

					if (w->callbacks.onDeviceAxis)
						w->callbacks.onDeviceAxis(w, dev, EMouseAxis_Temp1, nextY);
				}
			}

		cleanup:
			LRESULT lr = DefRawInputProc(&data, 1, sizeof(*data));
			return lr;
		}

		//TODO: Handle capture cursor

		case WM_INPUT_DEVICE_CHANGE: {

			RID_DEVICE_INFO deviceInfo = (RID_DEVICE_INFO) { 0 };
			U32 size = sizeof(deviceInfo);
			deviceInfo.cbSize = size;

			if (!GetRawInputDeviceInfoW((HANDLE)lParam, RIDI_DEVICEINFO, &deviceInfo, &size)) {

				Error_printx(
					Error_platformError(0, GetLastError(), "WWindow_onCallback() GetRawInputDeviceInfo failed"),
					ELogLevel_Error, ELogOptions_Default
				);

				Log_errorx(ELogOptions_Default, "Invalid data in WM_INPUT_DEVICE_CHANGE");
				break;
			}

			if(deviceInfo.dwType == RIM_TYPEHID)        //Irrelevant for us for now
				break;

			Error err;

			Bool isAdded = wParam == GIDC_ARRIVAL;

			if (isAdded) {

				Bool isKeyboard = deviceInfo.dwType == RIM_TYPEKEYBOARD;

				//Create input device

				InputDevice device = (InputDevice) { 0 };

				if (isKeyboard) {

					if ((err = Keyboard_create((Keyboard*) &device)).genericError) {
						Error_printx(err, ELogLevel_Error, ELogOptions_Default);
						break;
					}
				}

				else if ((err = Mouse_create((Mouse*) &device)).genericError) {
					Error_printx(err, ELogLevel_Error, ELogOptions_Default);
					break;
				}

				if((err = Buffer_createUninitializedBytesx(sizeof(HANDLE), &device.dataExt)).genericError) {
					InputDevice_free(&device);
					Error_printx(err, ELogLevel_Error, ELogOptions_Default);
					break;
				}

				RAWINPUTDEVICE rawDevice = (RAWINPUTDEVICE) {
					0x01,                                //Perhaps 0xD for touchscreen at some point            TODO:
					(U16)(isKeyboard ? 0x06 : 0x02),     //0x4-0x05 for game controllers in the future        TODO:
					0x0,
					hwnd
				};

				//Find free spot in device array
				//If this happens, we don't need to resize the array

				InputDevice *dev = ListInputDevice_begin(w->devices);
				InputDevice *end = ListInputDevice_end(w->devices);

				for(; dev != end; ++dev)
					if(dev->type == EInputDeviceType_Undefined)
						break;

				//Our list isn't big enough, we need to resize

				Bool pushed = false;

				if(dev == end) {

					//If it fails, we can't create a new device

					err = ListInputDevice_pushBackx(&w->devices, (InputDevice) { 0 });
					dev = ListInputDevice_last(w->devices);
					pushed = true;

					if(err.genericError) {
						Buffer_freex(&device.dataExt);
						InputDevice_free(&device);
						Log_errorx(ELogOptions_Default, "Couldn't register device");
						break;
					}

					//After this, our dev and end pointers are valid still
					//Because our list didn't reallocate, it just changed size
				}

				//Register device

				if (!RegisterRawInputDevices(&rawDevice, 1, sizeof(RAWINPUTDEVICE))) {

					Error_printx(
						Error_platformError(0, GetLastError(), "WWindow_onCallback() RegisterRawInputDevices failed"),
						ELogLevel_Error, ELogOptions_Default
					);

					if(pushed)
						ListInputDevice_popBack(&w->devices, NULL);

					Buffer_freex(&device.dataExt);
					InputDevice_free(&device);

					Log_errorx(ELogOptions_Default, "Couldn't create raw input device");
					break;
				}

				//Store device and call callback

				*(HANDLE*) device.dataExt.ptr = (HANDLE)lParam;
				*dev = device;

				if (w->callbacks.onDeviceAdd)
					w->callbacks.onDeviceAdd(w, dev);

			} else {

				//Find our device

				InputDevice *ours = ListInputDevice_begin(w->devices);
				InputDevice *end = ListInputDevice_end(w->devices);

				for(; ours != end; ++ours)
					if(*(HANDLE*) ours->dataExt.ptr == (HANDLE) lParam)
						break;

				if(ours == end)        //Unrecognized device
					break;

				//Notify our removal

				if (w->callbacks.onDeviceRemove)
					w->callbacks.onDeviceRemove(w, ours);

				//Cleanup our device

				InputDevice_free(ours);

				//We need to keep on popping the end of the array until we reach the next element that isn't invalid
				//This is to keep the list as small as possible because we might be looping over it at some point
				//We can of course have devices that aren't initialized in between valid ones,
				// because our list isn't contiguous

				if(ours == end - 1)
					while(
						w->devices.length &&
						ListInputDevice_last(w->devices)->type == EInputDeviceType_Undefined
					)
						if((ListInputDevice_popBack(&w->devices, NULL)).genericError)
							break;

			}

			return 0;
		}

		//Render

		case WM_PAINT: {

			if(!(w->hint & EWindowHint_AllowBackgroundUpdates) && (w->flags & EWindowFlags_IsMinimized))
				return 0;

			//Update interface

			Ns now = Time_now();

			if (w->callbacks.onUpdate) {
				F64 dt = w->lastUpdate ? (now - w->lastUpdate) / (F64)SECOND : 0;
				w->callbacks.onUpdate(w, dt);
			}

			w->lastUpdate = now;

			//Update input

			InputDevice *dit = ListInputDevice_begin(w->devices);
			InputDevice *dend = ListInputDevice_end(w->devices);

			for(; dit != dend; ++dit)
				InputDevice_markUpdate(*dit);

			//Render (if not minimized)

			if(w->callbacks.onDraw && !(w->flags & EWindowFlags_IsMinimized))
				w->callbacks.onDraw(w);

			return 0;
		}

		case WM_GETMINMAXINFO: {

			MINMAXINFO *lpMMI = (MINMAXINFO*) lParam;
			lpMMI->ptMinTrackSize.x = I32x2_x(w->minSize);
			lpMMI->ptMinTrackSize.y = I32x2_y(w->minSize);

			lpMMI->ptMaxTrackSize.x = I32x2_x(w->maxSize);
			lpMMI->ptMaxTrackSize.y = I32x2_y(w->maxSize);

			break;
		}

		case WM_SIZE: {

			RECT r;
			GetClientRect(hwnd, &r);
			I32x2 newSize = I32x2_create2(r.right - r.left, r.bottom - r.top);

			Bool prevState = w->flags & EWindowFlags_IsMinimized;

			if (wParam == SIZE_MINIMIZED)
				w->flags |= EWindowFlags_IsMinimized;

			else w->flags &= ~EWindowFlags_IsMinimized;

			Bool newState = w->flags & EWindowFlags_IsMinimized;

			if ((I32x2_any(I32x2_leq(newSize, I32x2_zero())) || I32x2_eq2(w->size, newSize)) && prevState == newState)
				break;

			w->size = newSize;
			Error err = WWindow_initSize(w, w->size);

			if(err.genericError)
				Error_printx(err, ELogLevel_Error, ELogOptions_Default);

			WWindow_updateMonitors(w);

			if (w->callbacks.onResize)
				w->callbacks.onResize(w);

			break;
		}

		case WM_MOVE: {

			RECT r;
			GetWindowRect(hwnd, &r);

			w->offset = I32x2_create2(r.left, r.top);

			WWindow_updateMonitors(w);

			if (w->callbacks.onWindowMove)
				w->callbacks.onWindowMove(w);

			break;
		}
	}

	return DefWindowProc(hwnd, message, wParam, lParam);
}

Bool WindowManager_supportsFormat(const WindowManager *manager, EWindowFormat format) {

	manager;

	//TODO: HDR support; ColorSpace
	//    https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgiswapchain-getcontainingoutput
	//    https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_6/ns-dxgi1_6-dxgi_output_desc1

	return format == EWindowFormat_BGRA8;
}

void WindowManager_freePhysical(Window *w) {

	if(w->nativeData)
		DeleteObject((HGDIOBJ) w->nativeData);

	HINSTANCE mainModule = Platform_instance->data;

	UnregisterClassW(L"OxC3: Oxsomi core 3", mainModule);

	if(w->nativeHandle)
		DestroyWindow(w->nativeHandle);
}*/

Bool Window_updatePhysicalTitle(Window *w, CharString title, Error *e_rr) {

	Bool s_uccess = true;
	U64 titlel = CharString_length(title);

	if(!w || !I32x2_any(w->size) || !title.ptr || !titlel || w->type != EWindowType_Physical)
		retError(clean, Error_nullPointer(
			!w || !I32x2_any(w->size) ? 0 : 1, "Window_updatePhysicalTitle()::w and title are required"
		));

	if(!(w->flags & EWindowFlags_IsActive)) {
		Log_warnLnx("Window_updatePhysicalTitle()::w triggered on inactive window. Ignored");
		goto clean;
	}

	//CharString copy = CharString_createNull();
	//id wrapped;
	//gotoIfError2(clean, ObjC_wrapString(title, &copy, &wrapped))

	//ObjC_sendVoidPtr(w->nativeHandle, selSetTitle(), wrapped);        TODO:

clean:
	//CharString_freex(&copy);
	return s_uccess;
}

Bool Window_toggleFullScreen(Window *w, Error *e_rr) {

	Bool s_uccess = true;

	if(!w || !I32x2_any(w->size) || w->type != EWindowType_Physical)
		retError(clean, Error_nullPointer(!w || !I32x2_any(w->size) ? 0 : 1, "Window_toggleFullScreen()::w is required"));

	if(!(w->hint & EWindowHint_AllowFullscreen))
		retError(clean, Error_unsupportedOperation(
			0, "Window_toggleFullScreen() isn't allowed if EWindowHint_AllowFullscreen is off"
		));

	if(!(w->flags & EWindowFlags_IsActive)) {
		Log_warnLnx("Window_updatePhysicalTitle()::w triggered on inactive window. Ignored");
		goto clean;
	}

	Bool wasFullScreen = w->flags & EWindowFlags_IsFullscreen;

	if(!wasFullScreen)
		w->flags |= EWindowFlags_IsFullscreen;

	else w->flags &= ~EWindowFlags_IsFullscreen;

	//ObjC_sendId((id)w->nativeHandle, selToggleFullScreen());        TODO:

clean:
	return s_uccess;
}

Bool WindowManager_supportsFormat(const WindowManager *manager, EWindowFormat format) {
	(void) manager;
	//TODO: HDR / wide color gamut via Metal.
	return format == EWindowFormat_BGRA8;
}

void WindowManager_freePhysical(Window *w) {
	(void) w;
	//TODO: Destroy the NSWindow once macOS windowing is implemented.
}

Bool Window_presentPhysical(Window *w, Error *e_rr) {
	(void) w;
	Bool s_uccess = true;
	retError(clean, Error_unimplemented(0, "Window_presentPhysical() is unimplemented"));        //TODO:
clean:
	return s_uccess;
}

Bool WindowManager_createWindowPhysical(Window *w, Error *e_rr) {
	(void) w;
	Bool s_uccess = true;
	retError(clean, Error_unimplemented(0, "WindowManager_createWindowPhysical() is unimplemented"));        //TODO:
clean:
	return s_uccess;
}

Bool Window_setCursorShape(Window *w, ECursorShape shape, Error *e_rr) {

	Bool s_uccess = true;

	if(!w)
		retError(clean, Error_nullPointer(0, "Window_setCursorShape()::w is required"));

	if((U32) shape >= (U32) ECursorShape_Count)
		retError(clean, Error_invalidEnum(1, (U64) shape, (U64) ECursorShape_Count, "Window_setCursorShape()::shape"));

	if(w->type != EWindowType_Physical)
		retError(clean, Error_unsupportedOperation(
			0, "Window_setCursorShape() virtual windows have no pointer"
		));

	retError(clean, Error_unsupportedOperation(0, "Window_setCursorShape() macOS has no cursor shape support"));

clean:
	return s_uccess;
}

/*
Error Window_presentPhysical(Window *w) {

	if(!w || !I32x2_any(w->size))
		return Error_nullPointer(0, "Window_presentPhysical()::w is required");

	if(!(w->flags & EWindowFlags_IsActive) || !(w->hint & EWindowHint_ProvideCPUBuffer))
		return Error_invalidOperation(0, "Window_presentPhysical() can only be called if there's a CPU-sided buffer");

	PAINTSTRUCT ps;
	HDC hdcBmp = NULL, oldBmp = NULL;
	U32 errId = 0;

	HDC hdc = BeginPaint(w->nativeHandle, &ps);

	if(!hdc)
		return Error_platformError(0, GetLastError(), "Window_presentPhysical() BeginPaint failed");

	hdcBmp = CreateCompatibleDC(hdc);

	if(!hdcBmp) {
		errId = 2;
		goto cleanup;
	}

	oldBmp = SelectObject(hdcBmp, w->nativeData);

	if(!oldBmp) {
		errId = 3;
		goto cleanup;
	}

	if(!BitBlt(hdc, 0, 0, I32x2_x(w->size), I32x2_y(w->size), hdcBmp, 0, 0, SRCCOPY)) {
		errId = 4;
		goto cleanup;
	}

cleanup:

	HRESULT res = GetLastError();

	if(oldBmp)
		SelectObject(hdc, oldBmp);

	if(hdcBmp)
		DeleteDC(hdcBmp);

	EndPaint(w->nativeHandle, &ps);
	return errId ? Error_platformError(errId, res, "Window_presentPhysical() failed in WinApi call") : Error_none();
}

Error WindowManager_createWindowPhysical(Window *w) {

	//Create native window

	Error err = Error_none();

	w->minSize
	w->maxSize

	id window = ObjC_sendId(clsNSWindow(), selAlloc());

	if(!window)

	I32x2 maxSize = I32x2_create2(GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));

	I32x2 size = w->size;
	I32x2 position = w->offset;

	for (U8 i = 0; i < 2; ++i)
		if (isFullScreen || (!I32x2_get(size, i) || I32x2_get(size, i) >= I32x2_get(maxSize, i)))
			I32x2_set(&size, i, I32x2_get(maxSize, i));

	HWND nativeWindow = CreateWindowExW(
		WS_EX_APPWINDOW, wc.lpszClassName, (const wchar_t*) tmp.ptr, style,
		I32x2_x(position), I32x2_y(position),
		I32x2_x(size), I32x2_y(size),
		NULL, NULL, mainModule, NULL
	);

	if(!nativeWindow) {
		HRESULT hr = GetLastError();
		gotoIfError(clean, Error_platformError(1, hr, "WindowManager_createWindowPhysical() CreateWindowEx failed"));
	}

	//Get real size and position

	RECT r = (RECT) { 0 };
	GetClientRect(nativeWindow, &r);
	w->size = I32x2_create2(r.right - r.left, r.bottom - r.top);

	GetWindowRect(nativeWindow, &r);
	w->offset = I32x2_create2(r.left, r.top);

	//Alloc cpu visible buffer if needed

	gotoIfError(clean, OWindow_initSize(w, w->size));

	//Reserve monitors and input device(s)

	gotoIfError(clean, ListInputDevice_reservex(&w->devices,  16));
	gotoIfError(clean, ListMonitor_reservex(&w->monitors, 16));

	w->nativeHandle = nativeWindow;

	//Toggle full screen & set title

	if(w->hint & EWindowHint_ForceFullscreen)
		gotoIfError(clean, Window_toggleFullScreen(w));

	gotoIfError(clean, Window_updatePhysicalTitle(w, w->title));

	//Bind our window

	SetWindowLongPtrW(nativeWindow, 0, (LONG_PTR) w);

clean:
	return err;
}*/
