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

//types/container/allocation_buffer.c

#include "types/container/list_impl.h"
#include "types/container/allocation_buffer.h"
#include "types/base/allocator.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"

TListImpl(AllocationBufferBlock);

Bool AllocationBuffer_create(const AllocationBufferCreate *create, Bool isVirtual, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = NULL;

	if(!create || !create->allocationBuffer || !create->size)
		retError(clean, Error_nullPointer(
			0, "AllocationBuffer_create()::create, create->size or create->allocationBuffer is NULL"
		));

	if(create->allocationBuffer->allocations.ptr)
		retError(clean, Error_invalidOperation(
			0, "AllocationBuffer_create()::allocationBuffer isn't NULL, might indicate memleak"
		));

	if(create->size >> 48)
		retError(clean, Error_invalidParameter(
			0, 0, "AllocationBuffer_create()::size is out of bounds (should be max 48-bit, as Buffer length is)"
		));

	if (!isVirtual) {

		if(create->baseAlignment)
			gotoIfError3(clean, Buffer_createEmptyBytesAligned(
				create->size, create->baseAlignment, 0, create->alloc, &create->allocationBuffer->buffer, e_rr
			));

		else
			gotoIfError3(clean, Buffer_createEmptyBytes(
				create->size, create->alloc, &create->allocationBuffer->buffer, e_rr
			));
	}

	else create->allocationBuffer->buffer = Buffer_createVirtualRefConst(create->size);

	create->allocationBuffer->nonLinearAlignment = create->nonLinearAlignment;
	create->allocationBuffer->baseAlignment = create->baseAlignment;
	alloc = create->alloc;

	gotoIfError3(clean, ListAllocationBufferBlock_reserve(
		&create->allocationBuffer->allocations, create->initialBlockCapacity ? create->initialBlockCapacity : 16,
		alloc, e_rr
	));

clean:

	if (alloc && !s_uccess) {
		Buffer_free(&create->allocationBuffer->buffer, alloc);        //Ignores if !ptr
		*create->allocationBuffer = (AllocationBuffer){ 0 };
	}

	return s_uccess;
}

Bool AllocationBuffer_createRefFromRegion(const AllocationBufferCreate *create, const Buffer origin, U64 offset, Error *e_rr) {

	Bool s_uccess = true;
	Bool alloc = false;

	if(!create || !create->allocationBuffer || !create->size)
		retError(clean, Error_nullPointer(
			create && !create->size ? 2 : 3, "AllocationBuffer_createRefFromRegion()::size or allocationBuffer is NULL"
		));

	if(create->allocationBuffer->allocations.ptr)
		retError(clean, Error_invalidOperation(
			0, "AllocationBuffer_createRefFromRegion()::allocationBuffer isn't NULL, might indicate memleak"
		));

	if(create->baseAlignment && (create->baseAlignment & (create->baseAlignment - 1)))
		retError(clean, Error_invalidParameter(
			0, 3, "AllocationBuffer_createRefFromRegion()::baseAlignment is not a power of two"
		));

	if (
		create->baseAlignment &&
		((U64) (const void*) origin.ptr + offset) % create->baseAlignment
	)
		retError(clean, Error_invalidParameter(
			0, 2, "AllocationBuffer_createRefFromRegion()::origin.ptr + offset is not a multiple of baseAlignment"
		));

	gotoIfError3(clean, Buffer_createSubset(origin, offset, create->size, false, &create->allocationBuffer->buffer, e_rr));

	create->allocationBuffer->nonLinearAlignment = create->nonLinearAlignment;
	create->allocationBuffer->baseAlignment = create->baseAlignment;
	alloc = true;

	gotoIfError3(clean, ListAllocationBufferBlock_reserve(
		&create->allocationBuffer->allocations, create->initialBlockCapacity ? create->initialBlockCapacity : 16,
		create->alloc, e_rr
	));

clean:

	if (alloc && !s_uccess)
		*create->allocationBuffer = (AllocationBuffer){ 0 };

	return s_uccess;
}

void AllocationBuffer_free(AllocationBuffer *allocationBuffer, const Allocator *alloc) {

	if (!allocationBuffer)
		return;

	Buffer_free(&allocationBuffer->buffer, alloc);        //Ignores if !ptr
	ListAllocationBufferBlock_free(&allocationBuffer->allocations, alloc);
	*allocationBuffer = (AllocationBuffer) { 0 };
}

static inline U64 AllocationBufferBlock_getStart(AllocationBufferBlock block) {
	return block.startAndNonLinearAndFree << 2 >> 2;
}

static inline U64 AllocationBufferBlock_size(AllocationBufferBlock block) {
	return block.end - AllocationBufferBlock_getStart(block);
}

static inline U64 AllocationBufferBlock_isFree(AllocationBufferBlock block) {
	return block.startAndNonLinearAndFree >> 63;
}

static inline Bool AllocationBufferBlock_isNonLinear(AllocationBufferBlock block) {
	return (block.startAndNonLinearAndFree >> 62) & 1;
}

static inline U64 AllocationBufferBlock_getCenter(AllocationBufferBlock block) {
	return (AllocationBufferBlock_getStart(block) + block.end) >> 1;
}

static inline U64 AllocationBufferBlock_alignTo(U64 a, U64 alignment) {
	return alignment ? (a + alignment - 1) / alignment * alignment : a;
}

static inline U64 AllocationBufferBlock_alignToBackwards(U64 a, U64 alignment) {
	return alignment ? a / alignment * alignment : a;
}

static inline U64 AllocationBufferBlock_getAligned(AllocationBufferBlock block) {
	return AllocationBufferBlock_alignTo(AllocationBufferBlock_getStart(block), block.alignment);
}

#ifndef NDEBUG
	Bool AllocationBuffer_validate(const AllocationBuffer *allocationBuffer) {

		if(!allocationBuffer || !allocationBuffer->allocations.ptr)
			return false;

		const ListAllocationBufferBlock blocks = allocationBuffer->allocations;
		const U64 length = Buffer_length(allocationBuffer->buffer);

		if(blocks.length > GenericList_capacity(ListAllocationBufferBlock_toList(blocks)))
			return false;

		Bool previousFree = false;

		for(U64 i = 0; i < blocks.length; ++i) {

			const AllocationBufferBlock block = blocks.ptr[i];
			const U64 start = AllocationBufferBlock_getStart(block);
			const Bool isFree = AllocationBufferBlock_isFree(block);

			if (
				start >= block.end || block.end > length || (i && start != blocks.ptr[i - 1].end) ||
				!block.alignment || block.alignment - 1 > U64_MAX - start ||
				AllocationBufferBlock_getAligned(block) >= block.end ||
				(isFree && (!i || previousFree || i + 1 == blocks.length))
			)
				return false;

			previousFree = isFree;
		}

		return true;
	}
#endif

//A virtual AllocationBuffer has no memory behind it: its base is NULL and the addresses it hands back are
// really offsets into a heap that lives somewhere else, which is the whole point of Buffer_createVirtualRefConst.
//Offsetting a null pointer is undefined even by zero, and every allocation here offsets the base, so the
// arithmetic goes through integers and converts back once at the end.
//Converting a pointer to an integer is implementation defined rather than undefined, which is what makes this
// well defined where the plain pointer arithmetic it replaces was not.

static inline U64 AllocationBuffer_addr(const U8 *ptr) { return (U64) (const void*) ptr; }

static inline const U8 *AllocationBuffer_at(const U8 *base, U64 offset) {
	return (const U8*) (AllocationBuffer_addr(base) + offset);
}

static inline Bool AllocationBufferBlock_isSame(AllocationBufferBlock block, const U8 *start, const U8 *ptr) {
	const U64 blockStart = AllocationBufferBlock_getStart(block);
	const U64 aligned = AllocationBufferBlock_getAligned(block);
	const U64 base = AllocationBuffer_addr(start), loc = AllocationBuffer_addr(ptr);

	//Only a held block, and only where it holds: rounded up past its end, the start of the NEXT block is reached

	return
		!AllocationBufferBlock_isFree(block) &&
		(loc == base + blockStart || (loc == base + aligned && aligned < block.end));
}

Bool AllocationBuffer_allocateAndFillBlock(
	const AllocationBufferAllocate *allocate,
	const Buffer data,
	U8 **result,
	Error *e_rr
) {

	Bool s_uccess = true;
	const U8 *defaultPtr = (U8*) 1, *ptr = defaultPtr;

	if(!allocate || !allocate->allocationBuffer || !allocate->allocationBuffer->buffer.ptr || !result)
		retError(clean, Error_nullPointer(
			!allocate->allocationBuffer ? 0 : (!allocate->allocationBuffer->buffer.ptr ? 0 : 4),
			"AllocationBuffer_allocateAndFillBlock()::allocate or allocate->allocationBuffer is NULL"
		));
	
	gotoIfError3(clean, AllocationBuffer_allocateBlock(allocate, Buffer_length(data), &ptr, e_rr));

	Buffer_memcpy(Buffer_createRef((U8*) ptr, Buffer_length(data)), data);
	*result = (U8*) ptr;

clean:

	if (!s_uccess && ptr != defaultPtr)        //Touch pointer so it can be checked if blocks are all gone or not.
		*result = NULL;

	return s_uccess;
}

Bool AllocationBuffer_allocateBlock(const AllocationBufferAllocate *allocate, U64 size, const U8 **result, Error *e_rr) {

	Bool s_uccess = true;

	if (!allocate || !allocate->allocationBuffer || !size || !allocate->alignment || !result)
		retError(clean, Error_nullPointer(
			!result ? 2 : (!size ? 1 : 0),
			"AllocationBuffer_allocateBlock()::allocate, allocate->allocationBuffer, result or size or alignment is 0/NULL"
		));

	AllocationBuffer *allocationBuffer = allocate->allocationBuffer;
	const U64 alignment = allocate->alignment;
	const Bool isNonLinearResource = allocate->isNonLinearResource;
	const Allocator *alloc = allocate->alloc;

	if(*result && *result != (const U8*) 1)
		retError(clean, Error_invalidParameter(
			4, 0, "AllocationBuffer_allocateBlock()::*result is not NULL, might indicate memleak"
		));

	if(((size >> 48) || (alignment >> 48)) && allocationBuffer->buffer.ptr)
		retError(clean, Error_outOfBounds(
			size >> 48 ? 2 : 1, size >> 48 ? size : alignment, (U64) 1 << 48,
			"AllocationBuffer_allocateBlock()::size or alignment is out of bounds (should be max 48-bit)"
		));

	const U64 len = Buffer_length(allocationBuffer->buffer);

	if(size > len || alignment > len) {
		*result = NULL;
		retError(clean, Error_outOfBounds(
			size > len ? 1 : 2, size > len ? size : alignment, len,
			"AllocationBuffer_allocateBlock()::size or alignment is bigger than allocationBuffer->buffer"
		));
	}

	if(allocationBuffer->buffer.ptr && allocationBuffer->baseAlignment && alignment > allocationBuffer->baseAlignment) {
		*result = NULL;
		retError(clean, Error_invalidParameter(
			2, 0, "AllocationBuffer_allocateBlock()::alignment is bigger than the buffer's baseAlignment"
		));
	}

	//One reservation up front: a split adds at most two blocks, so the inserts below cannot fail once this
	// has room, and geometric growth keeps the reallocations rare.

	if (
		allocationBuffer->allocations.length + 2 >
		GenericList_capacity(ListAllocationBufferBlock_toList(allocationBuffer->allocations))
	)
		gotoIfError3(clean, ListAllocationBufferBlock_reserve(
			&allocationBuffer->allocations, (allocationBuffer->allocations.length + 2) * 3 / 2,
			allocate->alloc, e_rr
		));

	//No allocations?
	//We start at the front, it's always aligned

	if (ListAllocationBufferBlock_empty(allocationBuffer->allocations)) {

		const AllocationBufferBlock v = (AllocationBufferBlock) {
			.startAndNonLinearAndFree = (U64) isNonLinearResource << 62,
			.end = size,
			.alignment = alignment
		};

		gotoIfError3(clean, ListAllocationBufferBlock_pushBack(&allocationBuffer->allocations, v, allocate->alloc, e_rr));

		*result = allocationBuffer->buffer.ptr;
		goto clean;
	}

	//Grab area behind last allocation to see if there's still space

	const AllocationBufferBlock last = *ListAllocationBufferBlock_last(allocationBuffer->allocations);

	U64 nonLinearAlignment = U64_max(allocationBuffer->nonLinearAlignment, alignment);
	Bool mismatchAlignment = AllocationBufferBlock_isNonLinear(last) != isNonLinearResource;
	U64 nextAlignment = mismatchAlignment ? nonLinearAlignment : alignment;

	const U64 lastAlign = AllocationBufferBlock_alignTo(last.end, nextAlignment);

	if (lastAlign + size <= len) {

		const AllocationBufferBlock v = (AllocationBufferBlock) {
			.startAndNonLinearAndFree = last.end | ((U64) isNonLinearResource << 62),
			.end = lastAlign + size,
			.alignment = nextAlignment
		};

		gotoIfError3(clean, ListAllocationBufferBlock_pushBack(&allocationBuffer->allocations, v, alloc, e_rr));

		*result = AllocationBuffer_at(allocationBuffer->buffer.ptr, lastAlign);
		goto clean;
	}

	//Grab area before first allocation to see if there's still space

	const AllocationBufferBlock first = *allocationBuffer->allocations.ptr;
	U64 firstOff = AllocationBufferBlock_getStart(first);

	mismatchAlignment = AllocationBufferBlock_isNonLinear(first) != isNonLinearResource;

	if (size <= firstOff && (!mismatchAlignment || !(firstOff & (allocationBuffer->nonLinearAlignment - 1)))) {

		const AllocationBufferBlock v = (AllocationBufferBlock) {

			.startAndNonLinearAndFree =
				AllocationBufferBlock_alignToBackwards(firstOff - size, alignment) | ((U64) isNonLinearResource << 62),

			.end = firstOff,
			.alignment = alignment
		};

		gotoIfError3(clean, ListAllocationBufferBlock_pushFront(&allocationBuffer->allocations, v, alloc, e_rr));

		*result = AllocationBuffer_at(allocationBuffer->buffer.ptr, AllocationBufferBlock_getStart(v));
		goto clean;
	}

	//Try to find an empty spot in between.
	//This technically makes it not a ring buffer, but it mostly functions like one

	for (U64 i = 0, j = allocationBuffer->allocations.length; i < j; ++i) {

		AllocationBufferBlock *b = &allocationBuffer->allocations.ptrNonConst[i], v = *b;

		if(!AllocationBufferBlock_isFree(v))
			continue;

		U64 vstart = AllocationBufferBlock_getStart(v);

		if (size <= AllocationBufferBlock_size(v)) {

			//See if the buffer can hold this aligned as well.
			//Linearity is the neighbour's: a free range's own flag is whatever was freed there last.

			mismatchAlignment =
				i && AllocationBufferBlock_isNonLinear(allocationBuffer->allocations.ptr[i - 1]) != isNonLinearResource;
			nextAlignment = mismatchAlignment ? nonLinearAlignment : alignment;
			U64 aligned = AllocationBufferBlock_alignTo(vstart, nextAlignment);

			if(aligned + size > v.end)
				continue;

			//Also make sure that if our next block mismatches type but isn't aligned to allocationBuffer->nonLinearAlignment
			// that we skip checking this spot

			if (i + 1 < j) {

				const AllocationBufferBlock *next = &allocationBuffer->allocations.ptrNonConst[i + 1];
				
				if (
					AllocationBufferBlock_isNonLinear(*next) != isNonLinearResource &&
					(AllocationBufferBlock_getStart(*next) & (allocationBuffer->nonLinearAlignment - 1))
				)
					continue;
			}

			//We only split if >33% is left over.
			//Otherwise, we scoop up the entire block.
			//This is to avoid tiny areas left over, causing the ring buffer portion to become slower.

			if (size * 4 / 3 >= AllocationBufferBlock_size(v)) {
				b->startAndNonLinearAndFree &= ~((U64) 3 << 62);
				b->startAndNonLinearAndFree |= (U64) isNonLinearResource << 62;
				b->alignment = nextAlignment;
				*result = AllocationBuffer_at(allocationBuffer->buffer.ptr, aligned);
				goto clean;
			}

			//Splitting the buffer, ideally if we're near the back of the buffer
			// we want to put the empty buffer at the back too.
			//This will make it easier for blocks at the end to merge.

			if (AllocationBufferBlock_getCenter(v) >= (len / 2)) {

				if(aligned + size != v.end) {

					const AllocationBufferBlock empty = (AllocationBufferBlock) {
						.startAndNonLinearAndFree = (aligned + size) | ((U64) 1 << 63),
						.end = v.end,
						.alignment = 1
					};

					gotoIfError3(clean, ListAllocationBufferBlock_insert(
						&allocationBuffer->allocations, i + 1, empty, alloc, e_rr
					));
				}

				//Occupied

				v.startAndNonLinearAndFree &= ~((U64) 3 << 62);
				v.startAndNonLinearAndFree |= (U64) isNonLinearResource << 62;
				v.end = aligned + size;
				v.alignment = nextAlignment;        //What aligned came from, so a free finds it again

				allocationBuffer->allocations.ptrNonConst[i] = v;
				*result = AllocationBuffer_at(allocationBuffer->buffer.ptr, aligned);
				goto clean;
			}

			aligned = AllocationBufferBlock_alignToBackwards(v.end - size, nextAlignment);

			if(aligned < AllocationBufferBlock_getStart(v))
				continue;

			if(aligned != AllocationBufferBlock_getStart(v)) {

				//Try to split near the front

				const AllocationBufferBlock empty = (AllocationBufferBlock) {
					.startAndNonLinearAndFree = ((U64) 1 << 63) | AllocationBufferBlock_getStart(v),
					.end = aligned,
					.alignment = 1
				};

				gotoIfError3(clean, ListAllocationBufferBlock_insert(&allocationBuffer->allocations, i, empty, alloc, e_rr));
			}

			const Bool spaceLeft = aligned != AllocationBufferBlock_getStart(v);

			//Rounding down can leave a tail behind it, which stays free rather than lost

			if(aligned + size != v.end) {

				const AllocationBufferBlock tail = (AllocationBufferBlock) {
					.startAndNonLinearAndFree = ((U64) 1 << 63) | (aligned + size),
					.end = v.end,
					.alignment = 1
				};

				gotoIfError3(clean, ListAllocationBufferBlock_insert(
					&allocationBuffer->allocations, i + spaceLeft + 1, tail, alloc, e_rr
				));
			}

			//The free range's alignment is whoever lived there last, so it's replaced; start is exact here

			v.startAndNonLinearAndFree = aligned | ((U64) isNonLinearResource << 62);
			v.end = aligned + size;
			v.alignment = 1;

			allocationBuffer->allocations.ptrNonConst[i + spaceLeft] = v;
			*result = AllocationBuffer_at(allocationBuffer->buffer.ptr, aligned);
			goto clean;
		}
	}

	*result = NULL;                    //Write null so out of memory can be detected
	retError(clean, Error_outOfMemory(0, "AllocationBuffer_allocateBlock() out of memory"));

clean:
	return s_uccess;
}

Bool AllocationBuffer_freeBlock(AllocationBuffer *allocationBuffer, const U8 *ptr) {

	if(!allocationBuffer)
		return false;

	//Same reason as the helpers above: a virtual buffer's base is NULL, so this is a range check on offsets.
	//A ptr below the base underflows to a huge offset and still fails the length test, which is the answer the
	// two sided pointer comparison gave, so the invalid-ptr no-ops behave exactly as before.

	const U64 offset = AllocationBuffer_addr(ptr) - AllocationBuffer_addr(allocationBuffer->buffer.ptr);

	if(offset >= Buffer_length(allocationBuffer->buffer) || !allocationBuffer->allocations.length)
		return false;

	//A block's aligned start always lies inside its own block, so the only block that can hold the offset is
	// the last one starting at or before it; the start bits are sorted, so a binary search finds it.

	U64 lo = 0, hi = allocationBuffer->allocations.length;

	while(lo < hi) {

		const U64 mid = lo + (hi - lo) / 2;

		if(AllocationBufferBlock_getStart(allocationBuffer->allocations.ptr[mid]) <= offset)
			lo = mid + 1;

		else hi = mid;
	}

	if(!lo)
		return false;

	AllocationBufferBlock *p = &allocationBuffer->allocations.ptrNonConst[lo - 1];

	if(!AllocationBufferBlock_isSame(*p, allocationBuffer->buffer.ptr, ptr))
		return false;

	p->startAndNonLinearAndFree |= (U64) 1 << 63;        //Free up
	U64 self = lo - 1;

	//Merge freed right blocks until they're gone

	AllocationBufferBlock *tmp;

	while (
		self + 1 < allocationBuffer->allocations.length &&
		AllocationBufferBlock_isFree(
			*(tmp = &allocationBuffer->allocations.ptrNonConst[self + 1])
		)
	) {
		p->end = tmp->end;
		ListAllocationBufferBlock_popLocation(&allocationBuffer->allocations, self + 1, NULL, NULL);
	}

	//Merge freed left blocks until they're gone

	while (
		self &&
		AllocationBufferBlock_isFree(
			*(tmp = &allocationBuffer->allocations.ptrNonConst[self - 1])
		)
	) {
		tmp->end = p->end;
		ListAllocationBufferBlock_popLocation(&allocationBuffer->allocations, self, NULL, NULL);
		--self;
	}

	//Check if it's the first block, so it can be popped

	if (
		allocationBuffer->allocations.length &&
		AllocationBufferBlock_isFree(*allocationBuffer->allocations.ptr)
	)
		ListAllocationBufferBlock_popFront(&allocationBuffer->allocations, NULL, NULL);

	//Check if it's the last block, so it can be popped

	if (
		allocationBuffer->allocations.length &&
		AllocationBufferBlock_isFree(*ListAllocationBufferBlock_last(allocationBuffer->allocations))
	)
		ListAllocationBufferBlock_popBack(&allocationBuffer->allocations, NULL, NULL);

	return true;
}

void AllocationBuffer_freeAll(AllocationBuffer *allocationBuffer) {
	ListAllocationBufferBlock_clear(&allocationBuffer->allocations, NULL);
}
