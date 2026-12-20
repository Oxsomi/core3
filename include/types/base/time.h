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

//types/base/time.h

#pragma once
#include "types/base/string_base.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef ShortString TimeFormat;

//UTC nanoseconds since the Unix epoch. Calendar time can move backwards.
Ns Time_now();

//Nanoseconds from a monotonic clock with an unspecified origin. Returns U64_MAX on failure.
//Subtract readings from the same clock to measure an interval.
//frequency (optional): the clock's ticks per second. Pass 0 the first time and the same variable on later reads,
// so it is only queried once; on Unix the clock ticks in nanoseconds and it is set to SECOND.
Ns Time_monotonic(U64 *frequency);

U64 Time_clocks();

//e.g. year: 1970, month: 1, day: 1, hour: 0, minute: 0, seconds: 0, ns: 0 = (Ns)0
typedef struct Date {
	U32 ns;
	U16 year;
	U8 month;
	U8 day;
	U8 hour;
	U8 minute;
	U8 second;
	U8 padding;
} Date;

//Returns U64_MAX for invalid dates or timestamps outside the representable nanosecond range.
Ns Time_date(const Date *date, Bool isLocalTime);
Bool Time_getDate(Ns timestamp, Date *date, Bool isLocalTime);

static inline DNs Time_dns(Ns timeStamp0, Ns timeStamp1) {
	return (DNs)(timeStamp1 - timeStamp0);
}

static inline F64 Time_dt(Ns timeStamp0, Ns timeStamp1) {
	return (F64) Time_dns(timeStamp0, timeStamp1) / SECOND;
}

static inline I64 Time_clocksElapsed(U64 prevClocks) { return Time_dns(prevClocks, Time_clocks()); }
static inline DNs Time_elapsed(Ns prev) { return Time_dns(prev, Time_now()); }

//Formats YYYY-MM-DDThh:mm:ss.fffffffff with a Z suffix only for UTC; local time has no timezone suffix.
void Time_format(Ns time, TimeFormat timeString, Bool isLocalTime);
//Parses one to nine fractional digits, requiring a Z suffix for UTC and no suffix for local time.
//Local timestamps use the system timezone and its daylight saving rules; repeated local times are ambiguous.
Bool Time_parseFormat(Ns *time, TimeFormat format, Bool isLocalTime);

#ifdef __cplusplus
	}
#endif
