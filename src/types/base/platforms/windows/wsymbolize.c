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

//types/base/platforms/windows/wsymbolize.c

#include "types/base/error.h"
#include "types/base/lock.h"
#include "types/base/buffer_base.h"
#include "types/base/string_base.h"
#include "types/base/string_read_helper.h"
#include "types/base/time.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>
#include <DbgHelp.h>

#pragma comment(lib, "DbgHelp.lib")

//DbgHelp is single threaded and gets initialized by whoever symbolizes first

static SpinLock Error_symbolLock;
static Bool Error_symbolsInitialized;

//Every field is cut at its buffer rather than refused, since a name that doesn't fit is still worth printing.
//The cut is at a whole code point.

static void Error_copy(C8 *dst, U32 size, const CharString src) {
	(void) CharString_formatFixed(Buffer_createRef(dst, size), NULL, NULL, NULL, "%.*s", (int) CharString_length(src), src.ptr);
}

//A name with an unpaired surrogate keeps what comes before it

static void Error_toUtf8(const wchar_t *src, C8 *dst, U32 size) {
	CharString converted = CharString_createNull();
	(void) CharString_createFromUTF16Fixed((const U16*) src, U64_MAX, Buffer_createRef(dst, size), &converted, NULL);
}

static void Error_moduleName(const C8 *path, C8 *name, U32 size) {

	CharString file = CharString_createRefCStrConst(path), part = CharString_createNull();

	if(CharString_cutBeforeLastSensitive(&file, '\\', &part))
		file = part;

	if(CharString_cutBeforeLastSensitive(&file, '/', &part))
		file = part;

	if(CharString_cutAfterLastSensitive(&file, '.', &part))
		file = part;

	Error_copy(name, size, file);
}

Bool Error_symbolizeFrame(const void *address, ErrorFrame *frame) {

	if(!address || !frame)
		return false;

	*frame = (ErrorFrame) { 0 };

	const HANDLE process = GetCurrentProcess();
	const DWORD64 addr = (DWORD64) address;

	//Bounded, so a fault while another thread is inside DbgHelp still gets reported

	const ELockAcquire acq = SpinLock_lock(&Error_symbolLock, 1 * SECOND);
	Bool success = false;

	if(acq < ELockAcquire_Success)
		return false;

	if(!Error_symbolsInitialized) {

		Error_symbolsInitialized = true;
		SymSetOptions(SymGetOptions() | SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);

		//Fails when something in the process already initialized it, which then serves as well

		SymInitialize(process, NULL, TRUE);
	}

	//An address in no module is where a walk left the code, which is not a frame

	const DWORD64 moduleBase = SymGetModuleBase64(process, addr);
	wchar_t modulePath[ERROR_FRAME_PATH] = { 0 };

	if(!moduleBase || !GetModuleFileNameW((HMODULE) moduleBase, modulePath, ERROR_FRAME_PATH - 1))
		goto clean;

	Error_toUtf8(modulePath, frame->modulePath, ERROR_FRAME_PATH);
	Error_moduleName(frame->modulePath, frame->module, sizeof(frame->module));

	success = true;

	//SYMBOL_INFO wants its name inline and is 8 byte aligned

	U64 symbolData[(sizeof(SYMBOL_INFO) + ERROR_FRAME_SYMBOL + 7) / 8] = { 0 };
	SYMBOL_INFO *symbol = (SYMBOL_INFO*) symbolData;
	symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
	symbol->MaxNameLen = ERROR_FRAME_SYMBOL - 1;

	if(SymFromAddr(process, addr, NULL, symbol))
		Error_copy(frame->symbol, ERROR_FRAME_SYMBOL, CharString_createRefAutoConst(symbol->Name, ERROR_FRAME_SYMBOL - 1));

	DWORD lineOffset = 0;
	IMAGEHLP_LINEW64 line = { .SizeOfStruct = sizeof(IMAGEHLP_LINEW64) };

	if(SymGetLineFromAddrW64(process, addr, &lineOffset, &line) && line.FileName) {
		Error_toUtf8(line.FileName, frame->file, ERROR_FRAME_PATH);
		frame->line = line.LineNumber;
	}

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Error_symbolLock);

	return success;
}
