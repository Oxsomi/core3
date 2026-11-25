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

//types/base/test/test_types_base_string_format.c

#include "test_types_base_shared.h"
#include "types/base/string_base.h"
#include "types/base/error.h"
#include <inttypes.h>

//Formats "%s" into the first size bytes of a buffer holding a sentinel, which a format has to leave alone past its end.
//What fits is kept and null terminated, and needed is the length of the whole result.

static Bool Test_formatIs(U64 size, const C8 *format, const C8 *arg, const C8 *expected, U64 expectedNeeded) {

	C8 storage[32];

	for(U64 i = 0; i < sizeof(storage); ++i)
		storage[i] = 0x55;

	CharString result = CharString_createNull();
	U64 needed = 0;
	const Bool ok = CharString_formatFixed(Buffer_createRef(storage, size), &result, &needed, NULL, format, arg);
	const U64 length = CharString_calcStrLen(expected, sizeof(storage));

	return
		ok && result.ptr == storage && CharString_isNullTerminated(result) && needed == expectedNeeded &&
		Buffer_eq(CharString_bufferConst(result), Buffer_createRefConst(expected, length)) &&
		!storage[length] && storage[size] == 0x55;
}

static Bool Test_formatVariadic(Buffer dst, CharString *result, U64 *needed, Error *e_rr, const C8 *format, ...) {

	va_list args;
	va_start(args, format);
	const Bool formatted = CharString_formatVariadicFixed(dst, result, needed, e_rr, format, args);
	va_end(args);

	return formatted;
}

void Test_stringFormat(Test *test) {

	Test_setModule(test, "String format");

	//What fits, an exact fit and one byte over

	Test_assert(test, "fits", Test_formatIs(16, "x%sy", "abc", "xabcy", 5));
	Test_assert(test, "exact fit", Test_formatIs(6, "x%sy", "abc", "xabcy", 5));
	Test_assert(test, "one byte over", Test_formatIs(5, "x%sy", "abc", "xabc", 5));
	Test_assert(test, "buffer of 1", Test_formatIs(1, "x%sy", "abc", "", 5));
	Test_assert(test, "empty format", Test_formatIs(8, "%s", "", "", 0));
	Test_assert(test, "empty format in a buffer of 1", Test_formatIs(1, "%s", "", "", 0));

	//A cut never splits a code point, whether it is 2, 3 or 4 bytes

	Test_assert(test, "2 byte fits", Test_formatIs(4, "a%s", "\xC3\xA9", "a\xC3\xA9", 3));
	Test_assert(test, "2 byte cut after lead", Test_formatIs(3, "a%s", "\xC3\xA9", "a", 3));
	Test_assert(test, "2 byte cut before lead", Test_formatIs(2, "a%s", "\xC3\xA9", "a", 3));

	Test_assert(test, "3 byte fits", Test_formatIs(5, "a%s", "\xE2\x82\xAC", "a\xE2\x82\xAC", 4));
	Test_assert(test, "3 byte cut after 2", Test_formatIs(4, "a%s", "\xE2\x82\xAC", "a", 4));
	Test_assert(test, "3 byte cut after lead", Test_formatIs(3, "a%s", "\xE2\x82\xAC", "a", 4));

	Test_assert(test, "4 byte fits", Test_formatIs(6, "a%s", "\xF0\x9F\x98\x80", "a\xF0\x9F\x98\x80", 5));
	Test_assert(test, "4 byte cut after 3", Test_formatIs(5, "a%s", "\xF0\x9F\x98\x80", "a", 5));
	Test_assert(test, "4 byte cut after 2", Test_formatIs(4, "a%s", "\xF0\x9F\x98\x80", "a", 5));
	Test_assert(test, "4 byte cut after lead", Test_formatIs(3, "a%s", "\xF0\x9F\x98\x80", "a", 5));

	//A cut that lands between two code points keeps the whole one before it, and the first one can go too

	Test_assert(test, "cut on a boundary", Test_formatIs(4, "%s", "\xC3\xA9\xC3\xA9", "\xC3\xA9", 4));
	Test_assert(test, "cut on a 3 byte boundary", Test_formatIs(4, "%s", "\xE2\x82\xAC" "z", "\xE2\x82\xAC", 4));
	Test_assert(test, "first code point alone doesn't fit", Test_formatIs(2, "%s", "\xE2\x82\xAC", "", 3));

	//Measuring without a buffer, and the result's optional outputs

	{
		CharString result = CharString_createNull();
		U64 needed = 0;

		Test_assert(
			test, "empty buffer measures",
			CharString_formatFixed(Buffer_createNull(), &result, &needed, NULL, "x%sy", "abc") && !result.ptr && needed == 5
		);

		C8 storage[8];
		Test_assert(
			test, "outputs are optional",
			CharString_formatFixed(Buffer_createRef(storage, sizeof(storage)), NULL, NULL, NULL, "%d", 42) &&
			storage[0] == '4' && storage[1] == '2' && !storage[2]
		);

		Test_assert(
			test, "unsigned 64 bit",
			CharString_formatFixed(Buffer_createRef(storage, 8), &result, &needed, NULL, "%"PRIu64, (U64) 1234567) &&
			needed == 7 && CharString_length(result) == 7 && storage[6] == '7'
		);

		Test_assert(
			test, "variadic",
			Test_formatVariadic(Buffer_createRef(storage, sizeof(storage)), &result, &needed, NULL, "%s-%d", "ab", 12) &&
			needed == 5 && CharString_length(result) == 5 && storage[2] == '-' && storage[4] == '2'
		);
	}

	//The errors

	{
		C8 storage[16] = "unchanged";
		CharString result = CharString_createRefCStrConst("kept");
		U64 needed = 99;
		Error err = Error_none();

		Test_assert(
			test, "const buffer refused",
			!CharString_formatFixed(Buffer_createRefConst(storage, sizeof(storage)), &result, &needed, &err, "x") &&
			err.genericError == EGenericError_ConstData && !result.ptr && !needed && storage[0] == 'u'
		);

		err = Error_none();

		Test_assert(
			test, "format required",
			!Test_formatVariadic(Buffer_createRef(storage, 8), &result, &needed, &err, NULL) &&
			err.genericError == EGenericError_NullPointer && !result.ptr && !needed
		);

		const Buffer dst = Buffer_createRef(storage, 8);
		Test_assert(test, "errors may go unreported", !Test_formatVariadic(dst, NULL, NULL, NULL, NULL));
	}
}
