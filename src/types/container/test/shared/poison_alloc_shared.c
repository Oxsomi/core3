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

//types/container/test/shared/poison_alloc_shared.c

#include "types/container/test/poison_alloc_shared.h"
#include "types/base/buffer_base.h"
#include "types/base/error.h"
#include "types/base/allocator.h"

#include <stdlib.h>

Bool Poison_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	if(((const PoisonAlloc*) allocator)->refuse)
		retError(clean, Error_outOfMemory(0, "Poison_alloc() was told to refuse"));

	if(!output)
		retError(clean, Error_nullPointer(2, "Poison_alloc()::output is required"));

	void *ptr = malloc(length ? length : 1);

	if(!ptr)
		retError(clean, Error_outOfMemory(0, "Poison_alloc() malloc failed"));

	*output = Buffer_createManagedPtr(ptr, length);

clean:
	return s_uccess;
}

void Poison_free(void *allocator, Buffer buf) {

	PoisonAlloc *p = (PoisonAlloc*) allocator;

	Buffer_setAllToU8(buf, 0xDD, NULL);

	if(p->count < 16)
		p->blocks[p->count++] = buf.ptrNonConst;

	else free(buf.ptrNonConst);
}

void Poison_release(PoisonAlloc *allocator) {

	for(U64 i = 0; i < allocator->count; ++i)
		free(allocator->blocks[i]);

	allocator->count = 0;
}
