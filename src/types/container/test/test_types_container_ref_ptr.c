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

//types/container/test/test_types_container_ref_ptr.c
//
//RefPtr_dec of an object whose free releases the block its own RefPtrType lives in.

#include "test_types_container_shared.h"
#include "types/container/ref_ptr.h"
#include "types/container/buffer.h"
#include "types/base/allocator.h"
#include "types/base/error.h"

typedef struct CountingAllocator {
	Allocator alloc;
	const Allocator *inner;
	U64 frees;
} CountingAllocator;

static Bool CountingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {
	const CountingAllocator *counting = (const CountingAllocator*) allocator;
	return counting->inner->alloc(counting->inner->ptr, length, output, e_rr);
}

static void CountingAllocator_free(void *allocator, Buffer buf) {
	CountingAllocator *counting = (CountingAllocator*) allocator;
	++counting->frees;
	counting->inner->free(counting->inner->ptr, buf);
}

//The object holds the block its own type lives in. Its free clears the type, then releases the block.

typedef struct TypeOwner {
	Buffer typeBlock;
} TypeOwner;

static void TypeOwner_free(void *ptr, const Allocator *alloc) {
	TypeOwner *owner = (TypeOwner*) ptr;
	Buffer_setAllToU8(owner->typeBlock, 0, NULL);
	Buffer_free(&owner->typeBlock, alloc);
}

void Test_refPtr(Test *t) {

	Test_setModule(t, "RefPtr: the free may release the type");

	Error *e_rr = &t->err;

	CountingAllocator counting = (CountingAllocator) { .inner = t->alloc };

	counting.alloc = (Allocator) {
		.ptr = &counting, .alloc = CountingAllocator_alloc, .free = CountingAllocator_free
	};

	Buffer typeBlock = Buffer_createNull();
	RefPtr *ref = NULL;

	if(!Test_assert(t, "type block", Buffer_createUninitializedBytes(sizeof(RefPtrType), &counting.alloc, &typeBlock, e_rr)))
		return;

	RefPtrType *type = (RefPtrType*) typeBlock.ptrNonConst;

	*type = (RefPtrType) {
		.typeId = 1,
		.lengthAndAlignment = RefPtrType_pack(sizeof(TypeOwner), alignof(TypeOwner)),
		.alloc = &counting.alloc,
		.free = TypeOwner_free
	};

	if(!Test_assert(t, "create", RefPtr_create(type, &ref, e_rr))) {
		Buffer_free(&typeBlock, &counting.alloc);
		return;
	}

	RefPtr_data(ref, TypeOwner)->typeBlock = typeBlock;

	RefPtr_dec(&ref);

	//The block of the type and the RefPtr itself, which is freed through the type the free just cleared

	Test_assert(t, "dec clears", !ref);
	Test_assert(t, "both blocks freed", counting.frees == 2);
}
