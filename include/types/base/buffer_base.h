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

//types/base/buffer_base.h

#pragma once
#include "types/base/platform_types.h"
#include "types/base/error.h"
#include "types/base/constants.h"
#include "types/base/c8.h"
#include "types/base/algorithm.h"
#include "types/base/unicode.h"

//The copies and fills below: gcc and clang take their builtins, which need no header, and MSVC what vcruntime_string.h
// declares, the part of string.h they live in, as atomic.h takes intrin0.h over intrin.h.

#if _COMPILER == COMPILER_MSVC
	#include <vcruntime_string.h>
#endif

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Buffer {

	union {
		const U8 *ptr;
		U8 *ptrNonConst;        //Requires !Buffer_isConstRef(buf)
	};

	U64 lengthAndRefBits;        //refBits: [ b63 isRef, b62 isConst, b61 isAligned ]. Length should be max 48 bits

} Buffer;

//Buffer (more functions in types/container/buffer.h)

static inline U64 Buffer_length(const Buffer buf) {
	return buf.lengthAndRefBits << 3 >> 3;
}

static inline Bool Buffer_isRef(const Buffer buf) {
	return (buf.lengthAndRefBits >> 62) & 3;
}

static inline Bool Buffer_isConstRef(const Buffer buf) {
	return ((buf.lengthAndRefBits >> 62) & 3) == 3;
}

//Allocated through Buffer_createUninitializedBytesAligned or its zeroed twin, which over-allocate and store the
// distance back to the real base in the byte before ptr.
//Buffer_free reads this so callers never have to remember which creator they used.

static inline Bool Buffer_isAligned(const Buffer buf) {
	return (buf.lengthAndRefBits >> 61) & 1;
}

//Only the aligned creators in buffer.c should call this, it is here so every use of the bit sits in one file.

static inline void Buffer_markAligned(Buffer *buf) {

	if(buf)
		buf->lengthAndRefBits |= (U64) 1 << 61;
}

//Replaces the length while leaving the ref, const and aligned bits alone.
//Anything narrowing a buffer in place wants this rather than touching lengthAndRefBits,
// which is easy to write in a way that silently drops whichever flag was added most recently.

static inline void Buffer_setLength(Buffer *buf, U64 length) {

	if(!buf || length >> 48)
		return;

	buf->lengthAndRefBits = length | (buf->lengthAndRefBits >> 61 << 61);
}

static inline Buffer Buffer_createNull() {
	Buffer buf = { { 0 } };
	return buf;
}

//The Buffer takes ownership of ptr: Buffer_free releases it.
//The creators below give a null Buffer for a null ptr, a zero length or a length over 48 bits.
static inline Buffer Buffer_createManagedPtr(void *ptr, U64 length) {

	if (length >> 48 || !ptr || !length)
		return Buffer_createNull();

	Buffer buf;
	buf.ptrNonConst = (U8*) ptr;
	buf.lengthAndRefBits = length;
	return buf;
}

//These should never be Buffer_free-d because Buffer doesn't know if it's allocated

static inline Buffer Buffer_createRef(void *v, U64 length) {

	if (!length || !v)
		return Buffer_createNull();

	if (length >> 48)
		return Buffer_createNull();

	Buffer buf;
	buf.ptrNonConst = (U8*) v;
	buf.lengthAndRefBits = length | ((U64) 1 << 63);
	return buf;
}

static inline Buffer Buffer_createRefConst(const void *v, U64 length) {

	if (!length || !v)
		return Buffer_createNull();

	if (length >> 48)
		return Buffer_createNull();

	Buffer buf;
	buf.ptr = (const U8*) v;
	buf.lengthAndRefBits = length | ((U64) 3 << 62);
	return buf;
}

//A range with no memory behind it, for bookkeeping that tracks offsets into something it never touches.
//AllocationBuffer uses it for virtual allocations, where the suballocator hands out addresses in a heap that
// lives somewhere else entirely, so there is nothing to point at and nothing to free.

static inline Buffer Buffer_createVirtualRefConst(U64 length) {

	if (!length || length >> 48)
		return Buffer_createNull();

	Buffer buf = { { 0 } };
	buf.lengthAndRefBits = length | ((U64) 3 << 62);
	return buf;
}

//Copies and fills

//Inline, so a copy or fill of a size the compiler can see becomes a few moves instead of a call.
//Link time optimization only removes the call within one link.
//The copies take the shorter of the two lengths. A null dst or src copies nothing and succeeds, a const dst fails.

static inline Bool Buffer_memcpy(const Buffer dst, const Buffer src) {        //Copies bytes from two separate ranges

	if(!dst.ptr || !src.ptr)
		return true;

	if(Buffer_isConstRef(dst))
		return false;

	const U64 dstLen = Buffer_length(dst), srcLen = Buffer_length(src);

	#if _COMPILER == COMPILER_MSVC
		memcpy(dst.ptrNonConst, src.ptr, srcLen <= dstLen ? srcLen : dstLen);
	#else
		__builtin_memcpy(dst.ptrNonConst, src.ptr, srcLen <= dstLen ? srcLen : dstLen);
	#endif

	return true;
}

static inline Bool Buffer_memmove(const Buffer dst, const Buffer src) {       //Copies bytes from two overlapping ranges

	if(!dst.ptr || !src.ptr)
		return true;

	if(Buffer_isConstRef(dst))
		return false;

	const U64 dstLen = Buffer_length(dst), srcLen = Buffer_length(src);

	#if _COMPILER == COMPILER_MSVC
		memmove(dst.ptrNonConst, src.ptr, srcLen <= dstLen ? srcLen : dstLen);
	#else
		__builtin_memmove(dst.ptrNonConst, src.ptr, srcLen <= dstLen ? srcLen : dstLen);
	#endif

	return true;
}

//Fails for a null or const-ref buffer.
static inline Bool Buffer_setAllToU8(const Buffer buf, U8 b8, Error *e_rr) {

	if(!buf.ptr || Buffer_isConstRef(buf)) {

		if(e_rr)
			*e_rr = !buf.ptr ? Error_nullPointer(0, "Buffer_setAllToU8()::buf is required") :
				Error_constData(0, 0, "Buffer_setAllToU8()::buf should be writable");

		return false;
	}

	#if _COMPILER == COMPILER_MSVC
		memset(buf.ptrNonConst, b8, Buffer_length(buf));
	#else
		__builtin_memset(buf.ptrNonConst, b8, Buffer_length(buf));
	#endif

	return true;
}

//Does nothing for a null or const-ref buffer.
void Buffer_clearAllSecure(Buffer buf);                            //Clear all without allowing optimization (sensitive data)

static inline Bool Buffer_setAllBits(const Buffer dst, Error *e_rr) {
	return Buffer_setAllToU8(dst, U8_MAX, e_rr);
}

static inline Bool Buffer_unsetAllBits(const Buffer dst, Error *e_rr) {
	return Buffer_setAllToU8(dst, 0, e_rr);
}

static inline Bool Buffer_setAllBitsTo(const Buffer buf, Bool isOn, Error *e_rr) {
	return isOn ? Buffer_setAllBits(buf, e_rr) : Buffer_unsetAllBits(buf, e_rr);
}

//Bit manipulation

//The bit offset is into the buffer, least significant bit first within each byte.
Bool Buffer_getBit(const Buffer buf, U64 offset, Bool *output, Error *e_rr);
Bool Buffer_setBit(Buffer buf, U64 offset, Error *e_rr);
Bool Buffer_resetBit(Buffer buf, U64 offset, Error *e_rr);

static inline Bool Buffer_setBitTo(const Buffer buf, U64 offset, Bool value, Error *e_rr) {
	return !value ? Buffer_resetBit(buf, offset, e_rr) : Buffer_setBit(buf, offset, e_rr);
}

//Only the shorter of the two lengths is touched.
Bool Buffer_bitwiseOr(const Buffer dst, Buffer src, Error *e_rr);

//Bits past src's end are cleared when dst is longer.
Bool Buffer_bitwiseAnd(const Buffer dst, const Buffer src, Error *e_rr);
Bool Buffer_bitwiseXor(const Buffer dst, const Buffer src, Error *e_rr);
Bool Buffer_bitwiseNot(const Buffer dst, Error *e_rr);

Bool Buffer_setBitRange(const Buffer dst, U64 dstOff, U64 bits, Error *e_rr);
Bool Buffer_unsetBitRange(const Buffer dst, U64 dstOff, U64 bits, Error *e_rr);

//Comparison

//Two null buffers compare equal; a shorter buffer is less and equal lengths compare byte for byte.
ECompareResult Buffer_cmp(const Buffer buf0, const Buffer buf1);
static inline Bool Buffer_eq(const Buffer buf0, const Buffer buf1) { return Buffer_cmp(buf0, buf1) == ECompareResult_Eq; }
static inline Bool Buffer_neq(const Buffer buf0, const Buffer buf1) { return !Buffer_eq(buf0, buf1); }

//Use this instead of simply copying the Buffer to a new location
//A copy like this is only fine if the other doesn't get freed.
//In all other cases, createRefFromBuffer should be called on the one that shouldn't be freeing.
//If it needs to be refcounted, RefPtr should be used.
static inline Buffer Buffer_createRefFromBuffer(const Buffer buf, Bool isConst) {

	Buffer copy = { { 0 } };

	if (!buf.ptr || (!isConst && Buffer_isConstRef(buf)))
		return copy;

	//The aligned bit is cleared rather than inherited: it says "this pointer is the interior of a bigger
	// allocation that I own", and a reference owns nothing.
	//Buffer_free bails on refs before it ever looks, so this is about the flag meaning one thing rather than
	// about preventing a free.

	copy = buf;
	copy.lengthAndRefBits &= ~((U64) 1 << 61);
	copy.lengthAndRefBits |= ((U64) 1 << 63) | ((U64) isConst << 62);
	return copy;
}

//Buffer_offset, Buffer_appendBuffer, Buffer_append and Buffer_consume treat a ref Buffer as a cursor and fail on an owned
// buffer, past the window's end, and append on a const buffer. A zero length succeeds for offset and consume, fails for append.
Bool Buffer_offset(Buffer *buf, U64 length, Error *e_rr);
Bool Buffer_appendBuffer(Buffer *buf, const Buffer append, Error *e_rr);

static inline Bool Buffer_append(Buffer *buf, const void *v, U64 length, Error *e_rr) {
	return Buffer_appendBuffer(buf, Buffer_createRefConst(v, length), e_rr);
}

Bool Buffer_consume(Buffer *buf, void *v, U64 length, Error *e_rr);

//The Buffer_read functions return the value at byte offset off and leave buf alone, giving 0 with *success false on failure.
//The Buffer_write functions write v there, fail on a const buffer or when the value doesn't fit, and use raw host-endian bytes.
#define BUFFER_OP_IMPL(T)                                                                   \
																							\
static inline Bool Buffer_append##T(Buffer *buf, T v, Error *e_rr) {                        \
	return Buffer_append(buf, &v, sizeof(v), e_rr);                                         \
}                                                                                           \
																							\
static inline Bool Buffer_consume##T(Buffer *buf, T *v, Error *e_rr) {                      \
	return Buffer_consume(buf, v, sizeof(*v), e_rr);                                        \
}                                                                                           \
																							\
static inline T Buffer_read##T(Buffer buf, U64 off, Bool *success, Error *e_rr) {           \
																							\
	buf = Buffer_createRefFromBuffer(buf, true);                                            \
	T v = { 0 };                                                                            \
	if(!Buffer_offset(&buf, off, e_rr)) { if(success) *success = false; return v; }         \
																							\
	Bool ok = Buffer_consume##T(&buf, &v, e_rr);                                            \
	if(success) *success = ok;                                                              \
	return v;                                                                               \
}                                                                                           \
																							\
static inline Bool Buffer_write##T(Buffer buf, U64 off, T v, Error *e_rr) {                 \
	buf = Buffer_createRefFromBuffer(buf, false);                                           \
	if(!Buffer_offset(&buf, off, e_rr)) return false;                                       \
	return Buffer_append##T(&buf, v, e_rr);                                                 \
}

BUFFER_OP_IMPL(U64);
BUFFER_OP_IMPL(U32);
BUFFER_OP_IMPL(U16);
BUFFER_OP_IMPL(U8);

BUFFER_OP_IMPL(I64);
BUFFER_OP_IMPL(I32);
BUFFER_OP_IMPL(I16);
BUFFER_OP_IMPL(I8);

BUFFER_OP_IMPL(F64);
BUFFER_OP_IMPL(F32);

//An empty buffer gives false; otherwise every byte must be valid ASCII.
static inline Bool Buffer_isAscii(const Buffer buf) {

	for (U64 i = 0; i < Buffer_length(buf); ++i)
		if (!C8_isValidAscii((C8) buf.ptr[i]))
			return false;

	return !!Buffer_length(buf);
}

//UTF-8 helpers

typedef struct UnicodeCodePointInfo {
	U8 chars, bytes, padding[2];
	UnicodeCodePoint index;
} UnicodeCodePointInfo;

Bool Buffer_readAsUTF8(const Buffer buf, U64 i, UnicodeCodePointInfo *codepoint, Error *e_rr);
Bool Buffer_writeAsUTF8(const Buffer buf, U64 i, UnicodeCodePoint codepoint, U8 *bytes, Error *e_rr);
Bool Buffer_readAsUTF16(const Buffer buf, U64 i, UnicodeCodePointInfo *codepoint, Error *e_rr);
Bool Buffer_writeAsUTF16(const Buffer buf, U64 i, UnicodeCodePoint codepoint, U8 *bytes, Error *e_rr);

//If the threshold (%) is met, it is identified as (mostly) unicode.
//If isUTF16 is set, it will try to find 2-byte width encoding (UTF16),
//otherwise it uses 1-byte width (UTF8).
//Both UTF16 and UTF8 can be variable length per codepoint.

Bool Buffer_isUnicode(const Buffer buf, F32 threshold, Bool isUTF16);

static inline Bool Buffer_isUTF8(const Buffer buf, F32 threshold) { return Buffer_isUnicode(buf, threshold, false); }
static inline Bool Buffer_isUTF16(const Buffer buf, F32 threshold) { return Buffer_isUnicode(buf, threshold, true); }

//Converts all of src (UTF-8) into dst as UTF-16 code units and sets *dstBytes to the bytes written.
//No terminator is written, and *dstBytes is only set on success.
//Refuses an invalid code point, as Buffer_readAsUTF8 does, and a dst too small for all of src.
Bool Buffer_convertUTF8ToUTF16(const Buffer src, const Buffer dst, U64 *dstBytes, Error *e_rr);

//The same from UTF-16 (src length in bytes, even) to UTF-8.
Bool Buffer_convertUTF16ToUTF8(const Buffer src, const Buffer dst, U64 *dstBytes, Error *e_rr);

//Every byte is zero when the first is and each byte equals the one after it, which is one memcmp at libc's own speed.
//An empty buffer holds no non-zero byte, so it counts as zero.
static inline Bool Buffer_isZero(const Buffer buf) {

	const U64 len = Buffer_length(buf);

	return !len || (!buf.ptr[0] && Buffer_eq(
		Buffer_createRefConst(buf.ptr, len - 1), Buffer_createRefConst(buf.ptr + 1, len - 1)
	));
}

typedef struct BitRef {
	U8 *ptr;
	U8 off, isConst, padding[6];
} BitRef;

//The bit offset is within the byte at ptr.
//A null ptr makes get give false; isConst additionally blocks set and reset, which also no-op on a null ptr.
static inline Bool BitRef_get(const BitRef b) { return b.ptr && (*b.ptr >> b.off) & 1; }
static inline void BitRef_set(const BitRef b) { if (b.ptr && !b.isConst) *b.ptr |= 1 << b.off; }
static inline void BitRef_reset(const BitRef b) { if (b.ptr && !b.isConst) *b.ptr &= ~(1 << b.off); }

static inline void BitRef_setTo(const BitRef b, Bool v) {
	if (v) BitRef_set(b);
	else BitRef_reset(b);
}

#ifdef __cplusplus
	}
#endif
