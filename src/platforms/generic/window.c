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

//platforms/generic/window.c

#include "types/container/list_impl.h"
#include "platforms/window.h"
#include "platforms/window_manager.h"
#include "platforms/platform.h"
#include "platforms/file.h"
#include "platforms/generic/file_internal.h"
#include "formats/dds/dds_file.h"
#include "types/container/string.h"
#include "types/container/texture_format.h"
#include "types/container/memory_stream.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"

TListImpl(InputDevice);
TListImpl(Monitor);

//A wrapper's callbacks go through these, so the window only calls functions with the type they were defined with.
//The window and device reach the wrapper as void*, see WindowInvoke.

static const WindowInvoke *WindowCallbacks_invokeOf(const Window *w) {
	if(!w || !w->owner || Buffer_length(w->owner->extendedData) < sizeof(WindowWrapperData))
		return NULL;
	return ((const WindowWrapperData*) w->owner->extendedData.ptr)->invoke;
}

static Bool WindowCallbacks_onCreate(Window *w, Error *e_rr) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);
	return !invoke || !invoke->onCreate || invoke->onCreate(w, e_rr);
}

static Bool WindowCallbacks_onResize(Window *w, Error *e_rr) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);
	return !invoke || !invoke->onResize || invoke->onResize(w, e_rr);
}

static void WindowCallbacks_onDestroy(Window *w) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDestroy)
		invoke->onDestroy(w);
}

static void WindowCallbacks_onDraw(Window *w) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDraw)
		invoke->onDraw(w);
}

static void WindowCallbacks_onUpdate(Window *w, F64 dt) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onUpdate)
		invoke->onUpdate(w, dt);
}

static void WindowCallbacks_onCursorMove(Window *w) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onCursorMove)
		invoke->onCursorMove(w);
}

static void WindowCallbacks_onDeviceAdd(Window *w, InputDevice *d) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDeviceAdd)
		invoke->onDeviceAdd(w, d);
}

static void WindowCallbacks_onDeviceRemove(Window *w, InputDevice *d) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDeviceRemove)
		invoke->onDeviceRemove(w, d);
}

static void WindowCallbacks_onDeviceButton(Window *w, InputDevice *d, InputHandle h, Bool down) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDeviceButton)
		invoke->onDeviceButton(w, d, h, down);
}

static void WindowCallbacks_onDeviceAxis(Window *w, InputDevice *d, InputHandle h, F32 value) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDeviceAxis)
		invoke->onDeviceAxis(w, d, h, value);
}

static void WindowCallbacks_onTypeChar(Window *w, CharString str) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onTypeChar)
		invoke->onTypeChar(w, &str);
}

static void WindowCallbacks_onDropFiles(Window *w, ListCharString paths) {
	const WindowInvoke *invoke = WindowCallbacks_invokeOf(w);

	if(invoke && invoke->onDropFiles)
		invoke->onDropFiles(w, &paths);
}

WindowCallbacks WindowCallbacks_wrapper() {
	return (WindowCallbacks) {
		.onCreate = WindowCallbacks_onCreate,
		.onResize = WindowCallbacks_onResize,
		.onDestroy = WindowCallbacks_onDestroy,
		.onDraw = WindowCallbacks_onDraw,
		.onUpdate = WindowCallbacks_onUpdate,
		.onCursorMove = WindowCallbacks_onCursorMove,
		.onDeviceAdd = WindowCallbacks_onDeviceAdd,
		.onDeviceRemove = WindowCallbacks_onDeviceRemove,
		.onDeviceButton = WindowCallbacks_onDeviceButton,
		.onDeviceAxis = WindowCallbacks_onDeviceAxis,
		.onTypeChar = WindowCallbacks_onTypeChar,
		.onDropFiles = WindowCallbacks_onDropFiles
	};
}

//TODO: Move this to texture class

Bool Window_resizeCPUBuffer(Window *w, Bool copyData, I32x2 newSiz, Error *e_rr) {

	Bool s_uccess = true;
	Bool resize = false;
	Buffer old = Buffer_createNull();
	Buffer neo = Buffer_createNull();

	if (!w)
		retError(clean, Error_nullPointer(0, "Window_resizeCPUBuffer()::w is required"));

	if(w->type >= EWindowType_Extended)
		retError(clean, Error_unsupportedOperation(0, "Window_resizeCPUBuffer() isn't supported for extended windows"));

	if(w->type == EWindowType_Physical && !(w->hint & EWindowHint_ProvideCPUBuffer))
		retError(clean, Error_invalidParameter(
			0, 0, "Window_resizeCPUBuffer()::w must be a virtual window or have EWindowHint_ProvideCPUBuffer"
		));
	
	newSiz = I32x2_clamp(newSiz, w->minSize, w->maxSize);

	if(I32x2_eq2(w->size, newSiz))
		goto clean;

	if(I32x2_any(I32x2_leq(newSiz, I32x2_zero)))
		retError(clean, Error_invalidParameter(2, 0, "Window_resizeCPUBuffer()::newSiz should be >0"));

	//Because we're resizing, we assume we will be resizing more often
	//To combat constantly reallocating, we will allocate 25% more memory than is needed.
	//And if our buffer should be 50% the size we downsize it to +25% of the real size.
	//Of course we will still have to resize sometimes

	old = w->cpuVisibleBuffer;
	neo = old;

	const U64 linSizOld = ETextureFormat_getSize((ETextureFormat) w->format, I32x2_x(w->size), I32x2_y(w->size), 1);
	const U64 linSiz = ETextureFormat_getSize((ETextureFormat) w->format, I32x2_x(newSiz), I32x2_y(newSiz), 1);

	//The new size is grown by 5/4 and compared at 3/2

	if(linSiz > U64_MAX / 5)
		retError(clean, Error_overflow(2, linSiz, U64_MAX / 5, "Window_resizeCPUBuffer()::newSiz is too large"));

	//We need to grow; we're out of bounds

	const U64 oldLen = Buffer_length(old);

	if (linSiz >= oldLen) {
		const U64 toAllocate = linSiz * 5 / 4;
		neo = Buffer_createNull();
		gotoIfError3(clean, Buffer_createUninitializedBytes(toAllocate, Platform_instance->alloc, &neo, e_rr));
		resize = true;
	}

	//We need to shrink; we're way over allocated (>50%)

	else if (oldLen > linSiz * 3 / 2) {
		const U64 toAllocate = linSiz * 5 / 4;
		neo = Buffer_createNull();
		gotoIfError3(clean, Buffer_createUninitializedBytes(toAllocate, Platform_instance->alloc, &neo, e_rr));
		resize = true;
	}

	//We need to preserve the data.
	//But stride might have changed, so we need to fill the gaps.

	if (copyData) {

		//Row remains in tact, no resize needed

		if (I32x2_x(w->size) == I32x2_x(newSiz)) {

			//If we resized the buffer, we still have to copy the old data

			if(resize)
				Buffer_memcpy(neo, Buffer_createRefConst(old.ptr, U64_min(linSizOld, linSiz)));

			//If we added size, we need to clear those pixels

			if(I32x2_y(newSiz) > I32x2_y(w->size))
				gotoIfError3(clean, Buffer_unsetAllBits(
					Buffer_createRef(neo.ptrNonConst + linSizOld, linSiz - linSizOld), e_rr
				));
		}

		//Row changed; we have to unfortunately copy this over

		else {

			const U64 rowSiz = linSiz / I32x2_y(newSiz);
			const U64 rowSizOld = linSizOld / I32x2_y(w->size);

			const U64 rows = U64_min(I32x2_y(newSiz), I32x2_y(w->size));
			const U64 bytes = U64_min(rowSiz, rowSizOld);

			//When the strides grow in place, the last shared row has to move first.

			for(U64 i = 0; i < rows; ++i) {

				const U64 y = rowSiz > rowSizOld ? rows - 1 - i : i;
				U8 *dst = neo.ptrNonConst + y * rowSiz;

				Buffer_memmove(Buffer_createRef(dst, bytes), Buffer_createRefConst(old.ptr + y * rowSizOld, bytes));

				if(rowSiz > bytes)
					gotoIfError3(clean, Buffer_unsetAllBits(Buffer_createRef(dst + bytes, rowSiz - bytes), e_rr));
			}

			const U64 used = rows * rowSiz;

			if(used < linSiz)
				gotoIfError3(clean, Buffer_unsetAllBits(Buffer_createRef(neo.ptrNonConst + used, linSiz - used), e_rr));
		}
	}

	//Ensure it's all properly cleared

	else gotoIfError3(clean, Buffer_unsetAllBits(Buffer_createRef(neo.ptrNonConst, linSiz), e_rr));

	//Get rid of our old data

	if (resize)
		Buffer_free(&old, Platform_instance->alloc);

	w->cpuVisibleBuffer = neo;
	w->size = newSiz;
	resize = false;

clean:

	if(resize)
		Buffer_free(&neo, Platform_instance->alloc);

	return s_uccess;
}

Bool Window_storeCPUBufferToDisk(const Window *w, CharString filePath, Ns maxTimeout, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	FileStreamRef *stream = NULL;
	MemoryStreamRef *memStream = NULL;

	if (!w)
		retError(clean, Error_nullPointer(0, "Window_storeCPUBufferToDisk()::w is required"));

	if(!Buffer_length(w->cpuVisibleBuffer))
		retError(clean, Error_invalidOperation(
			0, "Window_storeCPUBufferToDisk()::w must be a virtual window or have EWindowHint_ProvideCPUBuffer"
		));

	DDSInfo info = (DDSInfo) {

		.w = (U32) I32x2_x(w->size),
		.h = (U32) I32x2_y(w->size),

		.l = 1, .mips = 1, .layers = 1,

		.type = ETextureType_2D
	};

	switch (w->format) {
		default:                           info.textureFormatId = ETextureFormatId_BGRA8;      break;
		case EWindowFormat_RGBA8:          info.textureFormatId = ETextureFormatId_RGBA8;      break;
		case EWindowFormat_BGR10A2:        info.textureFormatId = ETextureFormatId_BGR10A2;    break;
		case EWindowFormat_RGBA16f:        info.textureFormatId = ETextureFormatId_RGBA16f;    break;
		case EWindowFormat_RGBA32f:        info.textureFormatId = ETextureFormatId_RGBA32f;    break;
	}

	gotoIfError3(clean, File_openStream(
		&filePath, maxTimeout, EFileOpenType_Write, true, NULL, NULL, &stream, e_rr
	));

	//The CPU buffer holds 25% spare capacity (Window_resizeCPUBuffer); the DDS payload is the logical image
	// only, so the stream gets a borrowed view of the image bytes, not of the storage behind them.
	//Buffer_createSubset refuses a view over an undersized backing, so a short buffer still fails here.

	const U64 linSiz = ETextureFormat_getSize((ETextureFormat) w->format, I32x2_x(w->size), I32x2_y(w->size), 1);

	Buffer view = Buffer_createNull();
	gotoIfError3(clean, Buffer_createSubset(w->cpuVisibleBuffer, 0, linSiz, true, &view, e_rr));

	gotoIfError3(clean, MemoryStream_createFromBuffer(
		&view, EMemoryStreamFlags_None, &Platform_instance->types.memoryStream, &memStream, e_rr
	));

	SubResourceData subResource = (SubResourceData) { .stream = memStream, .streamLen = linSiz };
	ListSubResourceData resources = (ListSubResourceData) { 0 };
	gotoIfError3(clean, ListSubResourceData_createRefConst(&subResource, 1, &resources, e_rr));

	U64 streamOff = 0;
	gotoIfError3(clean, DDS_write(stream, &streamOff, &resources, &info, alloc, e_rr));

clean:
	RefPtr_dec(&stream);
	RefPtr_dec(&memStream);
	return s_uccess;
}

Bool Window_openDroppedFile(const Window *w, U64 i, Ns maxTimeout, FileHandleRef **handle, Error *e_rr) {

	Bool s_uccess = true;

	if(!w)
		retError(clean, Error_nullPointer(0, "Window_openDroppedFile()::w is required"));

	if(!handle)
		retError(clean, Error_nullPointer(3, "Window_openDroppedFile()::handle is required"));

	if(i >= w->droppedFiles.length)
		retError(clean, Error_outOfBounds(
			1, i, w->droppedFiles.length,
			"Window_openDroppedFile()::i has to be a file of the drop that onDropFiles is handling"
		));

	gotoIfError3(clean, File_openResolved(
		&w->droppedFiles.ptr[i], maxTimeout, EFileOpenType_Read, &Platform_instance->types.fileHandle, handle, e_rr
	));

clean:
	return s_uccess;
}
