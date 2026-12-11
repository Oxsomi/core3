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

//types/container/test/generic_list_create_util.h

#pragma once
#include "types/base/types.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/base/error.h"
#include "types/container/generic_list.h"

#ifdef __cplusplus
	extern "C" {
#endif

//The bytes of a list match a table byte for byte.
Bool listBytesMatchTable(const GenericList list, const U8 *table, U64 tableLen);

//Counts the allocations that are still alive and the calls that were made, so a refused call can be shown to have
// allocated nothing without depending on the leak report at the end of the suite.
typedef struct GenericListCreateCountingAllocator {
	const Allocator *inner;
	I64 live;
	U64 allocCalls;
} GenericListCreateCountingAllocator;

Bool GenericListCreateCountingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr);
void GenericListCreateCountingAllocator_free(void *allocator, Buffer buf);

#ifdef __cplusplus
	}
#endif
