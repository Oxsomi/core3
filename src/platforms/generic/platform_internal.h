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

//platforms/generic/platform_internal.h

#pragma once
#include "types/base/error.h"
#include "types/base/atomic.h"
#include "types/base/allocator.h"
#include "types/container/hash_set.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct DebugAllocation {
	U64 location, length;
	StackTrace stack;

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
		Buffer traceText;        //Owns the callstack text stack[] points into; see Platform_ownStackTrace
	#endif
} DebugAllocation;

TList(DebugAllocation);
THashSet(DebugAllocation);

//The accounting step Platform_onAllocate runs under its lock: the counters move with the record, a failed
// registration gives both increments back and a stale record gives its own back. The caller holds the lock.
Bool Platform_accountAllocation(
	DebugAllocation *record,
	HashSetDebugAllocation *set,
	const Allocator *setAllocator,
	AtomicI64 *count,
	AtomicI64 *size,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
