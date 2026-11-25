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

//types/base/platforms/unix/uguard_pages.c

//MAP_ANONYMOUS is not in strict C11 headers; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "types/base/types.h"
#include "types/base/platform_types.h"
#include "types/base/guard_alloc.h"

#if _PLATFORM_TYPE != PLATFORM_WEB

#include <unistd.h>
#include <sys/mman.h>

//See GuardAlloc_alloc: a page mapped without access faults on any access, and mapping over a range gives its memory back
// while keeping the address taken.
//Each block is a few mappings, so a process holding more live blocks than vm.max_map_count allows fails to reserve.

#ifndef MAP_ANONYMOUS
	#define MAP_ANONYMOUS MAP_ANON
#endif

#ifndef MAP_NORESERVE
	#define MAP_NORESERVE 0
#endif

U64 GuardPages_size() {
	const long page = sysconf(_SC_PAGESIZE);
	return page > 0 ? (U64) page : 0;
}

void *GuardPages_reserve(U64 size) {
	void *ptr = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return ptr == MAP_FAILED ? NULL : ptr;
}

Bool GuardPages_commit(void *ptr, U64 size) {
	return !mprotect(ptr, size, PROT_READ | PROT_WRITE);
}

void GuardPages_decommit(void *ptr, U64 size) {
	mmap(ptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
}

void GuardPages_release(void *base, U64 size) {
	munmap(base, size);
}

Bool GuardPages_protect(void *ptr, U64 size, EGuardAccess access) {
	const int flags = access == EGuardAccess_NoAccess ? PROT_NONE :
		access == EGuardAccess_Read ? PROT_READ : PROT_READ | PROT_WRITE;
	return !mprotect(ptr, size, flags);
}

#endif
