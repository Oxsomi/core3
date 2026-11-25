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

//types/container/platforms/windows/wlog.c

#include "types/container/string.h"
#include "types/container/log.h"
#include "types/container/file_base.h"
#include "types/container/buffer.h"
#include "types/container/list_basic_types.h"
#include "types/container/string_unicode.h"
#include "types/base/string_mut.h"
#include "types/base/error.h"
#include "types/base/allocator.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>
#include <signal.h>
#include <stdio.h>

//Carried over from OxC2

typedef struct CapturedStackTrace {

	const void *addr;
	CharString mod, sym;

	//File and line don't have to be specified, for external calls

	CharString fil;
	U32 lin;

} CapturedStackTrace;

void Log_printCapturedStackTraceCustom(
	const Allocator *alloc,
	const void **stackTrace,
	U64 stackSize,
	ELogLevel lvl,
	ELogOptions opt
) {
	if(!stackTrace || lvl >= ELogLevel_Count)
		return;

	const CharString outOfStackSize = CharString_createRefCStrConst("DEV ERROR: Maximum stackSize exceeded, truncating!");

	if(stackSize > STACKTRACE_SIZE)
		Log_log(alloc, lvl, opt, &outOfStackSize);

	CapturedStackTrace captured[STACKTRACE_SIZE] = { 0 };
	U64 captureCount = 0;

	CharString tmp = CharString_createNull();
	Bool anySymbol = false;
	Bool allocFailed = false;

	for(
		U64 i = 0;
		i < stackSize && i < STACKTRACE_SIZE &&
		stackTrace[i] && stackTrace[i] != (void*) 0xCCCCCCCCCCCCCCCC;
		++i
	) {
		ErrorFrame frame;

		if(!Error_symbolizeFrame(stackTrace[i], &frame))
			continue;

		anySymbol = true;

		CapturedStackTrace *capture = &captured[captureCount];
		capture->addr = stackTrace[i];

		//Copy symbol name, it lives in frame which goes out of scope

		if(frame.symbol[0]) {

			CharString symRef = CharString_createRefAuto(frame.symbol, sizeof(frame.symbol));
			CharString_formatPath(&symRef);

			if(!CharString_createCopy(symRef, alloc, &capture->sym, NULL)) {
				allocFailed = true;
				break;
			}
		}

		if(!CharString_createCopy(
			CharString_createRefAuto(frame.modulePath, sizeof(frame.modulePath)), alloc, &capture->mod, NULL
		)) {
			allocFailed = true;
			break;
		}

		if(frame.file[0])
			if(!CharString_createCopy(CharString_createRefAuto(frame.file, sizeof(frame.file)), alloc, &capture->fil, NULL)) {
				allocFailed = true;
				break;
			}

		capture->lin = frame.line;
		++captureCount;
	}

	if(allocFailed) {

		//Free whatever we managed to capture
		for(U64 j = 0; j <= captureCount && j < STACKTRACE_SIZE; ++j) {

			CharString_free(&captured[j].fil, alloc);
			CharString_free(&captured[j].sym, alloc);
			CharString_free(&captured[j].mod, alloc);
		}

		const CharString failedPrintStack = CharString_createRefCStrConst("Failed to print stacktrace:");
		Log_log(alloc, lvl, opt, &failedPrintStack);
		return;
	}

	opt |= ELogOptions_NoBreak | ELogOptions_NewLine;

	const CharString stackTraceMsg    = CharString_createRefCStrConst("Stacktrace:");
	const CharString stackTraceNoSyms = CharString_createRefCStrConst("Stacktrace: (No symbols)");

	Log_log(alloc, lvl, opt, anySymbol ? &stackTraceMsg : &stackTraceNoSyms);

	Bool panic = false;

	for(U64 i = 0; i < captureCount; ++i) {
		CapturedStackTrace capture = captured[i];

		Error formatErr = Error_none();

		if(!CharString_length(capture.sym))
			CharString_format(alloc, &tmp, &formatErr, "%p\n", capture.addr);

		else if(capture.lin)
			CharString_format(alloc, &tmp, &formatErr,
				"%p: %.*s!%.*s (%.*s, Line %"PRIu32")\n",
				capture.addr,
				(int) CharString_length(capture.mod), capture.mod.ptr,
				(int) CharString_length(capture.sym), capture.sym.ptr,
				(int) CharString_length(capture.fil), capture.fil.ptr,
				capture.lin
			);

		else
			CharString_format(alloc, &tmp, &formatErr,
				"%p: %.*s!%.*s\n",
				capture.addr,
				(int) CharString_length(capture.mod), capture.mod.ptr,
				(int) CharString_length(capture.sym), capture.sym.ptr
			);

		if(formatErr.genericError)
			panic = true;
		else {
			Log_log(alloc, lvl, opt &~ ELogOptions_Default, &tmp);
			CharString_free(&tmp, alloc);
		}

		CharString_free(&capture.fil, alloc);
		CharString_free(&capture.sym, alloc);
		CharString_free(&capture.mod, alloc);
	}

	const CharString panicMsg = CharString_createRefCStrConst("PANIC: Failed to format one of the stacktraces");
	if(panic)
		Log_log(alloc, lvl, opt, &panicMsg);
}

CharString Error_formatPlatformError(const Allocator *alloc, const Error *e_rr) {

	if(e_rr->paramValue0 == ERROR_SUCCESS)
		return CharString_createNull();

	wchar_t *lpBuffer = NULL;

	const DWORD f = FormatMessageW(
		FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		NULL,
		(DWORD) e_rr->paramValue0,
		MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL),
		(LPWSTR) &lpBuffer,
		0,
		NULL
	);

	//Unfortunately we have to copy, because we can't tell CharString to use LocalFree instead of free

	if(!f)
		return CharString_createNull();

	CharString res = CharString_createNull();
	CharString_createFromUTF16((const U16*) lpBuffer, U64_MAX, alloc, &res, NULL);

	LocalFree(lpBuffer);
	return res;
}
