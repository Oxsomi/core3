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

//types/base/log_write.h

#pragma once
#include "types/base/string_base.h"
#include "types/base/platform_types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef enum ELogLevel {
	ELogLevel_Debug,
	ELogLevel_Performance,
	ELogLevel_Warn,
	ELogLevel_Error,
	ELogLevel_Count
} ELogLevel;

typedef enum ELogOptions {

	ELogOptions_None        = 0,

	ELogOptions_Timestamp    = 1 << 0,
	ELogOptions_NewLine        = 1 << 1,
	ELogOptions_Thread        = 1 << 2,
	ELogOptions_NoBreak        = 1 << 3,        //No debug break
	ELogOptions_NoColor        = 1 << 4,        //No color or escapes, for lines another program parses

	ELogOptions_Default        = ELogOptions_Timestamp | ELogOptions_NewLine | ELogOptions_Thread

} ELogOptions;

//The writer behind Log. It never allocates and needs no Platform or Allocator, so it works inside an allocator and in a
// crash handler. It is stdio on POSIX, so not async signal safe.
//Where Log is out of reach, library code prints through this and Log_writeFormat, not the printf family.

void Log_write(ELogLevel lvl, ELogOptions options, CharString msg);

//The same through a 1 KiB stack buffer, a longer result is cut at a whole code point. Not for a user supplied format.
void Log_writeFormat(ELogLevel lvl, ELogOptions options, const C8 *format, ...) OXC3_PRINTF_FORMAT(3, 4);

//Everything written so far has left the process.
//Call it before abort, _Exit or any path that skips stdio's flush at exit.
void Log_flush();

#ifdef __cplusplus
	}
#endif
