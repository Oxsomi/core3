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

//types/container/test/test_types_container_generic_list_create.cpp
//The untyped GenericList constructors create, createUninitialized, createRepeated, createCopy and GenericList_free.

#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/generic_list.h"
	#include "types/container/buffer.h"
	#include "types/base/allocator.h"
	#include "types/base/buffer_base.h"
	#include "types/base/error.h"
	#include "types/container/test/generic_list_create_util.h"
}}

//This TU drives the C GenericList API directly (the oxc::List RAII wrapper is deliberately not used), so the
// whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//hand picked source bytes
static const U8 kTableSrc[8] = {
	0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE,
};

//createRepeated(3, 4, pattern)
static const U8 kTableRepeated3[12] = {
	0xDE, 0xAD, 0xBE, 0xEF, 0xDE, 0xAD, 0xBE, 0xEF,
	0xDE, 0xAD, 0xBE, 0xEF,
};

//An allocator that always fails, for the rows that drive the allocation path of each constructor.

static Bool genericListCreateFailingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, Error_outOfMemory(0, "genericListCreateFailingAlloc() injected failure"));

clean:
	return s_uccess;
}

static void genericListCreateFailingFree(void *allocator, Buffer buf) {

	(void) allocator;
	(void) buf;

}

extern "C" void Test_genericListCreate(Test *t) {

	const Allocator *alloc = t->alloc;
	Error err = Error_none();
	Error *e_rr = &err;

	GenericListCreateCountingAllocator counting = { .inner = alloc };

	const Allocator countingAlloc = {
		.ptr = &counting, .alloc = GenericListCreateCountingAllocator_alloc,
		.free = GenericListCreateCountingAllocator_free
	};

	const Allocator failingAlloc = {
		.ptr = NULL, .alloc = genericListCreateFailingAlloc, .free = genericListCreateFailingFree
	};

	Test_setModule(t, "GenericListCreate");

	// -- GenericList_create -----------------------------------------------------------------------------

	{

		GenericList list = { };

		Test_assert(t, "GenericList_create length 5 stride 8", GenericList_create(5, 8, &countingAlloc, &list, e_rr));
		Test_assert(
			t, "GenericList_create fields",
			list.length == 5 && list.stride == 8 && list.ptr && !GenericList_isRef(list) &&
			!GenericList_isConstRef(list) && GenericList_capacity(list) == 5 && GenericList_bytes(list) == 40 &&
			GenericList_allocatedBytes(list) == 40
		);

		Bool zeroed = true;

		for(U64 i = 0; i < 40; ++i)
			zeroed &= !((const U8*) list.ptr)[i];

		Test_assert(t, "GenericList_create zeroes what it allocates", zeroed);

		GenericList_free(&list, &countingAlloc);
	}

	{

		GenericList empty = { };

		Test_assert(
			t, "GenericList_create length 0 keeps the list empty",
			GenericList_create(0, 4, &countingAlloc, &empty, e_rr)
		);

		Test_assert(t, "GenericList_create length 0 fields", !empty.ptr && !empty.length && empty.stride == 4);

		GenericList_free(&empty, &countingAlloc);
	}

	{

		GenericList res = { };

		err = Error_none();
		Test_assert(t, "GenericList_create stride 0 refused", !GenericList_create(4, 0, &countingAlloc, &res, e_rr));
		Test_assert(t, "GenericList_create stride 0 error kind", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "GenericList_create stride 0 result untouched", !res.ptr && !res.length && !res.capacityAndRefInfo);
	}

	{

		GenericList res = { };
		const U64 callsBefore = counting.allocCalls;

		err = Error_none();
		Test_assert(t, "GenericList_create overflow refused", !GenericList_create(U64_MAX, 2, &countingAlloc, &res, e_rr));
		Test_assert(t, "GenericList_create overflow error kind", err.genericError == EGenericError_Overflow);
		Test_assert(t, "GenericList_create overflow result untouched", !res.ptr && !res.length);
		Test_assert(
			t, "GenericList_create overflow allocated nothing",
			counting.allocCalls == callsBefore && counting.live == 0
		);

		err = Error_none();
		Test_assert(
			t, "GenericList_create product U64_MAX passes the overflow check",
			!GenericList_create(U64_MAX, 1, &countingAlloc, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_create product U64_MAX fails on the buffer size cap",
			err.genericError == EGenericError_InvalidParameter && !res.ptr
		);
	}

	{

		GenericList res = { };

		err = Error_none();
		Test_assert(t, "GenericList_create NULL allocator refused", !GenericList_create(4, 8, NULL, &res, e_rr));
		Test_assert(t, "GenericList_create NULL allocator error kind", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "GenericList_create NULL allocator result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(t, "GenericList_create failing allocator refused", !GenericList_create(4, 8, &failingAlloc, &res, e_rr));
		Test_assert(t, "GenericList_create failing allocator error kind", err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "GenericList_create failing allocator result untouched", !res.ptr && !res.length);
	}

	{

		GenericList filled = { };

		Test_assert(t, "GenericList_create filled setup", GenericList_create(2, 8, &countingAlloc, &filled, e_rr));

		err = Error_none();
		Test_assert(t, "GenericList_create filled result refused", !GenericList_create(3, 8, &countingAlloc, &filled, e_rr));
		Test_assert(t, "GenericList_create filled result error kind", err.genericError == EGenericError_InvalidOperation);
		Test_assert(t, "GenericList_create filled result untouched", filled.length == 2 && filled.ptr);

		GenericList_free(&filled, &countingAlloc);
	}

	{

		err = Error_none();
		Test_assert(t, "GenericList_create NULL result refused", !GenericList_create(4, 8, &countingAlloc, NULL, e_rr));
		Test_assert(t, "GenericList_create NULL result error kind", err.genericError == EGenericError_NullPointer);
	}

	// -- GenericList_createUninitialized ---------------------------------------------------------------

	//The contents are whatever the allocator returned, so the rows below assert the shape and the refusals,
	// never the bytes.

	{

		GenericList list = { };

		Test_assert(
			t, "GenericList_createUninitialized length 5 stride 8",
			GenericList_createUninitialized(5, 8, &countingAlloc, &list, e_rr)
		);

		Test_assert(
			t, "GenericList_createUninitialized fields",
			list.length == 5 && list.stride == 8 && list.ptr && !GenericList_isRef(list) &&
			GenericList_capacity(list) == 5 && GenericList_bytes(list) == 40
		);

		GenericList_free(&list, &countingAlloc);
	}

	{

		GenericList empty = { };

		Test_assert(
			t, "GenericList_createUninitialized length 0 keeps the list empty",
			GenericList_createUninitialized(0, 4, &countingAlloc, &empty, e_rr)
		);

		Test_assert(t, "GenericList_createUninitialized length 0 fields", !empty.ptr && !empty.length && empty.stride == 4);

		GenericList_free(&empty, &countingAlloc);
	}

	{

		GenericList res = { };
		const U64 callsBefore = counting.allocCalls;

		err = Error_none();
		Test_assert(
			t, "GenericList_createUninitialized stride 0 refused",
			!GenericList_createUninitialized(4, 0, &countingAlloc, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createUninitialized stride 0 error kind",
			err.genericError == EGenericError_InvalidParameter
		);

		Test_assert(t, "GenericList_createUninitialized stride 0 result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(
			t, "GenericList_createUninitialized overflow refused",
			!GenericList_createUninitialized(U64_MAX, 2, &countingAlloc, &res, e_rr)
		);

		Test_assert(t, "GenericList_createUninitialized overflow error kind", err.genericError == EGenericError_Overflow);
		Test_assert(
			t, "GenericList_createUninitialized overflow allocated nothing",
			counting.allocCalls == callsBefore && counting.live == 0
		);
	}

	{

		GenericList filled = { };

		Test_assert(
			t, "GenericList_createUninitialized filled setup",
			GenericList_createUninitialized(2, 8, &countingAlloc, &filled, e_rr)
		);

		err = Error_none();
		Test_assert(
			t, "GenericList_createUninitialized filled result refused",
			!GenericList_createUninitialized(3, 8, &countingAlloc, &filled, e_rr)
		);

		Test_assert(
			t, "GenericList_createUninitialized filled result error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(t, "GenericList_createUninitialized filled result untouched", filled.length == 2 && filled.ptr);

		GenericList_free(&filled, &countingAlloc);
	}

	{

		err = Error_none();
		Test_assert(
			t, "GenericList_createUninitialized NULL result refused",
			!GenericList_createUninitialized(4, 8, &countingAlloc, NULL, e_rr)
		);

		Test_assert(
			t, "GenericList_createUninitialized NULL result error kind",
			err.genericError == EGenericError_NullPointer
		);
	}

	// -- GenericList_createRepeated ---------------------------------------------------------------------

	{

		U8 pattern[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
		const Buffer patternBuf = Buffer_createRefConst(pattern, 4);
		GenericList list = { };

		Test_assert(
			t, "GenericList_createRepeated length 3",
			GenericList_createRepeated(3, 4, &patternBuf, &countingAlloc, &list, e_rr)
		);

		Test_assert(
			t, "GenericList_createRepeated fields",
			list.length == 3 && list.stride == 4 && list.ptr && !GenericList_isRef(list) &&
			GenericList_capacity(list) == 3
		);

		Test_assert(
			t, "GenericList_createRepeated every element equals the pattern",
			listBytesMatchTable(list, kTableRepeated3, 12)
		);

		pattern[0] ^= 0xFF;
		Test_assert(
			t, "GenericList_createRepeated independent of the pattern buffer",
			listBytesMatchTable(list, kTableRepeated3, 12)
		);

		GenericList_free(&list, &countingAlloc);
	}

	{

		U8 pattern[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
		const Buffer patternBuf = Buffer_createRefConst(pattern, 4);
		GenericList res = { };
		const U64 callsBefore = counting.allocCalls;

		err = Error_none();
		Test_assert(
			t, "GenericList_createRepeated length 0 refused",
			!GenericList_createRepeated(0, 4, &patternBuf, &countingAlloc, &res, e_rr)
		);

		Test_assert(t, "GenericList_createRepeated length 0 error kind", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "GenericList_createRepeated length 0 result untouched", !res.ptr && !res.length);
		err = Error_none();
		Test_assert(
			t, "GenericList_createRepeated stride 0 refused",
			!GenericList_createRepeated(2, 0, &patternBuf, &countingAlloc, &res, e_rr)
		);

		Test_assert(t, "GenericList_createRepeated stride 0 error kind", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "GenericList_createRepeated stride 0 result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(
			t, "GenericList_createRepeated overflow refused",
			!GenericList_createRepeated(U64_MAX, 2, &patternBuf, &countingAlloc, &res, e_rr)
		);

		Test_assert(t, "GenericList_createRepeated overflow error kind", err.genericError == EGenericError_Overflow);
		Test_assert(
			t, "GenericList_createRepeated overflow allocated nothing",
			counting.allocCalls == callsBefore && counting.live == 0
		);
	}

	{

		U8 data[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		const Buffer dataBuf = Buffer_createRefConst(data, 8);
		GenericList res = { };

		err = Error_none();
		Test_assert(
			t, "GenericList_createRepeated wrong data length refused",
			!GenericList_createRepeated(2, 4, &dataBuf, &countingAlloc, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createRepeated wrong data length error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(
			t, "GenericList_createRepeated wrong data length result reset",
			!res.ptr && !res.length && !res.capacityAndRefInfo
		);

		Test_assert(t, "GenericList_createRepeated wrong data length freed what it allocated", counting.live == 0);
	}

	{

		U8 pattern[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
		const Buffer patternBuf = Buffer_createRefConst(pattern, 4);
		GenericList filled = { };

		Test_assert(
			t, "GenericList_createRepeated filled setup",
			GenericList_createRepeated(2, 4, &patternBuf, &countingAlloc, &filled, e_rr)
		);

		err = Error_none();
		Test_assert(
			t, "GenericList_createRepeated filled result refused",
			!GenericList_createRepeated(3, 4, &patternBuf, &countingAlloc, &filled, e_rr)
		);

		Test_assert(
			t, "GenericList_createRepeated filled result error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(t, "GenericList_createRepeated filled result untouched", filled.length == 2 && filled.ptr);

		GenericList_free(&filled, &countingAlloc);
	}

	{

		U8 pattern[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
		const Buffer patternBuf = Buffer_createRefConst(pattern, 4);

		err = Error_none();
		Test_assert(
			t, "GenericList_createRepeated NULL result refused",
			!GenericList_createRepeated(2, 4, &patternBuf, &countingAlloc, NULL, e_rr)
		);

		Test_assert(t, "GenericList_createRepeated NULL result error kind", err.genericError == EGenericError_NullPointer);
	}

	// -- GenericList_createCopy --------------------------------------------------------------------------

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, copy = { };

		Test_assert(t, "GenericList_createCopy ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(t, "GenericList_createCopy", GenericList_createCopy(sourceRef, &countingAlloc, &copy, e_rr));
		Test_assert(
			t, "GenericList_createCopy fields",
			copy.ptr && copy.ptr != sourceRef.ptr && copy.length == 8 && copy.stride == 1 &&
			GenericList_capacity(copy) == 8 && !GenericList_isRef(copy)
		);

		Test_assert(t, "GenericList_createCopy contents", listBytesMatchTable(copy, kTableSrc, 8));

		source[0] ^= 0xFF;
		Test_assert(t, "GenericList_createCopy independent of the source", listBytesMatchTable(copy, kTableSrc, 8));

		GenericList_free(&copy, &countingAlloc);
	}

	{

		const U8 constSource[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList constRef = { }, copy = { };

		Test_assert(
			t, "GenericList_createCopy const ref setup",
			GenericList_createRefConst(constSource, 8, 1, &constRef, e_rr)
		);

		Test_assert(t, "GenericList_createCopy of a const ref", GenericList_createCopy(constRef, &countingAlloc, &copy, e_rr));
		Test_assert(t, "GenericList_createCopy of a const ref contents", listBytesMatchTable(copy, kTableSrc, 8));

		GenericList_free(&copy, &countingAlloc);
	}

	{

		GenericList emptySource = GenericList_createEmpty(4), emptyCopy = { };

		Test_assert(
			t, "GenericList_createCopy of empty keeps it empty",
			GenericList_createCopy(emptySource, &countingAlloc, &emptyCopy, e_rr)
		);

		Test_assert(t, "GenericList_createCopy of empty fields", !emptyCopy.ptr && !emptyCopy.length && emptyCopy.stride == 4);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, filled = { };

		Test_assert(t, "GenericList_createCopy filled setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(t, "GenericList_createCopy filled list", GenericList_create(2, 8, &countingAlloc, &filled, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createCopy filled result refused",
			!GenericList_createCopy(sourceRef, &countingAlloc, &filled, e_rr)
		);

		Test_assert(
			t, "GenericList_createCopy filled result error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(t, "GenericList_createCopy filled result untouched", filled.length == 2 && filled.ptr);

		GenericList_free(&filled, &countingAlloc);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { };

		Test_assert(t, "GenericList_createCopy NULL ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createCopy NULL result refused",
			!GenericList_createCopy(sourceRef, &countingAlloc, NULL, e_rr)
		);

		Test_assert(t, "GenericList_createCopy NULL result error kind", err.genericError == EGenericError_NullPointer);
	}

	// -- GenericList_free ------------------------------------------------------------------------------------------

	{

		GenericList list = { };

		Test_assert(t, "GenericList_free managed setup", GenericList_create(4, 8, &countingAlloc, &list, e_rr));
		Test_assert(t, "GenericList_free managed one alive", counting.live == 1);

		GenericList_free(&list, &countingAlloc);
		Test_assert(
			t, "GenericList_free managed resets the list",
			!list.ptr && !list.length && list.stride == 8 && !list.capacityAndRefInfo
		);

		Test_assert(t, "GenericList_free managed frees the memory", counting.live == 0);
	}

	{

		GenericList list = { };

		//Stride 64 puts the list on the aligned allocator path, where free has to mark the buffer before
		// handing it back, or the allocator sees an interior pointer.

		Test_assert(t, "GenericList_free aligned setup", GenericList_create(4, 64, &countingAlloc, &list, e_rr));
		Test_assert(t, "GenericList_free aligned one alive", counting.live == 1);

		GenericList_free(&list, &countingAlloc);
		Test_assert(t, "GenericList_free aligned frees the memory", counting.live == 0);
		Test_assert(t, "GenericList_free aligned resets the list", !list.ptr && !list.length && list.stride == 64);
	}

	{

		GenericList empty = GenericList_createEmpty(4);

		GenericList_free(&empty, &countingAlloc);
		Test_assert(t, "GenericList_free of an empty list is a no-op", !empty.ptr && !empty.length && empty.stride == 4);
	}

	{

		const I64 liveBeforeNullFree = counting.live;

		GenericList_free(NULL, &countingAlloc);
		Test_assert(t, "GenericList_free of NULL does nothing", counting.live == liveBeforeNullFree);
	}

	Test_assert(t, "GenericListCreate tracking allocator back to zero", counting.live == 0);

	Test_setModule(t, NULL);
}
