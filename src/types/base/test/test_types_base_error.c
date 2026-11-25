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

//types/base/test/test_types_base_error.c

//sigaction and sigsetjmp are not in strict C11 headers; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "test_types_base_shared.h"
#include "types/base/error.h"
#include "types/base/string_read_helper.h"

static void Test_errorSmall(Test *test) {

	Error full = Error_outOfBounds(3, 7, 5, "Test_errorSmall()::full is out of bounds");
	full.errorSubId = 9;
	full.stackTrace[0] = &full;

	ErrorSmall small = { .genericError = EGenericError_Stderr, .paramId = 1 };
	ErrorSmall_fromError(&full, &small);

	Test_assert(
		test, "small keeps the fields",
		small.genericError == EGenericError_OutOfBounds && small.errorSubId == 9 && small.paramId == 3 &&
		small.paramValue0 == 7 && small.paramValue1 == 5 && small.errorStr == full.errorStr
	);

	Error back;

	for (U64 i = 0; i < ERROR_STACKTRACE; ++i)
		back.stackTrace[i] = &back;

	back.genericError = EGenericError_Stderr;
	ErrorSmall_toError(&small, &back);

	Test_assert(
		test, "back keeps the fields",
		back.genericError == full.genericError && back.errorSubId == full.errorSubId && back.paramId == full.paramId &&
		back.paramValue0 == full.paramValue0 && back.paramValue1 == full.paramValue1 && back.errorStr == full.errorStr
	);

	Bool traceEmpty = true;

	for (U64 i = 0; i < ERROR_STACKTRACE; ++i)
		traceEmpty &= !back.stackTrace[i];

	Test_assert(test, "back has an empty stack trace", traceEmpty);

	ErrorSmall_fromError(NULL, &small);
	Test_assert(test, "NULL error keeps nothing", !small.genericError && !small.errorStr && !small.paramValue0);

	ErrorSmall_toError(&small, NULL);        //Must not crash

	ErrorSmall_toError(NULL, &back);
	Test_assert(test, "NULL small gives no error", !back.genericError && !back.errorStr && !back.stackTrace[0]);
}

#if _PLATFORM_TYPE != PLATFORM_WEB

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		#define UNICODE
		#define WIN32_LEAN_AND_MEAN
		#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
		#define NOMINMAX
		#include <Windows.h>

	#endif

	#include <signal.h>
	#include <setjmp.h>
	#include <stdlib.h>

	#if _COMPILER == COMPILER_MSVC
		#include <intrin.h>
		#define Test_returnAddress() _ReturnAddress()
	#else
		#define Test_returnAddress() __builtin_return_address(0)
	#endif

	//A frame holds the address its callee returns to, so each function records its own return address to compare against.
	//Nothing is inlined, cloned or tail called, which would merge or split the frames the captures are meant to tell apart.

	#if _COMPILER == COMPILER_GCC
		#define TEST_FRAME __attribute__((noipa))
	#else
		#define TEST_FRAME NO_INLINE
	#endif

	typedef struct ErrorCapture {
		StackTrace stack;
		void *ret[2];
	} ErrorCapture;

	static volatile U64 Test_errorSink;

	static TEST_FRAME void Test_errorInner(ErrorCapture *capture, U8 skip) {
		capture->ret[0] = Test_returnAddress();
		Error_captureStackTrace(capture->stack, STACKTRACE_SIZE, skip);
		++Test_errorSink;
	}

	static TEST_FRAME void Test_errorOuter(ErrorCapture *capture, U8 skip) {
		capture->ret[1] = Test_returnAddress();
		Test_errorInner(capture, skip);
		++Test_errorSink;
	}

	//Every level but the outermost returns into itself, so its return address shows up once per level

	static TEST_FRAME void Test_errorRecurse(ErrorCapture *capture, U8 depth) {

		capture->ret[0] = Test_returnAddress();

		if(depth)
			Test_errorRecurse(capture, depth - 1);

		else Error_captureStackTrace(capture->stack, STACKTRACE_SIZE, 0);

		++Test_errorSink;
	}

	static TEST_FRAME void Test_errorWrite(void *capture, volatile U8 *page) {
		((ErrorCapture*) capture)->ret[0] = Test_returnAddress();
		*page = 1;
	}

	static TEST_FRAME void Test_errorCallNull(void *capture, volatile U8 *page) {

		void (*volatile function)() = NULL;

		(void) page;
		((ErrorCapture*) capture)->ret[0] = Test_returnAddress();
		function();
		++Test_errorSink;
	}

	//Searched rather than indexed: the C library and the OS decide how many frames of theirs a handler runs under

	static Bool Test_errorHolds(const StackTrace stack, const void *address) {

		Bool found = false;

		for(U8 i = 0; i < STACKTRACE_SIZE && stack[i]; ++i)
			found |= stack[i] == address;

		return found;
	}

	//A handler leaves through a jump in place of the process ending. Where setjmp keeps no signal mask, a longjmp out of
	// a handler leaves its signal blocked, so POSIX jumps with sigsetjmp, which Windows doesn't have.

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS
		typedef jmp_buf TestErrorJump;
		#define Test_errorSetJump(jump) setjmp(jump)
		#define Test_errorJump(jump) longjmp(jump, 1)
	#else
		typedef sigjmp_buf TestErrorJump;
		#define Test_errorSetJump(jump) sigsetjmp(jump, 1)
		#define Test_errorJump(jump) siglongjmp(jump, 1)
	#endif

	//A capture from an abort handler has to cross the C library's frames, whose return addresses ARM64 can sign

	static TestErrorJump Test_errorAbortJump;
	static ErrorCapture Test_errorAbortCapture;

	static void Test_errorAbortHandler(int sig) {
		(void) sig;
		Error_captureStackTrace(Test_errorAbortCapture.stack, STACKTRACE_SIZE, 0);
		Test_errorJump(Test_errorAbortJump);
	}

	static TEST_FRAME void Test_errorAbort(ErrorCapture *capture) {
		capture->ret[0] = Test_returnAddress();
		abort();
	}

	static void Test_errorAbortTest(Test *test) {

		#if _PLATFORM_TYPE == PLATFORM_WINDOWS
			void (*previous)(int) = signal(SIGABRT, Test_errorAbortHandler);
		#else
			struct sigaction action = { 0 }, previous;
			action.sa_handler = Test_errorAbortHandler;
			sigemptyset(&action.sa_mask);
			sigaction(SIGABRT, &action, &previous);
		#endif

		if(!Test_errorSetJump(Test_errorAbortJump))
			Test_errorAbort(&Test_errorAbortCapture);

		#if _PLATFORM_TYPE == PLATFORM_WINDOWS
			signal(SIGABRT, previous);
		#else
			sigaction(SIGABRT, &previous, NULL);
		#endif

		Test_assert(
			test, "capture from the abort handler holds the aborting function's caller",
			Test_errorHolds(Test_errorAbortCapture.stack, Test_errorAbortCapture.ret[0])
		);
	}

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		typedef struct ErrorFault {
			ErrorCapture capture;
			void *faultAddress;
		} ErrorFault;

		static LONG Test_errorFilter(EXCEPTION_POINTERS *info, ErrorFault *fault) {
			fault->faultAddress = info->ExceptionRecord->ExceptionAddress;
			Error_captureStackTraceFromContext(fault->capture.stack, STACKTRACE_SIZE, 0, info->ContextRecord);
			return EXCEPTION_EXECUTE_HANDLER;
		}

		static TEST_FRAME void Test_errorFault(ErrorFault *fault, Bool callNull) {

			//A decommitted page is what a use after free leaves behind

			U8 *page = (U8*) VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);

			if(!page || !VirtualFree(page, 4096, MEM_DECOMMIT))
				return;

			__try {

				if(callNull)
					Test_errorCallNull(&fault->capture, NULL);

				else Test_errorWrite(&fault->capture, page);
			}

			__except(Test_errorFilter(GetExceptionInformation(), fault)) {}

			VirtualFree(page, 0, MEM_RELEASE);
		}

		static Bool Test_errorEquals(const C8 *a, const C8 *b, EStringCase caseSensitive) {
			const CharString str = CharString_createRefCStrConst(a);
			return CharString_equalsCString(&str, b, caseSensitive);
		}

		static Bool Test_errorEndsWith(const C8 *a, const C8 *b) {
			const CharString str = CharString_createRefCStrConst(a);
			return CharString_endsWithCStringSensitive(&str, b, 0);
		}

		//The last frame of a walk that reached its end is where the OS started the thread

		static Bool Test_errorEndsInThreadStart(const StackTrace stack) {

			U8 count = 0;

			while(count < STACKTRACE_SIZE && stack[count])
				++count;

			//A full stack was cut short rather than ended

			ErrorFrame frame;

			return
				count && count < STACKTRACE_SIZE &&
				Error_symbolizeFrame(stack[count - 1], &frame) &&
				Test_errorEquals(frame.module, "ntdll", EStringCase_Insensitive);
		}

		//This test is its own module: its name is the executable's file name, without directory or extension

		static void Test_errorModule(Test *test, const ErrorFrame *frame) {

			wchar_t wide[ERROR_FRAME_PATH] = { 0 };
			C8 narrow[ERROR_FRAME_PATH] = { 0 };

			CharString exe = CharString_createNull(), file = CharString_createNull(), stem = CharString_createNull();

			const Bool known = GetModuleFileNameW(NULL, wide, ERROR_FRAME_PATH - 1) && CharString_createFromUTF16Fixed(
				(const U16*) wide, U64_MAX, Buffer_createRef(narrow, sizeof(narrow)), &exe, NULL
			);

			const CharString module = CharString_createRefCStrConst(frame->module);
			const CharString path = CharString_createRefCStrConst(frame->modulePath);
			const CharString exeExtension = CharString_createRefCStrConst(".exe");

			Test_assert(test, "the executable's path is known", known);
			Test_assert(test, "the module path is the executable", CharString_equalsStringInsensitive(&exe, &path));

			Test_assert(
				test, "the module has no directory",
				!CharString_containsSensitive(&module, '/', 0, 0) && !CharString_containsSensitive(&module, '\\', 0, 0)
			);

			Test_assert(test, "the module has no extension", !CharString_containsSensitive(&module, '.', 0, 0));

			const Bool isFile =
				CharString_cutBeforeLastSensitive(&exe, '\\', &file) &&
				CharString_endsWithStringSensitive(&file, &exeExtension, 0) &&
				CharString_cut(&file, 0, CharString_length(file) - CharString_length(exeExtension), &stem);

			Test_assert(
				test, "the module is the executable's file name", isFile && CharString_equalsStringSensitive(&stem, &module)
			);
		}

	#endif

	void Test_error(Test *test) {

		Test_setModule(test, "Error");
		Test_errorSmall(test);

		ErrorCapture capture = { 0 };
		Test_errorOuter(&capture, 0);

		Test_assert(test, "capture starts at the caller", capture.stack[0] && capture.stack[0] != capture.ret[0]);
		Test_assert(test, "capture holds the first caller", capture.stack[1] == capture.ret[0]);
		Test_assert(test, "capture holds the second caller", capture.stack[2] == capture.ret[1]);

		Test_errorOuter(&capture, 1);
		Test_assert(test, "skip 1 starts at the first caller", capture.stack[0] == capture.ret[0]);
		Test_assert(test, "skip 1 holds the second caller", capture.stack[1] == capture.ret[1]);

		Test_errorOuter(&capture, 2);
		Test_assert(test, "skip 2 starts at the second caller", capture.stack[0] == capture.ret[1]);

		//Past the first few frames, which is as far as ARM64's own capture got

		const U8 depth = 11;
		Test_errorRecurse(&capture, depth);

		U8 recursed = 0;

		for(U8 i = 0; i < STACKTRACE_SIZE; ++i)
			recursed += capture.stack[i] && capture.stack[i] == capture.ret[0];

		Test_assert(test, "capture holds every level of a recursion", recursed == depth);

		#if _PLATFORM_TYPE == PLATFORM_WINDOWS

			Test_assert(test, "capture reaches the thread start", Test_errorEndsInThreadStart(capture.stack));

			ErrorFault fault = { 0 };
			Test_errorFault(&fault, false);

			Test_assert(
				test, "fault capture starts at the faulting instruction",
				fault.faultAddress && fault.capture.stack[0] == fault.faultAddress
			);

			Test_assert(test, "fault capture holds the caller", fault.capture.stack[1] == fault.capture.ret[0]);
			Test_assert(test, "fault capture reaches the thread start", Test_errorEndsInThreadStart(fault.capture.stack));

			fault = (ErrorFault) { 0 };
			Test_errorFault(&fault, true);

			Test_assert(test, "a call through NULL keeps the frame that made it", fault.capture.stack[0] != NULL);
			Test_assert(test, "a call through NULL holds the caller", fault.capture.stack[1] == fault.capture.ret[0]);

			ErrorFrame frame;
			Test_errorOuter(&capture, 0);

			Test_assert(
				test, "symbolize finds the module and its path",
				Error_symbolizeFrame(capture.stack[0], &frame) && frame.module[0] && frame.modulePath[0]
			);

			Test_errorModule(test, &frame);

			Test_assert(test, "NULL is in no module", !Error_symbolizeFrame(NULL, &frame));
			Test_assert(test, "an address in no module is not a frame", !Error_symbolizeFrame((const void*) 1, &frame));

			#ifndef NDEBUG
				Error_symbolizeFrame(capture.stack[0], &frame);

				Test_assert(
					test, "symbolize finds the function",
					Test_errorEquals(frame.symbol, "Test_errorInner", EStringCase_Sensitive)
				);

				Test_assert(
					test, "symbolize finds the line",
					frame.line && Test_errorEndsWith(frame.file, "test_types_base_error.c")
				);
			#endif

		#endif

		void *none[2] = { &none, &none };
		Error_captureStackTraceFromContext(none, 2, 0, NULL);
		Test_assert(test, "no context gives no frames", !none[0]);

		ErrorCapture wrote = { 0 }, called = { 0 };
		const Bool wroteFaults = Test_captureFault(Test_errorWrite, &wrote, wrote.stack);
		const Bool calledFaults = Test_captureFault(Test_errorCallNull, &called, called.stack);

		Test_assert(
			test, "capture from the fault handler holds the faulting function's caller",
			wroteFaults && Test_errorHolds(wrote.stack, wrote.ret[0])
		);

		Test_assert(
			test, "capture from the fault handler holds the caller of a call through NULL",
			calledFaults && Test_errorHolds(called.stack, called.ret[0])
		);

		//Where the walk reaches the interrupted pc, everywhere but macOS and iOS, the fault comes first and its caller next

		#if _PLATFORM_TYPE != PLATFORM_OSX && _PLATFORM_TYPE != PLATFORM_IOS
			Test_assert(test, "capture from the fault handler starts at the fault", wrote.stack[1] == wrote.ret[0]);
			Test_assert(test, "capture from the fault handler starts at the call", called.stack[1] == called.ret[0]);
		#endif

		Test_errorAbortTest(test);
	}

#else

	void Test_error(Test *test) {
		Test_setModule(test, "Error");        //Web has no frames to compare, only the trace text
		Test_errorSmall(test);
	}

#endif
