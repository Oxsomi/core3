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

//types/base/error.h

#pragma once
#include "types/base/platform_types.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Default stacktrace

#define STACKTRACE_SIZE 32
typedef void *StackTrace[STACKTRACE_SIZE];

//TODO: Make errors extendable like TypeId

typedef enum EGenericError {
	EGenericError_None,
	EGenericError_OutOfMemory,
	EGenericError_OutOfBounds,
	EGenericError_NullPointer,
	EGenericError_Unauthorized,             //For example if the local permissions or remote server disallow it
	EGenericError_NotFound,
	EGenericError_DivideByZero,
	EGenericError_Overflow,
	EGenericError_Underflow,
	EGenericError_NaN,
	EGenericError_InvalidEnum,
	EGenericError_InvalidParameter,
	EGenericError_InvalidOperation,
	EGenericError_InvalidCast,
	EGenericError_InvalidState,
	EGenericError_RateLimit,
	EGenericError_LoopLimit,                //If the platform decides that loop limit is reached, this will be thrown
	EGenericError_AlreadyDefined,
	EGenericError_UnsupportedOperation,
	EGenericError_TimedOut,
	EGenericError_ConstData,                //If an operation is done on data that is supposed to be const
	EGenericError_PlatformError,
	EGenericError_Unimplemented,
	EGenericError_Stderr
} EGenericError;

extern const C8 *EGenericError_TO_STRING[];

//CMake and Conan export the library's frame count so consumer build modes cannot change the Error ABI.
//Manual builds default to one frame in release and the full trace in debug.
//Web spends one entry on the trace ring generation rather than a frame (see the web branch of
// types/base/platforms/unix/uerror.c), so it needs one more entry to keep the same frame count.

#if _PLATFORM_TYPE == PLATFORM_WEB
	#define ERROR_STACKTRACE_RESERVED 1
#else
	#define ERROR_STACKTRACE_RESERVED 0
#endif

#ifndef _OXC3_ERROR_STACKTRACE
	#ifdef NDEBUG
		#define _OXC3_ERROR_STACKTRACE 1
	#else
		#define _OXC3_ERROR_STACKTRACE STACKTRACE_SIZE
	#endif
#endif

#if _OXC3_ERROR_STACKTRACE < 1 || _OXC3_ERROR_STACKTRACE > STACKTRACE_SIZE
	#error "_OXC3_ERROR_STACKTRACE must be between 1 and STACKTRACE_SIZE"
#endif

#define ERROR_STACKTRACE (_OXC3_ERROR_STACKTRACE + ERROR_STACKTRACE_RESERVED)

//

typedef struct Error {

	EGenericError genericError;
	U32 errorSubId;

	U32 paramId;
	U32 pad;

	U64 paramValue0;
	U64 paramValue1;

	const C8 *errorStr;

	//These are optional for functions that don't know about any platform dependent stuff
	//Code calling that should include their own stack trace if necessary.
	//When not present; stackTrace[0] will be null.

	void *stackTrace[ERROR_STACKTRACE];

} Error;

//An Error without its stack trace, for a failure kept past the call that raised it.
//errorStr is not copied, so it has to outlive the copy, as every string the Error_x functions take does.
//genericError is EGenericError_None when nothing is kept.

typedef struct ErrorSmall {

	EGenericError genericError;
	U32 errorSubId;

	U32 paramId;
	U32 pad;

	U64 paramValue0;
	U64 paramValue1;

	const C8 *errorStr;

} ErrorSmall;

//Error handling; functions return Bool success and set an optional Error.
//do while (0) makes each one a single statement that needs its ;, so it also stands alone as the body of an if with
// an else after it.

#define gotoIfError3(x, ...) do {    \
	if(!(__VA_ARGS__)) {             \
		s_uccess = false;            \
		goto x;                      \
	}                                \
} while(0)

#define retError(x, ...) do {        \
	if(e_rr) *e_rr = __VA_ARGS__;    \
	s_uccess = false;                \
	goto x;                          \
} while(0)

//Writes at most stackSize entries; short traces end in NULL and an unavailable trace starts with NULL.
//The first frame is the caller of this, and skip drops that many frames from it.
impl void Error_captureStackTrace(void **stackTrace, U8 stackSize, U8 skip);

#if _PLATFORM_TYPE != PLATFORM_WEB

	//The same from a fault's context, starting at its pc unless that is 0.
	//The context is a CONTEXT on Windows, elsewhere the ucontext_t of the SA_SIGINFO handler this is called from.
	//macOS and iOS give the handler's trace.
	impl void Error_captureStackTraceFromContext(void **stackTrace, U8 stackSize, U8 skip, const void *context);

#endif

#if _PLATFORM_TYPE == PLATFORM_WINDOWS

	#define ERROR_FRAME_PATH 512
	#define ERROR_FRAME_SYMBOL 256

	//A frame's module, symbol and source line as UTF8, each cut at its buffer. Without symbols or line info those stay
	// empty and line is 0. module is the file name of modulePath without its extension.

	typedef struct ErrorFrame {
		U32 line;
		C8 module[64];
		C8 modulePath[ERROR_FRAME_PATH];
		C8 symbol[ERROR_FRAME_SYMBOL];
		C8 file[ERROR_FRAME_PATH];
	} ErrorFrame;

	//False for an address in no module. Any thread may call this.
	impl Bool Error_symbolizeFrame(const void *address, ErrorFrame *frame);

#endif

#if _PLATFORM_TYPE == PLATFORM_WEB

	//Web keeps the trace text in a small recycled ring and stores the owning generation in stackTrace[0],
	// with the frames from stackTrace[1] on (see types/base/platforms/unix/uerror.c).
	//False means the ring has since reused that slot, so the frames now point at an unrelated stack.

	Bool Error_webStackTraceIsLive(const void *const *stackTrace);

	//Anything that prints a trace long after capturing it has to copy the text out of the ring, point the
	// frames at that copy, and stamp stackTrace[0] with this so a reader knows the frames are owned rather
	// than a generation to check.
	//The tracked allocator does exactly that: it captures per allocation and prints at shutdown, by which
	// point no ring size could still hold the text.

	#define ERROR_WEB_STACKTRACE_OWNED ((void*)(U64) U64_MAX)

#endif

void Error_fillStackTrace(Error *err);

#define Error_base(...) Error err = { __VA_ARGS__ }; Error_fillStackTrace(&err); return err

Error Error_platformError(U32 subId, U64 platformError, const C8 *errorStr);
Error Error_outOfMemory(U32 subId, const C8 *errorStr);
Error Error_outOfBounds(U32 paramId, U64 id, U64 limit, const C8 *errorStr);
Error Error_nullPointer(U32 paramId, const C8 *errorStr);
Error Error_unauthorized(U32 subId, const C8 *errorStr);
Error Error_notFound(U32 subId, U32 paramId, const C8 *errorStr);
Error Error_divideByZero(U32 subId, U64 a, U64 b, const C8 *errorStr);
Error Error_overflow(U32 paramId, U64 a, U64 b, const C8 *errorStr);
Error Error_underflow(U32 paramId, U64 a, U64 b, const C8 *errorStr);
Error Error_NaN(U32 subId, const C8 *errorStr);
Error Error_invalidEnum(U32 paramId, U64 value, U64 maxValue, const C8 *errorStr);
Error Error_invalidParameter(U32 paramId, U32 subId, const C8 *errorStr);
Error Error_invalidOperation(U32 subId, const C8 *errorStr);
Error Error_invalidCast(U32 subId, U32 typeId, U32 castTypeId, const C8 *errorStr);
Error Error_invalidState(U32 subId, const C8 *errorStr);
Error Error_rateLimit(U32 subId, U64 limit, const C8 *errorStr);
Error Error_loopLimit(U32 subId, U64 limit, const C8 *errorStr);
Error Error_alreadyDefined(U32 subId, const C8 *errorStr);
Error Error_unimplemented(U32 subId, const C8 *errorStr);
Error Error_unsupportedOperation(U32 subId, const C8 *errorStr);
Error Error_timedOut(U32 subId, U64 limit, const C8 *errorStr);
Error Error_constData(U32 paramId, U32 subId, const C8 *errorStr);
Error Error_stderr(U32 subId, const C8 *errorStr);
Error Error_none();

//Keeps err without its stack trace; a NULL err keeps nothing.
void ErrorSmall_fromError(const Error *err, ErrorSmall *small);

//Writes small to e_rr with an empty stack trace; a NULL e_rr is left alone, as it always may be.
void ErrorSmall_toError(const ErrorSmall *small, Error *e_rr);

#ifdef __cplusplus
	}
#endif
