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

//types/base/string_base.c

#include "types/base/string_base.h"
#include "types/base/buffer_unicode.h"
#include "types/base/algorithm.h"
#include "types/base/error.h"
#include <stdio.h>
#include <limits.h>

CharString CharString_createRefAutoConst(const C8 *ptr, U64 maxSize) {

	if (!ptr)
		return CharString_createNull();

	const U64 strl = CharString_calcStrLen(ptr, maxSize);

	return (CharString) {
		.lenAndNullTerminated = strl | ((U64) (strl != maxSize) << 63),
		.ptr = ptr,
		.capacityAndRefInfo = U64_MAX        //Flag as const
	};
}

CharString CharString_createRefSizedConst(const C8 *ptr, U64 size, Bool isNullTerminated) {

	if (!ptr || (size >> 48))
		return CharString_createNull();

	if (isNullTerminated && ptr[size])    //Invalid!
		return CharString_createNull();

	if (!isNullTerminated && size) {

		isNullTerminated = !ptr[size - 1];

		if (isNullTerminated)
			--size;
	}

	return (CharString) {
		.lenAndNullTerminated = size | ((U64) isNullTerminated << 63),
		.ptr = ptr,
		.capacityAndRefInfo = U64_MAX        //Flag as const
	};
}

Bool CharString_createFromUTF16Fixed(const U16 *ptr, U64 limit, Buffer dst, CharString *result, Error *e_rr) {

	Bool s_uccess = true;

	if(!result)
		retError(clean, Error_nullPointer(3, "CharString_createFromUTF16Fixed()::result is required"));

	*result = CharString_createNull();

	if(!ptr)
		retError(clean, Error_nullPointer(0, "CharString_createFromUTF16Fixed()::ptr is required"));

	if(Buffer_isConstRef(dst))
		retError(clean, Error_constData(2, 0, "CharString_createFromUTF16Fixed()::dst should be writable"));

	if(!Buffer_length(dst))
		retError(clean, Error_invalidParameter(2, 0, "CharString_createFromUTF16Fixed()::dst needs room for the terminator"));

	const U64 capacity = Buffer_length(dst) - 1;
	const Buffer src = Buffer_createRefConst(ptr, limit < ((U64) 1 << 47) ? limit * sizeof(U16) : ((U64) 1 << 48) - 1);

	UnicodeCodePointInfo codepoint = { 0 };
	U64 j = 0;

	for(U64 i = 0; i < Buffer_length(src); i += codepoint.bytes) {

		if(!ptr[i >> 1])
			break;

		if(!Buffer_readAsUTF16(src, i, &codepoint, e_rr)) {
			s_uccess = false;
			break;
		}

		const U8 bytes = codepoint.index < 0x80 ? 1 : codepoint.index < 0x800 ? 2 : codepoint.index < 0x10000 ? 3 : 4;

		if(bytes > capacity - j)
			break;

		if(!Buffer_writeAsUTF8(dst, j, codepoint.index, NULL, e_rr)) {
			s_uccess = false;
			break;
		}

		j += bytes;
	}

	dst.ptrNonConst[j] = '\0';
	*result = CharString_createRefSized((C8*) dst.ptrNonConst, j, true);

clean:
	return s_uccess;
}

Bool CharString_formatVariadicFixed(Buffer dst, CharString *result, U64 *needed, Error *e_rr, const C8 *format, va_list args) {

	Bool s_uccess = true;

	if(result)
		*result = CharString_createNull();

	if(needed)
		*needed = 0;

	if(!format)
		retError(clean, Error_nullPointer(4, "CharString_formatVariadicFixed()::format is required"));

	//Every byte of dst is usable, but vsnprintf can't take a size past what its int result reports

	const U64 size = Buffer_length(dst) < INT_MAX ? Buffer_length(dst) : INT_MAX;
	C8 *out = (C8*) dst.ptrNonConst;

	if(size && Buffer_isConstRef(dst))
		retError(clean, Error_constData(0, 0, "CharString_formatVariadicFixed()::dst should be writable"));

	const int length = vsnprintf(size ? out : NULL, (size_t) size, format, args);

	if(length < 0) {

		if(size)
			out[0] = '\0';

		retError(clean, Error_stderr(0, "CharString_formatVariadicFixed()::format couldn't be formatted"));
	}

	if(needed)
		*needed = (U64) length;

	if(!size)
		goto clean;

	U64 written = (U64) length < size ? (U64) length : size - 1;

	//A cut inside a code point drops the whole code point: the lead byte says how many bytes it needed

	if((U64) length >= size) {

		U64 back = 0;

		while(back < 3 && back < written && ((U8) out[written - 1 - back] & 0xC0) == 0x80)
			++back;

		if(back < written) {

			const U8 lead = (U8) out[written - 1 - back];
			const U64 bytes = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;

			if(bytes > back + 1)
				written -= back + 1;
		}
	}

	out[written] = '\0';

	if(result)
		*result = CharString_createRefSized(out, written, true);

clean:
	return s_uccess;
}

Bool CharString_formatFixed(Buffer dst, CharString *result, U64 *needed, Error *e_rr, const C8 *format, ...) {

	va_list args;
	va_start(args, format);
	const Bool formatted = CharString_formatVariadicFixed(dst, result, needed, e_rr, format, args);
	va_end(args);

	return formatted;
}
