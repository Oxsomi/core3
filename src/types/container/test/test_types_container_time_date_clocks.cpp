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

//types/container/test/test_types_container_time_date_clocks.cpp

#include "types/base/time.hpp"

//The C test framework carries an extern "C" guard, so include it inside oxc::c (after the wrapper,
// which already pulled its C-header deps into oxc::c). See test_types_container_hpp.cpp for why.
namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_timeDateClocks(Test *test) {

	Test_setModule(test, "TimeDateClocks");

	//UTC only; the expected fields follow the Unix epoch definition for each timestamp.

	//One row per Time_getDate case: the timestamp, the expected Date fields and the section name.
	typedef struct {
		Ns timestamp;
		U32 ns;
		U16 year;
		U8 month;
		U8 day;
		U8 hour;
		U8 minute;
		U8 second;
		const C8 *name;
	} GetDateCase;

	static const GetDateCase getDates[] = {
		{ 0ULL, 0, 1970, 1, 1, 0, 0, 0, "Time_getDate epoch 0" },
		{ 951827696123456789ULL, 123456789, 2000, 2, 29, 12, 34, 56, "Time_getDate 2000-02-29 leap day" },
		{ 4107542399999999999ULL, 999999999, 2100, 2, 28, 23, 59, 59, "Time_getDate 2100-02-28 last ns of Feb" },
		{ 4107542400000000000ULL, 0, 2100, 3, 1, 0, 0, 0, "Time_getDate 2100-03-01 after Feb 2100" },
		{ 1735689599999999999ULL, 999999999, 2024, 12, 31, 23, 59, 59, "Time_getDate 2024-12-31 23:59:59.999999999" },
		{ 18446744073709551615ULL, 709551615, 2554, 7, 21, 23, 34, 33, "Time_getDate U64_MAX" }
	};

	for (U64 i = 0; i < sizeof(getDates) / sizeof(getDates[0]); ++i) {
		const GetDateCase *c = &getDates[i];
		Date date = { };
		const Bool ok = Time_getDate(c->timestamp, &date, false);
		const Bool fields = date.ns == c->ns && date.year == c->year && date.month == c->month && date.day == c->day
			&& date.hour == c->hour && date.minute == c->minute && date.second == c->second;

		Test_assert(test, c->name, ok && fields);
	}

	//A NULL date pointer returns false and writes nothing.
	Date date = { 1, 2, 3, 4, 5, 6, 7, 0 };
	const Date sentinel = date;

	Test_assert(test, "Time_getDate NULL date returns false", !Time_getDate(0, NULL, false));

	const Bool untouched = date.ns == sentinel.ns && date.year == sentinel.year && date.month == sentinel.month
		&& date.day == sentinel.day && date.hour == sentinel.hour && date.minute == sentinel.minute
		&& date.second == sentinel.second;

	Test_assert(test, "Time_getDate NULL date leaves the output untouched", untouched);

	//Time_date converts a Date back to a timestamp; want U64_MAX marks the invalid cases.
	typedef struct {
		Date date;
		Ns want;
		const C8 *name;
	} DateCase;

	static const DateCase dateCases[] = {
		{ { 0, 1970, 1, 1, 0, 0, 0, 0 }, 0ULL, "Time_date epoch 0" },
		{ { 123456789, 2000, 2, 29, 12, 34, 56, 0 }, 951827696123456789ULL, "Time_date 2000-02-29 leap, divisible by 400" },
		{ { 999999999, 2100, 2, 28, 23, 59, 59, 0 }, 4107542399999999999ULL, "Time_date 2100-02-28 exact fit" },
		{ { 0, 2100, 3, 1, 0, 0, 0, 0 }, 4107542400000000000ULL, "Time_date 2100-03-01, 2100 not leap" },
		{ { 709551614, 2554, 7, 21, 23, 34, 33, 0 }, 18446744073709551614ULL, "Time_date U64_MAX - 1 exact fit" },
		{ { 709551615, 2554, 7, 21, 23, 34, 33, 0 }, U64_MAX, "Time_date U64_MAX sentinel, one past the fit" },
		{ { 0, 2100, 2, 29, 0, 0, 0, 0 }, U64_MAX, "Time_date 2100-02-29 invalid" },
		{ { 999999999, 1969, 12, 31, 23, 59, 59, 0 }, U64_MAX, "Time_date 1969 before the epoch" },
		{ { 0, 2000, 0, 15, 0, 0, 0, 0 }, U64_MAX, "Time_date month 0 invalid" },
		{ { 0, 2000, 13, 15, 0, 0, 0, 0 }, U64_MAX, "Time_date month 13 invalid" },
		{ { 0, 2000, 6, 0, 0, 0, 0, 0 }, U64_MAX, "Time_date day 0 invalid" },
		{ { 0, 2000, 6, 32, 0, 0, 0, 0 }, U64_MAX, "Time_date day 32 invalid" },
		{ { 0, 2000, 6, 15, 24, 0, 0, 0 }, U64_MAX, "Time_date hour 24 invalid" },
		{ { 0, 2000, 6, 15, 0, 60, 0, 0 }, U64_MAX, "Time_date minute 60 invalid" },
		{ { 0, 2000, 6, 15, 0, 0, 60, 0 }, U64_MAX, "Time_date second 60 invalid" },
		{ { 1000000000, 2000, 6, 15, 12, 0, 0, 0 }, U64_MAX, "Time_date ns 1000000000 invalid" }
	};

	for (U64 i = 0; i < sizeof(dateCases) / sizeof(dateCases[0]); ++i) {
		const DateCase *c = &dateCases[i];
		Test_assert(test, c->name, Time_date(&c->date, false) == c->want);
	}

	Test_assert(test, "Time_date NULL date returns U64_MAX", Time_date(NULL, false) == U64_MAX);

	//Time_clocksElapsed brackets the clocks read between: it is never smaller than the difference
	// of the two outer readings, nor larger than the difference of the two later ones.
	const U64 first = Time_clocks();
	const U64 second = Time_clocks();
	const I64 elapsed = Time_clocksElapsed(first);
	const U64 third = Time_clocks();

	Test_assert(test, "Time_clocksElapsed since a reading is not negative", elapsed >= 0);
	Test_assert(test, "Time_clocksElapsed is bracketed by the surrounding readings",
		elapsed >= (I64) (second - first) && elapsed <= (I64) (third - first)
	);

	//Time_dns is the signed clock difference between two readings.
	Test_assert(test, "Time_dns of equal stamps is 0", Time_dns(123456789, 123456789) == 0);
	Test_assert(test, "Time_dns forward is positive", Time_dns(5, 10) == 5);
	Test_assert(test, "Time_dns backward is negative", Time_dns(10, 5) == -5);
}
