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

//graphics/test/interface/test_graphics_shared.c

#include "test_graphics_shared.h"
#include "types/base/thread.h"
#include "types/base/error.h"
#include "types/container/buffer.h"

static Bool FailingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	FailingAllocator *failing = (FailingAllocator*) allocator;

	if(Thread_getId() == failing->thread && failing->failAt && ++failing->count == failing->failAt) {
		failing->hit = true;
		retError(clean, Error_outOfMemory(0, "FailingAllocator_alloc() fails this allocation on purpose"));
	}

	gotoIfError3(clean, failing->inner->alloc(failing->inner->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void FailingAllocator_free(void *allocator, Buffer buf) {
	const FailingAllocator *failing = (const FailingAllocator*) allocator;
	failing->inner->free(failing->inner->ptr, buf);
}

void FailingAllocator_init(FailingAllocator *failing, const Allocator *inner) {
	*failing = (FailingAllocator) {
		.alloc = (Allocator) { .ptr = failing, .alloc = FailingAllocator_alloc, .free = FailingAllocator_free },
		.inner = inner,
		.thread = Thread_getId()
	};
}

void FailingAllocator_arm(FailingAllocator *failing, U64 failAt) {
	failing->failAt = failAt;
	failing->count = 0;
	failing->hit = false;
}
