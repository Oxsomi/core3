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

//types/container/test/test_types_container_string_format.c
//
//CharString_format, CharString_formatVariadic, CharString_appendFormat and CharString_appendFormatVariadic.
//
//The value rows hold plain constants: every expected string is python % formatting of the same specifier
//and value. The error rows check the documented refusals: null pointers, a result that already holds
//memory, a const ref with content, and the first allocation failing.

#include "test_types_container_shared.h"
#include "types/base/allocator.h"
#include "types/base/string_read_helper.h"
#include "types/container/string.h"
#include <locale.h>

//Shorthand: a const ref to a literal, which is what most of these compare against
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

//Calls CharString_formatVariadic with a fresh va_list, the same way CharString_format does internally.
static Bool Test_formatVariadicCall(const Allocator *alloc, CharString *result, Error *e_rr, const C8 *format, ...) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_formatVariadic(alloc, result, e_rr, format, args);
	va_end(args);
	return ok;
}

//Calls CharString_appendFormatVariadic with a fresh va_list, the same way CharString_appendFormat does internally.
static Bool Test_appendFormatVariadicCall(const Allocator *alloc, CharString *s, Error *e_rr, const C8 *format, ...) {

	va_list args;
	va_start(args, format);
	const Bool ok = CharString_appendFormatVariadic(alloc, s, e_rr, format, args);
	va_end(args);
	return ok;
}

//========================= file scope value constants =========================

//Expected value of "%0*d" with width 400 and value 12345: 395 zeros and then 12345.
static const C8 formatGrowthExpected[] =
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"0000000000012345";

//Expected value of appending "%0*d" with width 400 and value 9 onto the accumulated prefix: 399 zeros and then 9.
static const C8 appendGrowthExpected[] =
	"seed7%tailcd000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"0000000000000000000000000009";

void Test_stringFormat(Test *t) {

	Test_setModule(t, "CharString format");

	//========================= format values =========================
	//Every expected string is python % formatting of the same specifier and value.
	//The float rows need the C numeric locale, pinned here the same way Test_stringDecimal does.
	setlocale(LC_NUMERIC, "C");

	CharString result = CharString_createNull();

	Test_assert(
		t, "format %d zero",
		CharString_format(t->alloc, &result, &t->err, "%d", (int) 0) &&
		Test_strEq(result, "0") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d one",
		CharString_format(t->alloc, &result, &t->err, "%d", (int) 1) &&
		Test_strEq(result, "1") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d minus one",
		CharString_format(t->alloc, &result, &t->err, "%d", (int) (-1)) &&
		Test_strEq(result, "-1") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d int max",
		CharString_format(t->alloc, &result, &t->err, "%d", (int) 2147483647) &&
		Test_strEq(result, "2147483647") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d int min",
		CharString_format(t->alloc, &result, &t->err, "%d", (int) (-2147483647 - 1)) &&
		Test_strEq(result, "-2147483648") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %i minus 42",
		CharString_format(t->alloc, &result, &t->err, "%i", (int) (-42)) &&
		Test_strEq(result, "-42") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %u zero",
		CharString_format(t->alloc, &result, &t->err, "%u", 0u) &&
		Test_strEq(result, "0") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %u one",
		CharString_format(t->alloc, &result, &t->err, "%u", 1u) &&
		Test_strEq(result, "1") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %u uint max",
		CharString_format(t->alloc, &result, &t->err, "%u", 4294967295u) &&
		Test_strEq(result, "4294967295") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %o zero",
		CharString_format(t->alloc, &result, &t->err, "%o", 0u) &&
		Test_strEq(result, "0") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %o eight",
		CharString_format(t->alloc, &result, &t->err, "%o", 8u) &&
		Test_strEq(result, "10") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %o uint max",
		CharString_format(t->alloc, &result, &t->err, "%o", 4294967295u) &&
		Test_strEq(result, "37777777777") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %x lower",
		CharString_format(t->alloc, &result, &t->err, "%x", 255u) &&
		Test_strEq(result, "ff") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %X upper",
		CharString_format(t->alloc, &result, &t->err, "%X", 255u) &&
		Test_strEq(result, "FF") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %x uint max",
		CharString_format(t->alloc, &result, &t->err, "%x", 4294967295u) &&
		Test_strEq(result, "ffffffff") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %llu zero",
		CharString_format(t->alloc, &result, &t->err, "%llu", (unsigned long long) 0) &&
		Test_strEq(result, "0") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %llu one",
		CharString_format(t->alloc, &result, &t->err, "%llu", (unsigned long long) 1) &&
		Test_strEq(result, "1") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %llu ulong max",
		CharString_format(t->alloc, &result, &t->err, "%llu", (unsigned long long) 18446744073709551615ULL) &&
		Test_strEq(result, "18446744073709551615") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld zero",
		CharString_format(t->alloc, &result, &t->err, "%lld", (long long) 0) &&
		Test_strEq(result, "0") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld minus one",
		CharString_format(t->alloc, &result, &t->err, "%lld", (long long) (-1)) &&
		Test_strEq(result, "-1") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld long max",
		CharString_format(t->alloc, &result, &t->err, "%lld", (long long) 9223372036854775807LL) &&
		Test_strEq(result, "9223372036854775807") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld long min",
		CharString_format(t->alloc, &result, &t->err, "%lld", (long long) (-9223372036854775807LL - 1)) &&
		Test_strEq(result, "-9223372036854775808") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %c letter",
		CharString_format(t->alloc, &result, &t->err, "%c", 'A') &&
		Test_strEq(result, "A") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %s text",
		CharString_format(t->alloc, &result, &t->err, "%s", "hello") &&
		Test_strEq(result, "hello") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %s empty",
		CharString_format(t->alloc, &result, &t->err, "%s", "") &&
		Test_strEq(result, "") && CharString_length(result) == 0
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d %s %u mixed",
		CharString_format(t->alloc, &result, &t->err, "%d/%s/%u", (int) (-5), "ab", 7u) &&
		Test_strEq(result, "-5/ab/7") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %5d right",
		CharString_format(t->alloc, &result, &t->err, "%5d|", (int) 42) &&
		Test_strEq(result, "   42|") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %-5d left",
		CharString_format(t->alloc, &result, &t->err, "%-5d|", (int) 42) &&
		Test_strEq(result, "42   |") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %05d zero pad",
		CharString_format(t->alloc, &result, &t->err, "%05d", (int) 42) &&
		Test_strEq(result, "00042") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %*d star width",
		CharString_format(t->alloc, &result, &t->err, "%*d", (int) 5, (int) 42) &&
		Test_strEq(result, "   42") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %.*s precision",
		CharString_format(t->alloc, &result, &t->err, "%.*s", (int) 3, "abcdef") &&
		Test_strEq(result, "abc") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format literal text",
		CharString_format(t->alloc, &result, &t->err, "plain text") &&
		Test_strEq(result, "plain text") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format empty literal",
		CharString_format(t->alloc, &result, &t->err, "") &&
		Test_strEq(result, "") && CharString_length(result) == 0
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent",
		CharString_format(t->alloc, &result, &t->err, "%%") &&
		Test_strEq(result, "%") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent middle",
		CharString_format(t->alloc, &result, &t->err, "a%%b") &&
		Test_strEq(result, "a%b") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent mixed",
		CharString_format(t->alloc, &result, &t->err, "100%% of %d", (int) 50) &&
		Test_strEq(result, "100% of 50") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent suffix",
		CharString_format(t->alloc, &result, &t->err, "%d%%", (int) 50) &&
		Test_strEq(result, "50%") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %f one and a half",
		CharString_format(t->alloc, &result, &t->err, "%f", 1.5) &&
		Test_strEq(result, "1.500000") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %f negative",
		CharString_format(t->alloc, &result, &t->err, "%f", -2.25) &&
		Test_strEq(result, "-2.250000") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %f zero",
		CharString_format(t->alloc, &result, &t->err, "%f", 0.0) &&
		Test_strEq(result, "0.000000") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %.2f pi",
		CharString_format(t->alloc, &result, &t->err, "%.2f", 3.14159) &&
		Test_strEq(result, "3.14") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %10.3f right",
		CharString_format(t->alloc, &result, &t->err, "%10.3f", 1.5) &&
		Test_strEq(result, "     1.500") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %-10.3f left",
		CharString_format(t->alloc, &result, &t->err, "%-10.3f", 1.5) &&
		Test_strEq(result, "1.500     ") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %g short",
		CharString_format(t->alloc, &result, &t->err, "%g", 1.5) &&
		Test_strEq(result, "1.5") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %g hundred",
		CharString_format(t->alloc, &result, &t->err, "%g", 100.0) &&
		Test_strEq(result, "100") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %g small",
		CharString_format(t->alloc, &result, &t->err, "%g", 1e-05) &&
		Test_strEq(result, "1e-05") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %e positive",
		CharString_format(t->alloc, &result, &t->err, "%e", 1.5) &&
		Test_strEq(result, "1.500000e+00") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %e negative",
		CharString_format(t->alloc, &result, &t->err, "%e", -0.5) &&
		Test_strEq(result, "-5.000000e-01") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	//%c with 0 embeds a NUL byte; the length counts it and the string stays terminated.
	Test_assert(t, "format %c zero embeds a NUL",
		CharString_format(t->alloc, &result, &t->err, "%c", '\0') &&
		CharString_length(result) == 1 &&
		result.ptr[0] == '\0' &&
		CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	//The Variadic twin called directly through a file local helper, so the va_list plumbing gets covered too.
	Test_assert(
		t, "formatVariadic direct call",
		Test_formatVariadicCall(t->alloc, &result, &t->err, "%d-%s", (int) 12, "x") &&
		Test_strEq(result, "12-x") && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	//Growth: width 400 forces the reserve path, the result grows from nothing to 400 characters.
	Test_assert(
		t, "format %0*d grows past capacity",
		CharString_format(t->alloc, &result, &t->err, "%0*d", (int) 400, (int) 12345) &&
		Test_strEq(result, formatGrowthExpected) && CharString_isNullTerminated(result)
	);

	CharString_free(&result, t->alloc);

	//========================= appendFormat values =========================
	//The append rows build on one seeded managed string; s keeps its contents across the appends.
	CharString s = CharString_createNull();
	Test_assert(
		t, "append seed",
		CharString_appendFormat(t->alloc, &s, &t->err, "%s", "seed") &&
		Test_strEq(s, "seed") && CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append %d onto seed",
		CharString_appendFormat(t->alloc, &s, &t->err, "%d", (int) 7) &&
		Test_strEq(s, "seed7") && CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append percent after %d",
		CharString_appendFormat(t->alloc, &s, &t->err, "%%") &&
		Test_strEq(s, "seed7%") && CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append literal after percent",
		CharString_appendFormat(t->alloc, &s, &t->err, "tail") &&
		Test_strEq(s, "seed7%tail") && CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append %s after literal",
		CharString_appendFormat(t->alloc, &s, &t->err, "%s", "cd") &&
		Test_strEq(s, "seed7%tailcd") && CharString_isNullTerminated(s)
	);

	//Growth: width 400 forces the reserve path onto the seeded string, the head must survive.
	Test_assert(t, "append %0*d grows past capacity",
		CharString_appendFormat(t->alloc, &s, &t->err, "%0*d", (int) 400, (int) 9) &&
		CharString_length(s) == 412 &&
		Test_strEq(s, appendGrowthExpected) &&
		CharString_isNullTerminated(s) &&
		Test_strEq(CharString_createRefSizedConst(s.ptr, 12, false), "seed7%tailcd")
	);

	CharString_free(&s, t->alloc);

	//Sequence: three appends accumulate, each expected value is the running concatenation.
	CharString seq = CharString_createNull();
	Test_assert(
		t, "sequence first literal",
		CharString_appendFormat(t->alloc, &seq, &t->err, "ab") &&
		Test_strEq(seq, "ab") && CharString_isNullTerminated(seq)
	);

	Test_assert(
		t, "sequence then %d",
		CharString_appendFormat(t->alloc, &seq, &t->err, "%d", (int) 3) &&
		Test_strEq(seq, "ab3") && CharString_isNullTerminated(seq)
	);

	Test_assert(
		t, "sequence then %s",
		CharString_appendFormat(t->alloc, &seq, &t->err, "%s", "cd") &&
		Test_strEq(seq, "ab3cd") && CharString_isNullTerminated(seq)
	);

	Test_assert(t, "sequence length", CharString_length(seq) == 5);
	Test_assert(t, "sequence terminator", CharString_isNullTerminated(seq) && !seq.ptr[CharString_length(seq)]);
	CharString_free(&seq, t->alloc);

	//The append Variadic twin called directly through a file local helper.
	CharString va = CharString_createNull();
	Test_assert(
		t, "appendFormatVariadic direct call",
		Test_appendFormatVariadicCall(t->alloc, &va, &t->err, "%d-%s", (int) 34, "y") &&
		Test_strEq(va, "34-y") && CharString_isNullTerminated(va)
	);

	CharString_free(&va, t->alloc);

	//Success with a NULL e_rr never touches the error slot.
	//CharString_format delegates to CharString_formatVariadic, so this covers both success paths.

	CharString nulErr = CharString_createNull();
	Test_assert(
		t, "format success with NULL e_rr",
		CharString_format(t->alloc, &nulErr, NULL, "%d", (int) 7) &&
		Test_strEq(nulErr, "7") && CharString_isNullTerminated(nulErr)
	);

	CharString_free(&nulErr, t->alloc);

	//The same holds for appendFormat, which delegates to CharString_appendFormatVariadic.

	CharString nulS = CharString_createNull();
	Test_assert(
		t, "appendFormat success with NULL e_rr",
		CharString_appendFormat(t->alloc, &nulS, NULL, "%s", "ok") &&
		Test_strEq(nulS, "ok") && CharString_isNullTerminated(nulS)
	);

	CharString_free(&nulS, t->alloc);

	//========================= format refusals =========================
	//The documented refusals, first with a real Error and then once with a NULL e_rr.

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
	Test_assert(t, "format null format refused without error", !CharString_format(t->alloc, &result, NULL, NULL));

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

	Test_assert(t, "formatVariadic null format refused without error", !Test_formatVariadicCall(t->alloc, &result, NULL, NULL));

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
	Test_assert(t, "appendFormat empty const ref accepted", CharString_appendFormat(t->alloc, &emptyRef, &err, "%d", (int) 5));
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

	//The empty const ref exception holds for the Variadic twin too.
	CharString emptyRefVar = CharString_createRefCStrConst("");

	err = Error_none();
	Test_assert(
		t, "appendFormatVariadic empty const ref accepted",
		Test_appendFormatVariadicCall(t->alloc, &emptyRefVar, &err, "%d", (int) 5)
	);

	Test_assert(t, "appendFormatVariadic empty const ref appends", Test_strEq(emptyRefVar, "5"));
	Test_assert(t, "appendFormatVariadic empty const ref is null terminated", CharString_isNullTerminated(emptyRefVar));

	CharString_free(&emptyRefVar, t->alloc);

	//The refusals hold with a NULL e_rr too.
	Test_assert(t, "appendFormat null s refused without error", !CharString_appendFormat(t->alloc, NULL, NULL, "%d", (int) 1));
	Test_assert(t, "appendFormat null format refused without error", !CharString_appendFormat(t->alloc, &s, NULL, NULL));
	Test_assert(t, "appendFormat ref refused without error", !CharString_appendFormat(t->alloc, &ref, NULL, "%d", (int) 1));

	Test_assert(
		t, "appendFormatVariadic null s refused without error",
		!Test_appendFormatVariadicCall(t->alloc, NULL, NULL, "%d", (int) 1)
	);

	Test_assert(
		t, "appendFormatVariadic null format refused without error",
		!Test_appendFormatVariadicCall(t->alloc, &s, NULL, NULL)
	);

	Test_assert(
		t, "appendFormatVariadic ref refused without error",
		!Test_appendFormatVariadicCall(t->alloc, &ref, NULL, "%d", (int) 1)
	);

	//========================= allocator failures =========================
	//The first allocation failing must report out of memory and leave the string untouched.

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
