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

//types/base/test/test_types_base_unicode.c

#include "test_types_base_shared.h"
#include "types/base/buffer_unicode.h"
#include "types/base/string_base.h"
#include "types/base/error.h"

//Converts into the first size bytes of a buffer holding a sentinel, which a conversion has to leave alone past its end.
//Everything that fits is kept and null terminated, whether the conversion succeeded or not.

static Bool Test_unicodeFixed(
	const U16 *units, U64 limit, U64 size, const U8 *expected, U64 expectedLength, Bool succeeds
) {

	C8 storage[32];

	for(U64 i = 0; i < sizeof(storage); ++i)
		storage[i] = 0x55;

	CharString result = CharString_createNull();
	const Bool ok = CharString_createFromUTF16Fixed(units, limit, Buffer_createRef(storage, size), &result, NULL);

	return
		ok == succeeds && result.ptr == storage && CharString_isNullTerminated(result) &&
		Buffer_eq(CharString_bufferConst(result), Buffer_createRefConst(expected, expectedLength)) &&
		!storage[expectedLength] && storage[size] == 0x55;
}

void Test_unicode(Test *test) {

	Test_setModule(test, "Unicode");

	//Every code point width, and the surrogate rule, through the code point layer

	{
		static const U32 values[] = { 0xD7FF, 0xE000, 0xFF21, 0xFFFD, 0xFFFF, 0x10000, 0x1F600, 0x20000, 0x10FFFF };
		static const U16 units[][2] = {
			{ 0xD7FF, 0 }, { 0xE000, 0 }, { 0xFF21, 0 }, { 0xFFFD, 0 }, { 0xFFFF, 0 },
			{ 0xD800, 0xDC00 }, { 0xD83D, 0xDE00 }, { 0xD840, 0xDC00 }, { 0xDBFF, 0xDFFF }
		};

		for(U64 i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {

			U16 encoded[2] = { 0 };
			U8 written = 0;
			UnicodeCodePointInfo decoded = { 0 };
			const U8 bytes = values[i] < 0x10000 ? 2 : 4;

			Test_assert(test, "UTF16 write scalar", Buffer_writeAsUTF16(
				Buffer_createRef(encoded, sizeof(encoded)), 0, values[i], &written, &test->err
			));

			Test_assert(
				test, "UTF16 canonical units", written == bytes && encoded[0] == units[i][0] && encoded[1] == units[i][1]
			);

			Test_assert(test, "UTF16 read canonical scalar", Buffer_readAsUTF16(
				Buffer_createRefConst(units[i], bytes), 0, &decoded, NULL
			) && decoded.index == values[i] && decoded.bytes == bytes);
		}

		static const U8 invalid[][4] = {
			{ 0xC0, 0x80 }, { 0xC0, 0xAF }, { 0xE0, 0x80, 0xAF }, { 0xED, 0xA0, 0x80 },
			{ 0xF0, 0x80, 0x80, 0xAF }, { 0xF4, 0x90, 0x80, 0x80 }, { 0xF8, 0x88, 0x80, 0x80 }
		};

		for(U64 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {

			UnicodeCodePointInfo decoded = { .index = 42, .bytes = 1, .chars = 1 };

			Test_assert(test, "UTF8 rejects invalid scalar encoding", !Buffer_readAsUTF8(
				Buffer_createRefConst(invalid[i], sizeof(invalid[i])), 0, &decoded, NULL
			));

			Test_assert(test, "UTF8 failure preserves result", decoded.index == 42 && decoded.bytes == 1 && decoded.chars == 1);
		}

		U8 storage[8] = { 0 };
		const Buffer target = Buffer_createRef(storage, sizeof(storage));

		Test_assert(test, "UTF8 refuses surrogate", !Buffer_writeAsUTF8(target, 0, 0xD800, NULL, NULL));
		Test_assert(test, "UTF16 refuses surrogate", !Buffer_writeAsUTF16(target, 0, 0xDFFF, NULL, NULL));
	}

	{
		//1, 2 and 3 byte UTF-8 sequences

		const U8 utf8[] = { 'a', 0xC3, 0xA9, 0xE2, 0x82, 0xAC };
		const Buffer b8 = Buffer_createRefConst(utf8, sizeof(utf8));

		UnicodeCodePointInfo cp = (UnicodeCodePointInfo) { 0 };

		Test_assert(test, "readAsUTF8 ascii", Buffer_readAsUTF8(b8, 0, &cp, &test->err));
		Test_assert(test, "readAsUTF8 ascii value", cp.index == 'a' && cp.bytes == 1);

		Test_assert(test, "readAsUTF8 two byte", Buffer_readAsUTF8(b8, 1, &cp, &test->err));
		Test_assert(test, "readAsUTF8 two byte value", cp.index == 0xE9 && cp.bytes == 2);

		Test_assert(test, "readAsUTF8 three byte", Buffer_readAsUTF8(b8, 3, &cp, &test->err));
		Test_assert(test, "readAsUTF8 three byte value", cp.index == 0x20AC && cp.bytes == 3);

		//Round trip through the writer

		U8 scratch[8] = { 0 };
		const Buffer bs = Buffer_createRef(scratch, sizeof(scratch));
		U8 written = 0;

		Test_assert(test, "writeAsUTF8", Buffer_writeAsUTF8(bs, 0, 0x20AC, &written, &test->err));
		Test_assert(test, "writeAsUTF8 width", written == 3);
		Test_assert(test, "writeAsUTF8 bytes", scratch[0] == 0xE2 && scratch[1] == 0x82 && scratch[2] == 0xAC);

		Test_assert(test, "writeAsUTF16", Buffer_writeAsUTF16(bs, 0, 'a', &written, &test->err));
		Test_assert(test, "writeAsUTF16 width", written == 2);

		Test_assert(test, "readAsUTF16", Buffer_readAsUTF16(bs, 0, &cp, &test->err));
		Test_assert(test, "readAsUTF16 value", cp.index == 'a');

		//Truncated sequences must be refused rather than read past the end

		const Buffer truncated = Buffer_createRefConst(utf8 + 3, 1);        //Lead byte of a 3 byte sequence
		Test_assert(test, "readAsUTF8 truncated", !Buffer_readAsUTF8(truncated, 0, &cp, NULL));
	}

	//UTF16 to UTF8 into a fixed buffer

	{
		static const U16 ascii[] = { 'a', 'b', 'c', 0 };
		static const U16 twoByte[] = { 0x00E9, 0 };
		static const U16 threeByte[] = { 0x20AC, 0 };
		static const U16 fourByte[] = { 0xD83D, 0xDE00, 0 };
		static const U16 mixed[] = { 'a', 0x00E9, 0x20AC, 0xD83D, 0xDE00, 0 };

		static const U8 abc[] = { 'a', 'b', 'c' };
		static const U8 two[] = { 0xC3, 0xA9 };
		static const U8 three[] = { 0xE2, 0x82, 0xAC };
		static const U8 four[] = { 0xF0, 0x9F, 0x98, 0x80 };
		static const U8 all[] = { 'a', 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80 };

		Test_assert(test, "UTF16 fixed ascii", Test_unicodeFixed(ascii, U64_MAX, 16, abc, 3, true));
		Test_assert(test, "UTF16 fixed 2 byte", Test_unicodeFixed(twoByte, U64_MAX, 16, two, 2, true));
		Test_assert(test, "UTF16 fixed 3 byte", Test_unicodeFixed(threeByte, U64_MAX, 16, three, 3, true));
		Test_assert(test, "UTF16 fixed 4 byte", Test_unicodeFixed(fourByte, U64_MAX, 16, four, 4, true));
		Test_assert(test, "UTF16 fixed every width", Test_unicodeFixed(mixed, U64_MAX, 16, all, 10, true));
		Test_assert(test, "UTF16 fixed empty", Test_unicodeFixed(&ascii[3], U64_MAX, 16, abc, 0, true));

		//The terminator is part of the buffer, so a string of exactly its size is one byte too long

		Test_assert(test, "UTF16 fixed fits exactly", Test_unicodeFixed(mixed, U64_MAX, 11, all, 10, true));
		Test_assert(test, "UTF16 fixed cuts before a 4 byte", Test_unicodeFixed(mixed, U64_MAX, 10, all, 6, true));
		Test_assert(test, "UTF16 fixed cuts before a 4 byte (1)", Test_unicodeFixed(mixed, U64_MAX, 7, all, 6, true));
		Test_assert(test, "UTF16 fixed cuts before a 3 byte", Test_unicodeFixed(mixed, U64_MAX, 6, all, 3, true));
		Test_assert(test, "UTF16 fixed cuts before a 3 byte (1)", Test_unicodeFixed(mixed, U64_MAX, 4, all, 3, true));
		Test_assert(test, "UTF16 fixed cuts before a 2 byte", Test_unicodeFixed(mixed, U64_MAX, 3, all, 1, true));
		Test_assert(test, "UTF16 fixed cuts before a 2 byte (1)", Test_unicodeFixed(mixed, U64_MAX, 2, all, 1, true));
		Test_assert(test, "UTF16 fixed buffer of 1", Test_unicodeFixed(mixed, U64_MAX, 1, all, 0, true));
		Test_assert(test, "UTF16 fixed 4 byte alone cut", Test_unicodeFixed(fourByte, U64_MAX, 4, four, 0, true));
		Test_assert(test, "UTF16 fixed 3 byte alone cut", Test_unicodeFixed(threeByte, U64_MAX, 3, three, 0, true));
		Test_assert(test, "UTF16 fixed 2 byte alone cut", Test_unicodeFixed(twoByte, U64_MAX, 2, two, 0, true));

		//The limit and the terminator end it, whichever is first

		Test_assert(test, "UTF16 fixed limit", Test_unicodeFixed(ascii, 2, 16, abc, 2, true));
		Test_assert(test, "UTF16 fixed limit past the terminator", Test_unicodeFixed(ascii, 10, 16, abc, 3, true));
		Test_assert(test, "UTF16 fixed limit 0", Test_unicodeFixed(ascii, 0, 16, abc, 0, true));

		//An unpaired surrogate fails like Buffer_readAsUTF16, keeping what came before it

		static const U16 highInside[] = { 'a', 'b', 0xD800, 'c', 0 };
		static const U16 lowAlone[] = { 'a', 0xDC00, 0 };
		static const U16 highThenAscii[] = { 0xD83D, 'a', 0 };

		Test_assert(test, "UTF16 fixed unpaired high", Test_unicodeFixed(highInside, U64_MAX, 16, abc, 2, false));
		Test_assert(test, "UTF16 fixed unpaired low", Test_unicodeFixed(lowAlone, U64_MAX, 16, abc, 1, false));
		Test_assert(test, "UTF16 fixed high then ascii", Test_unicodeFixed(highThenAscii, U64_MAX, 16, abc, 0, false));
		Test_assert(test, "UTF16 fixed high cut off by the limit", Test_unicodeFixed(fourByte, 1, 16, four, 0, false));

		Error err = (Error) { 0 };
		CharString result = CharString_createNull();
		C8 storage[8] = { 0 };

		Test_assert(
			test, "UTF16 fixed reports the surrogate",
			!CharString_createFromUTF16Fixed(highInside, U64_MAX, Buffer_createRef(storage, sizeof(storage)), &result, &err) &&
			err.genericError != EGenericError_None
		);

		//Arguments

		result = CharString_createRefCStrConst("kept");
		err = (Error) { 0 };

		Test_assert(
			test, "UTF16 fixed requires the string",
			!CharString_createFromUTF16Fixed(NULL, U64_MAX, Buffer_createRef(storage, sizeof(storage)), &result, &err) &&
			err.genericError == EGenericError_NullPointer && !result.ptr
		);

		err = (Error) { 0 };

		Test_assert(
			test, "UTF16 fixed requires the result",
			!CharString_createFromUTF16Fixed(ascii, U64_MAX, Buffer_createRef(storage, sizeof(storage)), NULL, &err) &&
			err.genericError == EGenericError_NullPointer
		);

		err = (Error) { 0 };
		result = CharString_createRefCStrConst("kept");

		Test_assert(
			test, "UTF16 fixed requires a writable buffer",
			!CharString_createFromUTF16Fixed(ascii, U64_MAX, Buffer_createRefConst(storage, sizeof(storage)), &result, &err) &&
			err.genericError == EGenericError_ConstData && !result.ptr
		);

		err = (Error) { 0 };
		result = CharString_createRefCStrConst("kept");

		Test_assert(
			test, "UTF16 fixed requires room for the terminator",
			!CharString_createFromUTF16Fixed(ascii, U64_MAX, Buffer_createRef(storage, 0), &result, &err) &&
			err.genericError == EGenericError_InvalidParameter && !result.ptr
		);
	}
}
