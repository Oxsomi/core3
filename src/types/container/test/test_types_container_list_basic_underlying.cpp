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

//types/container/test/test_types_container_list_basic_underlying.cpp
//ListListU{8,16,32,64} createCopyUnderlying and freeUnderlying: deep copy, failing allocator and invalid arguments.

#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/list_impl.h"
	#include "types/base/allocator.h"
	#include "types/base/buffer_base.h"
	#include "types/base/error.h"
}}

//This TU drives the C List API directly (the oxc::List RAII wrapper is deliberately not used), so the whole
// oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//Wraps the real allocator, counts the buffers still alive and can fail on the Nth alloc so cleanup paths run.
typedef struct TrackedFailAllocator {
	const Allocator *inner;
	U64 failAt;      //0 = never fail, otherwise fail once calls reaches this
	U64 calls;
	I64 live;
} TrackedFailAllocator;

static Bool TrackedFailAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	TrackedFailAllocator *state = (TrackedFailAllocator*) allocator;

	++state->calls;
	if(state->failAt && state->calls == state->failAt)
		retError(clean, Error_outOfMemory(0, "TrackedFailAllocator_alloc() injected failure"));

	gotoIfError3(clean, state->inner->alloc(state->inner->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void TrackedFailAllocator_free(void *allocator, Buffer buf) {

	TrackedFailAllocator *state = (TrackedFailAllocator*) allocator;

	--state->live;
	state->inner->free(state->inner->ptr, buf);
}

//Fill pattern for one element of width BITS: 0x0102030405060708 truncated to the width, plus the index, keeps
// a nonzero byte in every byte lane, so a copy that moves too few bytes leaves zeros the element compares see.
#define TEST_FILL(BITS, INDEX) ((ListU##BITS##_Type) (0x0102030405060708ULL + (INDEX)))

//Mutation value that differs from every TEST_FILL in every byte lane (truncated to the width).
#define TEST_DIRTY(BITS) ((ListU##BITS##_Type) (0xA5A5A5A5A5A5A5A5ULL >> (64 - BITS)))

//Declares a TrackedFailAllocator over the suite allocator plus an Allocator wrapper around it; FAILAT 0 never
// fails, otherwise the FAILAT'th alloc call fails once. Declarations only, so it can open a declaration group.
#define TEST_TRACKED_ALLOC(trackedName, allocName, FAILAT)                                              \
	TrackedFailAllocator trackedName = { alloc, (FAILAT) };   \
	const Allocator allocName = { &trackedName, TrackedFailAllocator_alloc, TrackedFailAllocator_free };

//Defines the per-width helper that builds outerLen inner lists of innerLen elements, filled with TEST_FILL.
#define TEST_DEFINE_NESTED_BUILD(BITS)                                                       \
	static Bool NestedList##BITS##_build(U64 outerLen, U64 innerLen, const Allocator *alloc, \
		ListListU##BITS *src, Error *e_rr) {                                                 \
		Bool s_uccess = ListListU##BITS##_resize(src, outerLen, alloc, e_rr);                \
		for(U64 i = 0; s_uccess && i < outerLen; ++i) {                                      \
			s_uccess = ListU##BITS##_create(innerLen, alloc, &src->ptrNonConst[i], e_rr);    \
			if(!s_uccess)                                                                    \
				break;                                                                       \
			for(U64 j = 0; j < innerLen; ++j)                                                \
				src->ptrNonConst[i].ptrNonConst[j] = TEST_FILL(BITS, i * innerLen + j);      \
		}                                                                                    \
		return s_uccess;                                                                     \
	}

TEST_DEFINE_NESTED_BUILD(8)
TEST_DEFINE_NESTED_BUILD(16)
TEST_DEFINE_NESTED_BUILD(32)
TEST_DEFINE_NESTED_BUILD(64)

//Deep-copies a 3x3 outer/inner structure, checks the copy is independent of the source in every inner list,
// then frees everything.
#define TEST_LIST_COPY_UNDERLYING_WIDTH(BITS)                                                                        \
	do {                                                                                                           \
		TEST_TRACKED_ALLOC(tracked, trackedAlloc, 0);                                                              \
		const U64 outerLen = 3, innerLen = 3;                                                                      \
		ListListU##BITS src = { };                                                                                 \
		ListListU##BITS dst = { };                                                                                 \
		Bool matches = false;                                                                                       \
		Bool independent = true;                                                                                   \
		Test_assert(t, "ListListU" #BITS "_createCopyUnderlying build",                                            \
			NestedList##BITS##_build(outerLen, innerLen, &trackedAlloc, &src, e_rr) && src.length == outerLen);    \
		Test_assert(t, "ListListU" #BITS "_createCopyUnderlying deep copy",                                        \
			ListListU##BITS##_createCopyUnderlying(&src, &trackedAlloc, &dst, e_rr));                              \
		matches = dst.length == outerLen;                                                                          \
		for(U64 i = 0; matches && i < outerLen; ++i) {                                                             \
			matches = dst.ptrNonConst[i].length == innerLen;                                                       \
			for(U64 j = 0; matches && j < innerLen; ++j)                                                           \
				matches = dst.ptrNonConst[i].ptrNonConst[j] == src.ptrNonConst[i].ptrNonConst[j];                  \
		}                                                                                                          \
		Test_assert(t, "ListListU" #BITS "_createCopyUnderlying inner equal", matches);                            \
		for(U64 i = 0; i < outerLen; ++i) {                                                                        \
			const ListU##BITS##_Type before = dst.ptrNonConst[i].ptrNonConst[0];                                   \
			src.ptrNonConst[i].ptrNonConst[0] = TEST_DIRTY(BITS);                                                  \
			independent = independent && dst.ptrNonConst[i].ptrNonConst[0] == before                               \
				&& before != TEST_DIRTY(BITS);                                                                     \
		}                                                                                                          \
		Test_assert(t, "ListListU" #BITS "_createCopyUnderlying inner independent", independent);                  \
		ListListU##BITS##_freeUnderlying(&dst, &trackedAlloc);                                                     \
		ListListU##BITS##_freeUnderlying(&src, &trackedAlloc);                                                     \
		Test_assert(t, "ListListU" #BITS "_createCopyUnderlying no leak", tracked.live == 0);                      \
	}                                                                                                              \
	while(0)

//Builds a 3x3 nested list with the shared build helper, frees the underlying lists and checks the outer list is
// left valid and empty, a second free is a no-op and NULL is safe.
#define TEST_LIST_FREE_UNDERLYING(BITS)                                                                  \
	do {                                                                                                 \
		TEST_TRACKED_ALLOC(counted, countedAlloc, 0);                                                    \
		const U64 outerLen = 3, innerLen = 3;                                                            \
		ListListU##BITS lists = { };                                                 \
		Test_assert(t, "ListListU" #BITS "_freeUnderlying build",                                        \
			NestedList##BITS##_build(outerLen, innerLen, &countedAlloc, &lists, e_rr)                    \
			&& lists.length == outerLen);                                                                \
		Test_assert(t, "ListListU" #BITS "_freeUnderlying tracked", counted.live == (I64) outerLen + 1); \
		ListListU##BITS##_freeUnderlying(&lists, &countedAlloc);                                         \
		Test_assert(t, "ListListU" #BITS "_freeUnderlying outer empty", !lists.length && !lists.ptr);    \
		Test_assert(t, "ListListU" #BITS "_freeUnderlying inner freed", counted.live == 0);              \
		ListListU##BITS##_freeUnderlying(&lists, &countedAlloc);                                         \
		Test_assert(t, "ListListU" #BITS "_freeUnderlying second call no-op", counted.live == 0);        \
		ListListU##BITS##_freeUnderlying(NULL, &countedAlloc);                                           \
		Test_assert(t, "ListListU" #BITS "_freeUnderlying NULL list safe", counted.live == 0);           \
	}                                                                                                    \
	while(0)

//The failing allocator and invalid argument rows of createCopyUnderlying do not depend on the element width,
// so they run once, at width 8.
static void listCopyUnderlyingRefusals(Test *t, const Allocator *alloc, Error *e_rr) {

	const U64 outerLen = 3, innerLen = 3;
	ListListU8 src = { };
	ListListU8 dstFailOuter = { };
	ListListU8 dstFailMid = { };
	ListListU8 dstInvalid = { };
	ListListU8 emptySrc = { };
	ListListU8 busyDst = { };
	Error err = Error_none();

	TEST_TRACKED_ALLOC(tracked, trackedAlloc, 0);
	Test_assert(t, "ListListU8_createCopyUnderlying refusals build",
		NestedList8_build(outerLen, innerLen, &trackedAlloc, &src, e_rr) && src.length == outerLen
	);

	TEST_TRACKED_ALLOC(failOuter, failOuterAlloc, 1);
	err = Error_none();
	Test_assert(t, "ListListU8_createCopyUnderlying fail outer resize",
		!ListListU8_createCopyUnderlying(&src, &failOuterAlloc, &dstFailOuter, &err)
	);

	Test_assert(t, "ListListU8_createCopyUnderlying fail outer resize OOM",
		err.genericError == EGenericError_OutOfMemory
	);

	Test_assert(t, "ListListU8_createCopyUnderlying fail outer resize stopped at first call",
		failOuter.calls == 1
	);

	Test_assert(t, "ListListU8_createCopyUnderlying fail outer resize dst empty",
		!dstFailOuter.length && !dstFailOuter.ptr
	);

	Test_assert(t, "ListListU8_createCopyUnderlying fail outer resize nothing live",
		failOuter.live == 0
	);

	TEST_TRACKED_ALLOC(failMid, failMidAlloc, 3);
	err = Error_none();
	Test_assert(t, "ListListU8_createCopyUnderlying fail midway",
		!ListListU8_createCopyUnderlying(&src, &failMidAlloc, &dstFailMid, &err)
	);

	Test_assert(t, "ListListU8_createCopyUnderlying fail midway OOM",
		err.genericError == EGenericError_OutOfMemory
	);

	Test_assert(t, "ListListU8_createCopyUnderlying fail midway stopped at injected call",
		failMid.calls == 3
	);

	ListListU8_freeUnderlying(&dstFailMid, &failMidAlloc);
	Test_assert(t, "ListListU8_createCopyUnderlying fail midway leaves nothing live",
		failMid.live == 0
	);

	err = Error_none();
	Test_assert(t, "ListListU8_createCopyUnderlying NULL src",
		!ListListU8_createCopyUnderlying(NULL, alloc, &dstInvalid, &err)
	);

	Test_assert(t, "ListListU8_createCopyUnderlying NULL src error",
		err.genericError == EGenericError_NullPointer
	);

	Test_assert(t, "ListListU8_createCopyUnderlying NULL src dst untouched",
		!dstInvalid.length && !dstInvalid.ptr
	);

	err = Error_none();
	Test_assert(t, "ListListU8_createCopyUnderlying NULL dst",
		!ListListU8_createCopyUnderlying(&emptySrc, alloc, NULL, &err)
	);

	Test_assert(t, "ListListU8_createCopyUnderlying NULL dst error",
		err.genericError == EGenericError_NullPointer
	);

	TEST_TRACKED_ALLOC(busy, busyAlloc, 0);
	Test_assert(t, "ListListU8_createCopyUnderlying non-empty dst build",
		ListListU8_resize(&busyDst, 1, &busyAlloc, e_rr) && busyDst.length == 1 && busyDst.ptr
	);

	err = Error_none();
	Test_assert(t, "ListListU8_createCopyUnderlying non-empty dst",
		!ListListU8_createCopyUnderlying(&emptySrc, alloc, &busyDst, &err)
	);

	Test_assert(t, "ListListU8_createCopyUnderlying non-empty dst error",
		err.genericError == EGenericError_InvalidParameter
	);

	Test_assert(t, "ListListU8_createCopyUnderlying non-empty dst untouched",
		busyDst.length == 1 && busyDst.ptr
	);

	ListListU8_freeUnderlying(&busyDst, &busyAlloc);
	Test_assert(t, "ListListU8_createCopyUnderlying non-empty dst freed", busy.live == 0);

	ListListU8_freeUnderlying(&src, &trackedAlloc);
	Test_assert(t, "ListListU8_createCopyUnderlying refusals no leak", tracked.live == 0);
}

extern "C" void Test_listBasicUnderlying(Test *t) {

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "ListCopyUnderlying");

	//createCopyUnderlying: deep copy with independence for every inner list, for each outer element width.
	TEST_LIST_COPY_UNDERLYING_WIDTH(8);
	TEST_LIST_COPY_UNDERLYING_WIDTH(16);
	TEST_LIST_COPY_UNDERLYING_WIDTH(32);
	TEST_LIST_COPY_UNDERLYING_WIDTH(64);

	//createCopyUnderlying: the failing allocator and invalid argument rows, once at width 8.
	listCopyUnderlyingRefusals(t, alloc, e_rr);

	//createCopyUnderlying edge: an empty outer list copies to an empty outer list and allocates nothing.
	{
		TEST_TRACKED_ALLOC(counted, countedAlloc, 0);
		ListListU8 src = { };
		ListListU8 dst = { };
		Test_assert(
			t, "ListListU8_createCopyUnderlying empty outer",
			ListListU8_createCopyUnderlying(&src, &countedAlloc, &dst, e_rr)
		);

		Test_assert(t, "ListListU8_createCopyUnderlying empty outer stays empty", dst.length == 0 && !dst.ptr);
		ListListU8_freeUnderlying(&src, &countedAlloc);
		ListListU8_freeUnderlying(&dst, &countedAlloc);
		Test_assert(t, "ListListU8_createCopyUnderlying empty outer no leak", counted.live == 0);
	}

	//createCopyUnderlying edge: an empty inner list copies to an empty inner list without allocating for it.
	{
		TEST_TRACKED_ALLOC(counted, countedAlloc, 0);
		ListListU8 src = { };
		ListListU8 dst = { };
		Bool built = ListListU8_resize(&src, 2, &countedAlloc, e_rr);

		if(built)
			built = ListU8_create(3, &countedAlloc, &src.ptrNonConst[0], e_rr);
		if(built)
			for(U64 j = 0; j < 3; ++j)
				src.ptrNonConst[0].ptrNonConst[j] = TEST_FILL(8, j);
		Test_assert(t, "ListListU8_createCopyUnderlying empty inner build", built && src.length == 2);

		Test_assert(
			t, "ListListU8_createCopyUnderlying empty inner copy",
			ListListU8_createCopyUnderlying(&src, &countedAlloc, &dst, e_rr)
		);

		Test_assert(
			t, "ListListU8_createCopyUnderlying empty inner copied",
			dst.length == 2 && dst.ptrNonConst[0].length == 3 && dst.ptrNonConst[1].length == 0 &&
			!dst.ptrNonConst[1].ptr
		);

		ListListU8_freeUnderlying(&src, &countedAlloc);
		ListListU8_freeUnderlying(&dst, &countedAlloc);
		Test_assert(t, "ListListU8_createCopyUnderlying empty inner no leak", counted.live == 0);
	}

	//createCopyUnderlying edge: 65537 inner lists, the last one holding one element, so a copy loop
	// that stops at 65536 leaves the last row empty and the row below fails. Tracked allocator, nothing live after.
	{
		TEST_TRACKED_ALLOC(counted, countedAlloc, 0);
		const U64 big = 65537;
		ListListU8 src = { };
		ListListU8 dst = { };
		Bool built = ListListU8_resize(&src, big, &countedAlloc, e_rr) && src.length == big;

		if(built)
			built = ListU8_create(1, &countedAlloc, &src.ptrNonConst[65536], e_rr);
		if(built)
			src.ptrNonConst[65536].ptrNonConst[0] = 0xA5;
		Test_assert(
			t, "ListListU8_createCopyUnderlying 65537 build",
			built && src.ptrNonConst[65536].length == 1 && src.ptrNonConst[65536].ptrNonConst[0] == 0xA5
		);

		Test_assert(
			t, "ListListU8_createCopyUnderlying 65537 copy",
			ListListU8_createCopyUnderlying(&src, &countedAlloc, &dst, e_rr) && dst.length == big
		);

		Test_assert(
			t, "ListListU8_createCopyUnderlying 65537 last inner copied",
			dst.ptrNonConst[65536].length == 1 && dst.ptrNonConst[65536].ptrNonConst[0] == 0xA5
		);

		ListListU8_freeUnderlying(&src, &countedAlloc);
		ListListU8_freeUnderlying(&dst, &countedAlloc);
		Test_assert(t, "ListListU8_createCopyUnderlying 65537 no leak", counted.live == 0);
	}

	Test_setModule(t, "ListFreeUnderlying");

	//freeUnderlying: inner lists freed, outer list left valid and empty, second call is a no-op, for each width.
	TEST_LIST_FREE_UNDERLYING(8);
	TEST_LIST_FREE_UNDERLYING(16);
	TEST_LIST_FREE_UNDERLYING(32);
	TEST_LIST_FREE_UNDERLYING(64);
}
