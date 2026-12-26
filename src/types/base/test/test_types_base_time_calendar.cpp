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

//types/base/test/test_types_base_time_calendar.cpp
//Pins the UTC calendar maths of Time_date, Time_getDate, Time_format and Time_parseFormat.

#include "types/base/time.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/string_read_helper.h"

	static Ns timeCalendarDate(
		const U16 year,
		const U8 month,
		const U8 day,
		const U8 hour,
		const U8 minute,
		const U8 second,
		const U32 ns
	) {
		const Date date = { ns, year, month, day, hour, minute, second, 0 };
		return Time::date(&date, false);
	}

	static Bool timeCalendarDateEq(const Date *a, const Date *b) {
		return Buffer_eq(Buffer_createRefConst(a, sizeof(*a)), Buffer_createRefConst(b, sizeof(*b)));
	}

	static Bool timeCalendarFormatEq(const Ns time, const C8 *expected) {

		TimeFormat text{};
		Time::format(time, text, false);

		const CharString ref = CharString_createRefShortString(text);

		return CharString_equalsCStringSensitive(&ref, expected);
	}

	static Bool timeCalendarParseEq(const C8 *text, const Ns expected) {
		Ns parsed = 0;
		return Time::parseFormat(&parsed, (C8 *) text, false) && parsed == expected;
	}

	static Bool timeCalendarParseRefused(const C8 *text) {
		Ns parsed = 12345;
		return !Time::parseFormat(&parsed, (C8 *) text, false) && parsed == 12345;
	}
}}

extern "C" void Test_timeCalendar(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "Time/calendar");

	//Time_date accepts valid UTC dates and rejects everything else; the expected timestamps
	// come from Python's datetime module.

	Test_assert(t, "epoch", timeCalendarDate(1970, 1, 1, 0, 0, 0, 0) == 0);
	Test_assert(t, "before the epoch is out of range", timeCalendarDate(1969, 12, 31, 23, 59, 59, 0) == U64_MAX);
	Test_assert(t, "century leap day", timeCalendarDate(2000, 2, 29, 12, 0, 0, 0) == 951825600000000000ULL);
	Test_assert(t, "century nonleap February 29", timeCalendarDate(2100, 2, 29, 12, 0, 0, 0) == U64_MAX);
	Test_assert(t, "century nonleap March 1", timeCalendarDate(2100, 3, 1, 0, 0, 0, 0) == 4107542400000000000ULL);
	Test_assert(t, "leap day", timeCalendarDate(2024, 2, 29, 12, 34, 56, 0) == 1709210096000000000ULL);
	Test_assert(t, "nonleap February 29", timeCalendarDate(2023, 2, 29, 12, 0, 0, 0) == U64_MAX);
	Test_assert(t, "400 year rule skips 2200", timeCalendarDate(2200, 2, 29, 0, 0, 0, 0) == U64_MAX);
	Test_assert(t, "hour 24", timeCalendarDate(2024, 6, 15, 24, 0, 0, 0) == U64_MAX);
	Test_assert(t, "minute 60", timeCalendarDate(2024, 6, 15, 0, 60, 0, 0) == U64_MAX);
	Test_assert(t, "second 60", timeCalendarDate(2024, 6, 15, 0, 0, 60, 0) == U64_MAX);
	Test_assert(t, "ns 999999999", timeCalendarDate(2024, 6, 15, 1, 2, 3, 999999999) == 1718413323999999999ULL);
	Test_assert(t, "ns 1000000000", timeCalendarDate(2024, 6, 15, 1, 2, 3, 1000000000) == U64_MAX);
	Test_assert(t, "month 0", timeCalendarDate(2024, 0, 15, 0, 0, 0, 0) == U64_MAX);
	Test_assert(t, "month 13", timeCalendarDate(2024, 13, 15, 0, 0, 0, 0) == U64_MAX);
	Test_assert(t, "day 0", timeCalendarDate(2024, 6, 0, 0, 0, 0, 0) == U64_MAX);
	Test_assert(t, "NULL date", Time::date(nullptr, false) == U64_MAX);
	Test_assert(t, "getDate without a date", !Time::getDate(0, nullptr, false));

	//The last representable timestamp is U64_MAX - 1; U64_MAX itself is the error value.

	Test_assert(t, "largest representable timestamp",
		timeCalendarDate(2554, 7, 21, 23, 34, 33, 709551614) == 18446744073709551614ULL
	);

	Test_assert(t, "U64_MAX is refused as a timestamp",
		timeCalendarDate(2554, 7, 21, 23, 34, 33, 709551615) == U64_MAX
	);

	Test_assert(t, "one second past the last second",
		timeCalendarDate(2554, 7, 21, 23, 34, 34, 0) == U64_MAX
	);

	//Every month of leap year 2024: the last day is valid, the day after it is not.
	//February carries the leap rule (29 days); the last days come from Python's calendar.

	const U8 lastDays[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

	Bool monthEndsValid = true;
	Bool monthEndsRefused = true;

	for(U8 month = 1; month <= 12; ++month) {
		monthEndsValid &= timeCalendarDate(2024, month, lastDays[month - 1], 12, 0, 0, 0) != U64_MAX;
		monthEndsRefused &= timeCalendarDate(2024, month, lastDays[month - 1] + 1, 12, 0, 0, 0) == U64_MAX;
	}

	Test_assert(t, "every month last day is valid", monthEndsValid);
	Test_assert(t, "every day after a month last day is invalid", monthEndsRefused);

	//Time_getDate inverts Time_date over dates spread across the whole range: leap days,
	// year boundaries and century nonleap years; the expected timestamps come from Python's datetime module.

	const Date table[] = {
		{ 0, 1970, 1, 1, 0, 0, 0, 0 },
		{ 123456789, 1972, 2, 29, 12, 34, 56, 0 },
		{ 999999999, 1999, 12, 31, 23, 59, 59, 0 },
		{ 0, 2000, 2, 29, 0, 0, 0, 0 },
		{ 1, 2023, 6, 15, 8, 9, 10, 0 },
		{ 500000000, 2024, 2, 29, 23, 59, 59, 0 },
		{ 0, 2100, 2, 28, 12, 0, 0, 0 },
		{ 0, 2100, 3, 1, 0, 0, 0, 0 },
		{ 0, 2400, 2, 29, 0, 0, 0, 0 },
		{ 0, 2500, 1, 1, 0, 0, 0, 0 },
		{ 0, 2554, 7, 21, 23, 34, 33, 0 },
		{ 709551614, 2554, 7, 21, 23, 34, 33, 0 }
	};

	const Ns tableNs[] = {
		0,
		68214896123456789ULL,
		946684799999999999ULL,
		951782400000000000ULL,
		1686816550000000001ULL,
		1709251199500000000ULL,
		4107499200000000000ULL,
		4107542400000000000ULL,
		13574563200000000000ULL,
		16725225600000000000ULL,
		18446744073000000000ULL,
		18446744073709551614ULL
	};

	Date back{};

	Bool tableOk = true;

	for(U64 i = 0; i < sizeof(table) / sizeof(table[0]); ++i) {
		const Ns ts = Time::date(&table[i], false);
		tableOk &= ts == tableNs[i];
		tableOk &= Time::getDate(ts, &back, false) && timeCalendarDateEq(&back, &table[i]);
	}

	Test_assert(t, "date and getDate roundtrip over the table", tableOk);

	//The nanosecond after the last of 1999 is the first of 2000.

	const Date newYear = { 0, 2000, 1, 1, 0, 0, 0, 0 };

	Test_assert(t, "year boundary rollover",
		Time::getDate(946684799999999999ULL + 1, &back, false) && timeCalendarDateEq(&back, &newYear)
	);

	//Timestamps around a day rollover: the last nanosecond of a day and the first of the next.

	const Date epochDay = { 0, 1970, 1, 1, 0, 0, 0, 0 };
	const Date firstNs = { 1, 1970, 1, 1, 0, 0, 0, 0 };
	const Date lastOfDay = { 999999999, 1970, 1, 1, 23, 59, 59, 0 };
	const Date nextDay = { 0, 1970, 1, 2, 0, 0, 0, 0 };

	Bool rolloverOk = Time::getDate(0, &back, false) && timeCalendarDateEq(&back, &epochDay);

	rolloverOk &= Time::getDate(1, &back, false) && timeCalendarDateEq(&back, &firstNs);
	rolloverOk &= Time::getDate(86399999999999ULL, &back, false) && timeCalendarDateEq(&back, &lastOfDay);
	rolloverOk &= Time::getDate(86400000000000ULL, &back, false) && timeCalendarDateEq(&back, &nextDay);

	Test_assert(t, "day rollover timestamps", rolloverOk);

	const Date lastNs = { 709551615, 2554, 7, 21, 23, 34, 33, 0 };

	Test_assert(t, "getDate U64_MAX", Time::getDate(U64_MAX, &back, false) && timeCalendarDateEq(&back, &lastNs));

	//Time_clocksElapsed read between two clock readings is bracketed by them.

	const U64 first = Time::clocks();
	const U64 second = Time::clocks();
	const I64 elapsed = Time::clocksElapsed(first);
	const U64 third = Time::clocks();

	Test_assert(t, "clocksElapsed is bracketed by the surrounding readings",
		elapsed >= (I64) (second - first) && elapsed <= (I64) (third - first)
	);

	//Time_dns is the signed difference between two stamps.

	Test_assert(t, "dns of equal stamps", Time::dns(123456789, 123456789) == 0);
	Test_assert(t, "dns forward", Time::dns(5, 10) == 5);
	Test_assert(t, "dns backward", Time::dns(10, 5) == -5);

	//Time_format writes the fixed width ISO 8601 UTC text; the expected texts come from
	// Python's datetime module.

	Test_assert(t, "format epoch", timeCalendarFormatEq(0, "1970-01-01T00:00:00.000000000Z"));
	Test_assert(t, "format leap day", timeCalendarFormatEq(1709210096123456789ULL, "2024-02-29T12:34:56.123456789Z"));
	Test_assert(t, "format year end", timeCalendarFormatEq(946684799999999999ULL, "1999-12-31T23:59:59.999999999Z"));
	Test_assert(t, "format max range", timeCalendarFormatEq(18446744073709551614ULL, "2554-07-21T23:34:33.709551614Z"));
	Test_assert(t, "format one digit month and day",
		timeCalendarFormatEq(1725498123000000000ULL, "2024-09-05T01:02:03.000000000Z")
	);

	//Time_parseFormat accepts one to nine fractional digits with the Z suffix and refuses
	// everything else, leaving the output untouched.

	Test_assert(t, "parse nine fractional digits",
		timeCalendarParseEq("2024-02-29T12:34:56.123456789Z", 1709210096123456789ULL)
	);

	Test_assert(t, "parse one fractional digit scaled",
		timeCalendarParseEq("2024-02-29T12:34:56.000000001Z", 1709210096000000001ULL)
	);

	Test_assert(t, "parse refuses lowercase t", timeCalendarParseRefused("2024-02-29t12:34:56.000000000Z"));
	Test_assert(t, "parse refuses missing Z", timeCalendarParseRefused("2024-02-29T12:34:56.000000000"));
	Test_assert(t, "parse refuses month 00", timeCalendarParseRefused("2024-00-15T12:34:56.000000000Z"));
	Test_assert(t, "parse refuses month 13", timeCalendarParseRefused("2024-13-15T12:34:56.000000000Z"));
	Test_assert(t, "parse refuses day 32", timeCalendarParseRefused("2024-02-32T12:34:56.000000000Z"));
	Test_assert(t, "parse refuses trailing junk", timeCalendarParseRefused("2024-02-29T12:34:56.00000000Z9"));
	Test_assert(t, "parse refuses zero fractional digits", timeCalendarParseRefused("2024-02-29T12:34:56Z"));
	Test_assert(t, "parse refuses ten fractional digits", timeCalendarParseRefused("2024-02-29T12:34:56.1234567890Z"));
}
