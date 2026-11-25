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

//types/base/log_write.c

#include "types/base/log_write.h"
#include "types/base/thread.h"
#include "types/base/time.h"

#include <stdio.h>
#include <stdarg.h>
#include <inttypes.h>
#include <limits.h>

//Implemented per platform: the head, the body and a new line if the options ask for one leave as one unit.

impl void Log_sink(ELogLevel lvl, ELogOptions options, CharString head, CharString body);

void Log_write(ELogLevel lvl, ELogOptions options, CharString msg) {

	if(lvl >= ELogLevel_Count)
		return;

	//logcat stamps every line itself

	#if _PLATFORM_TYPE == PLATFORM_ANDROID
		options &= ~ELogOptions_Timestamp;
	#endif

	C8 headChars[96] = { 0 };
	CharString head = CharString_createRefSizedConst(headChars, 0, true);

	if(options & (ELogOptions_Timestamp | ELogOptions_Thread)) {

		C8 thread[24] = { 0 };
		TimeFormat stamp = { 0 };

		if(options & ELogOptions_Thread)
			(void) CharString_formatFixed(
				Buffer_createRef(thread, sizeof(thread)), NULL, NULL, NULL, "%"PRIu64, Thread_getId()
			);

		if(options & ELogOptions_Timestamp)
			Time_format(Time_now(), stamp, true);

		const Bool both = (options & ELogOptions_Thread) && (options & ELogOptions_Timestamp);

		if(!CharString_formatFixed(
			Buffer_createRef(headChars, sizeof(headChars)), &head, NULL, NULL, "[%s%s%s]: ", thread, both ? " " : "", stamp
		))
			head = CharString_createRefSizedConst(headChars, 0, true);
	}

	//A message is cut at INT_MAX bytes, which every sink can take

	if(!msg.ptr)
		msg = CharString_createRefSizedConst("", 0, true);

	else if(CharString_length(msg) > INT_MAX)
		msg = CharString_createRefSizedConst(msg.ptr, INT_MAX, false);

	Log_sink(lvl, options, head, msg);
}

void Log_writeFormat(ELogLevel lvl, ELogOptions options, const C8 *format, ...) {

	if(!format)
		return;

	C8 line[1024];
	CharString text = CharString_createNull();
	const Buffer buffer = Buffer_createRef(line, sizeof(line));

	va_list args;
	va_start(args, format);
	const Bool formatted = CharString_formatVariadicFixed(buffer, &text, NULL, NULL, format, args);
	va_end(args);

	if(formatted)
		Log_write(lvl, options, text);
}

void Log_flush() {
	fflush(stdout);
}
