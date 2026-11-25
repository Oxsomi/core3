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

//types/base/test/shared/windows/wfault.c

#include "types/test/test.h"
#include "types/base/platform_types.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

//Only an access violation counts, so a crash of another kind still reaches the crash report.

static int Test_accessFault(DWORD code) {
	return code == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

//The access is a call of its own because clang only covers calls with a handler, so one inlined into the __try would not
// be caught.

static NO_INLINE void Test_readByte(const void *ptr) {
	const U8 value = *(volatile const U8*) ptr;
	(void) value;
}

static NO_INLINE void Test_writeByte(void *ptr) {
	volatile U8 *byte = (volatile U8*) ptr;
	*byte = *byte;
}

Bool Test_readFaults(const void *ptr) {

	__try {
		Test_readByte(ptr);
	}

	__except(Test_accessFault(GetExceptionCode())) {
		return true;
	}

	return false;
}

Bool Test_writeFaults(void *ptr) {

	__try {
		Test_writeByte(ptr);
	}

	__except(Test_accessFault(GetExceptionCode())) {
		return true;
	}

	return false;
}

static int Test_captureAccessFault(EXCEPTION_POINTERS *info, void **stack) {

	if(info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
		return EXCEPTION_CONTINUE_SEARCH;

	Error_captureStackTraceFromContext(stack, STACKTRACE_SIZE, 0, info->ContextRecord);
	return EXCEPTION_EXECUTE_HANDLER;
}

Bool Test_captureFault(TestFaultFunc fn, void *ctx, StackTrace stack) {

	if(!fn || !stack)
		return false;

	U8 *page = (U8*) VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	Bool faulted = false;

	if(page && VirtualFree(page, 4096, MEM_DECOMMIT)) {

		__try {
			fn(ctx, page);
		}

		__except(Test_captureAccessFault(GetExceptionInformation(), stack)) {
			faulted = true;
		}
	}

	if(page)
		VirtualFree(page, 0, MEM_RELEASE);

	return faulted;
}
