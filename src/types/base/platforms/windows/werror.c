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

//types/base/platforms/windows/werror.c

#include "types/base/error.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

#if defined(_M_ARM64)
	#define Error_pc(context) ((context)->Pc)
	#define Error_sp(context) ((context)->Sp)
#else
	#define Error_pc(context) ((context)->Rip)
	#define Error_sp(context) ((context)->Rsp)
#endif

//Walks with the unwinder the OS uses for exceptions.
//RtlCaptureStackBackTrace can't be used: on ARM64 it ends at the first frame whose return address is signed
// (CRT code such as abort), which drops the frames that explain how it was reached.

static void Error_walk(CONTEXT *walk, void **stack, U8 stackSize, U32 skip, U8 *count) {

	U32 skipped = 0;

	for(U32 i = 0; *count < stackSize && i <= (U32) stackSize + skip; ++i) {

		const DWORD64 pc = Error_pc(walk), sp = Error_sp(walk);

		if(!pc && i)
			break;

		//A call through a NULL pointer leaves no frame of its own, but the caller still unwinds

		if(pc) {

			if(skipped < skip)
				++skipped;

			else stack[(*count)++] = (void*) pc;
		}

		DWORD64 imageBase = 0;
		RUNTIME_FUNCTION *function = RtlLookupFunctionEntry(pc, &imageBase, NULL);

		//A function without unwind info is a leaf that hasn't touched its return address

		if(function) {
			void *handlerData = NULL;
			DWORD64 establisher = 0;
			RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, pc, function, walk, &handlerData, &establisher, NULL);
		}

		#if defined(_M_ARM64)
			else walk->Pc = walk->Lr;
		#else
			else {
				walk->Rip = *(const DWORD64*) walk->Rsp;
				walk->Rsp += 8;
			}
		#endif

		if(Error_pc(walk) == pc && Error_sp(walk) == sp)
			break;
	}
}

//A stack that isn't readable ends the trace, which can happen for a fault on a corrupted one

static void Error_capture(CONTEXT *walk, void **stack, U8 stackSize, U32 skip) {

	U8 count = 0;

	__try {
		Error_walk(walk, stack, stackSize, skip, &count);
	}

	__except(EXCEPTION_EXECUTE_HANDLER) {}

	if(count < stackSize)
		stack[count] = NULL;
}

//The walk starts in this frame and drops it first, which only holds while it is a frame of its own

NO_INLINE void Error_captureStackTrace(void **stack, U8 stackSize, U8 skip) {

	if(!stack || !stackSize)
		return;

	CONTEXT walk;
	RtlCaptureContext(&walk);
	Error_capture(&walk, stack, stackSize, 1 + (U32) skip);
}

void Error_captureStackTraceFromContext(void **stack, U8 stackSize, U8 skip, const void *context) {

	if(!stack || !stackSize)
		return;

	if(!context) {
		stack[0] = NULL;
		return;
	}

	CONTEXT walk = *(const CONTEXT*) context;
	Error_capture(&walk, stack, stackSize, skip);
}
