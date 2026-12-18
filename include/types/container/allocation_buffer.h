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

//types/container/allocation_buffer.h

#pragma once
#include "types/container/list.h"
#include "types/base/buffer_base.h"

#ifdef __cplusplus
	extern "C" {
#endif

//An allocation buffer functions mostly like a ring buffer,
// but it falls back to a normal block buffer if it can't allocate in O(1) (e.g. space at back or front is unavailable).
//This means it can be used for both purposes.
//
//"Non linear" is a flag that can be used for Vulkan when textures and buffers are placed closely together.
//In that case, the block's alignment isn't the only one that is important, but also the buffer's nonLinearAlignment is.
//If a non linear buffer is next to a linear buffer it needs to introduce this extra padding.

typedef struct AllocationBufferBlock {
	U64 startAndNonLinearAndFree;    //1 bit isFree, 1 bit isNonLinear, 62 bit start
	U64 end, alignment;
} AllocationBufferBlock;

TList(AllocationBufferBlock);

typedef struct AllocationBuffer {
	Buffer buffer;                            //Our data buffer
	ListAllocationBufferBlock allocations;
	U64 nonLinearAlignment;                    //Padding between linear and non linear allocations
	U64 baseAlignment;                         //The data buffer's own alignment; 0 leaves the base as it comes
} AllocationBuffer;

typedef struct AllocationBufferCreate {
	U64 size;
	U64 nonLinearAlignment;
	U64 baseAlignment;                         //0 leaves the base as it comes; a power of two aligns it, create up to 128
	U64 initialBlockCapacity;                  //The block list's first capacity; 0 takes 16
	const Allocator *alloc;
	AllocationBuffer *allocationBuffer;
} AllocationBufferCreate;

//An allocationBuffer that was already created (its block list is allocated) is refused and left as it was.
//isVirtual allocates no memory: buffer.ptr stays NULL and the pointers handed out are offsets from NULL;
// baseAlignment is stored but not checked there. A non virtual buffer with baseAlignment != 0 has its data
// buffer aligned to baseAlignment, so the addresses handed out carry that alignment themselves.
Bool AllocationBuffer_create(const AllocationBufferCreate *create, Bool isVirtual, Error *e_rr);

//The region is a view into origin: nothing is copied and nothing is owned, so AllocationBuffer_free on the
// buffer leaves origin alone. baseAlignment must be a power of two; with baseAlignment != 0 the address
// origin.ptr + offset must be a multiple of it, or the call fails.
Bool AllocationBuffer_createRefFromRegion(const AllocationBufferCreate *create, const Buffer origin, U64 offset, Error *e_rr);

//Frees the data buffer and every block with the allocator that created the buffer; a NULL allocationBuffer
// is tolerated. The struct is zeroed afterwards.
void AllocationBuffer_free(AllocationBuffer *allocationBuffer, const Allocator *alloc);

//Frees the held block that starts, or has its aligned start, at ptr; neighbouring free blocks merge. Returns
// true when the block was freed and false when the pointer matches no held block, which also makes a double
// free a no-op.
Bool AllocationBuffer_freeBlock(AllocationBuffer *allocationBuffer, const U8 *ptr);

#ifndef NDEBUG
	//Checks the stored ranges, alignment and free space between live blocks.
	Bool AllocationBuffer_validate(const AllocationBuffer *allocationBuffer);
#endif

//Drops every block but keeps the data buffer; the argument must not be NULL.
void AllocationBuffer_freeAll(AllocationBuffer *allocationBuffer);

//If !allocationBuffer->buffer.ptr the pointer shouldn't be de-referenced, it's just for offset tracking.

typedef struct AllocationBufferAllocate {
	AllocationBuffer *allocationBuffer;
	U64 alignment;
	Bool isNonLinearResource;
	const Allocator *alloc;
} AllocationBufferAllocate;

//Alignment applies to the offset from the buffer start, not to the address; the first block starts at
// offset 0. *result must be NULL; a block bigger than the buffer, no room left or an alignment bigger than
// the buffer's baseAlignment sets it to NULL, every other failure leaves it alone.
Bool AllocationBuffer_allocateBlock(const AllocationBufferAllocate *allocate, U64 size, const U8 **result, Error *e_rr);

//The buffer must not be virtual. *result becomes NULL when the data does not fit, the buffer has no room or
// the alignment is above its baseAlignment; other failures leave it as it was.
Bool AllocationBuffer_allocateAndFillBlock(
	const AllocationBufferAllocate *allocate,
	const Buffer data,
	U8 **result,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
