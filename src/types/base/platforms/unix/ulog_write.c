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

//types/base/platforms/unix/ulog_write.c

#include "types/base/log_write.h"
#include "types/base/platform_types.h"

//Android has logcat instead, and both directories build there

#if _PLATFORM_TYPE != PLATFORM_ANDROID

	#include <stdio.h>

	//See Log_sink.
	//The whole line is written under one stdio lock, which keeps it from mixing with another thread's.

	static const C8 *COLORS[] = {
		"\x1b[1;32m",    //green
		"\x1b[1;36m",    //cyan
		"\x1b[1;33m",    //yellow
		"\x1b[1;31m"     //red
	};

	static void Log_put(CharString str) {

		const U64 length = CharString_length(str);

		if(length)
			fwrite(str.ptr, 1, length, stdout);
	}

	void Log_sink(ELogLevel lvl, ELogOptions options, CharString head, CharString body) {

		const Bool color = !(options & ELogOptions_NoColor);

		flockfile(stdout);

		if(color)
			Log_put(CharString_createRefCStrConst(COLORS[lvl]));

		Log_put(head);
		Log_put(body);

		if(options & ELogOptions_NewLine)
			Log_put(CharString_createRefCStrConst("\n"));

		if(color)
			Log_put(CharString_createRefCStrConst("\x1b[1;0m"));

		funlockfile(stdout);
	}

#endif
