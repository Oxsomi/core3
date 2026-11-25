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

//types/base/guard_alloc.h

#pragma once
#include "types/base/types.h"
#include "types/base/platform_types.h"
#include "types/base/allocator.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Debug only allocation mode for where no sanitizer runs: a memory error faults at the access instead of corrupting.
//The environment variable OXC3_GUARD_ALLOC, set to 1 or true, turns it on for the platform allocator and the test
// allocator. Any other value leaves it off.
//Every block ends flush against an inaccessible page, and a freed block stays inaccessible until
// GUARD_ALLOC_QUARANTINE_COUNT later frees followed it.
//
//A block is 16 byte aligned, so up to 15 bytes of padding sit before the inaccessible page.
//Those and the bytes before the block are checked at free, which reports a write there but not a read.
//Free has to be given the length the block was allocated with; a mismatch, damage or a foreign pointer ends the process.
//Not available on web, and off in release builds.

#define GUARD_ALLOC_QUARANTINE_COUNT 8192
#define GUARD_ALLOC_PARKED_COUNT 256        //Blocks that can be EGuardAccess_NoAccess at once

#if defined(NDEBUG) || _PLATFORM_TYPE == PLATFORM_WEB
	static inline Bool GuardAlloc_enabled() { return false; }
#else
	Bool GuardAlloc_enabled();        //Read from the environment once
#endif

void *GuardAlloc_alloc(U64 length);                   //NULL if the pages can't be had; a length of 0 faults on any access
void GuardAlloc_free(void *ptr, U64 length);

//A block can be made read only, so a write into a structure nothing writes after it is built faults at the writer.
//Reads and the free are unaffected; anything that writes into a block before freeing it makes it ReadWrite first.
//EGuardAccess_NoAccess faults reads too. Such blocks are tracked in a table of GUARD_ALLOC_PARKED_COUNT entries and
// protect declines once it is full.
//It is per process, so every thread faults, a legitimate writer included.
//Whole blocks only, with the pointer and length the allocation returned.
//A list that grows frees its old block, which ends its protection, so only what no longer grows is protected.

typedef struct Buffer Buffer;

//Shaped as a ProtectFunc; allocator is unused. False when nothing was done.
Bool GuardAlloc_protect(void *allocator, Buffer buf, EGuardAccess access);

#ifdef __cplusplus
	}
#endif
