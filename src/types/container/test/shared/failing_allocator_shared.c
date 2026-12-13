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

//types/container/test/shared/failing_allocator_shared.c
//C, so the C and C++ container tests share one failing allocator

#include "types/container/test/failing_allocator.h"
#include "types/base/buffer_base.h"
#include "types/test/test.h"

static Bool FailingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	FailingAllocator *state = (FailingAllocator*) allocator;

	if(++state->calls == state->failAt)
		retError(clean, Error_outOfMemory(0, "FailingAllocator_alloc() injected allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void FailingAllocator_free(void *allocator, Buffer buffer) {
	FailingAllocator *state = (FailingAllocator*) allocator;
	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

Allocator FailingAllocator_create(FailingAllocator *state, const Allocator *alloc, U64 failAt) {

	state->alloc = alloc;
	state->failAt = failAt;
	state->calls = 0;
	state->live = 0;

	const Allocator result = { .ptr = state, .alloc = FailingAllocator_alloc, .free = FailingAllocator_free };
	return result;
}
