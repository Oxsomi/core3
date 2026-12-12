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

//formats/tags/tags_text.c

//Text decoding and parsing helpers shared by the ID3v2 and FLAC tag readers.

#include "tags_internal.h"

#include <string.h>

//Decodes UTF-16 of either byte order into out at *written, which advances past what was written.
//Buffer_readAsUTF16 reads little endian units and refuses unpaired surrogates, so big endian input is
// first swapped into a scratch buffer (U16_swapEndianness over Buffer_readU16 / Buffer_writeU16) and
// both orders run through that one decoder. An odd length or a refused unit sets *invalidOut and the
// caller skips the frame; decoding stops at the first NUL unit, so a v2.4 multi-value field yields its
// first value; the NUL check happens on the raw unit first, because Buffer_readAsUTF16 refuses a NUL
// unit as invalid ascii.
static Bool decodeUTF16(Buffer out, const U8 *bytes, U64 length, Bool bigEndian,
	const Allocator *alloc, U64 *written, Bool *invalidOut, Error *e_rr) {

	Bool s_uccess = true;
	Buffer scratch = Buffer_createNull();
	Buffer src = Buffer_createRefConst(bytes, length);

	//An odd length would truncate the last unit: the text is refused, not the allocation.

	if(length & 1) {
		*invalidOut = true;
		goto clean;
	}

	if(bigEndian) {

		gotoIfError3(clean, Buffer_createUninitializedBytes(length, alloc, &scratch, e_rr));

		for(U64 i = 0; i + 1 < length; i += 2)
			gotoIfError3(clean, Buffer_writeU16(scratch, i, U16_swapEndianness(Buffer_readU16(src, i, NULL, NULL)), e_rr));

		src = scratch;
	}

	UnicodeCodePointInfo codepoint = { 0 };
	U64 i = 0;

	while(i + 1 < length) {

		if(!Buffer_readU16(src, i, NULL, NULL))
			break;

		//A refused unit refuses the text, not the allocation: the read carries no Error, so the
		// refusal never leaves one behind.

		if(!Buffer_readAsUTF16(src, i, &codepoint, NULL)) {
			*invalidOut = true;
			break;
		}

		U8 writtenBytes = 0;
		gotoIfError3(clean, Buffer_writeAsUTF8(out, *written, codepoint.index, &writtenBytes, e_rr));

		*written += writtenBytes;
		i += codepoint.bytes;
	}

clean:

	if(scratch.ptr)
		Buffer_free(&scratch, alloc);

	return s_uccess;
}

//Whether bytes[0, length) is text by the one rule in tags.h. The strict Buffer_readAsUTF8 does the
// validating (control characters, surrogates, overlongs and truncated sequences included); this loop
// only walks the codepoints. A NUL byte refuses: it is a control character here, and in the ID3
// encodings a NUL ends the field instead of appearing inside it.

Bool Tags_textIsValidUtf8(const U8 *bytes, U64 length) {

	const Buffer buf = Buffer_createRefConst(bytes, length);
	UnicodeCodePointInfo codepoint = { 0 };

	for(U64 i = 0; i < length; ) {

		if(!Buffer_readAsUTF8(buf, i, &codepoint, NULL))
			return false;

		i += codepoint.chars;
	}

	return true;
}

C8 *Tags_decodeText(Tags *tags, U8 encoding, const U8 *bytes, U64 length, const Allocator *alloc,
	Bool *invalidOut, Error *e_rr) {

	Bool s_uccess = true;

	//An unknown encoding byte refuses the text; the caller skips the frame (the rule in tags.h).

	if(encoding >= Id3TextEncoding_Count) {
		*invalidOut = true;
		return NULL;
	}

	//The worst case is one byte in, two out (Latin-1 high bytes, UTF-16 BMP units), plus the NUL.

	Buffer buf = Buffer_createNull();

	gotoIfError3(clean, Tags_recordAlloc(tags, alloc, length * 2 + 1, &buf, e_rr));

	U8 *out = buf.ptrNonConst;
	U64 j = 0;

	if (encoding == Id3TextEncoding_Latin1) {

		//Latin-1: every byte is the codepoint of the same number. core3 has no Latin-1 decoder
		// (string_unicode.h covers UTF-8, UTF-16 and UTF-32 only), so this small loop stays; the
		// writing itself goes through Buffer_writeAsUTF8. Stops at the first NUL byte. A control
		// character (below U+0080, tab, newline and carriage return excepted) refuses the text;
		// the high bytes stay, as Latin-1 reads them.

		for(U64 i = 0; i < length && bytes[i]; ++i) {

			if((U8) bytes[i] < 0x80 && !C8_isValidAscii((C8) bytes[i])) {
				*invalidOut = true;
				goto clean;
			}

			U8 writtenBytes = 0;
			gotoIfError3(clean, Buffer_writeAsUTF8(buf, j, bytes[i], &writtenBytes, e_rr));
			j += writtenBytes;
		}
	}

	else if (encoding == Id3TextEncoding_Utf8) {

		//Validate then pass through as it stands: the field runs to its NUL and everything past it
		// is not part of the text. Invalid UTF-8 or a control character refuses the frame.

		const C8 *nulHit = memchr(bytes, 0, length);
		const U64 textLength = nulHit ? (U64) (nulHit - (const C8 *) bytes) : length;

		if(!Tags_textIsValidUtf8(bytes, textLength)) {
			*invalidOut = true;
			goto clean;
		}

		while (j < length && bytes[j])
			out[j] = bytes[j], ++j;
	}

	else {

		const U8 *src = bytes;
		U64 srcLength = length;
		Bool bigEndian = encoding == Id3TextEncoding_Utf16Be;

		if (
			encoding == Id3TextEncoding_Utf16Bom && length >= 2 &&
			((bytes[0] == 0xFF && bytes[1] == 0xFE) || (bytes[0] == 0xFE && bytes[1] == 0xFF))
		) {

			//Only a real BOM is consumed; without one the text starts at the first unit, little endian.

			bigEndian = bytes[0] == 0xFE;
			src += 2;
			srcLength -= 2;
		}

		gotoIfError3(clean, decodeUTF16(buf, src, srcLength, bigEndian, alloc, &j, invalidOut, e_rr));
	}

	out[j] = '\0';

clean:

	//A refused frame's buffer is freed at once and dropped from the ledger, so a walk that skips
	// many bad frames does not pile garbage up; an allocation failure never recorded it.

	if (buf.ptr && *invalidOut) {
		alloc->free(alloc->ptr, buf);
		--tags->allocationCount;
	}

	return (s_uccess && !*invalidOut) ? (C8*) buf.ptr : NULL;
}

void Tags_parseNumbered(const C8 *text, U16 *number, U16 *total) {

	*number = 0;
	*total = 0;

	U64 i = 0;
	U64 digits = 0;
	U32 value = 0;

	while (text[i] && C8_isWhitespace(text[i]))
		++i;

	while (text[i] && C8_isDec(text[i]) && digits < 5)
		value = value * 10 + (U32) (text[i++] - '0'), ++digits;

	//A number past 65535 does not fit the U16 field: it stays unset, like an unparsable one.

	if (value <= 65535)
		*number = (U16) value;

	while (text[i] && C8_isWhitespace(text[i]))
		++i;

	//The separator is a slash or the word "of"; anything else ends the number.

	if (text[i] == '/')
		++i;

	else if (C8_toLower(text[i]) == 'o' && C8_toLower(text[i + 1]) == 'f')
		i += 2;

	else return;

	while (text[i] && C8_isWhitespace(text[i]))
		++i;

	digits = 0;
	value = 0;

	while (text[i] && C8_isDec(text[i]) && digits < 5)
		value = value * 10 + (U32) (text[i++] - '0'), ++digits;

	if (value <= 65535)
		*total = (U16) value;
}

U16 Tags_parseYear(const C8 *text) {

	//The first run of four or more decimal digits is the year, and its first four digits are the
	// year: "Jun 14 1977" gives 1977 and "1977-06-14" gives 1977. A run below four digits is not
	// a year, so the walk moves on; 0 when no run qualifies.

	const C8 *p = text;

	while (*p) {

		if (!C8_isDec(*p)) {
			++p;
			continue;
		}

		const C8 *start = p;

		while (C8_isDec(*p))
			++p;

		if (p - start >= 4) {
			U16 year = 0;

			for (U8 i = 0; i < 4; ++i)
				year = (U16) (year * 10 + (U16) (start[i] - '0'));

			return year;
		}
	}

	return 0;
}

Bool Tags_keyEquals(const U8 *key, U64 length, const C8 *name) {

	//The key is a byte slice of the comment, so it gets a reference CharString over it; the compare
	// is core3's case insensitive ASCII one, length equality included.

	const CharString keyStr = CharString_createRefSizedConst((const C8*) key, length, false);

	return CharString_equalsCStringInsensitiveAscii(&keyStr, name);
}

U64 Tags_unsync(U8 *bytes, U64 length) {

	U64 src = 0, dst = 0;

	while(src < length) {

		const C8 *hit = memchr(bytes + src, 0xFF, length - src);
		const U64 ffPosition = hit ? (U64) (hit - (const C8 *) bytes) : 0;
		const U64 runLength = hit ? ffPosition - src : length - src;

		//Move the run before the next 0xFF (or the rest of the body when there is none), then the
		// 0xFF itself. dst never passes src, so the in-place move is always forward; memmove keeps
		// the overlap defined.

		Buffer_memmove(Buffer_createRef(bytes + dst, runLength), Buffer_createRefConst(bytes + src, runLength));
		dst += runLength;

		if(!hit)
			break;

		bytes[dst++] = (U8) 0xFF;
		src = ffPosition + 1;

		//A 0x00 after the 0xFF is the stuffed byte and drops; anything else stays.

		if(src < length && bytes[src] == 0x00)
			++src;
	}

	return dst;
}
