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
//
//CharString_format, CharString_formatVariadic, CharString_appendFormat and CharString_appendFormatVariadic.
//
//The success rows cover the CharString-specific paths: NUL embedding, the empty result, the Variadic
// twin and success with a NULL e_rr. The error rows check the documented refusals: null pointers,
// a result that already holds memory, a const ref with content, and the first allocation failing.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#define S(x) CharString_createRefCStrConst(x)

static Bool Test_strEq(CharString a, const C8 *b) {
	const CharString bs = S(b);
	return CharString_equalsStringSensitive(&a, &bs);
}

//Allocator wrapper that fails the first allocation, to exercise the failure paths of the format functions.
typedef struct FormatFailAllocator {
	const Allocator *alloc;
	U64 calls, live;
} FormatFailAllocator;

//C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function type
extern "C" {
	static Bool FormatFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

		Bool s_uccess = true;
		FormatFailAllocator *state = (FormatFailAllocator*) allocator;

		if(++state->calls == 1)
			retError(clean, Error_outOfMemory(0, "FormatFail_alloc() injected first allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void FormatFail_free(void *allocator, Buffer buffer) {

		FormatFailAllocator *state = (FormatFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

//Calls CharString_formatVariadic with a fresh va_list, the same way CharString_format does internally.
static Bool Test_formatVariadicCall(
	const Allocator *alloc, CharString *result, Error *e_rr, const C8 *format, ...
) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_formatVariadic(alloc, result, e_rr, format, args);
	va_end(args);
	return ok;
}

//Calls CharString_appendFormatVariadic with a fresh va_list, the same way CharString_appendFormat does internally.
static Bool Test_appendFormatVariadicCall(
	const Allocator *alloc, CharString *s, Error *e_rr, const C8 *format, ...
) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_appendFormatVariadic(alloc, s, e_rr, format, args);
	va_end(args);
	return ok;
}

//Success rows for the four format functions, one module so a failure names the group.
static void Test_formatValues(Test *t) {
	Test_setModule(t, "CharString format");

	//========================= format values =========================

	CharString result = CharString_createNull();

	//%c with 0 embeds a NUL byte; the length counts it and the string stays terminated.
	Test_assert(t, "format %c zero embeds a NUL",
		CharString_format(t->alloc, &result, &t->err, "%c", '\0') &&
		CharString_length(result) == 1 &&
		result.ptr[0] == '\0' &&
		CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	//An empty result allocates nothing: it comes back as the null string.
	Test_assert(t, "format empty result is null",
		CharString_format(t->alloc, &result, &t->err, "%s", "") && !result.ptr && !CharString_length(result)
	);

	//The Variadic twin called directly through a file local helper, so the va_list plumbing gets covered too.
	Test_assert(
		t, "formatVariadic direct call",
		Test_formatVariadicCall(t->alloc, &result, &t->err, "%d-%s", (int) 12, "x") &&
		Test_strEq(result, "12-x") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	CharString nulErr = CharString_createNull();
	Test_assert(
		t, "format success with NULL e_rr",
		CharString_format(t->alloc, &nulErr, NULL, "%d", (int) 7) &&
		Test_strEq(nulErr, "7") && CharString_isNullTerminated(nulErr)
	);

	CharString_free(&nulErr, t->alloc);

	CharString nulS = CharString_createNull();
	Test_assert(
		t, "appendFormat success with NULL e_rr",
		CharString_appendFormat(t->alloc, &nulS, NULL, "%s", "ok") &&
		Test_strEq(nulS, "ok") && CharString_isNullTerminated(nulS)
	);

	CharString_free(&nulS, t->alloc);

}

//Refusal rows for the four format functions: the documented errors, with a real Error and once
// with a NULL e_rr. result and s are re-declared here because the success helper owns its own.
static void Test_formatRefusals(Test *t) {
	Test_setModule(t, "CharString format errors");

	CharString result = CharString_createNull();
	CharString s = CharString_createNull();

	//========================= format refusals =========================
	// The documented refusals, first with a real Error and then once with a NULL e_rr.

	Error err = Error_none();

	//A null result is refused with a null pointer error naming parameter 1.
	Test_assert(t, "format null result refused", !CharString_format(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "format null result reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "format null result names parameter 1", err.paramId == 1);

	//A null format is refused with a null pointer error naming parameter 2.
	err = Error_none();
	Test_assert(t, "format null format refused", !CharString_format(t->alloc, &result, &err, NULL));
	Test_assert(t, "format null format reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "format null format names parameter 2", err.paramId == 2);

	//A result that already holds memory is refused, and its contents survive the refusal.
	Test_assert(t, "format seeds result for refusal", CharString_format(t->alloc, &result, &err, "x"));
	err = Error_none();
	Test_assert(t, "format non empty result refused", !CharString_format(t->alloc, &result, &err, "%d", (int) 1));
	Test_assert(t, "format non empty result reports invalid operation", err.genericError == EGenericError_InvalidOperation);
	Test_assert(t, "format non empty result keeps contents", Test_strEq(result, "x"));
	CharString_free(&result, t->alloc);

	//The same refusals hold with a NULL e_rr, they just return false without a report.
	Test_assert(t, "format null result refused without error", !CharString_format(t->alloc, NULL, NULL, "%d", (int) 1));

	//The Variadic twin refuses the same inputs.
	err = Error_none();
	Test_assert(t, "formatVariadic null result refused", !Test_formatVariadicCall(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "formatVariadic null result reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "formatVariadic null result names parameter 1", err.paramId == 1);

	err = Error_none();
	Test_assert(t, "formatVariadic null format refused", !Test_formatVariadicCall(t->alloc, &result, &err, NULL));
	Test_assert(t, "formatVariadic null format reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "formatVariadic null format names parameter 2", err.paramId == 2);

	Test_assert(t, "formatVariadic seeds result for refusal", CharString_format(t->alloc, &result, &err, "x"));
	err = Error_none();
	Test_assert(t, "formatVariadic non empty result refused", !Test_formatVariadicCall(t->alloc, &result, &err, "%d", (int) 1));
	Test_assert(
		t, "formatVariadic non empty result reports invalid operation",
		err.genericError == EGenericError_InvalidOperation
	);

	Test_assert(t, "formatVariadic non empty result keeps contents", Test_strEq(result, "x"));
	CharString_free(&result, t->alloc);

	Test_assert(
		t, "formatVariadic null result refused without error",
		!Test_formatVariadicCall(t->alloc, NULL, NULL, "%d", (int) 1)
	);

	//========================= appendFormat refusals =========================

	//appendFormat refuses a null string and a null format.
	err = Error_none();
	Test_assert(t, "appendFormat null s refused", !CharString_appendFormat(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "appendFormat null s reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "appendFormat null s names parameter 1", err.paramId == 1);

	err = Error_none();
	Test_assert(t, "appendFormat null format refused", !CharString_appendFormat(t->alloc, &s, &err, NULL));
	Test_assert(t, "appendFormat null format reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "appendFormat null format names parameter 3", err.paramId == 3);

	//A const ref that holds content is refused, and the ref survives untouched.
	CharString ref = CharString_createRefCStrConst("ref");

	err = Error_none();
	Test_assert(t, "appendFormat ref refused", !CharString_appendFormat(t->alloc, &ref, &err, "%d", (int) 1));
	Test_assert(t, "appendFormat ref reports invalid parameter", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "appendFormat ref names parameter 1", err.paramId == 1);
	Test_assert(t, "appendFormat ref keeps contents", Test_strEq(ref, "ref"));

	//An empty const ref is accepted: s has to be managed memory unless it is empty.
	CharString emptyRef = CharString_createRefCStrConst("");

	err = Error_none();
	Test_assert(t, "appendFormat empty const ref accepted",
		CharString_appendFormat(t->alloc, &emptyRef, &err, "%d", (int) 5)
	);

	Test_assert(t, "appendFormat empty const ref appends", Test_strEq(emptyRef, "5"));
	Test_assert(t, "appendFormat empty const ref is null terminated", CharString_isNullTerminated(emptyRef));

	CharString_free(&emptyRef, t->alloc);

	//The append Variadic twin refuses the same inputs.
	err = Error_none();
	Test_assert(t, "appendFormatVariadic null s refused", !Test_appendFormatVariadicCall(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "appendFormatVariadic null s reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "appendFormatVariadic null s names parameter 1", err.paramId == 1);

	err = Error_none();
	Test_assert(t, "appendFormatVariadic null format refused", !Test_appendFormatVariadicCall(t->alloc, &s, &err, NULL));
	Test_assert(t, "appendFormatVariadic null format reports null pointer", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "appendFormatVariadic null format names parameter 3", err.paramId == 3);

	err = Error_none();
	Test_assert(t, "appendFormatVariadic ref refused", !Test_appendFormatVariadicCall(t->alloc, &ref, &err, "%d", (int) 1));
	Test_assert(t, "appendFormatVariadic ref reports invalid parameter", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "appendFormatVariadic ref names parameter 1", err.paramId == 1);
	Test_assert(t, "appendFormatVariadic ref keeps contents", Test_strEq(ref, "ref"));

	//The refusals hold with a NULL e_rr too.
	Test_assert(t, "appendFormat null s refused without error",
		!CharString_appendFormat(t->alloc, NULL, NULL, "%d", (int) 1)
	);

	Test_assert(
		t, "appendFormatVariadic null s refused without error",
		!Test_appendFormatVariadicCall(t->alloc, NULL, NULL, "%d", (int) 1)
	);

}

//Allocation-failure rows: the first allocation failing must report out of memory and leave the
// string untouched. err is re-declared here because the refusal helper owns its own.
static void Test_formatAllocFailure(Test *t) {
	Test_setModule(t, "CharString format allocation failure");

	Error err = Error_none();

	//========================= allocator failures =========================
	// The first allocation failing must report out of memory and leave the string untouched.

	FormatFailAllocator state = { .alloc = t->alloc };
	const Allocator alloc = { .ptr = &state, .alloc = FormatFail_alloc, .free = FormatFail_free };
	CharString failResult = CharString_createNull();
	CharString failS = CharString_createNull();

	//Seed one string through the real allocator; the failing run below must not touch it.
	Test_assert(t, "append failure seeds string", CharString_appendFormat(t->alloc, &failS, &err, "%s", "seed"));

	//format: the create allocation fails, so the result stays empty.
	err = Error_none();
	Test_assert(t, "format first allocation fails", !CharString_format(&alloc, &failResult, &err, "%d", (int) 1));
	Test_assert(t, "format allocation failure reports out of memory", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "format allocation failure attempted one allocation", state.calls == 1);
	Test_assert(t, "format allocation failure leaves result empty", !failResult.ptr && !CharString_length(failResult));
	Test_assert(t, "format allocation failure leaks nothing", !state.live);

	//appendFormat: the reserve allocation fails, so the seeded string keeps its contents.
	state.calls = 0;
	err = Error_none();
	Test_assert(
		t, "append growth allocation fails",
		!CharString_appendFormat(&alloc, &failS, &err, "%0*d", (int) 400, (int) 9)
	);

	Test_assert(t, "append allocation failure reports out of memory", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "append allocation failure attempted one allocation", state.calls == 1);
	Test_assert(t, "append allocation failure keeps contents", Test_strEq(failS, "seed"));
	Test_assert(t, "append allocation failure keeps terminator", CharString_isNullTerminated(failS));
	Test_assert(t, "append allocation failure leaks nothing", !state.live);

	CharString_free(&failS, t->alloc);
	CharString_free(&failResult, t->alloc);
}

extern "C" void Test_stringFormat(Test *t) {

	Test_formatValues(t);
	Test_formatRefusals(t);
	Test_formatAllocFailure(t);
}
