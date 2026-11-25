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

//types/base/platforms/windows/wguard_pages.c

#include "types/base/types.h"
#include "types/base/guard_alloc.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

//See GuardAlloc_alloc: reserved memory that isn't committed faults on access, same as an inaccessible page.

U64 GuardPages_size() {
	SYSTEM_INFO info = { 0 };
	GetSystemInfo(&info);
	return info.dwPageSize;
}

void *GuardPages_reserve(U64 size) {
	return VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
}

Bool GuardPages_commit(void *ptr, U64 size) {
	return !!VirtualAlloc(ptr, size, MEM_COMMIT, PAGE_READWRITE);
}

void GuardPages_decommit(void *ptr, U64 size) {
	VirtualFree(ptr, size, MEM_DECOMMIT);
}

void GuardPages_release(void *base, U64 size) {
	(void) size;
	VirtualFree(base, 0, MEM_RELEASE);
}

Bool GuardPages_protect(void *ptr, U64 size, EGuardAccess access) {
	DWORD previous = 0;
	const DWORD flags = access == EGuardAccess_NoAccess ? PAGE_NOACCESS :
		access == EGuardAccess_Read ? PAGE_READONLY : PAGE_READWRITE;
	return !!VirtualProtect(ptr, size, flags, &previous);
}
