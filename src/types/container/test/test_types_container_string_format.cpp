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

using namespace oxc::c;

static Bool Test_formatVariadicCall(
	const Allocator *alloc, CharString *result, Error *e_rr, const C8 *format, ...
) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_formatVariadic(alloc, result, e_rr, format, args);
	va_end(args);
	return ok;
}

static Bool Test_appendFormatVariadicCall(
	const Allocator *alloc, CharString *s, Error *e_rr, const C8 *format, ...
) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_appendFormatVariadic(alloc, s, e_rr, format, args);
	va_end(args);
	return ok;
}

static void Test_formatValues(Test *t) {

	Test_setModule(t, "CharString format");

	CharString result = CharString_createNull();

	Test_assert(t, "format %c zero embeds a NUL",
		CharString_format(t->alloc, &result, &t->err, "%c", '\0') && CharString_length(result) == 1 &&
		result.ptr[0] == '\0' && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(t, "format empty result is null",
		CharString_format(t->alloc, &result, &t->err, "%s", "") && !result.ptr && !CharString_length(result)
	);

	Test_assert(t, "formatVariadic direct call",
		Test_formatVariadicCall(t->alloc, &result, &t->err, "%d-%s", (int) 12, "x") &&
		CharString_equalsCStringSensitive(&result, "12-x") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	CharString nulErr = CharString_createNull();
	Test_assert(t, "format success with NULL e_rr",
		CharString_format(t->alloc, &nulErr, NULL, "%d", (int) 7) &&
		CharString_equalsCStringSensitive(&nulErr, "7") && CharString_isNullTerminated(nulErr)
	);

	CharString_free(&nulErr, t->alloc);

	CharString nulS = CharString_createNull();
	Test_assert(t, "appendFormat success with NULL e_rr",
		CharString_appendFormat(t->alloc, &nulS, NULL, "%s", "ok") &&
		CharString_equalsCStringSensitive(&nulS, "ok") && CharString_isNullTerminated(nulS)
	);

	CharString_free(&nulS, t->alloc);
}

static void Test_formatRefusals(Test *t) {

	Test_setModule(t, "CharString format errors");

	CharString result = CharString_createNull();
	CharString s = CharString_createNull();
	Error err = Error_none();
	Bool ok = false;

	ok = CharString_format(t->alloc, NULL, &err, "%d", (int) 1);
	Test_assertRefused(t, "format null result", ok, err, EGenericError_NullPointer, 1, 0);
	err = Error_none();
	ok = CharString_format(t->alloc, &result, &err, NULL);
	Test_assertRefused(t, "format null format", ok, err, EGenericError_NullPointer, 2, 0);

	Test_assert(t, "format seeds result", CharString_format(t->alloc, &result, &err, "x"));
	err = Error_none();
	ok = CharString_format(t->alloc, &result, &err, "%d", (int) 1);
	Test_assertRefused(t, "format non empty result", ok, err, EGenericError_InvalidOperation, 0, 0);
	Test_assert(t, "format non empty result keeps contents", CharString_equalsCStringSensitive(&result, "x"));
	err = Error_none();
	ok = Test_formatVariadicCall(t->alloc, &result, &err, "%d", (int) 1);
	Test_assertRefused(t, "formatVariadic non empty result", ok, err, EGenericError_InvalidOperation, 0, 0);
	CharString_free(&result, t->alloc);
	Test_assert(t, "format null result without error", !CharString_format(t->alloc, NULL, NULL, "%d", (int) 1));

	err = Error_none();
	ok = Test_formatVariadicCall(t->alloc, NULL, &err, "%d", (int) 1);
	Test_assertRefused(t, "formatVariadic null result", ok, err, EGenericError_NullPointer, 1, 0);
	err = Error_none();
	ok = Test_formatVariadicCall(t->alloc, &result, &err, NULL);
	Test_assertRefused(t, "formatVariadic null format", ok, err, EGenericError_NullPointer, 2, 0);

	err = Error_none();
	ok = CharString_appendFormat(t->alloc, NULL, &err, "%d", (int) 1);
	Test_assertRefused(t, "appendFormat null s", ok, err, EGenericError_NullPointer, 1, 0);
	err = Error_none();
	ok = CharString_appendFormat(t->alloc, &s, &err, NULL);
	Test_assertRefused(t, "appendFormat null format", ok, err, EGenericError_NullPointer, 3, 0);

	CharString ref = CharString_createRefCStrConst("ref");
	err = Error_none();
	ok = CharString_appendFormat(t->alloc, &ref, &err, "%d", (int) 1);
	Test_assertRefused(t, "appendFormat ref", ok, err, EGenericError_InvalidParameter, 1, 0);
	Test_assert(t, "appendFormat ref keeps contents", CharString_equalsCStringSensitive(&ref, "ref"));

	//An empty const ref is accepted; a non-empty ref needs managed memory.
	CharString emptyRef = CharString_createRefCStrConst("");
	err = Error_none();
	ok = CharString_appendFormat(t->alloc, &emptyRef, &err, "%d", (int) 5) &&
		CharString_equalsCStringSensitive(&emptyRef, "5") && CharString_isNullTerminated(emptyRef);
	Test_assert(t, "appendFormat empty const ref accepted", ok);
	CharString_free(&emptyRef, t->alloc);

	err = Error_none();
	ok = Test_appendFormatVariadicCall(t->alloc, NULL, &err, "%d", (int) 1);
	Test_assertRefused(t, "appendFormatVariadic null s", ok, err, EGenericError_NullPointer, 1, 0);
	err = Error_none();
	ok = Test_appendFormatVariadicCall(t->alloc, &s, &err, NULL);
	Test_assertRefused(t, "appendFormatVariadic null format", ok, err, EGenericError_NullPointer, 3, 0);
	err = Error_none();
	ok = Test_appendFormatVariadicCall(t->alloc, &ref, &err, "%d", (int) 1);
	Test_assertRefused(t, "appendFormatVariadic ref", ok, err, EGenericError_InvalidParameter, 1, 0);
}

static void Test_formatAllocFailure(Test *t) {

	Test_setModule(t, "CharString format allocation failure");

	Error err = Error_none();

	FailingAllocator state;
	const Allocator alloc = FailingAllocator_create(&state, t->alloc, 1);
	CharString failResult = CharString_createNull();
	CharString failS = CharString_createNull();

	Test_assert(t, "append failure seeds string", CharString_appendFormat(t->alloc, &failS, &err, "%s", "seed"));

	err = Error_none();
	const Bool fmtOk = CharString_format(&alloc, &failResult, &err, "%d", (int) 1);
	Test_assertOomRefused(
		t, "format first allocation", fmtOk, err, &state, 1,
		!failResult.ptr && !CharString_length(failResult)
	);

	state.calls = 0;
	err = Error_none();
	const Bool appOk = CharString_appendFormat(&alloc, &failS, &err, "%0*d", (int) 400, (int) 9);
	Test_assertOomRefused(
		t, "append growth allocation", appOk, err, &state, 1,
		CharString_equalsCStringSensitive(&failS, "seed") && CharString_isNullTerminated(failS)
	);

	CharString_free(&failS, t->alloc);
	CharString_free(&failResult, t->alloc);
}

extern "C" void Test_stringFormat(Test *t) {
	Test_formatValues(t);
	Test_formatRefusals(t);
	Test_formatAllocFailure(t);
}
