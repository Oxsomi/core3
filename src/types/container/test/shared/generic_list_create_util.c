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

//types/container/test/shared/generic_list_create_util.c

#include "types/container/test/generic_list_create_util.h"

//In C rather than C++: CMake compiles test/shared/*.c into the one OxC3_types_container_test_util static
// library that every container test TU links, so these helpers stay C beside failing_stream.c and stream_harness.c.

Bool listBytesMatchTable(const GenericList list, const U8 *table, U64 tableLen) {
	return Buffer_eq(GenericList_bufferConst(list), Buffer_createRefConst(table, tableLen));
}

Bool GenericListCreateCountingAllocator_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	GenericListCreateCountingAllocator *counting = (GenericListCreateCountingAllocator*) allocator;

	if(!counting->inner->alloc(counting->inner->ptr, length, output, e_rr))
		return false;

	++counting->live;
	++counting->allocCalls;
	return true;
}

void GenericListCreateCountingAllocator_free(void *allocator, Buffer buf) {

	GenericListCreateCountingAllocator *counting = (GenericListCreateCountingAllocator*) allocator;

	--counting->live;
	counting->inner->free(counting->inner->ptr, buf);
}
