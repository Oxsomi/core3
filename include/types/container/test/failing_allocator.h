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

//types/container/test/failing_allocator.h

#pragma once
#include "types/base/allocator.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Wraps an Allocator so a test can fail one numbered allocation (failAt, 1 based, 0 refuses none) and count the rest:
// calls counts every allocation seen, live the ones not freed yet. The state must outlive the returned Allocator.
typedef struct FailingAllocator {
	const Allocator *alloc;
	U64 failAt, calls, live;
} FailingAllocator;

Allocator FailingAllocator_create(FailingAllocator *state, const Allocator *alloc, U64 failAt);

#ifdef __cplusplus
	}
#endif
