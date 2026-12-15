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

//types/base/test/test_types_base_buffer_base_append.cpp
//Also covers setLength, createVirtualRefConst, markAligned, createRefFromBuffer, CharString_createRefAutoConst, Buffer_offset.

#include "types/container/buffer.hpp"
#include "types/container/string.hpp"

//The C test framework is declared inside oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_bufferBaseAppend(Test *test) {

	Test_setModule(test, "Buffer append");

	//Buffer_appendBuffer treats the destination as a cursor ref: ptr is the write position and length is the
	// remaining capacity. Appending lands at ptr, advances it and shrinks the remaining length.

	U8 dst[16] = { 0 };
	U8 src1[4] = { 1, 2, 3, 4 };
	U8 src2[2] = { 5, 6 };
	const U8 firstExpected[16] = { 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	const U8 secondExpected[16] = { 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

	Buffer dstRef = Buffer_createRef(dst, sizeof(dst));
	Buffer append1 = Buffer_createRefConst(src1, sizeof(src1));
	Buffer append2 = Buffer_createRefConst(src2, sizeof(src2));
	Error err = Error_none();

	Test_assert(test, "Buffer_appendBuffer (first append)", Buffer_appendBuffer(&dstRef, append1, &err));
	Test_assert(
		test, "Buffer_appendBuffer (first bytes)", Buffer_eq(
			Buffer_createRefConst(dst, sizeof(dst)), Buffer_createRefConst(firstExpected, sizeof(firstExpected))
		)
	);

	Test_assert(test, "Buffer_appendBuffer (cursor advanced)", dstRef.ptr == dst + 4);
	Test_assert(test, "Buffer_appendBuffer (remaining shrunk)", Buffer_length(dstRef) == 12);

	Test_assert(test, "Buffer_appendBuffer (second append)", Buffer_appendBuffer(&dstRef, append2, &err));
	Test_assert(
		test, "Buffer_appendBuffer (second bytes)", Buffer_eq(
			Buffer_createRefConst(dst, sizeof(dst)), Buffer_createRefConst(secondExpected, sizeof(secondExpected))
		)
	);

	Test_assert(test, "Buffer_appendBuffer (cursor after second)", dstRef.ptr == dst + 6);
	Test_assert(test, "Buffer_appendBuffer (remaining after second)", Buffer_length(dstRef) == 10);

	U8 big[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };

	Buffer append8 = Buffer_createRefConst(big, 8);

	//Appending exactly the remaining bytes succeeds: the bytes land and the remaining count drops to 0.
	//One byte more is OutOfBounds and writes nothing. The success also runs with e_rr NULL.

	U8 fitDst[8] = { 0 };
	U8 fitDstNull[8] = { 0 };
	U8 fitDstOver[8] = { 0 };
	Buffer fitRef = Buffer_createRef(fitDst, sizeof(fitDst));
	Buffer fitRefNull = Buffer_createRef(fitDstNull, sizeof(fitDstNull));
	Buffer fitRefOver = Buffer_createRef(fitDstOver, sizeof(fitDstOver));
	Buffer append9 = Buffer_createRefConst(big, 9);
	const U8 fitExpected[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	const U8 fitDstOverZero[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (exact fit)", Buffer_appendBuffer(&fitRef, append8, &err));
	Test_assert(
		test, "Buffer_appendBuffer (exact fit bytes)", Buffer_eq(
			Buffer_createRefConst(fitDst, sizeof(fitDst)), Buffer_createRefConst(fitExpected, sizeof(fitExpected))
		)
	);

	Test_assert(
		test, "Buffer_appendBuffer (exact fit remaining)", !Buffer_length(fitRef) &&
			fitRef.ptr == fitDst + sizeof(fitDst)
	);

	Test_assert(test, "Buffer_appendBuffer (exact fit NULL e_rr)", Buffer_appendBuffer(&fitRefNull, append8, NULL));
	Test_assert(
		test, "Buffer_appendBuffer (exact fit NULL bytes)", Buffer_eq(
			Buffer_createRefConst(fitDstNull, sizeof(fitDstNull)), Buffer_createRefConst(fitExpected, sizeof(fitExpected))
		)
	);

	Test_assert(
		test, "Buffer_appendBuffer (exact fit NULL remaining)", !Buffer_length(fitRefNull) &&
			fitRefNull.ptr == fitDstNull + sizeof(fitDstNull)
	);

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (remaining + 1)", !Buffer_appendBuffer(&fitRefOver, append9, &err));
	Test_assert(
		test, "Buffer_appendBuffer (remaining + 1 error)", err.genericError == EGenericError_OutOfBounds &&
			err.paramId == 1 && err.errorSubId == 0 && err.paramValue0 == 9 && err.paramValue1 == 8
	);

	Test_assert(
		test, "Buffer_appendBuffer (remaining + 1 no write)", Buffer_eq(
			Buffer_createRefConst(fitDstOver, sizeof(fitDstOver)), Buffer_createRefConst(fitDstOverZero, sizeof(fitDstOverZero))
		)
	);

	Test_assert(
		test, "Buffer_appendBuffer (remaining + 1 length)", Buffer_length(fitRefOver) == 8 &&
			fitRefOver.ptr == fitDstOver
	);

	Test_assert(test, "Buffer_appendBuffer (remaining + 1 NULL e_rr)", !Buffer_appendBuffer(&fitRefOver, append9, NULL));

	//A const ref destination is rejected before any write.

	const U8 cDst[8] = { 0 };
	Buffer constRef = Buffer_createRefConst(cDst, sizeof(cDst));

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (const dst)", !Buffer_appendBuffer(&constRef, append1, &err));
	Test_assert(
		test, "Buffer_appendBuffer (const dst error)", err.genericError == EGenericError_ConstData &&
			err.paramId == 0 && err.errorSubId == 0
	);

	Test_assert(test, "Buffer_appendBuffer (const dst NULL e_rr)", !Buffer_appendBuffer(&constRef, append1, NULL));

	//An owned (non-ref) buffer is rejected by Buffer_offset, which needs a ref to move the cursor.

	U8 rawDst[8] = { 0 };
	Buffer rawBuf = Buffer_createManagedPtr(rawDst, sizeof(rawDst));

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (owned dst)", !Buffer_appendBuffer(&rawBuf, append1, &err));
	Test_assert(
		test, "Buffer_appendBuffer (owned dst error)", err.genericError == EGenericError_InvalidOperation &&
			err.paramId == 0 && err.errorSubId == 0
	);

	Test_assert(test, "Buffer_appendBuffer (owned dst NULL e_rr)", !Buffer_appendBuffer(&rawBuf, append1, NULL));

	//A null append is rejected with a NullPointer error.

	Buffer nullAppend = Buffer_createNull();

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (null append)", !Buffer_appendBuffer(&dstRef, nullAppend, &err));
	Test_assert(
		test, "Buffer_appendBuffer (null append error)", err.genericError == EGenericError_NullPointer &&
			err.paramId == 1 && err.errorSubId == 0
	);

	Test_assert(test, "Buffer_appendBuffer (null append NULL e_rr)", !Buffer_appendBuffer(&dstRef, nullAppend, NULL));

	//A null destination buffer is refused with NullPointer before any write: appendBuffer hands the bounds
	// work to Buffer_offset, which checks the ptr. The NULL buf pointer row lives in the main buffer test.

	Buffer nullDst = Buffer_createNull();

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (null dst)", !Buffer_appendBuffer(&nullDst, append1, &err));
	Test_assert(
		test, "Buffer_appendBuffer (null dst error)", err.genericError == EGenericError_NullPointer &&
			err.paramId == 0 && err.errorSubId == 0
	);

	Test_assert(test, "Buffer_appendBuffer (null dst NULL e_rr)", !Buffer_appendBuffer(&nullDst, append1, NULL));

	//A disjoint adjacent source inside the same allocation is an ordinary copy: bytes land at the cursor and
	// the source after it stays untouched; touching ranges are defined, overlapping ones are not.

	U8 adjDst[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	Buffer adjRef = Buffer_createRef(adjDst, sizeof(adjDst));
	Buffer adjAppend = Buffer_createRefConst(adjDst + 8, 8);
	const U8 adjExpected[8] = { 9, 10, 11, 12, 13, 14, 15, 16 };

	err = Error_none();
	Test_assert(test, "Buffer_appendBuffer (adjacent source)", Buffer_appendBuffer(&adjRef, adjAppend, &err));
	Test_assert(
		test, "Buffer_appendBuffer (adjacent copied)", Buffer_eq(
			Buffer_createRefConst(adjDst, 8), Buffer_createRefConst(adjExpected, sizeof(adjExpected))
		)
	);

	Test_assert(
		test, "Buffer_appendBuffer (adjacent source kept)", Buffer_eq(
			Buffer_createRefConst(adjDst + 8, 8), Buffer_createRefConst(adjExpected, sizeof(adjExpected))
		)
	);

	Test_assert(test, "Buffer_appendBuffer (adjacent cursor)", adjRef.ptr == adjDst + 8);
	Test_assert(test, "Buffer_appendBuffer (adjacent remaining)", Buffer_length(adjRef) == 8);

	Test_setModule(test, "Buffer base helpers");

	//Buffer_offset directly: the cursor moves and the remaining count shrinks, and a move past the end is
	// rejected with OutOfBounds and leaves both alone. appendBuffer runs its bounds check through this call.

	U8 offDst[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	Buffer offRef = Buffer_createRef(offDst, sizeof(offDst));

	err = Error_none();
	Test_assert(test, "Buffer_offset (move)", Buffer_offset(&offRef, 3, &err));
	Test_assert(test, "Buffer_offset (move cursor)", offRef.ptr == offDst + 3 && Buffer_length(offRef) == 5);

	err = Error_none();
	Test_assert(test, "Buffer_offset (past end)", !Buffer_offset(&offRef, 6, &err));
	Test_assert(
		test, "Buffer_offset (past end error)", err.genericError == EGenericError_OutOfBounds &&
			err.paramId == 1 && err.errorSubId == 0 && err.paramValue0 == 6 && err.paramValue1 == 5
	);

	Test_assert(test, "Buffer_offset (past end cursor)", offRef.ptr == offDst + 3 && Buffer_length(offRef) == 5);

	//Buffer_setLength replaces the length while leaving the ref, const and aligned bits alone.
	//Lengths at or above 2^48 are ignored.

	U8 setDst[16] = { 0 };
	const U8 setSrc[8] = { 0 };

	Buffer setRef = Buffer_createRef(setDst, sizeof(setDst));
	Buffer setConst = Buffer_createRefConst(setSrc, sizeof(setSrc));

	Buffer_setLength(&setRef, 10);
	Test_assert(test, "Buffer_setLength", Buffer_length(setRef) == 10);
	Test_assert(test, "Buffer_setLength (ref kept)", Buffer_isRef(setRef));
	Test_assert(test, "Buffer_setLength (ptr kept)", setRef.ptr == setDst);

	Buffer_setLength(&setRef, (U64) 1 << 48);
	Test_assert(test, "Buffer_setLength (>= 2^48 ignored)", Buffer_length(setRef) == 10);

	Buffer_setLength(&setConst, 4);
	Test_assert(test, "Buffer_setLength (const kept)", Buffer_length(setConst) == 4 && Buffer_isConstRef(setConst));

	//Buffer_createVirtualRefConst creates a const ref with no memory behind it.

	Buffer virt8 = Buffer_createVirtualRefConst(8);
	Test_assert(test, "Buffer_createVirtualRefConst", !virt8.ptr && Buffer_length(virt8) == 8);
	Test_assert(test, "Buffer_createVirtualRefConst (const ref)", Buffer_isConstRef(virt8));

	Buffer virt0 = Buffer_createVirtualRefConst(0);
	Test_assert(test, "Buffer_createVirtualRefConst (zero)", !virt0.ptr && !Buffer_length(virt0));
	Test_assert(test, "Buffer_createVirtualRefConst (zero not a ref)", !Buffer_isRef(virt0));

	Buffer virtBig = Buffer_createVirtualRefConst((U64) 1 << 48);
	Test_assert(test, "Buffer_createVirtualRefConst (>= 2^48)", !virtBig.ptr && !Buffer_length(virtBig));
	Test_assert(test, "Buffer_createVirtualRefConst (>= 2^48 not a ref)", !Buffer_isRef(virtBig));

	//Buffer_isAligned reports the aligned bit and Buffer_markAligned sets it.
	//Buffer_createRefFromBuffer clears the aligned bit rather than inheriting it.

	U8 alignDst[16] = { 0 };
	const U8 fromSrc[4] = { 0 };
	U8 ownedDst[8] = { 0 };

	Buffer alignRef = Buffer_createRef(alignDst, sizeof(alignDst));

	Test_assert(test, "Buffer_isAligned (ref)", !Buffer_isAligned(alignRef));

	Buffer_markAligned(&alignRef);
	Test_assert(test, "Buffer_markAligned", Buffer_isAligned(alignRef));

	Buffer_setLength(&alignRef, 8);
	Test_assert(test, "Buffer_setLength (aligned kept)", Buffer_isAligned(alignRef) && Buffer_length(alignRef) == 8);

	Buffer fromBuf = Buffer_createRefFromBuffer(alignRef, false);
	Test_assert(test, "Buffer_createRefFromBuffer", Buffer_isRef(fromBuf) && !Buffer_isConstRef(fromBuf));
	Test_assert(test, "Buffer_createRefFromBuffer (aligned cleared)", !Buffer_isAligned(fromBuf));
	Test_assert(test, "Buffer_createRefFromBuffer (ptr)", fromBuf.ptr == alignDst);
	Test_assert(test, "Buffer_createRefFromBuffer (length)", Buffer_length(fromBuf) == 8);

	Buffer fromConst = Buffer_createRefConst(fromSrc, sizeof(fromSrc));

	Buffer constCopy = Buffer_createRefFromBuffer(fromConst, true);
	Test_assert(test, "Buffer_createRefFromBuffer (const copy)", Buffer_isRef(constCopy) && Buffer_isConstRef(constCopy));

	Buffer writableCopy = Buffer_createRefFromBuffer(fromConst, false);
	Test_assert(test, "Buffer_createRefFromBuffer (const to writable)", !writableCopy.ptr);
	Test_assert(test, "Buffer_createRefFromBuffer (const to writable len)", !Buffer_length(writableCopy));

	Buffer nullCopy = Buffer_createRefFromBuffer(Buffer_createNull(), false);
	Test_assert(test, "Buffer_createRefFromBuffer (null)", !nullCopy.ptr && !Buffer_length(nullCopy));

	Buffer ownedBuf = Buffer_createManagedPtr(ownedDst, sizeof(ownedDst));
	Buffer ownedRef = Buffer_createRefFromBuffer(ownedBuf, false);
	Test_assert(test, "Buffer_createRefFromBuffer (owned)", Buffer_isRef(ownedRef) && !Buffer_isConstRef(ownedRef));
	Test_assert(test, "Buffer_createRefFromBuffer (owned ptr)", ownedRef.ptr == ownedDst);
	Test_assert(test, "Buffer_createRefFromBuffer (owned length)", Buffer_length(ownedRef) == 8);

	Test_setModule(test, "String auto const");

	//CharString_createRefAutoConst scans up to maxSize characters or the first NUL and flags the result as a
	// const ref. The null-terminated bit is set only when the scan stopped before maxSize.

	//CharString_isRef treats a zero capacityAndRefInfo as a ref: a null string owns nothing to free.
	CharString nullStr = CharString_createRefAutoConst(NULL, 10);
	Test_assert(test, "CharString_createRefAutoConst (NULL)", !nullStr.ptr && !CharString_length(nullStr));
	Test_assert(test, "CharString_createRefAutoConst (NULL empty)", CharString_isEmpty(nullStr));
	Test_assert(test, "CharString_createRefAutoConst (NULL is a ref)", CharString_isRef(nullStr));
	Test_assert(test, "CharString_createRefAutoConst (NULL not const)", !CharString_isConstRef(nullStr));

	const C8 *atZero = "";
	CharString zeroStr = CharString_createRefAutoConst(atZero, 4);
	Test_assert(test, "CharString_createRefAutoConst (NUL at 0)", !CharString_length(zeroStr) && zeroStr.ptr == atZero);
	Test_assert(test, "CharString_createRefAutoConst (NUL at 0 terminated)", CharString_isNullTerminated(zeroStr));
	Test_assert(test, "CharString_createRefAutoConst (const ref)", CharString_isConstRef(zeroStr));
	Test_assert(test, "CharString_createRefAutoConst (const ref capacity)", !CharString_capacity(zeroStr));

	const C8 atEnd[] = { 'a', 'b', 'c', 0 };
	CharString endStr = CharString_createRefAutoConst(atEnd, sizeof(atEnd));
	Test_assert(test, "CharString_createRefAutoConst (NUL at maxSize - 1)", CharString_length(endStr) == 3);
	Test_assert(test, "CharString_createRefAutoConst (NUL at maxSize - 1 terminated)", CharString_isNullTerminated(endStr));

	const C8 beforeEnd[] = { 'a', 'b', 0, 'c' };
	CharString beforeStr = CharString_createRefAutoConst(beforeEnd, 8);
	Test_assert(test, "CharString_createRefAutoConst (NUL before maxSize)", CharString_length(beforeStr) == 2);
	Test_assert(
		test, "CharString_createRefAutoConst (NUL before maxSize terminated)", CharString_isNullTerminated(beforeStr)
	);

	const C8 noNul[] = { 'a', 'b', 'c', 'd', 'e', 'f' };
	CharString cappedStr = CharString_createRefAutoConst(noNul, 3);
	Test_assert(test, "CharString_createRefAutoConst (no NUL within maxSize)", CharString_length(cappedStr) == 3);
	Test_assert(test, "CharString_createRefAutoConst (no NUL not terminated)", !CharString_isNullTerminated(cappedStr));
	Test_assert(test, "CharString_createRefAutoConst (capped ptr)", cappedStr.ptr == noNul);
	Test_assert(test, "CharString_createRefAutoConst (capped first)", CharString_getAt(cappedStr, 0) == 'a');
	Test_assert(test, "CharString_createRefAutoConst (capped last)", CharString_getAt(cappedStr, 2) == 'c');

	const C8 maxZero[] = { 'a', 0 };
	CharString maxSizeZeroStr = CharString_createRefAutoConst(maxZero, 0);
	Test_assert(test, "CharString_createRefAutoConst (maxSize 0)", !CharString_length(maxSizeZeroStr));
	Test_assert(test, "CharString_createRefAutoConst (maxSize 0 ptr)", maxSizeZeroStr.ptr == maxZero);
	Test_assert(
		test, "CharString_createRefAutoConst (maxSize 0 not terminated)", !CharString_isNullTerminated(maxSizeZeroStr)
	);

	const C8 *hello = "Hello";
	CharString helloStr = CharString_createRefAutoConst(hello, U64_MAX);
	Test_assert(test, "CharString_createRefAutoConst (maxSize U64_MAX)", CharString_length(helloStr) == 5);
	Test_assert(test, "CharString_createRefAutoConst (maxSize U64_MAX terminated)", CharString_isNullTerminated(helloStr));
}
