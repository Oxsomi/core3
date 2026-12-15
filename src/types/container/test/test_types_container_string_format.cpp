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

//types/container/test/test_types_container_string_format.cpp
//CharString_format/formatVariadic/appendFormat/appendFormatVariadic: CharString paths, refusals, allocation failure.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
}}

using namespace oxc;
using namespace oxc::c;

static Bool Test_formatVariadicCall(
	const Allocator *alloc,
	CharString *result,
	Error *e_rr,
	const C8 *format,
	...
) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_formatVariadic(alloc, result, e_rr, format, args);
	va_end(args);
	return ok;
}

static Bool Test_appendFormatVariadicCall(
	const Allocator *alloc,
	CharString *s,
	Error *e_rr,
	const C8 *format,
	...
) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_appendFormatVariadic(alloc, s, e_rr, format, args);
	va_end(args);
	return ok;
}

static void Test_formatValues(Test *t) {

	Test_setModule(t, "CharString format");

	String embedded(*t->alloc), empty(*t->alloc), result(*t->alloc), noError(*t->alloc);

	Test_assert(t, "format %c zero embeds a NUL", (
		CharString_format(t->alloc, &embedded.handle(), &t->err, "%c", '\0') && embedded.length() == 1 &&
		embedded.data() && !embedded[0] && embedded.view().nullTerminated() && !embedded[1]
	));

	Test_assert(t, "format empty result is null", (
		CharString_format(t->alloc, &empty.handle(), &t->err, "%s", "") && !empty.data() && empty.empty()
	));

	Test_assert(t, "formatVariadic direct call", (
		Test_formatVariadicCall(t->alloc, &result.handle(), &t->err, "%d-%s", 12, "x") &&
		result == "12-x" && result.view().nullTerminated() && !result[result.length()]
	));

	Test_assert(t, "format success with NULL e_rr", (
		CharString_format(t->alloc, &noError.handle(), nullptr, "%d", 7) &&
		noError == "7" && noError.view().nullTerminated() && !noError[noError.length()]
	));
}

static void Test_formatRefusals(Test *t) {

	Test_setModule(t, "CharString format errors");

	struct FormatRow {
		const C8 *label;
		Bool append, variadic;
	};

	const FormatRow rows[] = {
		{ "format", false, false },
		{ "formatVariadic", false, true },
		{ "appendFormat", true, false },
		{ "appendFormatVariadic", true, true }
	};

	for(const auto &row : rows) {

		Test_setModule(t, row.label);

		auto call = [&](CharString *out, Error *err, const C8 *format) {

			if(row.append)
				return row.variadic ?
					Test_appendFormatVariadicCall(t->alloc, out, err, format, 1) :
					CharString_appendFormat(t->alloc, out, err, format, 1);

			return row.variadic ?
				Test_formatVariadicCall(t->alloc, out, err, format, 1) :
				CharString_format(t->alloc, out, err, format, 1);
		};

		String result(*t->alloc);
		Error err = Error_none();
		Bool ok = call(nullptr, &err, "%d");

		Test_assertRefused(t, "null result", ok, err, EGenericError_NullPointer, 1, 0);

		err = Error_none();
		ok = call(&result.handle(), &err, nullptr);
		Test_assertRefused(t, "null format", ok, err, EGenericError_NullPointer, row.append ? 3 : 2, 0);

		CharString ref = StringView("ref").handle();

		if(!row.append && !Test_assert(t, "format seed", result.createCopy("x", &t->err)))
			continue;

		err = Error_none();
		ok = call(row.append ? &ref : &result.handle(), &err, "%d");

		if(row.append) {
			Test_assertRefused(t, "const ref", ok, err, EGenericError_InvalidParameter, 1, 0);
			Test_assert(t, "ref unchanged", StringView(ref) == "ref");
		}

		else {
			Test_assertRefused(t, "nonempty result", ok, err, EGenericError_InvalidOperation, 0, 0);
			Test_assert(t, "result unchanged", result == "x");
		}
	}

	Test_setModule(t, "CharString format boundaries");
	Test_assert(t, "null result without error", !CharString_format(t->alloc, nullptr, nullptr, "%d", 1));

	String output(*t->alloc);
	output.handle() = StringView("").handle();

	Test_assert(t, "append empty const ref", (
		CharString_appendFormat(t->alloc, &output.handle(), &t->err, "%d", 5) &&
		output == "5" && output.view().nullTerminated() && !output[output.length()]
	));
}

static void Test_formatAllocFailure(Test *t) {

	Test_setModule(t, "CharString format allocation failure");

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);
	String result(alloc), seed(*t->alloc);
	Error err = Error_none();

	if(!Test_assert(t, "append failure seed", seed.createCopy("seed", &t->err)))
		return;

	const Bool fmtOk = CharString_format(&alloc, &result.handle(), &err, "%d", 1);
	Test_assertOomRefused(t, "format first allocation", fmtOk, err, &state, 1, !result.data() && result.empty());

	state.calls = 0;
	err = Error_none();

	const Bool appOk = CharString_appendFormat(&alloc, &seed.handle(), &err, "%0*d", 400, 9);

	Test_assertOomRefused(
		t, "append growth allocation", appOk, err, &state, 1,
		seed == "seed" && seed.view().nullTerminated() && !seed[seed.length()]
	);
}

extern "C" void Test_stringFormat(Test *t) {
	Test_formatValues(t);
	Test_formatRefusals(t);
	Test_formatAllocFailure(t);
}
