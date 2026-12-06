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

#include "types/container/buffer.hpp"
#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so include it inside oxc::c (the wrappers above
//already pulled the C buffer and string headers, buffer_base.h and string_base.h among them, into
//oxc::c). Its declarations then live in oxc::c with C linkage, matching the C-compiled framework.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_bufferBaseAppend(oxc::c::Test *test) {

	using namespace oxc;

	Test_setModule(test, "Buffer append");

	//Buffer_appendBuffer treats the destination as a cursor ref: ptr is the write position and length is the
	// remaining capacity. Appending lands at ptr, advances it and shrinks the remaining length.

	c::U8 dst[16] = { 0 };
	c::U8 src1[4] = { 1, 2, 3, 4 };
	c::U8 src2[2] = { 5, 6 };

	c::Buffer dstRef = c::Buffer_createRef(dst, sizeof(dst));
	c::Buffer append1 = c::Buffer_createRefConst(src1, sizeof(src1));
	c::Buffer append2 = c::Buffer_createRefConst(src2, sizeof(src2));
	c::Error err = c::Error_none();

	Test_assert(test, "Buffer_appendBuffer (first append)", c::Buffer_appendBuffer(&dstRef, append1, &err));
	Test_assert(test, "Buffer_appendBuffer (first bytes)", dst[0] == 1 && dst[1] == 2 && dst[2] == 3 && dst[3] == 4);
	Test_assert(test, "Buffer_appendBuffer (tail untouched)", dst[4] == 0 && dst[15] == 0);
	Test_assert(test, "Buffer_appendBuffer (cursor advanced)", dstRef.ptr == dst + 4);
	Test_assert(test, "Buffer_appendBuffer (remaining shrunk)", c::Buffer_length(dstRef) == 12);

	Test_assert(test, "Buffer_appendBuffer (second append)", c::Buffer_appendBuffer(&dstRef, append2, &err));
	Test_assert(test, "Buffer_appendBuffer (second bytes)", dst[4] == 5 && dst[5] == 6);
	Test_assert(test, "Buffer_appendBuffer (cursor after second)", dstRef.ptr == dst + 6);
	Test_assert(test, "Buffer_appendBuffer (remaining after second)", c::Buffer_length(dstRef) == 10);

	//A ref that cannot hold the append rejects it before any write: the bytes and the cursor stay.

	c::U8 full[8] = { 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA };
	c::U8 big[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };

	c::Buffer fullRef = c::Buffer_createRef(full, 4);
	c::Buffer append8 = c::Buffer_createRefConst(big, 8);
	c::Buffer append16 = c::Buffer_createRefConst(big, sizeof(big));

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (full ref)", !c::Buffer_appendBuffer(&fullRef, append8, &err));
	Test_assert(test, "Buffer_appendBuffer (full ref error)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "Buffer_appendBuffer (full ref no write)", full[0] == 0xAA && full[7] == 0xAA);
	Test_assert(test, "Buffer_appendBuffer (full ref cursor kept)", fullRef.ptr == full && c::Buffer_length(fullRef) == 4);
	Test_assert(test, "Buffer_appendBuffer (full ref NULL e_rr)", !c::Buffer_appendBuffer(&fullRef, append8, NULL));

	//Appending exactly the remaining bytes succeeds: the bytes land and the remaining count drops to 0.
	//One byte more is OutOfBounds and writes nothing. The success also runs with e_rr NULL.

	c::U8 fitDst[8] = { 0 };
	c::U8 fitDstNull[8] = { 0 };
	c::U8 fitDstOver[8] = { 0 };
	c::Buffer fitRef = c::Buffer_createRef(fitDst, sizeof(fitDst));
	c::Buffer fitRefNull = c::Buffer_createRef(fitDstNull, sizeof(fitDstNull));
	c::Buffer fitRefOver = c::Buffer_createRef(fitDstOver, sizeof(fitDstOver));
	c::Buffer append9 = c::Buffer_createRefConst(big, 9);

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (exact fit)", c::Buffer_appendBuffer(&fitRef, append8, &err));
	Test_assert(test, "Buffer_appendBuffer (exact fit bytes)", fitDst[0] == 1 && fitDst[7] == 8);
	Test_assert(test, "Buffer_appendBuffer (exact fit remaining)", !c::Buffer_length(fitRef));
	Test_assert(test, "Buffer_appendBuffer (exact fit NULL e_rr)", c::Buffer_appendBuffer(&fitRefNull, append8, NULL));
	Test_assert(test, "Buffer_appendBuffer (exact fit NULL bytes)", fitDstNull[0] == 1 && fitDstNull[7] == 8);
	Test_assert(test, "Buffer_appendBuffer (exact fit NULL remaining)", !c::Buffer_length(fitRefNull));

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (remaining + 1)", !c::Buffer_appendBuffer(&fitRefOver, append9, &err));
	Test_assert(test, "Buffer_appendBuffer (remaining + 1 error)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "Buffer_appendBuffer (remaining + 1 no write)", fitDstOver[0] == 0 && fitDstOver[7] == 0);
	Test_assert(test, "Buffer_appendBuffer (remaining + 1 length)", c::Buffer_length(fitRefOver) == 8);
	Test_assert(test, "Buffer_appendBuffer (remaining + 1 NULL e_rr)", !c::Buffer_appendBuffer(&fitRefOver, append9, NULL));

	//More than what remains is the same OutOfBounds failure.

	c::U8 mid[16] = { 0 };
	c::Buffer midRef = c::Buffer_createRef(mid, sizeof(mid) / 2);

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (over remaining)", !c::Buffer_appendBuffer(&midRef, append16, &err));
	Test_assert(test, "Buffer_appendBuffer (over remaining error)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "Buffer_appendBuffer (over remaining NULL e_rr)", !c::Buffer_appendBuffer(&midRef, append16, NULL));

	//A const ref destination is rejected before any write.

	const c::U8 cDst[8] = { 0 };
	c::Buffer constRef = c::Buffer_createRefConst(cDst, sizeof(cDst));

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (const dst)", !c::Buffer_appendBuffer(&constRef, append1, &err));
	Test_assert(test, "Buffer_appendBuffer (const dst error)", err.genericError == c::EGenericError_ConstData);
	Test_assert(test, "Buffer_appendBuffer (const dst NULL e_rr)", !c::Buffer_appendBuffer(&constRef, append1, NULL));

	//An owned (non-ref) buffer is rejected by Buffer_offset, which needs a ref to move the cursor.

	c::U8 rawDst[8] = { 0 };
	c::Buffer rawBuf = c::Buffer_createManagedPtr(rawDst, sizeof(rawDst));

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (owned dst)", !c::Buffer_appendBuffer(&rawBuf, append1, &err));
	Test_assert(test, "Buffer_appendBuffer (owned dst error)", err.genericError == c::EGenericError_InvalidOperation);
	Test_assert(test, "Buffer_appendBuffer (owned dst NULL e_rr)", !c::Buffer_appendBuffer(&rawBuf, append1, NULL));

	//A null append is rejected with a NullPointer error.

	c::Buffer nullAppend = c::Buffer_createNull();

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (null append)", !c::Buffer_appendBuffer(&dstRef, nullAppend, &err));
	Test_assert(test, "Buffer_appendBuffer (null append error)", err.genericError == c::EGenericError_NullPointer);
	Test_assert(test, "Buffer_appendBuffer (null append NULL e_rr)", !c::Buffer_appendBuffer(&dstRef, nullAppend, NULL));

	//A NULL buf pointer and a null destination buffer are both refused with NullPointer before any write.

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (NULL buf)", !c::Buffer_appendBuffer(NULL, append1, &err));
	Test_assert(test, "Buffer_appendBuffer (NULL buf error)", err.genericError == c::EGenericError_NullPointer);
	Test_assert(test, "Buffer_appendBuffer (NULL buf NULL e_rr)", !c::Buffer_appendBuffer(NULL, append1, NULL));

	c::Buffer nullDst = c::Buffer_createNull();

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (null dst)", !c::Buffer_appendBuffer(&nullDst, append1, &err));
	Test_assert(test, "Buffer_appendBuffer (null dst error)", err.genericError == c::EGenericError_NullPointer);
	Test_assert(test, "Buffer_appendBuffer (null dst NULL e_rr)", !c::Buffer_appendBuffer(&nullDst, append1, NULL));

	//A zero-length ref with a real pointer is a successful no-op. The creators reject length 0, so the inline
	//Buffer_append with length 0 passes a null append and fails instead.

	c::U8 zeroByte = 0;
	c::Buffer zeroAppend = { .ptr = &zeroByte, .lengthAndRefBits = (c::U64) 1 << 63 };

	c::U8 lenDst[16] = { 0 };
	c::Buffer lenRef = c::Buffer_createRef(lenDst, sizeof(lenDst));

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (zero-length append)", c::Buffer_appendBuffer(&lenRef, zeroAppend, &err));
	Test_assert(test, "Buffer_appendBuffer (zero-length no error)", err.genericError == c::EGenericError_None);
	Test_assert(test, "Buffer_appendBuffer (zero-length cursor kept)", lenRef.ptr == lenDst && c::Buffer_length(lenRef) == 16);
	Test_assert(test, "Buffer_appendBuffer (zero-length NULL e_rr)", c::Buffer_appendBuffer(&lenRef, zeroAppend, NULL));

	err = c::Error_none();
	Test_assert(test, "Buffer_append (zero length)", !c::Buffer_append(&lenRef, &zeroByte, 0, &err));
	Test_assert(test, "Buffer_append (zero length error)", err.genericError == c::EGenericError_NullPointer);
	Test_assert(test, "Buffer_append (zero length NULL e_rr)", !c::Buffer_append(&lenRef, &zeroByte, 0, NULL));

	//A handcrafted append length near the 61-bit mask must be rejected by the bounds check, not wrapped.
	//Buffer_length masks to 61 bits, so an all-ones word reads as 2^61 - 1; the creators reject lengths at
	//or above 2^48, so this ref can only be built by hand.

	c::U8 fakeByte = 0;
	c::Buffer hugeAppend = { .ptr = &fakeByte, .lengthAndRefBits = c::U64_MAX };

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (huge append)", !c::Buffer_appendBuffer(&lenRef, hugeAppend, &err));
	Test_assert(test, "Buffer_appendBuffer (huge append error)", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(test, "Buffer_appendBuffer (huge append NULL e_rr)", !c::Buffer_appendBuffer(&lenRef, hugeAppend, NULL));
	Test_assert(test, "Buffer_appendBuffer (huge append cursor kept)", lenRef.ptr == lenDst && c::Buffer_length(lenRef) == 16);

	//A disjoint adjacent source inside the same allocation is an ordinary copy: the bytes land at the cursor
	//and the source range after it is untouched. The write and the source ranges touch but do not overlap,
	//so the copy stays defined. An overlapping source would be undefined behaviour and is not a valid test.

	c::U8 adjDst[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	c::Buffer adjRef = c::Buffer_createRef(adjDst, sizeof(adjDst));
	c::Buffer adjAppend = c::Buffer_createRefConst(adjDst + 8, 8);

	err = c::Error_none();
	Test_assert(test, "Buffer_appendBuffer (adjacent source)", c::Buffer_appendBuffer(&adjRef, adjAppend, &err));
	Test_assert(test, "Buffer_appendBuffer (adjacent copied)", adjDst[0] == 9 && adjDst[7] == 16);
	Test_assert(test, "Buffer_appendBuffer (adjacent source kept)", adjDst[8] == 9 && adjDst[15] == 16);
	Test_assert(test, "Buffer_appendBuffer (adjacent cursor)", adjRef.ptr == adjDst + 8);
	Test_assert(test, "Buffer_appendBuffer (adjacent remaining)", c::Buffer_length(adjRef) == 8);

	Test_setModule(test, "Buffer base helpers");

	//Buffer_setLength replaces the length while leaving the ref, const and aligned bits alone.
	//Lengths at or above 2^48 are ignored.

	c::U8 setDst[16] = { 0 };
	const c::U8 setSrc[8] = { 0 };

	c::Buffer setRef = c::Buffer_createRef(setDst, sizeof(setDst));
	c::Buffer setConst = c::Buffer_createRefConst(setSrc, sizeof(setSrc));

	c::Buffer_setLength(&setRef, 10);
	Test_assert(test, "Buffer_setLength", c::Buffer_length(setRef) == 10);
	Test_assert(test, "Buffer_setLength (ref kept)", c::Buffer_isRef(setRef));
	Test_assert(test, "Buffer_setLength (ptr kept)", setRef.ptr == setDst);

	c::Buffer_setLength(&setRef, (c::U64) 1 << 48);
	Test_assert(test, "Buffer_setLength (>= 2^48 ignored)", c::Buffer_length(setRef) == 10);

	c::Buffer_setLength(&setConst, 4);
	Test_assert(test, "Buffer_setLength (const kept)", c::Buffer_length(setConst) == 4 && c::Buffer_isConstRef(setConst));

	//Buffer_createVirtualRefConst creates a const ref with no memory behind it.

	c::Buffer virt8 = c::Buffer_createVirtualRefConst(8);
	Test_assert(test, "Buffer_createVirtualRefConst", !virt8.ptr && c::Buffer_length(virt8) == 8);
	Test_assert(test, "Buffer_createVirtualRefConst (const ref)", c::Buffer_isConstRef(virt8));

	c::Buffer virt0 = c::Buffer_createVirtualRefConst(0);
	Test_assert(test, "Buffer_createVirtualRefConst (zero)", !virt0.ptr && !c::Buffer_length(virt0));
	Test_assert(test, "Buffer_createVirtualRefConst (zero not a ref)", !c::Buffer_isRef(virt0));

	c::Buffer virtBig = c::Buffer_createVirtualRefConst((c::U64) 1 << 48);
	Test_assert(test, "Buffer_createVirtualRefConst (>= 2^48)", !virtBig.ptr && !c::Buffer_length(virtBig));
	Test_assert(test, "Buffer_createVirtualRefConst (>= 2^48 not a ref)", !c::Buffer_isRef(virtBig));

	//Buffer_isAligned reports the aligned bit and Buffer_markAligned sets it.
	//Buffer_createRefFromBuffer clears the aligned bit rather than inheriting it.

	c::U8 alignDst[16] = { 0 };
	const c::U8 fromSrc[4] = { 0 };
	c::U8 ownedDst[8] = { 0 };

	c::Buffer alignRef = c::Buffer_createRef(alignDst, sizeof(alignDst));

	Test_assert(test, "Buffer_isAligned (ref)", !c::Buffer_isAligned(alignRef));

	c::Buffer_markAligned(&alignRef);
	Test_assert(test, "Buffer_markAligned", c::Buffer_isAligned(alignRef));

	c::Buffer_setLength(&alignRef, 8);
	Test_assert(test, "Buffer_setLength (aligned kept)", c::Buffer_isAligned(alignRef) && c::Buffer_length(alignRef) == 8);

	c::Buffer fromBuf = c::Buffer_createRefFromBuffer(alignRef, false);
	Test_assert(test, "Buffer_createRefFromBuffer", c::Buffer_isRef(fromBuf) && !c::Buffer_isConstRef(fromBuf));
	Test_assert(test, "Buffer_createRefFromBuffer (aligned cleared)", !c::Buffer_isAligned(fromBuf));
	Test_assert(test, "Buffer_createRefFromBuffer (ptr)", fromBuf.ptr == alignDst);
	Test_assert(test, "Buffer_createRefFromBuffer (length)", c::Buffer_length(fromBuf) == 8);

	c::Buffer fromConst = c::Buffer_createRefConst(fromSrc, sizeof(fromSrc));

	c::Buffer constCopy = c::Buffer_createRefFromBuffer(fromConst, true);
	Test_assert(test, "Buffer_createRefFromBuffer (const copy)", c::Buffer_isRef(constCopy) && c::Buffer_isConstRef(constCopy));

	c::Buffer writableCopy = c::Buffer_createRefFromBuffer(fromConst, false);
	Test_assert(test, "Buffer_createRefFromBuffer (const to writable)", !writableCopy.ptr);
	Test_assert(test, "Buffer_createRefFromBuffer (const to writable len)", !c::Buffer_length(writableCopy));

	c::Buffer nullCopy = c::Buffer_createRefFromBuffer(c::Buffer_createNull(), false);
	Test_assert(test, "Buffer_createRefFromBuffer (null)", !nullCopy.ptr && !c::Buffer_length(nullCopy));

	c::Buffer ownedBuf = c::Buffer_createManagedPtr(ownedDst, sizeof(ownedDst));
	c::Buffer ownedRef = c::Buffer_createRefFromBuffer(ownedBuf, false);
	Test_assert(test, "Buffer_createRefFromBuffer (owned)", c::Buffer_isRef(ownedRef) && !c::Buffer_isConstRef(ownedRef));
	Test_assert(test, "Buffer_createRefFromBuffer (owned ptr)", ownedRef.ptr == ownedDst);
	Test_assert(test, "Buffer_createRefFromBuffer (owned length)", c::Buffer_length(ownedRef) == 8);

	Test_setModule(test, "String auto const");

	//CharString_createRefAutoConst scans up to maxSize characters or the first NUL and flags the result as a
	// const ref. The null-terminated bit is set only when the scan stopped before maxSize.

	//CharString_isRef treats a zero capacityAndRefInfo as a ref: a null string owns nothing to free.
	c::CharString nullStr = c::CharString_createRefAutoConst(NULL, 10);
	Test_assert(test, "CharString_createRefAutoConst (NULL)", !nullStr.ptr && !c::CharString_length(nullStr));
	Test_assert(test, "CharString_createRefAutoConst (NULL empty)", c::CharString_isEmpty(nullStr));
	Test_assert(test, "CharString_createRefAutoConst (NULL is a ref)", c::CharString_isRef(nullStr));
	Test_assert(test, "CharString_createRefAutoConst (NULL not const)", !c::CharString_isConstRef(nullStr));

	const c::C8 *atZero = "";
	c::CharString zeroStr = c::CharString_createRefAutoConst(atZero, 4);
	Test_assert(test, "CharString_createRefAutoConst (NUL at 0)", !c::CharString_length(zeroStr) && zeroStr.ptr == atZero);
	Test_assert(test, "CharString_createRefAutoConst (NUL at 0 terminated)", c::CharString_isNullTerminated(zeroStr));
	Test_assert(test, "CharString_createRefAutoConst (const ref)", c::CharString_isConstRef(zeroStr));
	Test_assert(test, "CharString_createRefAutoConst (const ref capacity)", !c::CharString_capacity(zeroStr));

	const c::C8 atEnd[] = { 'a', 'b', 'c', 0 };
	c::CharString endStr = c::CharString_createRefAutoConst(atEnd, sizeof(atEnd));
	Test_assert(test, "CharString_createRefAutoConst (NUL at maxSize - 1)", c::CharString_length(endStr) == 3);
	Test_assert(test, "CharString_createRefAutoConst (NUL at maxSize - 1 terminated)", c::CharString_isNullTerminated(endStr));

	const c::C8 beforeEnd[] = { 'a', 'b', 0, 'c' };
	c::CharString beforeStr = c::CharString_createRefAutoConst(beforeEnd, 8);
	Test_assert(test, "CharString_createRefAutoConst (NUL before maxSize)", c::CharString_length(beforeStr) == 2);
	Test_assert(
		test, "CharString_createRefAutoConst (NUL before maxSize terminated)", c::CharString_isNullTerminated(beforeStr)
	);

	const c::C8 noNul[] = { 'a', 'b', 'c', 'd', 'e', 'f' };
	c::CharString cappedStr = c::CharString_createRefAutoConst(noNul, 3);
	Test_assert(test, "CharString_createRefAutoConst (no NUL within maxSize)", c::CharString_length(cappedStr) == 3);
	Test_assert(test, "CharString_createRefAutoConst (no NUL not terminated)", !c::CharString_isNullTerminated(cappedStr));
	Test_assert(test, "CharString_createRefAutoConst (capped ptr)", cappedStr.ptr == noNul);
	Test_assert(test, "CharString_createRefAutoConst (capped first)", c::CharString_getAt(cappedStr, 0) == 'a');
	Test_assert(test, "CharString_createRefAutoConst (capped last)", c::CharString_getAt(cappedStr, 2) == 'c');

	const c::C8 maxZero[] = { 'a', 0 };
	c::CharString maxSizeZeroStr = c::CharString_createRefAutoConst(maxZero, 0);
	Test_assert(test, "CharString_createRefAutoConst (maxSize 0)", !c::CharString_length(maxSizeZeroStr));
	Test_assert(test, "CharString_createRefAutoConst (maxSize 0 ptr)", maxSizeZeroStr.ptr == maxZero);
	Test_assert(
		test, "CharString_createRefAutoConst (maxSize 0 not terminated)", !c::CharString_isNullTerminated(maxSizeZeroStr)
	);

	const c::C8 *hello = "Hello";
	c::CharString helloStr = c::CharString_createRefAutoConst(hello, c::U64_MAX);
	Test_assert(test, "CharString_createRefAutoConst (maxSize U64_MAX)", c::CharString_length(helloStr) == 5);
	Test_assert(test, "CharString_createRefAutoConst (maxSize U64_MAX terminated)", c::CharString_isNullTerminated(helloStr));
}
