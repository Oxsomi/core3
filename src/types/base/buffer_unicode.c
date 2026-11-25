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

//types/base/buffer_unicode.c

#include "types/base/buffer_unicode.h"
#include "types/base/error.h"
#include "types/base/c8.h"

//UTF-8
//https://en.wikipedia.org/wiki/UTF-8

Bool Buffer_readAsUTF8(Buffer buf, U64 i, UnicodeCodePointInfo *codepoint, Error *e_rr) {

	Bool s_uccess = true;

	if(!codepoint)
		retError(clean, Error_nullPointer(3, "Buffer_readAsUTF8()::codepoint is required"));

	if(i >= Buffer_length(buf))
		retError(clean, Error_outOfBounds(0, i, Buffer_length(buf), "Buffer_readAsUTF8() out of bounds"));

	const U8 v0 = buf.ptr[i++];

	if (!(v0 >> 7)) {

		if(!C8_isValidAscii((C8) v0))
			retError(clean, Error_invalidParameter(0, 0, "Buffer_readAsUTF8()::buf[i] didn't contain valid ascii"));

		*codepoint = (UnicodeCodePointInfo) { .chars = 1, .bytes = 1, .index = v0 };
		goto clean;
	}

	if(v0 < 0xC2 || v0 > 0xF4)
		retError(clean, Error_invalidParameter(0, 1, "Buffer_readAsUTF8()::buf[i] didn't contain valid UTF8"));

	if(i + 1 > Buffer_length(buf))
		retError(clean, Error_outOfBounds(1, i, Buffer_length(buf), "Buffer_readAsUTF8()::buf UTF8 ended unexpectedly"));

	const U8 v1 = buf.ptr[i++];

	if(v1 < 0x80 || v1 >= 0xC0)
		retError(clean, Error_invalidParameter(0, 2, "Buffer_readAsUTF8()::buf[i + 1] had invalid encoding"));

	if (
		(v0 == 0xE0 && v1 < 0xA0) || (v0 == 0xED && v1 >= 0xA0) ||
		(v0 == 0xF0 && v1 < 0x90) || (v0 == 0xF4 && v1 >= 0x90)
	)
		retError(clean, Error_invalidParameter(0, 2, "Buffer_readAsUTF8()::buf contains an invalid Unicode scalar"));

	if (v0 < 0xE0) {
		*codepoint = (UnicodeCodePointInfo) { .chars = 2, .bytes = 2, .index = (((U16) v0 & 0x1F) << 6) | (v1 & 0x3F) };
		goto clean;
	}

	if(i + 1 > Buffer_length(buf))
		retError(clean, Error_outOfBounds(2, i, Buffer_length(buf), "Buffer_readAsUTF8()::buf UTF8 ended unexpectedly"));

	const U8 v2 = buf.ptr[i++];

	if(v2 < 0x80 || v2 >= 0xC0)
		retError(clean, Error_invalidParameter(0, 3, "Buffer_readAsUTF8()::buf[i + 2] had invalid encoding"));

	if (v0 < 0xF0) {

		*codepoint = (UnicodeCodePointInfo) {
			.chars = 3, .bytes = 3, .index = (((U32) v0 & 0xF) << 12) | (((U32) v1 & 0x3F) << 6) | (v2 & 0x3F)
		};

		goto clean;
	}

	if(i + 1 > Buffer_length(buf))
		retError(clean, Error_outOfBounds(3, i, Buffer_length(buf), "Buffer_readAsUTF8()::buf UTF8 ended unexpectedly"));

	const U8 v3 = buf.ptr[i++];

	if(v3 < 0x80 || v3 >= 0xC0)
		retError(clean, Error_invalidParameter(0, 4, "Buffer_readAsUTF8()::buf[i + 3] had invalid encoding"));

	*codepoint = (UnicodeCodePointInfo) {
		.chars = 4,
		.bytes = 4,
		.index = (((U32) v0 & 0x7) << 18) | (((U32) v1 & 0x3F) << 12) | (((U32) v2 & 0x3F) << 6) | (v3 & 0x3F)
	};

clean:
	return s_uccess;
}

Bool Buffer_writeAsUTF8(const Buffer buf, U64 i, UnicodeCodePoint codepoint, U8 *bytes, Error *e_rr) {

	Bool s_uccess = true;

	if(Buffer_isConstRef(buf))
		retError(clean, Error_constData(0, 0, "Buffer_writeAsUTF8()::buf should be writable"));

	if(codepoint >= 0xD800 && codepoint <= 0xDFFF)
		retError(clean, Error_invalidParameter(2, 0, "Buffer_writeAsUTF8()::codepoint is a surrogate"));

	if ((codepoint & 0x7F) == codepoint) {

		if(i >= Buffer_length(buf))
			retError(clean, Error_outOfBounds(0, i + 1, Buffer_length(buf), "Buffer_writeAsUTF8()::i out of bounds"));

		if(bytes)
			*bytes = 1;

		buf.ptrNonConst[i] = (U8) codepoint;
		goto clean;
	}

	if ((codepoint & 0x7FF) == codepoint) {

		if(i > Buffer_length(buf) || Buffer_length(buf) - i < 2)
			retError(clean, Error_outOfBounds(0, i + 2, Buffer_length(buf), "Buffer_writeAsUTF8()::i + 1 out of bounds"));

		if(bytes)
			*bytes = 2;

		buf.ptrNonConst[i]        = 0xC0 | (U8) (codepoint >> 6);
		buf.ptrNonConst[i + 1]    = 0x80 | (U8) (codepoint & 0x3F);
		goto clean;
	}

	if ((codepoint & 0xFFFF) == codepoint) {

		if(i > Buffer_length(buf) || Buffer_length(buf) - i < 3)
			retError(clean, Error_outOfBounds(0, i + 3, Buffer_length(buf), "Buffer_writeAsUTF8()::i + 2 out of bounds"));

		if(bytes)
			*bytes = 3;

		buf.ptrNonConst[i]        = 0xE0 | (U8) (codepoint >> 12);
		buf.ptrNonConst[i + 1]    = 0x80 | (U8) ((codepoint >> 6) & 0x3F);
		buf.ptrNonConst[i + 2]    = 0x80 | (U8) (codepoint & 0x3F);
		goto clean;
	}

	if (codepoint <= 0x10FFFF) {

		if(i > Buffer_length(buf) || Buffer_length(buf) - i < 4)
			retError(clean, Error_outOfBounds(0, i + 4, Buffer_length(buf), "Buffer_writeAsUTF8()::i + 3 out of bounds"));

		if(bytes)
			*bytes = 4;

		buf.ptrNonConst[i]        = 0xF0 | (U8) (codepoint >> 18);
		buf.ptrNonConst[i + 1]    = 0x80 | (U8) ((codepoint >> 12) & 0x3F);
		buf.ptrNonConst[i + 2]    = 0x80 | (U8) ((codepoint >> 6) & 0x3F);
		buf.ptrNonConst[i + 3]    = 0x80 | (U8) (codepoint & 0x3F);
		goto clean;
	}

	retError(clean, Error_invalidParameter(2, 0, "Buffer_writeAsUTF8()::codepoint out of bounds (>0x10FFFF)"));

clean:
	return s_uccess;
}

//https://en.wikipedia.org/wiki/UTF-16

Bool Buffer_readAsUTF16(const Buffer buf, U64 i, UnicodeCodePointInfo *codepoint, Error *e_rr) {

	Bool s_uccess = true;

	if(!codepoint)
		retError(clean, Error_nullPointer(3, "Buffer_readAsUTF16()::codepoint is required"));

	if(i > Buffer_length(buf) || Buffer_length(buf) - i < 2)
		retError(clean, Error_outOfBounds(0, i, Buffer_length(buf), "Buffer_readAsUTF16() out of bounds"));

	const U16 v0 = Buffer_readU16(buf, i, NULL, NULL);
	i += 2;

	if (v0 < 0xD800 || v0 > 0xDFFF) {

		if(v0 <= 0x7F && !C8_isValidAscii((C8) v0))
			retError(clean, Error_invalidParameter(0, 0, "Buffer_readAsUTF16()::buf[i] didn't contain valid ascii"));

		*codepoint = (UnicodeCodePointInfo) { .chars = 1, .bytes = 2, .index = v0 };
		goto clean;
	}

	if((v0 - 0xD800) >= (1 << 10))
		retError(clean, Error_invalidParameter(0, 1, "Buffer_readAsUTF16()::buf[i] didn't contain valid UTF16"));

	if(i + 2 > Buffer_length(buf))
		retError(clean, Error_outOfBounds(1, i, Buffer_length(buf), "Buffer_readAsUTF16()::buf UTF16 ended unexpectedly"));

	const U16 v1 = Buffer_readU16(buf, i, NULL, NULL);

	if(v1 < 0xDC00 || (v1 - 0xDC00) >= (1 << 10))
		retError(clean, Error_invalidParameter(0, 2, "Buffer_readAsUTF16()::buf[i + 1] had invalid encoding"));

	*codepoint = (UnicodeCodePointInfo) {
		.chars = 2, .bytes = 4, .index = (((U32) v0 - 0xD800) << 10) + (v1 - 0xDC00) + 0x10000
	};

clean:
	return s_uccess;
}

Bool Buffer_writeAsUTF16(const Buffer buf, U64 i, UnicodeCodePoint codepoint, U8 *bytes, Error *e_rr) {

	Bool s_uccess = true;

	if(Buffer_isConstRef(buf))
		retError(clean, Error_constData(0, 0, "Buffer_writeAsUTF16()::buf should be writable"));

	if(codepoint >= 0xD800 && codepoint <= 0xDFFF)
		retError(clean, Error_invalidParameter(2, 0, "Buffer_writeAsUTF16()::codepoint is a surrogate"));

	if (codepoint <= 0xFFFF) {

		if(i > Buffer_length(buf) || Buffer_length(buf) - i < 2)
			retError(clean, Error_outOfBounds(0, i + 2, Buffer_length(buf), "Buffer_writeAsUTF16()::i out of bounds"));

		if(bytes)
			*bytes = 2;

		Buffer_writeU16(buf, i, (U16) codepoint, NULL);
		goto clean;
	}

	if (codepoint <= 0x10FFFF) {

		if(i > Buffer_length(buf) || Buffer_length(buf) - i < 4)
			retError(clean, Error_outOfBounds(0, i + 4, Buffer_length(buf), "Buffer_writeAsUTF16()::i + 4 out of bounds"));

		if(bytes)
			*bytes = 4;

		const U32 pair = codepoint - 0x10000;

		Buffer_writeU16(buf, i,     0xD800 | (U16) (pair >> 10), NULL);
		Buffer_writeU16(buf, i + 2, 0xDC00 | (U16) (pair & 1023), NULL);
		goto clean;
	}

	retError(clean, Error_invalidParameter(2, 0, "Buffer_writeAsUTF16()::codepoint out of bounds (>0x10FFFF)"));

clean:
	return s_uccess;
}
