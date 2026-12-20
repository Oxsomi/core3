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

//types/base/buffer_base.c

#include "types/base/buffer_base.h"
#include "types/base/error.h"
#include "types/base/constants.h"
#include "types/base/unicode.h"

#include <string.h>

Bool Buffer_getBit(const Buffer buf, U64 offset, Bool *output, Error *e_rr) {

	Bool s_uccess = true;

	if(!output || !buf.ptr)
		retError(clean, Error_nullPointer(!buf.ptr ? 0 : 2, "Buffer_getBit()::output and buf are required"));

	if((offset >> 3) >= Buffer_length(buf))
		retError(clean, Error_outOfBounds(1, offset >> 3, Buffer_length(buf), "Buffer_getBit()::offset out of bounds"));

	*output = (buf.ptr[offset >> 3] >> (offset & 7)) & 1;

clean:
	return s_uccess;
}

Bool Buffer_setBit(const Buffer buf, U64 offset, Error *e_rr) {

	Bool s_uccess = true;

	if(!buf.ptr)
		retError(clean, Error_nullPointer(0, "Buffer_setBit()::buf is required"));

	if(Buffer_isConstRef(buf))
		retError(clean, Error_constData(0, 0, "Buffer_setBit()::buf should be writable"));

	if((offset >> 3) >= Buffer_length(buf))
		retError(clean, Error_outOfBounds(1, offset, Buffer_length(buf) << 3, "Buffer_setBit()::offset out of bounds"));

	buf.ptrNonConst[offset >> 3] |= 1 << (offset & 7);

clean:
	return s_uccess;
}

Bool Buffer_resetBit(Buffer buf, U64 offset, Error *e_rr) {

	Bool s_uccess = true;

	if(!buf.ptr)
		retError(clean, Error_nullPointer(0, "Buffer_resetBit()::buf is required"));

	if(Buffer_isConstRef(buf))
		retError(clean, Error_constData(0, 0, "Buffer_resetBit()::buf should be writable"));

	if((offset >> 3) >= Buffer_length(buf))
		retError(clean, Error_outOfBounds(1, offset, Buffer_length(buf) << 3, "Buffer_resetBit()::offset out of bounds"));

	buf.ptrNonConst[offset >> 3] &= ~(1 << (offset & 7));

clean:
	return s_uccess;
}

#define BitOp(x, dst, src, ...) {                                                                   \
																									\
	Bool s_uccess = true;                                                                           \
																									\
	if(!dst.ptr || !src.ptr)                                                                        \
		retError(clean, Error_nullPointer(!dst.ptr ? 0 : 1, "BitOp::dst and src are required"));    \
																									\
	if(Buffer_isConstRef(dst))                                                                      \
		retError(clean, Error_constData(0, 0, "BitOp::dst should be writable"));                    \
																									\
	U64 dstLen = Buffer_length(dst), srcLen = Buffer_length(src);                                   \
	U64 l = dstLen <= srcLen ? dstLen : srcLen;                                                     \
																									\
	if(!((U64)dst.ptr & 7) && !((U64)src.ptr & 7)) {                                                \
																									\
		for(U64 i = 0, j = l >> 3; i < j; ++i)                                                      \
			*((U64*)dst.ptrNonConst + i) x *((const U64*)src.ptr + i);                              \
																									\
		for (U64 i = l >> 3 << 3; i < l; ++i)                                                       \
			dst.ptrNonConst[i] x src.ptr[i];                                                        \
	}                                                                                               \
																									\
	else for(U64 i = 0; i < l; ++i)                                                                 \
		dst.ptrNonConst[i] x src.ptr[i];                                                            \
																									\
	__VA_ARGS__                                                                                     \
																									\
clean:                                                                                              \
	return s_uccess;                                                                                \
}

//TODO: Optimize this

Bool Buffer_bitwiseOr(const Buffer dst, const Buffer src, Error *e_rr)  BitOp(|=, dst, src, )
Bool Buffer_bitwiseXor(const Buffer dst, const Buffer src, Error *e_rr) BitOp(^=, dst, src, )
Bool Buffer_bitwiseNot(const Buffer dst, Error *e_rr) BitOp(=~, dst, dst, )
Bool Buffer_bitwiseAnd(const Buffer dst, const Buffer src, Error *e_rr) BitOp(
	&=, dst, src,
	if(dstLen > srcLen)
		gotoIfError3(clean, Buffer_unsetAllBits(Buffer_createRef(dst.ptrNonConst + srcLen, dstLen - srcLen), e_rr));
)

ECompareResult Buffer_cmp(const Buffer buf0, const Buffer buf1) {

	if (!buf0.ptr && !buf1.ptr)
		return ECompareResult_Eq;

	const U64 len0 = Buffer_length(buf0);
	const U64 len1 = Buffer_length(buf1);

	if(len0 != len1)
		return len0 < len1 ? ECompareResult_Lt : ECompareResult_Gt;

	int cmp = memcmp(buf0.ptr, buf1.ptr, len0);
	return cmp == 0 ? ECompareResult_Eq : (cmp < 0? ECompareResult_Lt : ECompareResult_Gt);
}

Bool Buffer_offset(Buffer *buf, U64 length, Error *e_rr) {

	Bool s_uccess = true;

	if (!length)
		goto clean;

	if(!buf || !buf->ptr)
		retError(clean, Error_nullPointer(0, "Buffer_offset()::buf and buf->ptr are required"));

	if(!Buffer_isRef(*buf))                                //Ensure we don't accidentally call this and leak memory
		retError(clean, Error_invalidOperation(0, "Buffer_offset() can only be called on a ref"));

	const U64 bufLen = Buffer_length(*buf);

	if(length > bufLen)
		retError(clean, Error_outOfBounds(1, length, bufLen, "Buffer_offset()::length is out of bounds"));

	buf->ptr += length;

	//Maintain constness

	Buffer_setLength(buf, bufLen - length);

	if(!bufLen)
		*buf = Buffer_createNull();

clean:
	return s_uccess;
}

void Buffer_copyBytesInternal(U8 *ptr, const void *v, U64 length) {
	Buffer_memcpy(Buffer_createRef(ptr, length), Buffer_createRefConst(v, length));
}

Bool Buffer_appendBuffer(Buffer *buf, const Buffer append, Error *e_rr) {

	Bool s_uccess = true;

	if(!buf)
		retError(clean, Error_nullPointer(0, "Buffer_appendBuffer()::buf is required"));

	if(!append.ptr)
		retError(clean, Error_nullPointer(1, "Buffer_appendBuffer()::append is required"));

	if(Buffer_isConstRef(*buf))                         //We need write access
		retError(clean, Error_constData(0, 0, "Buffer_appendBuffer()::buf should be writable"));

	U8 *ptr = buf->ptrNonConst;
	gotoIfError3(clean, Buffer_offset(buf, Buffer_length(append), e_rr));

	Buffer_copyBytesInternal(ptr, append.ptr, Buffer_length(append));

clean:
	return s_uccess;
}

Bool Buffer_consume(Buffer *buf, void *v, U64 length, Error *e_rr) {

	Bool s_uccess = true;

	if(!buf)
		retError(clean, Error_nullPointer(!buf ? 0 : 1, "Buffer_consume()::buf is required"));

	const void *ptr = buf ? buf->ptr : NULL;
	gotoIfError3(clean, Buffer_offset(buf, length, e_rr));

	if(v)
		Buffer_copyBytesInternal(v, ptr, length);

clean:
	return s_uccess;
}

Bool Buffer_setBitRange(const Buffer dst, U64 dstOff, U64 bits, Error *e_rr) {

	Bool s_uccess = true;

	if(!dst.ptr)
		retError(clean, Error_nullPointer(0, "Buffer_setBitRange()::dst is required"));

	if(Buffer_isConstRef(dst))
		retError(clean, Error_constData(0, 0, "Buffer_setBitRange()::dst should be writable"));

	if(!bits)
		retError(clean, Error_invalidParameter(2, 0, "Buffer_setBitRange()::bits should be non zero"));

	const U64 bitCount = Buffer_length(dst) << 3;

	if(dstOff > bitCount || bits > bitCount - dstOff)
		retError(clean, Error_outOfBounds(
			1, dstOff, bitCount, "Buffer_setBitRange()::dstOff or bits out of bounds"
		));

	//Split into: leading partial byte, whole bytes in the middle, trailing partial byte.
	//firstFull is the first byte entirely inside the range, lastFull one past the last such byte.
	//When the range doesn't span a byte boundary at all there is no middle, and the two partial writes
	// would overlap, so that case is handled on its own.

	const U64 end = dstOff + bits;
	const U64 firstFull = (dstOff + 7) >> 3;
	const U64 lastFull = end >> 3;

	if (firstFull > lastFull)
		dst.ptrNonConst[dstOff >> 3] |= (U8) (((1U << bits) - 1) << (dstOff & 7));

	else {

		if(dstOff & 7)
			dst.ptrNonConst[dstOff >> 3] |= (U8) (0xFF << (dstOff & 7));

		if(lastFull > firstFull)
			memset(dst.ptrNonConst + firstFull, 0xFF, lastFull - firstFull);

		//The trailing bits start at bit 0 of lastFull, so this mask isn't shifted

		if(end & 7)
			dst.ptrNonConst[lastFull] |= (U8) ((1U << (end & 7)) - 1);
	}

clean:
	return s_uccess;
}

Bool Buffer_unsetBitRange(const Buffer dst, U64 dstOff, U64 bits, Error *e_rr) {

	Bool s_uccess = true;

	if(!dst.ptr)
		retError(clean, Error_nullPointer(0, "Buffer_unsetBitRange()::dst is required"));

	if(Buffer_isConstRef(dst))
		retError(clean, Error_constData(0, 0, "Buffer_unsetBitRange()::dst should be writable"));

	if(!bits)
		retError(clean, Error_invalidParameter(2, 0, "Buffer_unsetBitRange()::bits should be non zero"));

	const U64 bitCount = Buffer_length(dst) << 3;

	if(dstOff > bitCount || bits > bitCount - dstOff)
		retError(clean, Error_outOfBounds(
			1, dstOff, bitCount, "Buffer_unsetBitRange()::dstOff or bits out of bounds"
		));

	//Same split as Buffer_setBitRange, see the comment there

	const U64 end = dstOff + bits;
	const U64 firstFull = (dstOff + 7) >> 3;
	const U64 lastFull = end >> 3;

	if (firstFull > lastFull)
		dst.ptrNonConst[dstOff >> 3] &=~ (U8) (((1U << bits) - 1) << (dstOff & 7));

	else {

		if(dstOff & 7)
			dst.ptrNonConst[dstOff >> 3] &=~ (U8) (0xFF << (dstOff & 7));

		if(lastFull > firstFull)
			memset(dst.ptrNonConst + firstFull, 0x00, lastFull - firstFull);

		if(end & 7)
			dst.ptrNonConst[lastFull] &=~ (U8) ((1U << (end & 7)) - 1);
	}

clean:
	return s_uccess;
}

static void *(*volatile memset_secure)(void *, int, size_t) = memset;

void Buffer_clearAllSecure(Buffer buf) {
	if(buf.ptr && !Buffer_isConstRef(buf))
		memset_secure(buf.ptrNonConst, 0, Buffer_length(buf));
}

//UTF-8
//https://en.wikipedia.org/wiki/UTF-8

Bool Buffer_readAsUTF8(Buffer buf, U64 i, UnicodeCodePointInfo *codepoint, Error *e_rr) {

	Bool s_uccess = true;

	if(!codepoint)
		retError(clean, Error_nullPointer(3, "Buffer_readAsUTF8()::codepoint is required"));

	if(i >= Buffer_length(buf))
		retError(clean, Error_outOfBounds(0, i, Buffer_length(buf), "Buffer_readAsUTF8() out of bounds"));

	const C8 lead = (C8) buf.ptr[i];
	const U64 left = Buffer_length(buf) - i;

	if((U8) lead < 0x80 && !C8_isValidAscii(lead))
		retError(clean, Error_invalidParameter(0, 0, "Buffer_readAsUTF8()::buf[i] didn't contain valid ascii"));

	UnicodeCodePoint c = 0;
	const U8 bytes = UnicodeCodePoint_fromUTF8((const C8*) buf.ptr + i, left, &c);

	//A sequence the buffer cuts off is out of bounds, whatever its bytes say

	if(!bytes && UnicodeCodePoint_leadLengthUTF8(lead) > left)
		retError(clean, Error_outOfBounds(1, i, Buffer_length(buf), "Buffer_readAsUTF8()::buf UTF8 ended unexpectedly"));

	if(!bytes)
		retError(clean, Error_invalidParameter(0, 1, "Buffer_readAsUTF8()::buf[i] didn't start valid UTF8"));

	*codepoint = (UnicodeCodePointInfo) { .chars = bytes, .bytes = bytes, .index = c };

clean:
	return s_uccess;
}

Bool Buffer_writeAsUTF8(const Buffer buf, U64 i, UnicodeCodePoint codepoint, U8 *bytes, Error *e_rr) {

	Bool s_uccess = true;

	if(Buffer_isConstRef(buf))
		retError(clean, Error_constData(0, 0, "Buffer_writeAsUTF8()::buf should be writable"));

	if(codepoint >= 0xD800 && codepoint <= 0xDFFF)
		retError(clean, Error_invalidParameter(2, 0, "Buffer_writeAsUTF8()::codepoint is a surrogate"));

	if(codepoint > 0x10FFFF)
		retError(clean, Error_invalidParameter(2, 0, "Buffer_writeAsUTF8()::codepoint out of bounds (>0x10FFFF)"));

	const U8 length = UnicodeCodePoint_lengthUTF8(codepoint);

	if(i > Buffer_length(buf) || Buffer_length(buf) - i < length)
		retError(clean, Error_outOfBounds(0, i + length, Buffer_length(buf), "Buffer_writeAsUTF8()::i out of bounds"));

	UnicodeCodePoint_toUTF8(codepoint, (C8*) buf.ptrNonConst + i, length);

	if(bytes)
		*bytes = length;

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

	//1 U16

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

	//2 U16s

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

Bool Buffer_convertUTF8ToUTF16(const Buffer src, const Buffer dst, U64 *dstBytes, Error *e_rr) {

	Bool s_uccess = true;

	if(!dstBytes)
		retError(clean, Error_nullPointer(2, "Buffer_convertUTF8ToUTF16()::dstBytes is required"));

	UnicodeCodePointInfo info = (UnicodeCodePointInfo) { 0 };
	U64 i = 0, j = 0;
	U8 written = 0;

	while(i < Buffer_length(src)) {
		gotoIfError3(clean, Buffer_readAsUTF8(src, i, &info, e_rr));
		i += info.bytes;
		gotoIfError3(clean, Buffer_writeAsUTF16(dst, j, info.index, &written, e_rr));
		j += written;
	}

	*dstBytes = j;

clean:
	return s_uccess;
}

Bool Buffer_convertUTF16ToUTF8(const Buffer src, const Buffer dst, U64 *dstBytes, Error *e_rr) {

	Bool s_uccess = true;

	if(!dstBytes)
		retError(clean, Error_nullPointer(2, "Buffer_convertUTF16ToUTF8()::dstBytes is required"));

	UnicodeCodePointInfo info = (UnicodeCodePointInfo) { 0 };
	U64 i = 0, j = 0;
	U8 written = 0;

	while(i < Buffer_length(src)) {
		gotoIfError3(clean, Buffer_readAsUTF16(src, i, &info, e_rr));
		i += info.bytes;
		gotoIfError3(clean, Buffer_writeAsUTF8(dst, j, info.index, &written, e_rr));
		j += written;
	}

	*dstBytes = j;

clean:
	return s_uccess;
}

//Detect unicode

Bool Buffer_isUnicode(const Buffer buf, F32 threshold, Bool isUTF16) {

	if (!Buffer_length(buf))
		return true;

	threshold = 1 - threshold;

	U64 i = 0;
	F64 counter = 0;
	const F64 invLen = 1.0 / (F64) Buffer_length(buf);
	const U64 minWidth = isUTF16 ? 2 : 1;

	if(Buffer_length(buf) & (minWidth - 1))
		return false;

	while (i + minWidth <= Buffer_length(buf)) {

		UnicodeCodePointInfo info = (UnicodeCodePointInfo) { 0 };

		if (
			(!isUTF16 && !Buffer_readAsUTF8(buf, i, &info, NULL)) ||
			(isUTF16 && !Buffer_readAsUTF16(buf, i, &info, NULL))
		) {
			counter += invLen;

			if(counter >= threshold)
				return false;

			i += minWidth;
			continue;
		}

		i += info.bytes;
	}

	return !!i;
}
