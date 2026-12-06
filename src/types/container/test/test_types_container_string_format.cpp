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
//The value rows hold plain constants: every expected string is python % formatting of the same specifier
// and value. The error rows check the documented refusals: null pointers, a result that already holds
// memory, a const ref with content, and the first allocation failing.

//System header for setlocale below; it stays at global scope.
#include <locale.h>

#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c (after the wrapper,
// which already pulled its C-header deps into oxc::c).
namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;

//Shorthand: a const ref to a literal, which is what most of these compare against
#define S(x) c::CharString_createRefCStrConst(x)

static c::Bool Test_strEq(c::CharString a, const c::C8 *b) {
	const c::CharString bs = S(b);
	return c::CharString_equalsStringSensitive(&a, &bs);
}

//Allocator wrapper that fails the first allocation, to exercise the failure paths of the format functions.
typedef struct FormatFailAllocator {
	const c::Allocator *alloc;
	c::U64 calls, live;
} FormatFailAllocator;

//The Allocator stores these pointers and the C code calls them through them, so they are defined with
// C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function
// type, the same reason test_platforms_hpp.cpp defines its File_foreach callback here.
extern "C" {
	static c::Bool FormatFail_alloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		c::Bool s_uccess = true;
		FormatFailAllocator *state = (FormatFailAllocator*) allocator;

		if(++state->calls == 1)
			retError(clean, c::Error_outOfMemory(0, "FormatFail_alloc() injected first allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void FormatFail_free(void *allocator, c::Buffer buffer) {

		FormatFailAllocator *state = (FormatFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

//Calls CharString_formatVariadic with a fresh va_list, the same way CharString_format does internally.
static c::Bool Test_formatVariadicCall(
	const c::Allocator *alloc, c::CharString *result, c::Error *e_rr, const c::C8 *format, ...
) {

	va_list args;
	va_start(args, format);
	const c::Bool ok = c::CharString_formatVariadic(alloc, result, e_rr, format, args);
	va_end(args);
	return ok;
}

//Calls CharString_appendFormatVariadic with a fresh va_list, the same way CharString_appendFormat does internally.
static c::Bool Test_appendFormatVariadicCall(
	const c::Allocator *alloc, c::CharString *s, c::Error *e_rr, const c::C8 *format, ...
) {

	va_list args;
	va_start(args, format);
	const c::Bool ok = c::CharString_appendFormatVariadic(alloc, s, e_rr, format, args);
	va_end(args);
	return ok;
}

//========================= file scope value constants =========================

//Expected value of "%0*d" with width 400 and value 12345: 395 zeros and then 12345.
static const c::C8 formatGrowthExpected[] =
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"0000000000012345";

//Expected value of appending "%0*d" with width 400 and value 9 onto the accumulated prefix: 399 zeros and then 9.
static const c::C8 appendGrowthExpected[] =
	"seed7%tailcd000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
	"0000000000000000000000000009";

extern "C" void Test_stringFormat(c::Test *t) {

	c::Test_setModule(t, "CharString format");

	//========================= format values =========================
	// Every expected string is python % formatting of the same specifier and value.
	//The float rows need the C numeric locale, pinned here the same way Test_stringDecimal does.
	setlocale(LC_NUMERIC, "C");

	c::CharString result = c::CharString_createNull();

	Test_assert(
		t, "format %d zero",
		c::CharString_format(t->alloc, &result, &t->err, "%d", (int) 0) &&
		Test_strEq(result, "0") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d one",
		c::CharString_format(t->alloc, &result, &t->err, "%d", (int) 1) &&
		Test_strEq(result, "1") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d minus one",
		c::CharString_format(t->alloc, &result, &t->err, "%d", (int) (-1)) &&
		Test_strEq(result, "-1") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d int max",
		c::CharString_format(t->alloc, &result, &t->err, "%d", (int) 2147483647) &&
		Test_strEq(result, "2147483647") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d int min",
		c::CharString_format(t->alloc, &result, &t->err, "%d", (int) (-2147483647 - 1)) &&
		Test_strEq(result, "-2147483648") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %i minus 42",
		c::CharString_format(t->alloc, &result, &t->err, "%i", (int) (-42)) &&
		Test_strEq(result, "-42") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %u zero",
		c::CharString_format(t->alloc, &result, &t->err, "%u", 0u) &&
		Test_strEq(result, "0") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %u one",
		c::CharString_format(t->alloc, &result, &t->err, "%u", 1u) &&
		Test_strEq(result, "1") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %u uint max",
		c::CharString_format(t->alloc, &result, &t->err, "%u", 4294967295u) &&
		Test_strEq(result, "4294967295") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %o zero",
		c::CharString_format(t->alloc, &result, &t->err, "%o", 0u) &&
		Test_strEq(result, "0") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %o eight",
		c::CharString_format(t->alloc, &result, &t->err, "%o", 8u) &&
		Test_strEq(result, "10") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %o uint max",
		c::CharString_format(t->alloc, &result, &t->err, "%o", 4294967295u) &&
		Test_strEq(result, "37777777777") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %x lower",
		c::CharString_format(t->alloc, &result, &t->err, "%x", 255u) &&
		Test_strEq(result, "ff") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %X upper",
		c::CharString_format(t->alloc, &result, &t->err, "%X", 255u) &&
		Test_strEq(result, "FF") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %x uint max",
		c::CharString_format(t->alloc, &result, &t->err, "%x", 4294967295u) &&
		Test_strEq(result, "ffffffff") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %llu zero",
		c::CharString_format(t->alloc, &result, &t->err, "%llu", (unsigned long long) 0) &&
		Test_strEq(result, "0") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %llu one",
		c::CharString_format(t->alloc, &result, &t->err, "%llu", (unsigned long long) 1) &&
		Test_strEq(result, "1") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %llu ulong max",
		c::CharString_format(t->alloc, &result, &t->err, "%llu", (unsigned long long) 18446744073709551615ULL) &&
		Test_strEq(result, "18446744073709551615") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld zero",
		c::CharString_format(t->alloc, &result, &t->err, "%lld", (long long) 0) &&
		Test_strEq(result, "0") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld minus one",
		c::CharString_format(t->alloc, &result, &t->err, "%lld", (long long) (-1)) &&
		Test_strEq(result, "-1") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld long max",
		c::CharString_format(t->alloc, &result, &t->err, "%lld", (long long) 9223372036854775807LL) &&
		Test_strEq(result, "9223372036854775807") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %lld long min",
		c::CharString_format(t->alloc, &result, &t->err, "%lld", (long long) (-9223372036854775807LL - 1)) &&
		Test_strEq(result, "-9223372036854775808") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %c letter",
		c::CharString_format(t->alloc, &result, &t->err, "%c", 'A') &&
		Test_strEq(result, "A") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %s text",
		c::CharString_format(t->alloc, &result, &t->err, "%s", "hello") &&
		Test_strEq(result, "hello") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %s empty",
		c::CharString_format(t->alloc, &result, &t->err, "%s", "") &&
		Test_strEq(result, "") && c::CharString_length(result) == 0
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %d %s %u mixed",
		c::CharString_format(t->alloc, &result, &t->err, "%d/%s/%u", (int) (-5), "ab", 7u) &&
		Test_strEq(result, "-5/ab/7") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %5d right",
		c::CharString_format(t->alloc, &result, &t->err, "%5d|", (int) 42) &&
		Test_strEq(result, "   42|") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %-5d left",
		c::CharString_format(t->alloc, &result, &t->err, "%-5d|", (int) 42) &&
		Test_strEq(result, "42   |") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %05d zero pad",
		c::CharString_format(t->alloc, &result, &t->err, "%05d", (int) 42) &&
		Test_strEq(result, "00042") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %*d star width",
		c::CharString_format(t->alloc, &result, &t->err, "%*d", (int) 5, (int) 42) &&
		Test_strEq(result, "   42") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %.*s precision",
		c::CharString_format(t->alloc, &result, &t->err, "%.*s", (int) 3, "abcdef") &&
		Test_strEq(result, "abc") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format literal text",
		c::CharString_format(t->alloc, &result, &t->err, "plain text") &&
		Test_strEq(result, "plain text") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format empty literal",
		c::CharString_format(t->alloc, &result, &t->err, "") &&
		Test_strEq(result, "") && c::CharString_length(result) == 0
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent",
		c::CharString_format(t->alloc, &result, &t->err, "%%") &&
		Test_strEq(result, "%") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent middle",
		c::CharString_format(t->alloc, &result, &t->err, "a%%b") &&
		Test_strEq(result, "a%b") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent mixed",
		c::CharString_format(t->alloc, &result, &t->err, "100%% of %d", (int) 50) &&
		Test_strEq(result, "100% of 50") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format percent suffix",
		c::CharString_format(t->alloc, &result, &t->err, "%d%%", (int) 50) &&
		Test_strEq(result, "50%") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %f one and a half",
		c::CharString_format(t->alloc, &result, &t->err, "%f", 1.5) &&
		Test_strEq(result, "1.500000") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %f negative",
		c::CharString_format(t->alloc, &result, &t->err, "%f", -2.25) &&
		Test_strEq(result, "-2.250000") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %f zero",
		c::CharString_format(t->alloc, &result, &t->err, "%f", 0.0) &&
		Test_strEq(result, "0.000000") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %.2f pi",
		c::CharString_format(t->alloc, &result, &t->err, "%.2f", 3.14159) &&
		Test_strEq(result, "3.14") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %10.3f right",
		c::CharString_format(t->alloc, &result, &t->err, "%10.3f", 1.5) &&
		Test_strEq(result, "     1.500") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %-10.3f left",
		c::CharString_format(t->alloc, &result, &t->err, "%-10.3f", 1.5) &&
		Test_strEq(result, "1.500     ") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %g short",
		c::CharString_format(t->alloc, &result, &t->err, "%g", 1.5) &&
		Test_strEq(result, "1.5") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %g hundred",
		c::CharString_format(t->alloc, &result, &t->err, "%g", 100.0) &&
		Test_strEq(result, "100") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %g small",
		c::CharString_format(t->alloc, &result, &t->err, "%g", 1e-05) &&
		Test_strEq(result, "1e-05") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %e positive",
		c::CharString_format(t->alloc, &result, &t->err, "%e", 1.5) &&
		Test_strEq(result, "1.500000e+00") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "format %e negative",
		c::CharString_format(t->alloc, &result, &t->err, "%e", -0.5) &&
		Test_strEq(result, "-5.000000e-01") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	//%c with 0 embeds a NUL byte; the length counts it and the string stays terminated.
	Test_assert(t, "format %c zero embeds a NUL",
		c::CharString_format(t->alloc, &result, &t->err, "%c", '\0') &&
		c::CharString_length(result) == 1 &&
		result.ptr[0] == '\0' &&
		c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	//The Variadic twin called directly through a file local helper, so the va_list plumbing gets covered too.
	Test_assert(
		t, "formatVariadic direct call",
		Test_formatVariadicCall(t->alloc, &result, &t->err, "%d-%s", (int) 12, "x") &&
		Test_strEq(result, "12-x") && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	//Growth: width 400 forces the reserve path, the result grows from nothing to 400 characters.
	Test_assert(
		t, "format %0*d grows past capacity",
		c::CharString_format(t->alloc, &result, &t->err, "%0*d", (int) 400, (int) 12345) &&
		Test_strEq(result, formatGrowthExpected) && c::CharString_isNullTerminated(result)
	);

	c::CharString_free(&result, t->alloc);

	//========================= appendFormat values =========================
	// The append rows build on one seeded managed string; s keeps its contents across the appends.
	c::CharString s = c::CharString_createNull();
	Test_assert(
		t, "append seed",
		c::CharString_appendFormat(t->alloc, &s, &t->err, "%s", "seed") &&
		Test_strEq(s, "seed") && c::CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append %d onto seed",
		c::CharString_appendFormat(t->alloc, &s, &t->err, "%d", (int) 7) &&
		Test_strEq(s, "seed7") && c::CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append percent after %d",
		c::CharString_appendFormat(t->alloc, &s, &t->err, "%%") &&
		Test_strEq(s, "seed7%") && c::CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append literal after percent",
		c::CharString_appendFormat(t->alloc, &s, &t->err, "tail") &&
		Test_strEq(s, "seed7%tail") && c::CharString_isNullTerminated(s)
	);

	Test_assert(
		t, "append %s after literal",
		c::CharString_appendFormat(t->alloc, &s, &t->err, "%s", "cd") &&
		Test_strEq(s, "seed7%tailcd") && c::CharString_isNullTerminated(s)
	);

	//Growth: width 400 forces the reserve path onto the seeded string, the head must survive.
	Test_assert(t, "append %0*d grows past capacity",
		c::CharString_appendFormat(t->alloc, &s, &t->err, "%0*d", (int) 400, (int) 9) &&
		c::CharString_length(s) == 412 &&
		Test_strEq(s, appendGrowthExpected) &&
		c::CharString_isNullTerminated(s) &&
		Test_strEq(c::CharString_createRefSizedConst(s.ptr, 12, false), "seed7%tailcd")
	);

	c::CharString_free(&s, t->alloc);

	//Sequence: three appends accumulate, each expected value is the running concatenation.
	c::CharString seq = c::CharString_createNull();
	Test_assert(
		t, "sequence first literal",
		c::CharString_appendFormat(t->alloc, &seq, &t->err, "ab") &&
		Test_strEq(seq, "ab") && c::CharString_isNullTerminated(seq)
	);

	Test_assert(
		t, "sequence then %d",
		c::CharString_appendFormat(t->alloc, &seq, &t->err, "%d", (int) 3) &&
		Test_strEq(seq, "ab3") && c::CharString_isNullTerminated(seq)
	);

	Test_assert(
		t, "sequence then %s",
		c::CharString_appendFormat(t->alloc, &seq, &t->err, "%s", "cd") &&
		Test_strEq(seq, "ab3cd") && c::CharString_isNullTerminated(seq)
	);

	Test_assert(t, "sequence length", c::CharString_length(seq) == 5);
	Test_assert(t, "sequence terminator", c::CharString_isNullTerminated(seq) && !seq.ptr[c::CharString_length(seq)]);
	c::CharString_free(&seq, t->alloc);

	//The append Variadic twin called directly through a file local helper.
	c::CharString va = c::CharString_createNull();
	Test_assert(
		t, "appendFormatVariadic direct call",
		Test_appendFormatVariadicCall(t->alloc, &va, &t->err, "%d-%s", (int) 34, "y") &&
		Test_strEq(va, "34-y") && c::CharString_isNullTerminated(va)
	);

	c::CharString_free(&va, t->alloc);

	//Success with a NULL e_rr never touches the error slot.
	//CharString_format delegates to CharString_formatVariadic, so this covers both success paths.

	c::CharString nulErr = c::CharString_createNull();
	Test_assert(
		t, "format success with NULL e_rr",
		c::CharString_format(t->alloc, &nulErr, NULL, "%d", (int) 7) &&
		Test_strEq(nulErr, "7") && c::CharString_isNullTerminated(nulErr)
	);

	c::CharString_free(&nulErr, t->alloc);

	//The same holds for appendFormat, which delegates to CharString_appendFormatVariadic.

	c::CharString nulS = c::CharString_createNull();
	Test_assert(
		t, "appendFormat success with NULL e_rr",
		c::CharString_appendFormat(t->alloc, &nulS, NULL, "%s", "ok") &&
		Test_strEq(nulS, "ok") && c::CharString_isNullTerminated(nulS)
	);

	c::CharString_free(&nulS, t->alloc);

	//========================= format refusals =========================
	// The documented refusals, first with a real Error and then once with a NULL e_rr.

	c::Error err = c::Error_none();

	//A null result is refused with a null pointer error naming parameter 1.
	Test_assert(t, "format null result refused", !c::CharString_format(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "format null result reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "format null result names parameter 1", err.paramId == 1);

	//A null format is refused with a null pointer error naming parameter 2.
	err = c::Error_none();
	Test_assert(t, "format null format refused", !c::CharString_format(t->alloc, &result, &err, NULL));
	Test_assert(t, "format null format reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "format null format names parameter 2", err.paramId == 2);

	//A result that already holds memory is refused, and its contents survive the refusal.
	Test_assert(t, "format seeds result for refusal", c::CharString_format(t->alloc, &result, &err, "x"));
	err = c::Error_none();
	Test_assert(t, "format non empty result refused", !c::CharString_format(t->alloc, &result, &err, "%d", (int) 1));
	Test_assert(t, "format non empty result reports invalid operation", err.genericError == c::EGenericError_InvalidOperation);
	Test_assert(t, "format non empty result keeps contents", Test_strEq(result, "x"));
	c::CharString_free(&result, t->alloc);

	//The same refusals hold with a NULL e_rr, they just return false without a report.
	Test_assert(t, "format null result refused without error", !c::CharString_format(t->alloc, NULL, NULL, "%d", (int) 1));
	Test_assert(t, "format null format refused without error", !c::CharString_format(t->alloc, &result, NULL, NULL));

	//The Variadic twin refuses the same inputs.
	err = c::Error_none();
	Test_assert(t, "formatVariadic null result refused", !Test_formatVariadicCall(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "formatVariadic null result reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "formatVariadic null result names parameter 1", err.paramId == 1);

	err = c::Error_none();
	Test_assert(t, "formatVariadic null format refused", !Test_formatVariadicCall(t->alloc, &result, &err, NULL));
	Test_assert(t, "formatVariadic null format reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "formatVariadic null format names parameter 2", err.paramId == 2);

	Test_assert(t, "formatVariadic seeds result for refusal", c::CharString_format(t->alloc, &result, &err, "x"));
	err = c::Error_none();
	Test_assert(t, "formatVariadic non empty result refused", !Test_formatVariadicCall(t->alloc, &result, &err, "%d", (int) 1));
	Test_assert(
		t, "formatVariadic non empty result reports invalid operation",
		err.genericError == c::EGenericError_InvalidOperation
	);

	Test_assert(t, "formatVariadic non empty result keeps contents", Test_strEq(result, "x"));
	c::CharString_free(&result, t->alloc);

	Test_assert(
		t, "formatVariadic null result refused without error",
		!Test_formatVariadicCall(t->alloc, NULL, NULL, "%d", (int) 1)
	);

	Test_assert(t, "formatVariadic null format refused without error", !Test_formatVariadicCall(t->alloc, &result, NULL, NULL));

	//========================= appendFormat refusals =========================

	//appendFormat refuses a null string and a null format.
	err = c::Error_none();
	Test_assert(t, "appendFormat null s refused", !c::CharString_appendFormat(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "appendFormat null s reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "appendFormat null s names parameter 1", err.paramId == 1);

	err = c::Error_none();
	Test_assert(t, "appendFormat null format refused", !c::CharString_appendFormat(t->alloc, &s, &err, NULL));
	Test_assert(t, "appendFormat null format reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "appendFormat null format names parameter 3", err.paramId == 3);

	//A const ref that holds content is refused, and the ref survives untouched.
	c::CharString ref = c::CharString_createRefCStrConst("ref");

	err = c::Error_none();
	Test_assert(t, "appendFormat ref refused", !c::CharString_appendFormat(t->alloc, &ref, &err, "%d", (int) 1));
	Test_assert(t, "appendFormat ref reports invalid parameter", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "appendFormat ref names parameter 1", err.paramId == 1);
	Test_assert(t, "appendFormat ref keeps contents", Test_strEq(ref, "ref"));

	//An empty const ref is accepted: s has to be managed memory unless it is empty.
	c::CharString emptyRef = c::CharString_createRefCStrConst("");

	err = c::Error_none();
	Test_assert(t, "appendFormat empty const ref accepted",
		c::CharString_appendFormat(t->alloc, &emptyRef, &err, "%d", (int) 5)
	);

	Test_assert(t, "appendFormat empty const ref appends", Test_strEq(emptyRef, "5"));
	Test_assert(t, "appendFormat empty const ref is null terminated", c::CharString_isNullTerminated(emptyRef));

	c::CharString_free(&emptyRef, t->alloc);

	//The append Variadic twin refuses the same inputs.
	err = c::Error_none();
	Test_assert(t, "appendFormatVariadic null s refused", !Test_appendFormatVariadicCall(t->alloc, NULL, &err, "%d", (int) 1));
	Test_assert(t, "appendFormatVariadic null s reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "appendFormatVariadic null s names parameter 1", err.paramId == 1);

	err = c::Error_none();
	Test_assert(t, "appendFormatVariadic null format refused", !Test_appendFormatVariadicCall(t->alloc, &s, &err, NULL));
	Test_assert(t, "appendFormatVariadic null format reports null pointer", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "appendFormatVariadic null format names parameter 3", err.paramId == 3);

	err = c::Error_none();
	Test_assert(t, "appendFormatVariadic ref refused", !Test_appendFormatVariadicCall(t->alloc, &ref, &err, "%d", (int) 1));
	Test_assert(t, "appendFormatVariadic ref reports invalid parameter", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "appendFormatVariadic ref names parameter 1", err.paramId == 1);
	Test_assert(t, "appendFormatVariadic ref keeps contents", Test_strEq(ref, "ref"));

	//The empty const ref exception holds for the Variadic twin too.
	c::CharString emptyRefVar = c::CharString_createRefCStrConst("");

	err = c::Error_none();
	Test_assert(
		t, "appendFormatVariadic empty const ref accepted",
		Test_appendFormatVariadicCall(t->alloc, &emptyRefVar, &err, "%d", (int) 5)
	);

	Test_assert(t, "appendFormatVariadic empty const ref appends", Test_strEq(emptyRefVar, "5"));
	Test_assert(t, "appendFormatVariadic empty const ref is null terminated", c::CharString_isNullTerminated(emptyRefVar));

	c::CharString_free(&emptyRefVar, t->alloc);

	//The refusals hold with a NULL e_rr too.
	Test_assert(t, "appendFormat null s refused without error",
		!c::CharString_appendFormat(t->alloc, NULL, NULL, "%d", (int) 1)
	);

	Test_assert(t, "appendFormat null format refused without error", !c::CharString_appendFormat(t->alloc, &s, NULL, NULL));
	Test_assert(t, "appendFormat ref refused without error", !c::CharString_appendFormat(t->alloc, &ref, NULL, "%d", (int) 1));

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
	// The first allocation failing must report out of memory and leave the string untouched.

	FormatFailAllocator state = { .alloc = t->alloc };
	const c::Allocator alloc = { .ptr = &state, .alloc = FormatFail_alloc, .free = FormatFail_free };
	c::CharString failResult = c::CharString_createNull();
	c::CharString failS = c::CharString_createNull();

	//Seed one string through the real allocator; the failing run below must not touch it.
	Test_assert(t, "append failure seeds string", c::CharString_appendFormat(t->alloc, &failS, &err, "%s", "seed"));

	//format: the create allocation fails, so the result stays empty.
	err = c::Error_none();
	Test_assert(t, "format first allocation fails", !c::CharString_format(&alloc, &failResult, &err, "%d", (int) 1));
	Test_assert(t, "format allocation failure reports out of memory", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "format allocation failure attempted one allocation", state.calls == 1);
	Test_assert(t, "format allocation failure leaves result empty", !failResult.ptr && !c::CharString_length(failResult));
	Test_assert(t, "format allocation failure leaks nothing", !state.live);

	//appendFormat: the reserve allocation fails, so the seeded string keeps its contents.
	state.calls = 0;
	err = c::Error_none();
	Test_assert(
		t, "append growth allocation fails",
		!c::CharString_appendFormat(&alloc, &failS, &err, "%0*d", (int) 400, (int) 9)
	);

	Test_assert(t, "append allocation failure reports out of memory", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "append allocation failure attempted one allocation", state.calls == 1);
	Test_assert(t, "append allocation failure keeps contents", Test_strEq(failS, "seed"));
	Test_assert(t, "append allocation failure keeps terminator", c::CharString_isNullTerminated(failS));
	Test_assert(t, "append allocation failure leaks nothing", !state.live);

	c::CharString_free(&failS, t->alloc);
	c::CharString_free(&failResult, t->alloc);
}
