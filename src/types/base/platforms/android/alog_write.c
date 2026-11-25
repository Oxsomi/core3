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

//types/base/platforms/android/alog_write.c

#include "types/base/log_write.h"
#include <android/log.h>

//See Log_sink.
//logcat has no colors and stamps every line itself.
//A line is cut at the buffer's 4 KiB, which is about what one logcat entry holds.

void Log_sink(ELogLevel lvl, ELogOptions options, CharString head, CharString body) {

	int androidLvl;

	switch(lvl) {
		default:                        androidLvl = ANDROID_LOG_DEBUG;     break;
		case ELogLevel_Performance:     androidLvl = ANDROID_LOG_INFO;      break;
		case ELogLevel_Warn:            androidLvl = ANDROID_LOG_WARN;      break;
		case ELogLevel_Error:           androidLvl = ANDROID_LOG_ERROR;     break;
	}

	C8 line[4096];

	(void) CharString_formatFixed(
		Buffer_createRef(line, sizeof(line)), NULL, NULL, NULL, "%.*s%.*s%s",
		(int) CharString_length(head), head.ptr,
		(int) CharString_length(body), body.ptr,
		options & ELogOptions_NewLine ? "\n" : ""
	);

	__android_log_write(androidLvl, "OxC3", line);
}
