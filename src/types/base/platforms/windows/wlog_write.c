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

//types/base/platforms/windows/wlog_write.c

#include "types/base/log_write.h"
#include "types/base/buffer_unicode.h"
#include "types/base/lock.h"
#include "types/base/constants.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

//See Log_sink.
//A console and the debugger take UTF-16 and a console takes colors, a redirected stdout takes the UTF-8 as it is.
//Console colors are attributes set around the text, so the lock keeps them from mixing between threads.

static const WORD COLORS[] = {
	2,    //green
	3,    //cyan
	14,   //yellow
	4     //red
};

static SpinLock Log_lock = { 0 };

static Bool Log_isConsole(HANDLE stdOut) {

	//GetFileType returning FILE_TYPE_UNKNOWN on failure already fails this check, so no GetLastError is needed.

	if((GetFileType(stdOut) &~ FILE_TYPE_REMOTE) != FILE_TYPE_CHAR)
		return false;

	DWORD mode;
	return GetConsoleMode(stdOut, &mode);
}

//UTF-8 to UTF-16 through a stack chunk, which only ever ends between code points.
//Bytes that are not valid UTF-8 come out as U+FFFD.

#define LOG_CHUNK 256

static void Log_emitWide(HANDLE console, Bool debugger, U16 *chars, U64 count) {

	chars[count] = 0;

	if(debugger)
		OutputDebugStringW((LPCWSTR) chars);

	if(console)
		WriteConsoleW(console, (LPCWSTR) chars, (DWORD) count, NULL, NULL);
}

static void Log_writeWide(HANDLE console, Bool debugger, CharString str) {

	const Buffer in = CharString_bufferConst(str);

	U16 chars[LOG_CHUNK + 1];
	const Buffer out = Buffer_createRef(chars, LOG_CHUNK * sizeof(U16));
	U64 count = 0;

	for(U64 i = 0; i < Buffer_length(in); ) {

		//A code point takes two units at most

		if(count + 2 > LOG_CHUNK) {
			Log_emitWide(console, debugger, chars, count);
			count = 0;
		}

		UnicodeCodePoint codePoint = in.ptr[i];
		U64 used = 1;

		if(codePoint >= 0x80) {

			UnicodeCodePointInfo info;

			if(Buffer_readAsUTF8(in, i, &info, NULL)) {
				codePoint = info.index;
				used = info.bytes;
			}

			else codePoint = 0xFFFD;
		}

		U8 bytes = 0;

		if(Buffer_writeAsUTF16(out, count * sizeof(U16), codePoint, &bytes, NULL))
			count += bytes / sizeof(U16);

		i += used;
	}

	if(count)
		Log_emitWide(console, debugger, chars, count);
}

static Bool Log_writeFile(HANDLE file, CharString str) {

	const C8 *ptr = str.ptr;
	U64 left = CharString_length(str);

	while(left) {

		DWORD written = 0;

		if(!WriteFile(file, ptr, (DWORD) left, &written, NULL) || !written)
			return false;

		ptr += written;
		left -= written;
	}

	return true;
}

void Log_sink(ELogLevel lvl, ELogOptions options, CharString head, CharString body) {

	const Bool debugger = IsDebuggerPresent();
	const HANDLE stdOut = GetStdHandle(STD_OUTPUT_HANDLE);
	const Bool hasStdOut = stdOut && stdOut != INVALID_HANDLE_VALUE;
	const Bool console = hasStdOut && Log_isConsole(stdOut);

	if(hasStdOut || debugger) {

		//A holder that doesn't let go within a second costs this line its color, not the line

		const ELockAcquire acq = SpinLock_lock(&Log_lock, SECOND);
		const Bool color = console && !(options & ELogOptions_NoColor) && acq >= ELockAcquire_Success;

		CONSOLE_SCREEN_BUFFER_INFO info = { 0 };

		if(color) {
			GetConsoleScreenBufferInfo(stdOut, &info);
			SetConsoleTextAttribute(stdOut, COLORS[lvl]);
		}

		const Bool newLine = options & ELogOptions_NewLine;
		const CharString parts[3] = { head, body, CharString_createRefSizedConst(newLine ? "\n" : "", newLine, true) };

		Bool failed = false;

		for(U64 i = 0; i < 3 && !failed; ++i) {

			if(console || debugger)
				Log_writeWide(console ? stdOut : NULL, debugger, parts[i]);

			if(hasStdOut && !console)
				failed = !Log_writeFile(stdOut, parts[i]);
		}

		if(color)
			SetConsoleTextAttribute(stdOut, info.wAttributes);

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&Log_lock);
	}

	if(debugger && lvl >= ELogLevel_Error && !(options & ELogOptions_NoBreak))
		DebugBreak();
}
