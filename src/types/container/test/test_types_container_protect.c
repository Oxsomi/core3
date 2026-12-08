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

//types/container/test/test_types_container_protect.c
//
//Buffer_protectDbg and the list protect: with the guard allocator on, a protected allocation faults on a write and reads
// and frees carry on, and without it nothing changes. Every assert holds in both modes.

#include "test_types_container_shared.h"
#include "types/container/list_impl.h"
#include "types/container/buffer.h"
#include "types/container/string.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/base/guard_alloc.h"

//32 bytes makes GenericList_alignment 32, so a list of these is an aligned block

typedef struct Wide {
	U64 v[4];
} Wide;

TList(Wide);
TListImpl(Wide);

static void Test_expectProtected(Test *t, const C8 *name, void *ptr, Bool guarded) {
	Test_assert(t, name, !Test_readFaults(ptr));
	Test_assert(t, name, Test_writeFaults(ptr) == guarded);
}

void Test_bufferProtect(Test *t) {

	Test_setModule(t, "Buffer: protect makes an allocation read only");

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;
	const Bool guarded = GuardAlloc_enabled();

	Buffer buf = Buffer_createNull();

	if(Test_assert(t, "plain alloc", Buffer_createUninitializedBytes(100, alloc, &buf, e_rr))) {

		Buffer_setAllToU8(buf, 0xA5, NULL);
		Buffer_protectDbg(buf, alloc, EGuardAccess_Read);

		Test_expectProtected(t, "plain first byte", buf.ptrNonConst, guarded);
		Test_expectProtected(t, "plain last byte", buf.ptrNonConst + 99, guarded);
		Test_assert(t, "plain contents", Buffer_isAllU8(buf, 0xA5));

		Buffer_protectDbg(buf, alloc, EGuardAccess_ReadWrite);
		Test_assert(t, "plain writable again", !Test_writeFaults(buf.ptrNonConst) && !Test_writeFaults(buf.ptrNonConst + 99));

		Buffer_protectDbg(buf, alloc, EGuardAccess_Read);
		Buffer_free(&buf, alloc);
		Test_assert(t, "plain freed", !buf.ptr);
	}

	//NoAccess faults a read too, so the buffer is lifted to be read, and the free needs nothing undone

	if(Test_assert(t, "NoAccess alloc", Buffer_createUninitializedBytes(100, alloc, &buf, e_rr))) {

		Buffer_setAllToU8(buf, 0xA5, NULL);
		Buffer_protectDbg(buf, alloc, EGuardAccess_NoAccess);

		Test_assert(t, "NoAccess first byte", Test_readFaults(buf.ptr) == guarded);
		Test_assert(t, "NoAccess last byte", Test_readFaults(buf.ptr + 99) == guarded);
		Test_assert(t, "NoAccess first byte write", Test_writeFaults(buf.ptrNonConst) == guarded);

		Buffer_protectDbg(buf, alloc, EGuardAccess_ReadWrite);
		Test_assert(t, "NoAccess contents", Buffer_isAllU8(buf, 0xA5));

		Buffer_protectDbg(buf, alloc, EGuardAccess_NoAccess);
		Buffer_free(&buf, alloc);
		Test_assert(t, "NoAccess freed", !buf.ptr);
	}

	//An aligned buffer is unwrapped to the block it sits in, whose header and slack are protected with it

	if(Test_assert(t, "aligned alloc", Buffer_createUninitializedBytesAligned(100, 64, 0, alloc, &buf, e_rr))) {

		Test_assert(t, "aligned", !((U64) buf.ptr & 63));
		Buffer_setAllToU8(buf, 0xA5, NULL);
		Buffer_protectDbg(buf, alloc, EGuardAccess_Read);

		Test_expectProtected(t, "aligned first byte", buf.ptrNonConst, guarded);
		Test_expectProtected(t, "aligned last byte", buf.ptrNonConst + 99, guarded);

		Buffer_protectDbg(buf, alloc, EGuardAccess_ReadWrite);
		Test_assert(t, "aligned writable again", !Test_writeFaults(buf.ptrNonConst));

		//Its free reads the byte before it, so NoAccess is declined

		Buffer_protectDbg(buf, alloc, EGuardAccess_NoAccess);
		Test_assert(t, "aligned NoAccess declines", !Test_readFaults(buf.ptr - 1));

		Buffer_protectDbg(buf, alloc, EGuardAccess_Read);
		Buffer_free(&buf, alloc);
		Test_assert(t, "aligned freed", !buf.ptr);
	}

	//What it declines: a ref, an empty buffer, an allocator without protect and no allocator at all

	U8 stack[16] = { 0 };
	Buffer_protectDbg(Buffer_createRef(stack, sizeof(stack)), alloc, EGuardAccess_Read);
	Test_assert(t, "ref stays writable", !Test_writeFaults(stack));

	Buffer_protectDbg(Buffer_createNull(), alloc, EGuardAccess_Read);
	Buffer_protectDbg(buf, NULL, EGuardAccess_Read);

	Allocator unprotected = *alloc;
	unprotected.protect = NULL;

	if(Test_assert(t, "unprotected alloc", Buffer_createUninitializedBytes(64, &unprotected, &buf, e_rr))) {
		Buffer_protectDbg(buf, &unprotected, EGuardAccess_Read);
		Buffer_protectDbg(buf, NULL, EGuardAccess_Read);
		Test_assert(t, "no protect stays writable", !Test_writeFaults(buf.ptrNonConst));
		Buffer_free(&buf, &unprotected);
	}

	CharString str = CharString_createNull();

	if(Test_assert(t, "string alloc", CharString_createCopy(CharString_createRefCStrConst("string"), alloc, &str, e_rr))) {

		CharString_protectDbg(str, alloc, EGuardAccess_Read);
		Test_expectProtected(t, "string", str.ptrNonConst, guarded);

		CharString_protectDbg(str, alloc, EGuardAccess_ReadWrite);
		Test_assert(t, "string writable again", !Test_writeFaults(str.ptrNonConst));

		CharString_protectDbg(str, alloc, EGuardAccess_NoAccess);
		Test_assert(t, "string NoAccess", Test_readFaults(str.ptr) == guarded);

		CharString_protectDbg(str, alloc, EGuardAccess_ReadWrite);
		Test_assert(t, "string readable again", !Test_readFaults(str.ptr));

		CharString_protectDbg(str, alloc, EGuardAccess_NoAccess);
		CharString_free(&str, alloc);
	}

	C8 chars[8] = "ref";
	CharString_protectDbg(CharString_createRefSized(chars, 3, true), alloc, EGuardAccess_Read);
	CharString_protectDbg(CharString_createRefCStrConst("literal"), alloc, EGuardAccess_Read);
	CharString_protectDbg(CharString_createNull(), alloc, EGuardAccess_Read);
	Test_assert(t, "ref string stays writable", !Test_writeFaults(chars));

	//A list is protected as the allocation it is, slack and the aligned block of a wide stride included

	ListWide wide = (ListWide) { 0 };

	if(Test_assert(t, "list alloc", ListWide_reserve(&wide, 4, alloc, e_rr) && ListWide_resize(&wide, 2, alloc, e_rr))) {

		wide.ptrNonConst[0].v[0] = 7;
		wide.ptrNonConst[1].v[3] = 9;

		ListWide_protectDbg(wide, alloc, EGuardAccess_Read);

		Test_expectProtected(t, "list first element", &wide.ptrNonConst[0], guarded);
		Test_expectProtected(t, "list last element", &wide.ptrNonConst[1].v[3], guarded);
		Test_expectProtected(t, "list slack", &wide.ptrNonConst[3], guarded);
		Test_assert(t, "list contents", wide.ptr[0].v[0] == 7 && wide.ptr[1].v[3] == 9);

		ListWide_protectDbg(wide, alloc, EGuardAccess_ReadWrite);
		Test_assert(t, "list writable again", !Test_writeFaults(&wide.ptrNonConst[3]));

		//A push that fits in the capacity writes into the protected block, so it faults rather than ending protection

		ListWide_protectDbg(wide, alloc, EGuardAccess_Read);
		Test_expectProtected(t, "next element faults", &wide.ptrNonConst[wide.length], guarded);

		//A push past the capacity reads the old block and copies into a new one, which nothing protects

		ListWide_protectDbg(wide, alloc, EGuardAccess_ReadWrite);
		ListWide_resize(&wide, 4, alloc, e_rr);
		ListWide_protectDbg(wide, alloc, EGuardAccess_Read);

		Test_assert(t, "grows past capacity", ListWide_pushBack(&wide, (Wide) { { 1 } }, alloc, e_rr) && wide.length == 5);
		Test_assert(t, "grown list writable", !Test_writeFaults(&wide.ptrNonConst[4]));
		Test_assert(t, "grown contents", wide.ptr[0].v[0] == 7 && wide.ptr[4].v[0] == 1);

		ListWide_protectDbg(wide, alloc, EGuardAccess_Read);
		ListWide_free(&wide, alloc);
		Test_assert(t, "list freed", !wide.ptr);
	}

	ListWide ref = (ListWide) { 0 };
	Wide elements[2] = { 0 };

	if(Test_assert(t, "ref list", ListWide_createRef(elements, 2, &ref, e_rr))) {
		ListWide_protectDbg(ref, alloc, EGuardAccess_Read);
		Test_assert(t, "ref list stays writable", !Test_writeFaults(&elements[0]));
	}
}
