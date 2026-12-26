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

//types/container/perf/exec/perf_main.c

#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/base/atomic.h"
#include "types/base/buffer_base.h"
#include "types/base/string_base.h"
#include "types/container/log.h"
#include "types/container/perf/container_perf.h"

#include "types/base/mathi.h"
#include "types/base/string_read.h"
#include "types/base/time.h"
#include "types/container/allocation_buffer.h"
#include "types/container/list_basic_types.h"
#include <stdio.h>
#include <stdlib.h>

//OxC3's widest type is I32x4, alignas(16) on every SIMD backend (see types/math/vec4_*.inc.h),
// so an allocator feeding OxC3 has to return memory that can hold one.
//malloc only promises alignof(max_align_t): that IS 16 on the x64/arm64 ABIs, but only 8 on wasm.
//See the allocator contract in types/base/allocator.h.

#if _PLATFORM_TYPE == PLATFORM_WEB
	//aligned_alloc wants a size that's a multiple of the alignment (C11 7.22.3.1)
	#define OXC3_RAW_ALLOC(len) aligned_alloc(16, (len) ? (((len) + 15) &~ (U64)15) : 16)
#else
	#define OXC3_RAW_ALLOC(len) malloc(len)
#endif

static AtomicI64 allocCounter = { 0 };
static AtomicI64 allocBytes = { 0 };

Bool ourAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;

	if (!output)
		retError(clean, Error_nullPointer(2, "ourAlloc()::output is required"));

	void *ptr = OXC3_RAW_ALLOC(length);

	if (!ptr)
		retError(clean, Error_outOfMemory(0, "ourAlloc() malloc failed"));

	*output = Buffer_createManagedPtr(ptr, length);
	AtomicI64_inc(&allocCounter);
	AtomicI64_add(&allocBytes, (I64) length);

clean:
	return s_uccess;
}

void ourFree(void *allocator, Buffer buf) {
	(void) allocator;
	free((void *) buf.ptrNonConst);
	AtomicI64_dec(&allocCounter);
	AtomicI64_sub(&allocBytes, (I64) Buffer_length(buf));
}

static Bool Perf_readRow(const C8 *line, U64 *values, U32 count) {

	const CharString str = CharString_createRefCStrConst(line);
	CharString token = CharString_createNull();
	U64 pos = 0;

	if(CharString_length(str) >= 127)
		return false;

	for(U32 i = 0; i < count; ++i)
		if(!CharString_nextToken(str, &pos, &token) || !CharString_parseDec(token, &values[i]))
			return false;

	return !CharString_nextToken(str, &pos, &token);
}

static void Perf_measureHeap(const AllocationBuffer *heap, U64 *peak, F64 *fragmentation) {

	const ListAllocationBufferBlock blocks = heap->allocations;
	const U64 capacity = Buffer_length(heap->buffer);
	U64 total = 0, largest = 0, end = 0;

	for(U64 i = 0; i < blocks.length; ++i) {

		const AllocationBufferBlock block = blocks.ptr[i];

		if(block.startAndNonLinearAndFree >> 63)
			continue;

		const U64 gap = (block.startAndNonLinearAndFree << 2 >> 2) - end;
		total += gap;
		largest = U64_max(largest, gap);
		end = block.end;
	}

	total += capacity - end;
	largest = U64_max(largest, capacity - end);
	*peak = U64_max(*peak, capacity - total);

	const F64 ratio = total ? 1 - (F64) largest / (F64) total : 0;

	if(ratio > *fragmentation)
		*fragmentation = ratio;
}

static Bool Perf_allocationTrace(const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	AllocationBuffer heap = (AllocationBuffer) { 0 };
	ListU64 slots = (ListU64) { 0 }, times = (ListU64) { 0 };
	U64 row[4] = { 0 }, peak = 0;
	F64 fragmentation = 0;
	C8 line[128];

	if(!fgets(line, sizeof(line), stdin) || !Perf_readRow(line, row, 3) || row[2] > 1 || (row[1] & (row[1] - 1)))
		retError(clean, Error_invalidParameter(0, 0, "Perf_allocationTrace() invalid heap description"));

	const AllocationBufferCreate create = {
		.size = row[0], .nonLinearAlignment = row[1], .alloc = alloc, .allocationBuffer = &heap
	};

	gotoIfError3(clean, AllocationBuffer_create(&create, (Bool) row[2], e_rr));

	while(fgets(line, sizeof(line), stdin)) {

		if(!Perf_readRow(line, row, 4) || row[3] > 1)
			retError(clean, Error_invalidParameter(0, 1, "Perf_allocationTrace() invalid event"));

		const U64 id = row[0], bytes = row[1];
		DNs elapsed;

		if(bytes) {

			if(id != slots.length)
				retError(clean, Error_invalidParameter(0, 2, "Perf_allocationTrace() expected consecutive allocation IDs"));

			const AllocationBufferAllocate request = {
				.allocationBuffer = &heap, .alignment = row[2], .isNonLinearResource = (Bool) row[3], .alloc = alloc
			};

			const U8 *ptr = NULL;
			const Ns start = Time_now();
			gotoIfError3(clean, AllocationBuffer_allocateBlock(&request, bytes, &ptr, e_rr));
			elapsed = Time_elapsed(start);
			gotoIfError3(clean, ListU64_pushBack(&slots, (U64) ptr, alloc, e_rr));

		} else {

			if(id >= slots.length || slots.ptr[id] == U64_MAX || row[2] || row[3])
				retError(clean, Error_invalidParameter(0, 3, "Perf_allocationTrace() invalid free"));

			const Ns start = Time_now();
			AllocationBuffer_freeBlock(&heap, (const U8*) slots.ptr[id]);
			elapsed = Time_elapsed(start);
			slots.ptrNonConst[id] = U64_MAX;
		}

		if(elapsed < 0)
			retError(clean, Error_invalidState(1, "Perf_allocationTrace() clock moved backwards"));

		gotoIfError3(clean, ListU64_pushBack(&times, (U64) elapsed, alloc, e_rr));
		Perf_measureHeap(&heap, &peak, &fragmentation);
	}

	if(ferror(stdin) || !times.length || !ListU64_sort(times))
		retError(clean, Error_invalidState(2, "Perf_allocationTrace() missing or unreadable samples"));

	Log_debugLn(
		alloc, "AllocationBuffer: %"PRIu64" ops, p50 %"PRIu64" ns, p99 %"PRIu64" ns, peak %"PRIu64" bytes, max frag %f",
		times.length, times.ptr[(times.length - 1) / 2], times.ptr[(times.length * 99 - 1) / 100], peak, fragmentation
	);

clean:

	ListU64_free(&times, alloc);
	ListU64_free(&slots, alloc);
	AllocationBuffer_free(&heap, alloc);
	return s_uccess;
}

int main(int argc, char **argv) {

	const Allocator alloc = (Allocator){
		.alloc = ourAlloc,
		.free = ourFree,
		.ptr = NULL
	};

	Bool s_uccess = true;
	Error err = Error_none();

	if(argc > 1) {

		const CharString mode = CharString_createRefCStrConst(argv[1]);

		if(argc != 2 || !CharString_equalsCString(&mode, "--allocations", EStringCase_Sensitive)) {
			Log_errorLn(&alloc, "Expected --allocations or no arguments");
			return 1;
		}

		gotoIfError3(clean, Perf_allocationTrace(&alloc, &err));
		goto clean;
	}

	const CharString outputCsv = CharString_createRefCStrConst("test.csv");
	const CharString hashCsv = CharString_createRefCStrConst("hash_index.csv");
	const CharString sha512Csv = CharString_createRefCStrConst("sha512.csv");

	gotoIfError3(clean, Perf_sha512Throughput(&alloc, &sha512Csv, true, &err));
	gotoIfError3(clean, Perf_hashIndex(&alloc, &hashCsv, true, &err));
	gotoIfError3(clean, Perf_aesThroughput(&alloc, &outputCsv, true, &err));

clean:

	if(!s_uccess)
		Error_print(&alloc, &err, ELogLevel_Error, ELogOptions_Default);

	return !s_uccess;
}
