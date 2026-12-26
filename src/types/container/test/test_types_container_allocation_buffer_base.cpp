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

//types/container/test/test_types_container_allocation_buffer_base.cpp

#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/allocation_buffer.h"
	#include "types/base/allocator.h"
}}

using namespace oxc::c;

static Bool Test_baseCreate(
	Test *t,
	AllocationBuffer *ab,
	U64 size,
	U64 baseAlignment,
	U64 initialBlockCapacity,
	Error *e_rr
) {

	const AllocationBufferCreate create = {
		.size                 = size,
		.baseAlignment        = baseAlignment,
		.initialBlockCapacity = initialBlockCapacity,
		.alloc                = t->alloc,
		.allocationBuffer     = ab
	};

	return AllocationBuffer_create(&create, false, e_rr);
}

static const U8 *Test_baseAlloc(Test *t, AllocationBuffer *ab, U64 size, U64 alignment) {

	const AllocationBufferAllocate allocate = {
		.allocationBuffer    = ab,
		.alignment           = alignment,
		.isNonLinearResource = false,
		.alloc               = t->alloc
	};

	const U8 *result = NULL;

	if(!AllocationBuffer_allocateBlock(&allocate, size, &result, &t->err))
		return NULL;

	return result;
}

//freeBlock rows: the binary search has to find the block a pointer belongs to, and refuse everything else.

static void Test_baseFree(Test *t) {

	Test_setModule(t, "AllocationBuffer freeBlock results");

	AllocationBuffer ab = {};

	if(!Test_assert(t, "baseFreeCreate", Test_baseCreate(t, &ab, 1024, 0, 0, &t->err)))
		return;

	const U8 *held = Test_baseAlloc(t, &ab, 64, 1);
	Test_assert(t, "baseFreeHeld", held);

	Test_assert(t, "freeInsideBlockFalse", !AllocationBuffer_freeBlock(&ab, held + 1));

	Test_assert(t, "freeUnderflowFalse", !AllocationBuffer_freeBlock(&ab, ab.buffer.ptr - 1));

	Test_assert(t, "freeOverflowFalse", !AllocationBuffer_freeBlock(&ab, ab.buffer.ptr + Buffer_length(ab.buffer)));

	Test_assert(t, "freeHeldTrue", AllocationBuffer_freeBlock(&ab, held));

	//Three blocks, free the middle one, then free its pointer a second time

	const U8 *a = Test_baseAlloc(t, &ab, 64, 1);
	const U8 *b = Test_baseAlloc(t, &ab, 64, 1);
	const U8 *c = Test_baseAlloc(t, &ab, 64, 1);
	Test_assert(t, "baseFreeAllocA", a);
	Test_assert(t, "baseFreeAllocB", b);
	Test_assert(t, "baseFreeAllocC", c);

	Test_assert(t, "freeHoleFirst", AllocationBuffer_freeBlock(&ab, b));

	Test_assert(t, "freeHoleFalse", !AllocationBuffer_freeBlock(&ab, b));

	//Freeing the first block pops it, so freeing it again has to be refused

	Test_assert(t, "freePoppedFrontTrue", AllocationBuffer_freeBlock(&ab, a));

	Test_assert(t, "freePoppedFrontFalse", !AllocationBuffer_freeBlock(&ab, a));

	AllocationBuffer_free(&ab, t->alloc);

	//A block placed at its alignment after a short block is freed by its aligned pointer

	AllocationBuffer ab2 = {};

	if(!Test_assert(t, "baseFreeAlignedCreate", Test_baseCreate(t, &ab2, 1024, 0, 0, &t->err)))
		return;

	Test_baseAlloc(t, &ab2, 100, 1);
	const U8 *aligned = Test_baseAlloc(t, &ab2, 64, 256);
	Test_assert(t, "baseFreeAlignedAlloc", aligned);

	Test_assert(t, "freeAlignedStartTrue", AllocationBuffer_freeBlock(&ab2, aligned));

	AllocationBuffer_free(&ab2, t->alloc);

	//200 blocks, free every second one from the back; every free has to find its block

	AllocationBuffer ab3 = {};

	if(!Test_assert(t, "baseFreeManyCreate", Test_baseCreate(t, &ab3, 64 * 256, 0, 0, &t->err)))
		return;

	const U8 *ptrs[200];
	U64 allocCount = 0;

	for(U64 i = 0; i < 200; ++i) {
		ptrs[i] = Test_baseAlloc(t, &ab3, 64, 1);
		allocCount += ptrs[i] != nullptr ? 1 : 0;
	}

	Test_assert(t, "freeManyBlocksAlloc", allocCount == 200);

	U64 freeCount = 0;

	for(U64 i = 0; i < 100; ++i)
		freeCount += AllocationBuffer_freeBlock(&ab3, ptrs[199 - 2 * i]) ? 1 : 0;

	Test_assert(t, "freeManyBlocks", freeCount == 100);

#ifndef NDEBUG
	Test_assert(t, "freeManyBlocksValidate", AllocationBuffer_validate(&ab3));
#endif

	AllocationBuffer_free(&ab3, t->alloc);

	//Virtual buffers answer the same with offsets: a held block frees true, a past-end offset false

	AllocationBuffer abv = {};

	const AllocationBufferCreate virtualCreate = {
		.size               = 1024,
		.alloc              = t->alloc,
		.allocationBuffer   = &abv
	};

	if(!Test_assert(t, "baseFreeVirtualCreate", AllocationBuffer_create(&virtualCreate, true, &t->err)))
		return;

	const U8 *vp = Test_baseAlloc(t, &abv, 64, 1);
	Test_assert(t, "baseFreeVirtualAllocOffsetZero", !vp);

	Test_assert(t, "baseFreeVirtualSecond", Test_baseAlloc(t, &abv, 256, 1));

	Test_assert(t, "freeVirtualTrue", AllocationBuffer_freeBlock(&abv, vp));

	Test_assert(t, "freeVirtualPastEndFalse", !AllocationBuffer_freeBlock(&abv, (const U8*) (U64) 2000));

	AllocationBuffer_free(&abv, t->alloc);
}

//baseAlignment rows: the data buffer itself is aligned, and blocks may not ask for more than it is.

static void Test_baseAlignment(Test *t) {

	Test_setModule(t, "AllocationBuffer baseAlignment");

	AllocationBuffer ab = {};

	if(!Test_assert(t, "baseAlignmentCreate", Test_baseCreate(t, &ab, 4096, 64, 0, &t->err)))
		return;

	Test_assert(t, "baseAlignmentPointerBuffer", !((U64) (const void*) ab.buffer.ptr % 64));

	Test_assert(t, "baseAlignmentShortBlock", Test_baseAlloc(t, &ab, 8, 1));

	const U8 *p = Test_baseAlloc(t, &ab, 64, 64);
	Test_assert(t, "baseAlignmentPointerAlloc", p);
	Test_assert(t, "baseAlignmentPointerResult", !((U64) (const void*) p % 64));

	const AllocationBufferAllocate allocate = {
		.allocationBuffer    = &ab,
		.alignment           = 128,
		.isNonLinearResource = false,
		.alloc               = t->alloc
	};

	Error err = Error_none();
	const U8 *tooBig = (const U8*) 1;

	Test_assert(t, "baseAlignmentTooBigRefused", !AllocationBuffer_allocateBlock(&allocate, 64, &tooBig, &err));
	Test_assert(t, "baseAlignmentTooBigNullResult", !tooBig);
	Test_assert(t, "baseAlignmentTooBigError", err.paramId == 2 && err.errorSubId == 0);

	AllocationBuffer_free(&ab, t->alloc);

	//baseAlignment 0 puts no limit on the alignment

	AllocationBuffer ab2 = {};

	if(!Test_assert(t, "baseAlignmentZeroCreate", Test_baseCreate(t, &ab2, 4096, 0, 0, &t->err)))
		return;

	Test_assert(t, "baseAlignmentZeroKeeps", Test_baseAlloc(t, &ab2, 64, 128));

	AllocationBuffer_free(&ab2, t->alloc);

	//3 is not a power of two and 256 is over BUFFER_ALIGN_MAX

	AllocationBuffer bad = {};
	Error errBad = Error_none();
	Test_assert(t, "baseAlignmentBadValue3", !Test_baseCreate(t, &bad, 1024, 3, 0, &errBad));
	Test_assert(t, "baseAlignmentBadValue3Error", errBad.genericError == EGenericError_InvalidParameter);

	AllocationBuffer bad2 = {};
	Error errBad2 = Error_none();
	Test_assert(t, "baseAlignmentBadValue256", !Test_baseCreate(t, &bad2, 1024, 256, 0, &errBad2));
	Test_assert(t, "baseAlignmentBadValue256Error", errBad2.genericError == EGenericError_InvalidParameter);

	AllocationBuffer_free(&bad, t->alloc);
	AllocationBuffer_free(&bad2, t->alloc);

	//createRefFromRegion refuses an origin offset that is not a multiple of baseAlignment

	alignas(64) U8 data[128];
	const Buffer origin = Buffer_createRef(data, sizeof(data));

	AllocationBuffer region = {};

	const AllocationBufferCreate create = {
		.size                 = 64,
		.baseAlignment        = 64,
		.alloc                = t->alloc,
		.allocationBuffer     = &region
	};

	Error errRegion = Error_none();
	Test_assert(t, "regionMisaligned", !AllocationBuffer_createRefFromRegion(&create, origin, 8, &errRegion));
	Test_assert(t, "regionMisalignedError", errRegion.paramId == 0 && errRegion.errorSubId == 2);

	AllocationBufferCreate createBadAlign = {
		.size                 = 64,
		.baseAlignment        = 3,
		.alloc                = t->alloc,
		.allocationBuffer     = &region
	};

	Error errRegionBad = Error_none();
	Test_assert(t, "regionBadPower", !AllocationBuffer_createRefFromRegion(&createBadAlign, origin, 0, &errRegionBad));
	Test_assert(t, "regionBadPowerError", errRegionBad.paramId == 0 && errRegionBad.errorSubId == 3);

	AllocationBuffer_free(&region, t->alloc);

	AllocationBuffer regionOk = {};

	const AllocationBufferCreate createOk = {
		.size                 = 64,
		.baseAlignment        = 64,
		.alloc                = t->alloc,
		.allocationBuffer     = &regionOk
	};

	Error errRegionOk = Error_none();
	Test_assert(t, "regionAligned", AllocationBuffer_createRefFromRegion(&createOk, origin, 0, &errRegionOk));

	AllocationBuffer_free(&regionOk, t->alloc);
}

//initialBlockCapacity rows: create reserves it once, and a full list makes allocateBlock fail without touching state.

static void Test_baseCapacity(Test *t) {

	Test_setModule(t, "AllocationBuffer initialBlockCapacity");

	AllocationBuffer ab = {};

	if(!Test_assert(t, "initialCapacityCreate", Test_baseCreate(t, &ab, 4096, 0, 64, &t->err)))
		return;

	Test_assert(t, "initialCapacity", GenericList_capacity(ListAllocationBufferBlock_toList(ab.allocations)) >= 64);

	AllocationBuffer_free(&ab, t->alloc);

	//initialBlockCapacity 4 fits exactly three blocks; the fourth has to fail on a dead allocator

	AllocationBuffer ab2 = {};

	if(!Test_assert(t, "reserveFirstCreate", Test_baseCreate(t, &ab2, 4096, 0, 4, &t->err)))
		return;

	Test_assert(t, "reserveFirstA", Test_baseAlloc(t, &ab2, 1, 1));
	Test_assert(t, "reserveFirstB", Test_baseAlloc(t, &ab2, 1, 1));
	Test_assert(t, "reserveFirstC", Test_baseAlloc(t, &ab2, 1, 1));

	const Allocator failing = {};

	const AllocationBufferAllocate allocate = {
		.allocationBuffer    = &ab2,
		.alignment           = 1,
		.isNonLinearResource = false,
		.alloc               = &failing
	};

	Error err = Error_none();
	const U8 *result = (const U8*) 1;

	Test_assert(t, "reserveFirstRefused", !AllocationBuffer_allocateBlock(&allocate, 1, &result, &err));
	Test_assert(t, "reserveFirstCount", ab2.allocations.length == 3);

#ifndef NDEBUG
	Test_assert(t, "reserveFirstValidate", AllocationBuffer_validate(&ab2));
#endif

	AllocationBuffer_free(&ab2, t->alloc);
}

extern "C" void Test_allocationBufferBase(Test *t) {
	Test_baseFree(t);
	Test_baseAlignment(t);
	Test_baseCapacity(t);
}
