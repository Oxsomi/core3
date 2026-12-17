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

//types/container/test/test_types_container_generic_list_refs.cpp
//The GenericList subset and ref API: createSubset, createSubsetReverse, createRef, createRefConst and the two inline wrappers.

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

//createSubset(2, 3) of kTableSrc
static const U8 kTableSubset23[3] = {
	0x54, 0x76, 0x98,
};

//createSubset(1, 2) of kTableSrc, const ref source row
static const U8 kTableSubset12[2] = {
	0x32, 0x54,
};

//createSubset(5, 3), exact fit at the end
static const U8 kTableSubsetExactEnd[3] = {
	0xBA, 0xDC, 0xFE,
};

//createCopySubset(2, 4) of kTableSrc
static const U8 kTableCopySubset24[4] = {
	0x54, 0x76, 0x98, 0xBA,
};

//createSubsetReverse(1, 2) of kTableSrc
static const U8 kTableSubsetReverse12[2] = {
	0x54, 0x32,
};

//createSubsetReverse(5, 3), exact fit at the end
static const U8 kTableSubsetReverse53[3] = {
	0xFE, 0xDC, 0xBA,
};

//createSubsetReverse(0, 8) / createReverse of kTableSrc
static const U8 kTableSubsetReverseFull[8] = {
	0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10,
};

extern "C" void Test_genericListRefs(Test *t) {

	const Allocator *alloc = t->alloc;
	Error err = Error_none();
	Error *e_rr = &err;

	GenericListCreateCountingAllocator counting = { .inner = alloc };

	const Allocator countingAlloc = {
		.ptr = &counting, .alloc = GenericListCreateCountingAllocator_alloc,
		.free = GenericListCreateCountingAllocator_free
	};

	Test_setModule(t, "GenericListRefs");

	// -- GenericList_createSubset ------------------------------------------------------------------------

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, subset = { };

		Test_assert(t, "GenericList_createSubset ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(t, "GenericList_createSubset 2 3", GenericList_createSubset(sourceRef, 2, 3, &subset, e_rr));
		Test_assert(
			t, "GenericList_createSubset flags",
			GenericList_isRef(subset) && !GenericList_isConstRef(subset) && subset.capacityAndRefInfo == 0 &&
			GenericList_capacity(subset) == 0 && GenericList_allocatedBytes(subset) == 0
		);

		Test_assert(
			t, "GenericList_createSubset pointer",
			subset.ptr == source + 2 && subset.length == 3 && subset.stride == 1
		);

		Test_assert(t, "GenericList_createSubset contents", listBytesMatchTable(subset, kTableSubset23, 3));
		Test_assert(t, "GenericList_createSubset buffer", Buffer_length(GenericList_buffer(subset)) == 3);
		Test_assert(
			t, "GenericList_createSubset begin end last",
			GenericList_begin(subset) == source + 2 && GenericList_end(subset) == source + 5 &&
			GenericList_last(subset) == source + 4
		);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, subset = { };

		Test_assert(t, "GenericList_createSubset exact end setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(
			t, "GenericList_createSubset 5 3 exact fit at the end",
			GenericList_createSubset(sourceRef, 5, 3, &subset, e_rr)
		);

		Test_assert(t, "GenericList_createSubset exact fit contents", listBytesMatchTable(subset, kTableSubsetExactEnd, 3));
	}

	{

		const U8 constSource[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList constRef = { }, subset = { };

		Test_assert(
			t, "GenericList_createSubset const ref setup",
			GenericList_createRefConst(constSource, 8, 1, &constRef, e_rr)
		);

		Test_assert(t, "GenericList_createSubset of a const ref", GenericList_createSubset(constRef, 1, 2, &subset, e_rr));
		Test_assert(
			t, "GenericList_createSubset of a const ref flags",
			GenericList_isConstRef(subset) && GenericList_isRef(subset) && subset.capacityAndRefInfo == U64_MAX &&
			subset.ptr == constSource + 1
		);

		Test_assert(t, "GenericList_createSubset of a const ref contents", listBytesMatchTable(subset, kTableSubset12, 2));
		Test_assert(t, "GenericList_createSubset of a const ref has no writable buffer", !GenericList_buffer(subset).ptr);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, res = { };

		Test_assert(t, "GenericList_createSubset refusals setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubset one past the end refused",
			!GenericList_createSubset(sourceRef, 5, 4, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubset one past the end error kind",
			err.genericError == EGenericError_OutOfBounds
		);

		Test_assert(t, "GenericList_createSubset one past the end result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubset index plus length overflow refused",
			!GenericList_createSubset(sourceRef, U64_MAX - 1, 3, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubset index plus length overflow error kind",
			err.genericError == EGenericError_Overflow
		);

		Test_assert(t, "GenericList_createSubset index plus length overflow result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(t, "GenericList_createSubset length 0 refused", !GenericList_createSubset(sourceRef, 0, 0, &res, e_rr));

		//A zero length is refused; the undocumented kind (NullPointer today) is observed only, not asserted.
		Test_assert(t, "GenericList_createSubset length 0 result untouched", !res.ptr && !res.length);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, filled = { };

		Test_assert(t, "GenericList_createSubset filled setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(t, "GenericList_createSubset filled list", GenericList_create(2, 8, &countingAlloc, &filled, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubset filled result refused",
			!GenericList_createSubset(sourceRef, 0, 1, &filled, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubset filled result error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(t, "GenericList_createSubset filled result untouched", filled.length == 2 && filled.ptr);

		GenericList_free(&filled, &countingAlloc);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { };

		Test_assert(t, "GenericList_createSubset NULL ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));

		err = Error_none();
		Test_assert(t, "GenericList_createSubset NULL result refused", !GenericList_createSubset(sourceRef, 0, 1, NULL, e_rr));
		Test_assert(t, "GenericList_createSubset NULL result error kind", err.genericError == EGenericError_NullPointer);
	}

	// -- GenericList_createSubsetReverse ------------------------------------------------------------------

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, reversed = { };

		Test_assert(t, "GenericList_createSubsetReverse ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(
			t, "GenericList_createSubsetReverse 1 2",
			GenericList_createSubsetReverse(sourceRef, 1, 2, &countingAlloc, &reversed, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse 1 2 fields",
			reversed.ptr && !GenericList_isRef(reversed) && reversed.length == 2 && reversed.stride == 1 &&
			GenericList_capacity(reversed) == 2
		);

		Test_assert(t, "GenericList_createSubsetReverse 1 2 contents", listBytesMatchTable(reversed, kTableSubsetReverse12, 2));

		GenericList_free(&reversed, &countingAlloc);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, reversed = { };

		Test_assert(
			t, "GenericList_createSubsetReverse exact end setup",
			GenericList_createRef(source, 8, 1, &sourceRef, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse 5 3 exact fit at the end",
			GenericList_createSubsetReverse(sourceRef, 5, 3, &countingAlloc, &reversed, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse exact fit contents",
			listBytesMatchTable(reversed, kTableSubsetReverse53, 3)
		);

		GenericList_free(&reversed, &countingAlloc);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, reversed = { };

		Test_assert(t, "GenericList_createSubsetReverse full setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(
			t, "GenericList_createSubsetReverse 0 8",
			GenericList_createSubsetReverse(sourceRef, 0, 8, &countingAlloc, &reversed, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse 0 8 contents",
			listBytesMatchTable(reversed, kTableSubsetReverseFull, 8)
		);

		GenericList_free(&reversed, &countingAlloc);
	}

	{

		const U8 constSource[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList constRef = { }, reversed = { };

		Test_assert(
			t, "GenericList_createSubsetReverse const ref setup",
			GenericList_createRefConst(constSource, 8, 1, &constRef, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse of a const ref",
			GenericList_createSubsetReverse(constRef, 1, 2, &countingAlloc, &reversed, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse of a const ref contents",
			listBytesMatchTable(reversed, kTableSubsetReverse12, 2)
		);

		GenericList_free(&reversed, &countingAlloc);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, res = { };

		Test_assert(t, "GenericList_createSubsetReverse refusals setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubsetReverse one past the end refused",
			!GenericList_createSubsetReverse(sourceRef, 5, 4, &countingAlloc, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse one past the end error kind",
			err.genericError == EGenericError_OutOfBounds
		);

		Test_assert(t, "GenericList_createSubsetReverse one past the end result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubsetReverse index plus length overflow refused",
			!GenericList_createSubsetReverse(sourceRef, U64_MAX - 1, 3, &countingAlloc, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse index plus length overflow error kind",
			err.genericError == EGenericError_Overflow
		);

		Test_assert(t, "GenericList_createSubsetReverse index plus length overflow result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubsetReverse length 0 refused",
			!GenericList_createSubsetReverse(sourceRef, 0, 0, &countingAlloc, &res, e_rr)
		);

		//A zero length is refused; the undocumented kind (NullPointer today) is observed only, not asserted.
		Test_assert(t, "GenericList_createSubsetReverse length 0 result untouched", !res.ptr && !res.length);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, filled = { };

		Test_assert(t, "GenericList_createSubsetReverse filled setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(t, "GenericList_createSubsetReverse filled list", GenericList_create(2, 8, &countingAlloc, &filled, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubsetReverse filled result refused",
			!GenericList_createSubsetReverse(sourceRef, 0, 1, &countingAlloc, &filled, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse filled result error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(t, "GenericList_createSubsetReverse filled result untouched", filled.length == 2 && filled.ptr);

		GenericList_free(&filled, &countingAlloc);
	}

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { };

		Test_assert(t, "GenericList_createSubsetReverse NULL ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createSubsetReverse NULL result refused",
			!GenericList_createSubsetReverse(sourceRef, 0, 1, &countingAlloc, NULL, e_rr)
		);

		Test_assert(
			t, "GenericList_createSubsetReverse NULL result error kind",
			err.genericError == EGenericError_NullPointer
		);
	}

	// -- GenericList_createReverse (inline) ----------------------------------------------------------------

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, reversed = { };

		Test_assert(t, "GenericList_createReverse ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(t, "GenericList_createReverse", GenericList_createReverse(sourceRef, &countingAlloc, &reversed, e_rr));
		Test_assert(t, "GenericList_createReverse contents", listBytesMatchTable(reversed, kTableSubsetReverseFull, 8));

		GenericList_free(&reversed, &countingAlloc);
	}

	{

		GenericList empty = GenericList_createEmpty(1), res = { };

		err = Error_none();
		Test_assert(
			t, "GenericList_createReverse of an empty list refused",
			!GenericList_createReverse(empty, &countingAlloc, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createReverse of an empty list error kind",
			err.genericError == EGenericError_NullPointer
		);

		Test_assert(t, "GenericList_createReverse of an empty list result untouched", !res.ptr && !res.length);
	}

	// -- GenericList_createCopySubset (inline) --------------------------------------------------------------

	{

		U8 source[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList sourceRef = { }, subset = { };

		Test_assert(t, "GenericList_createCopySubset ref setup", GenericList_createRef(source, 8, 1, &sourceRef, e_rr));
		Test_assert(
			t, "GenericList_createCopySubset 2 4",
			GenericList_createCopySubset(sourceRef, 2, 4, &countingAlloc, &subset, e_rr)
		);

		Test_assert(
			t, "GenericList_createCopySubset fields",
			subset.ptr && !GenericList_isRef(subset) && subset.length == 4 && GenericList_capacity(subset) == 4
		);

		Test_assert(t, "GenericList_createCopySubset contents", listBytesMatchTable(subset, kTableCopySubset24, 4));

		GenericList_free(&subset, &countingAlloc);
	}

	// -- GenericList_createRef -------------------------------------------------------------------------------

	{

		U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList ref = { };

		Test_assert(t, "GenericList_createRef", GenericList_createRef(backing, 8, 1, &ref, e_rr));
		Test_assert(
			t, "GenericList_createRef flags",
			ref.capacityAndRefInfo == 0 && GenericList_isRef(ref) && !GenericList_isConstRef(ref) &&
			GenericList_capacity(ref) == 0 && GenericList_allocatedBytes(ref) == 0
		);

		Test_assert(t, "GenericList_createRef fields", ref.ptr == backing && ref.length == 8 && ref.stride == 1);
		Test_assert(t, "GenericList_createRef buffer", Buffer_length(GenericList_buffer(ref)) == 8);
		Test_assert(
			t, "GenericList_createRef begin end last",
			GenericList_begin(ref) == backing && GenericList_end(ref) == backing + 8 && GenericList_last(ref) == backing + 7
		);

		U8 byte = 0x77;
		const Buffer byteBuf = Buffer_createRefConst(&byte, 1);

		Test_assert(t, "GenericList_createRef write reaches the backing memory", GenericList_set(ref, 0, &byteBuf, e_rr));
		Test_assert(t, "GenericList_createRef write visible in the backing memory", backing[0] == 0x77);
	}

	{

		U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList ref = { };

		Test_assert(t, "GenericList_createRef free setup", GenericList_createRef(backing, 8, 1, &ref, e_rr));

		GenericList_free(&ref, &countingAlloc);
		Test_assert(
			t, "GenericList_createRef free of a ref is a no-op",
			backing[0] == 0x10 && backing[7] == 0xFE && !ref.ptr && !ref.length && ref.stride == 1
		);
	}

	{

		U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList res = { };

		err = Error_none();
		Test_assert(t, "GenericList_createRef NULL ptr refused", !GenericList_createRef(NULL, 8, 1, &res, e_rr));
		Test_assert(t, "GenericList_createRef NULL ptr error kind", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "GenericList_createRef NULL ptr result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(t, "GenericList_createRef length 0 refused", !GenericList_createRef(backing, 0, 1, &res, e_rr));
		Test_assert(t, "GenericList_createRef length 0 error kind", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "GenericList_createRef length 0 result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(t, "GenericList_createRef overflow refused", !GenericList_createRef(backing, U64_MAX, 2, &res, e_rr));
		Test_assert(t, "GenericList_createRef overflow error kind", err.genericError == EGenericError_Overflow);
		Test_assert(t, "GenericList_createRef overflow result untouched", !res.ptr && !res.length);
	}

	{

		U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList res = { };

		Test_assert(t, "GenericList_createRef refused setup", GenericList_createRef(backing, 8, 1, &res, e_rr));

		err = Error_none();
		Test_assert(t, "GenericList_createRef filled result refused", !GenericList_createRef(backing, 4, 1, &res, e_rr));
		Test_assert(t, "GenericList_createRef filled result error kind", err.genericError == EGenericError_InvalidOperation);
		Test_assert(t, "GenericList_createRef filled result untouched", res.length == 8 && res.ptr == backing);
	}

	{

		U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };

		err = Error_none();
		Test_assert(t, "GenericList_createRef NULL result refused", !GenericList_createRef(backing, 8, 1, NULL, e_rr));
		Test_assert(t, "GenericList_createRef NULL result error kind", err.genericError == EGenericError_NullPointer);
	}

	// -- GenericList_createRefConst -----------------------------------------------------------------------------

	{

		const U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList ref = { };

		Test_assert(t, "GenericList_createRefConst", GenericList_createRefConst(backing, 8, 1, &ref, e_rr));
		Test_assert(t, "GenericList_createRefConst isConstRef", GenericList_isConstRef(ref));
		Test_assert(t, "GenericList_createRefConst capacityAndRefInfo", ref.capacityAndRefInfo == U64_MAX);
		Test_assert(
			t, "GenericList_createRefConst flags",
			GenericList_isRef(ref) && GenericList_capacity(ref) == 0 && GenericList_allocatedBytes(ref) == 0
		);

		Test_assert(t, "GenericList_createRefConst fields", ref.ptr == backing && ref.length == 8 && ref.stride == 1);
		Test_assert(t, "GenericList_createRefConst has no writable buffer", !GenericList_buffer(ref).ptr);
		Test_assert(t, "GenericList_createRefConst begin end are NULL", !GenericList_begin(ref) && !GenericList_end(ref));
		Test_assert(
			t, "GenericList_createRefConst bufferConst",
			Buffer_eq(GenericList_bufferConst(ref), Buffer_createRefConst(backing, 8))
		);
	}

	{

		const U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList res = { };

		err = Error_none();
		Test_assert(t, "GenericList_createRefConst NULL ptr refused", !GenericList_createRefConst(NULL, 8, 1, &res, e_rr));
		Test_assert(t, "GenericList_createRefConst NULL ptr error kind", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "GenericList_createRefConst NULL ptr result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(t, "GenericList_createRefConst length 0 refused", !GenericList_createRefConst(backing, 0, 1, &res, e_rr));
		Test_assert(t, "GenericList_createRefConst length 0 error kind", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "GenericList_createRefConst length 0 result untouched", !res.ptr && !res.length);

		err = Error_none();
		Test_assert(
			t, "GenericList_createRefConst overflow refused",
			!GenericList_createRefConst(backing, U64_MAX, 2, &res, e_rr)
		);

		Test_assert(t, "GenericList_createRefConst overflow error kind", err.genericError == EGenericError_Overflow);
		Test_assert(t, "GenericList_createRefConst overflow result untouched", !res.ptr && !res.length);
	}

	{

		const U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };
		GenericList res = { };

		Test_assert(t, "GenericList_createRefConst refused setup", GenericList_createRefConst(backing, 8, 1, &res, e_rr));

		err = Error_none();
		Test_assert(
			t, "GenericList_createRefConst filled result refused",
			!GenericList_createRefConst(backing, 4, 1, &res, e_rr)
		);

		Test_assert(
			t, "GenericList_createRefConst filled result error kind",
			err.genericError == EGenericError_InvalidOperation
		);

		Test_assert(
			t, "GenericList_createRefConst filled result untouched",
			res.length == 8 && res.capacityAndRefInfo == U64_MAX
		);
	}

	{

		const U8 backing[8] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE };

		err = Error_none();
		Test_assert(
			t, "GenericList_createRefConst NULL result refused",
			!GenericList_createRefConst(backing, 8, 1, NULL, e_rr)
		);

		Test_assert(t, "GenericList_createRefConst NULL result error kind", err.genericError == EGenericError_NullPointer);
	}

	Test_assert(t, "GenericListRefs tracking allocator back to zero", counting.live == 0);

	Test_setModule(t, NULL);
}
