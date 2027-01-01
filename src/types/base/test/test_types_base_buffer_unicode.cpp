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

//types/base/test/test_types_base_buffer_unicode.cpp
//UTF-8 and UTF-16 reads, writes and conversions over Buffer.

#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/buffer_base.h"
}}

extern "C" void Test_bufferUnicode(oxc::c::Test *t) {

	using namespace oxc::c;

	Error *e_rr = &t->err;

	Test_setModule(t, "BufferUnicode");

	{
		static const U32 values[] = { 0xD7FF, 0xE000, 0xFF21, 0xFFFD, 0xFFFF, 0x10000, 0x1F600, 0x20000, 0x10FFFF };
		static const U16 units[][2] = {
			{ 0xD7FF, 0 }, { 0xE000, 0 }, { 0xFF21, 0 }, { 0xFFFD, 0 }, { 0xFFFF, 0 },
			{ 0xD800, 0xDC00 }, { 0xD83D, 0xDE00 }, { 0xD840, 0xDC00 }, { 0xDBFF, 0xDFFF }
		};

		for(U64 i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {

			U16 encoded[2]{};
			U8 written = 0;
			UnicodeCodePointInfo decoded{};
			const U8 bytes = values[i] < 0x10000 ? 2 : 4;

			Test_assert(t, "UTF16 write scalar", Buffer_writeAsUTF16(
				Buffer_createRef(encoded, sizeof(encoded)), 0, values[i], &written, e_rr
			));

			Test_assert(t, "UTF16 canonical units", written == bytes && encoded[0] == units[i][0] && encoded[1] == units[i][1]);
			Test_assert(t, "UTF16 read canonical scalar", Buffer_readAsUTF16(
				Buffer_createRefConst(units[i], bytes), 0, &decoded, NULL
			) && decoded.index == values[i] && decoded.bytes == bytes);
		}

		static const U8 invalid[][4] = {
			{ 0xC0, 0x80 }, { 0xC0, 0xAF }, { 0xE0, 0x80, 0xAF }, { 0xED, 0xA0, 0x80 },
			{ 0xF0, 0x80, 0x80, 0xAF }, { 0xF4, 0x90, 0x80, 0x80 }, { 0xF8, 0x88, 0x80, 0x80 }
		};

		for(U64 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {

			UnicodeCodePointInfo decoded = { .chars = 1, .bytes = 1, .index = 42 };

			Test_assert(t, "UTF8 rejects invalid scalar encoding", !Buffer_readAsUTF8(
				Buffer_createRefConst(invalid[i], sizeof(invalid[i])), 0, &decoded, NULL
			));

			Test_assert(t, "UTF8 failure preserves result", decoded.index == 42 && decoded.bytes == 1 && decoded.chars == 1);
		}

		U8 storage[8]{};
		const Buffer target = Buffer_createRef(storage, sizeof(storage));

		Test_assert(t, "UTF8 refuses surrogate", !Buffer_writeAsUTF8(target, 0, 0xD800, NULL, NULL));
		Test_assert(t, "UTF16 refuses surrogate", !Buffer_writeAsUTF16(target, 0, 0xDFFF, NULL, NULL));
	}

	{
		//Codepoints U+0061, U+00E9 and U+20AC: 1, 2 and 3 byte UTF-8 sequences, so every width is exercised

		const U8 utf8[] = { 'a', 0xC3, 0xA9, 0xE2, 0x82, 0xAC };
		const Buffer b8 = Buffer_createRefConst(utf8, sizeof(utf8));

		UnicodeCodePointInfo cp{};

		Test_assert(t, "readAsUTF8 ascii", Buffer_readAsUTF8(b8, 0, &cp, e_rr));
		Test_assert(t, "readAsUTF8 ascii value", cp.index == 'a' && cp.bytes == 1);

		Test_assert(t, "readAsUTF8 two byte", Buffer_readAsUTF8(b8, 1, &cp, e_rr));
		Test_assert(t, "readAsUTF8 two byte value", cp.index == 0xE9 && cp.bytes == 2);

		Test_assert(t, "readAsUTF8 three byte", Buffer_readAsUTF8(b8, 3, &cp, e_rr));
		Test_assert(t, "readAsUTF8 three byte value", cp.index == 0x20AC && cp.bytes == 3);

		//Round trip through the writer

		U8 scratch[8]{};
		const Buffer bs = Buffer_createRef(scratch, sizeof(scratch));
		U8 written = 0;

		Test_assert(t, "writeAsUTF8", Buffer_writeAsUTF8(bs, 0, 0x20AC, &written, e_rr));
		Test_assert(t, "writeAsUTF8 width", written == 3);
		Test_assert(t, "writeAsUTF8 bytes", scratch[0] == 0xE2 && scratch[1] == 0x82 && scratch[2] == 0xAC);

		Test_assert(t, "writeAsUTF16", Buffer_writeAsUTF16(bs, 0, 'a', &written, e_rr));
		Test_assert(t, "writeAsUTF16 width", written == 2);

		Test_assert(t, "readAsUTF16", Buffer_readAsUTF16(bs, 0, &cp, e_rr));
		Test_assert(t, "readAsUTF16 value", cp.index == 'a');

		//Truncated sequences must be refused rather than read past the end

		const Buffer truncated = Buffer_createRefConst(utf8 + 3, 1);        //Lead byte of a 3 byte sequence
		Test_assert(t, "readAsUTF8 truncated", !Buffer_readAsUTF8(truncated, 0, &cp, NULL));

		//isAscii / isUnicode heuristics

		const U8 ascii[] = { 'h', 'e', 'l', 'l', 'o' };
		Test_assert(t, "isAscii", Buffer_isAscii(Buffer_createRefConst(ascii, sizeof(ascii))));
		Test_assert(t, "isAscii false for utf8", !Buffer_isAscii(b8));
		Test_assert(t, "isUTF8", Buffer_isUTF8(b8, 0.75f));
	}

	{
		//Codepoints U+0061, U+00E9, U+20AC and U+1F600: 1 to 4 byte UTF-8, the last one a UTF-16 surrogate pair.
		//The destinations fit exactly, and one unit or byte less is refused.

		static const U8 utf8[] = { 'a', 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80 };
		static const U16 utf16[] = { 'a', 0x00E9, 0x20AC, 0xD83D, 0xDE00 };

		U16 wide[5]{};
		U8 narrow[10]{};
		U64 wideBytes = 0, narrowBytes = 0;

		Test_assert(t, "convertRoundTrip", Buffer_convertUTF8ToUTF16(
			Buffer_createRefConst(utf8, sizeof(utf8)), Buffer_createRef(wide, sizeof(wide)), &wideBytes, e_rr
		));

		Test_assert(t, "convertRoundTrip units", wideBytes == sizeof(wide) && Buffer_eq(
			Buffer_createRefConst(wide, sizeof(wide)), Buffer_createRefConst(utf16, sizeof(utf16))
		));

		Test_assert(t, "convertRoundTrip back", Buffer_convertUTF16ToUTF8(
			Buffer_createRefConst(wide, sizeof(wide)), Buffer_createRef(narrow, sizeof(narrow)), &narrowBytes, e_rr
		));

		Test_assert(t, "convertRoundTrip bytes", narrowBytes == sizeof(narrow) && Buffer_eq(
			Buffer_createRefConst(narrow, sizeof(narrow)), Buffer_createRefConst(utf8, sizeof(utf8))
		));

		//A refusal leaves *dstBytes alone

		Error err = oxc::Error::none();
		U64 untouched = 7;

		Test_assert(t, "convertDstTooSmall", !Buffer_convertUTF8ToUTF16(
			Buffer_createRefConst(utf8, sizeof(utf8)), Buffer_createRef(wide, sizeof(wide) - 2), &untouched, &err
		) && err.genericError == EGenericError_OutOfBounds && untouched == 7);

		err = oxc::Error::none();
		untouched = 7;

		Test_assert(t, "convertDstTooSmall back", !Buffer_convertUTF16ToUTF8(
			Buffer_createRefConst(utf16, sizeof(utf16)), Buffer_createRef(narrow, sizeof(narrow) - 1), &untouched, &err
		) && err.genericError == EGenericError_OutOfBounds && untouched == 7);

		//An invalid code point after a valid one: an overlong NUL, and a lone low surrogate

		static const U8 badUtf8[] = { 'a', 0xC0, 0x80 };
		static const U16 badUtf16[] = { 'a', 0xDC00 };

		err = oxc::Error::none();
		untouched = 7;

		Test_assert(t, "convertInvalid", !Buffer_convertUTF8ToUTF16(
			Buffer_createRefConst(badUtf8, sizeof(badUtf8)), Buffer_createRef(wide, sizeof(wide)), &untouched, &err
		) && err.genericError == EGenericError_InvalidParameter && untouched == 7);

		err = oxc::Error::none();
		untouched = 7;

		Test_assert(t, "convertInvalid back", !Buffer_convertUTF16ToUTF8(
			Buffer_createRefConst(badUtf16, sizeof(badUtf16)), Buffer_createRef(narrow, sizeof(narrow)), &untouched, &err
		) && err.genericError == EGenericError_InvalidParameter && untouched == 7);

		//A UTF-16 source that ends halfway through a unit

		err = oxc::Error::none();
		untouched = 7;

		Test_assert(t, "convertOddLength", !Buffer_convertUTF16ToUTF8(
			Buffer_createRefConst(utf16, 3), Buffer_createRef(narrow, sizeof(narrow)), &untouched, &err
		) && err.genericError == EGenericError_OutOfBounds && untouched == 7);

		err = oxc::Error::none();

		Test_assert(t, "convert dstBytes NULL", !Buffer_convertUTF8ToUTF16(
			Buffer_createRefConst(utf8, sizeof(utf8)), Buffer_createRef(wide, sizeof(wide)), NULL, &err
		) && err.genericError == EGenericError_NullPointer && err.paramId == 2);

		err = oxc::Error::none();

		Test_assert(t, "convert dstBytes NULL back", !Buffer_convertUTF16ToUTF8(
			Buffer_createRefConst(utf16, sizeof(utf16)), Buffer_createRef(narrow, sizeof(narrow)), NULL, &err
		) && err.genericError == EGenericError_NullPointer && err.paramId == 2);
	}
}
