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

//types/base/test/shared/shared.c

//sigaction and siginfo_t are not in strict C11 headers; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "types/test/test.h"
#include "types/base/platform_types.h"
#include "types/base/log_write.h"
#include <stdlib.h>
#include <inttypes.h>
#include <signal.h>

//A sanitizer reports faults itself, and a handler installed over its own would hide the report.

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
	#define OXC3_TEST_SANITIZED
#elif defined(__has_feature)
	#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer)
		#define OXC3_TEST_SANITIZED
	#endif
#endif

#if _PLATFORM_TYPE == PLATFORM_WINDOWS && !defined(OXC3_TEST_SANITIZED)

	#define OXC3_TEST_CRASH_REPORT
	#define UNICODE
	#define WIN32_LEAN_AND_MEAN
	#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
	#define NOMINMAX
	#include <Windows.h>

#elif (_PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_OSX) && !defined(OXC3_TEST_SANITIZED)
	#define OXC3_TEST_CRASH_REPORT
#endif

#include "types/base/error.h"

//A line is plain text, since CTest and the test script match it.

#define Test_line(...) Log_writeFormat(ELogLevel_Debug, ELogOptions_NewLine | ELogOptions_NoColor, __VA_ARGS__)

//What a fault names: the module running and the last assert that completed.
//Set as the suite goes, since a handler can't ask anyone.

static const Test *Test_crashTest = NULL;
static const C8 *Test_crashSection = NULL;

static inline const C8 *Test_prefix(Test *test) {
	return !test ? "???" : (test->currentModule ? test->currentModule : "End");
}

void Test_print(Test *test, const C8 *str) {
	Test_line("-- %s: %s", Test_prefix(test), str);
}

void Test_printPlatformCreateFail(const Error *e) {

	if (!e || !e->genericError) {
		Test_line("-- Fatal: Platform_create failed without error info");
		return;
	}

	Test_line(
		"-- Fatal: Platform_create failed: %s (%s, sub %"PRIu32", param %"PRIu32": %"PRIX64" %"PRIX64")",
		e->errorStr ? e->errorStr : "???",
		EGenericError_TO_STRING[e->genericError],
		e->errorSubId, e->paramId, e->paramValue0, e->paramValue1
	);
}

//Whether entering a module is announced as well as leaving one, off unless OXC3_TEST_TRACE says otherwise.

static Bool Test_tracesModules() {
	const C8 *trace = getenv("OXC3_TEST_TRACE");
	return trace && trace[0] && trace[0] != '0';
}

//A fault reports what was accessed, the module and assert it happened in, and the stack, since it would end the suite silently.

#ifdef OXC3_TEST_CRASH_REPORT

	static void Test_crashContext() {

		const C8 *module = Test_crashTest ? Test_crashTest->currentModule : NULL;

		Test_line(
			"-- Crash: in module \"%s\", after assert \"%s\"",
			module ? module : "???", Test_crashSection ? Test_crashSection : "(none yet)"
		);
	}

	//POSIX prints addresses only: a signal handler can't spawn a symbolizer.

	static void Test_crashStack(const StackTrace stack) {

		Test_line("-- Crash stack:");

		for(U8 i = 0; i < STACKTRACE_SIZE && stack[i]; ++i) {

			#if _PLATFORM_TYPE == PLATFORM_WINDOWS

				ErrorFrame frame;

				if(Error_symbolizeFrame(stack[i], &frame) && frame.symbol[0]) {

					if(frame.line)
						Test_line(
							"--   %p: %s!%s (%s:%"PRIu32")", stack[i], frame.module, frame.symbol, frame.file, frame.line
						);

					else Test_line("--   %p: %s!%s", stack[i], frame.module, frame.symbol);

					continue;
				}

			#endif

			Test_line("--   %p", stack[i]);
		}

		Log_flush();
	}

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		static LONG WINAPI Test_crashFilter(EXCEPTION_POINTERS *info) {

			const EXCEPTION_RECORD *record = info->ExceptionRecord;

			if(record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2)
				Test_line(
					"-- Crash: access violation %s address %p (exception %08lX at %p)",
					record->ExceptionInformation[0] == 0 ? "reading" :
						record->ExceptionInformation[0] == 1 ? "writing" : "executing",
					(const void*) record->ExceptionInformation[1], record->ExceptionCode, record->ExceptionAddress
				);

			else Test_line("-- Crash: exception %08lX at %p", record->ExceptionCode, record->ExceptionAddress);

			Log_flush();
			Test_crashContext();

			StackTrace stack = { 0 };
			Error_captureStackTraceFromContext(stack, STACKTRACE_SIZE, 0, info->ContextRecord);
			Test_crashStack(stack);

			return EXCEPTION_EXECUTE_HANDLER;
		}

		static void Test_crashAbort(int sig) {

			(void) sig;

			Test_line("-- Crash: abort() was called");
			Log_flush();
			Test_crashContext();

			StackTrace stack = { 0 };
			Error_captureStackTrace(stack, STACKTRACE_SIZE, 0);
			Test_crashStack(stack);

			_exit(3);
		}

		//An abort handler somebody installed already (Platform_create does) stays.

		static void Test_installCrashReport() {

			SetUnhandledExceptionFilter(Test_crashFilter);

			void (*previous)(int) = signal(SIGABRT, Test_crashAbort);

			if(previous != SIG_DFL)
				signal(SIGABRT, previous);
		}

	#else

		static void Test_crashSignal(int sig, siginfo_t *info, void *context) {

			Test_line(
				"-- Crash: signal %d at address %p (code %d)",
				sig, info ? info->si_addr : NULL, info ? info->si_code : 0
			);

			Log_flush();
			Test_crashContext();

			StackTrace stack = { 0 };
			Error_captureStackTraceFromContext(stack, STACKTRACE_SIZE, 0, context);
			Test_crashStack(stack);
		}

		//An alternate stack lets an overflow be reported, and the default action comes back after the first delivery,
		// which ends the process once the handler returns.
		//A signal somebody handles already (Platform_create, a sanitizer) keeps its handler.

		static void Test_installCrashReport() {

			//The first walk on glibc loads its unwinder, which a handler can't safely do, so one happens here first

			StackTrace warm;
			Error_captureStackTrace(warm, 1, 0);

			static C8 altStack[64 * 1024];
			stack_t alt = { .ss_sp = altStack, .ss_size = sizeof(altStack) };
			sigaltstack(&alt, NULL);

			struct sigaction action = { 0 };
			action.sa_sigaction = Test_crashSignal;
			action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
			sigemptyset(&action.sa_mask);

			const int signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };

			for(U8 i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i) {

				struct sigaction previous = { 0 };
				sigaction(signals[i], NULL, &previous);

				if(previous.sa_handler == SIG_DFL && !(previous.sa_flags & SA_SIGINFO))
					sigaction(signals[i], &action, NULL);
			}
		}

	#endif

#endif

void Test_setModule(Test *test, const C8 *moduleName) {

	#ifdef OXC3_TEST_CRASH_REPORT

		//Every suite sets a module before it runs anything, so this is the one place all of them pass through

		static Bool installed = false;

		if(!installed) {
			installed = true;
			Test_installCrashReport();
		}

	#endif

	Test_crashTest = test;

	if (test->currentModule) {

		if (test->succeeded == test->tests)
			Test_line("-- %s: Success (%"PRIu64")", Test_prefix(test), test->succeeded);

		else Test_line("-- %s: Failed (%"PRIu64"/%"PRIu64")", Test_prefix(test), test->succeeded, test->tests);
	}

	test->currentModule = moduleName;
	test->tests = 0;
	test->succeeded = 0;

	//The line above only appears once a module has FINISHED, so a module that takes the process down with it
	//is never named. Tracing announces the one being entered instead, which is what a log that simply stops
	// then points at.

	if (moduleName && Test_tracesModules())
		Test_line("-- entering %s", Test_prefix(test));

	//Flushed because stdio buffers a redirected stream and a process killed outright gets no chance to, which
	// is exactly when these lines are the only thing left to read.

	Log_flush();
}

int Test_end(Test *test) {

	Test_setModule(test, NULL);

	if (test->totalSucceeded == test->totalTests)
		Test_line("-- %s: Success (%"PRIu64")", Test_prefix(test), test->totalSucceeded);

	else Test_line("-- %s: Failed (%"PRIu64"/%"PRIu64")", Test_prefix(test), test->totalSucceeded, test->totalTests);

	return test->totalSucceeded != test->totalTests;
}

Bool Test_assert2(Test *test, const C8 *section, Bool value, const C8 *file, U64 line, const C8 *source) {

	if (!test)
		return false;

	++test->tests;
	++test->totalTests;

	Test_crashSection = section;

	if (value && !test->err.genericError) {
		++test->succeeded;
		++test->totalSucceeded;
	}

	else Test_line(
		"-- %s (%s): Failed at %s:%"PRIu64" (%s)",
		Test_prefix(test),
		!section ? "???" : section,
		!file ? "???" : file,
		line,
		!source ? "???" : source
	);

	//Guarded since this runs while a failure is reported, and a NULL errorStr would crash the harness mid-report.

	if (test->err.genericError)
		Test_line(
			"-- Error: %s (%s)",
			test->err.genericError < EGenericError_Stderr + 1 ?
				EGenericError_TO_STRING[test->err.genericError] : "???",
			test->err.errorStr ? test->err.errorStr : "???"
		);

	//Tracing names each assert as it COMPLETES, so a module that takes the process down leaves its last finished
	//step as the final line and the fault is in whatever runs between that assert and the next.

	if (Test_tracesModules()) {
		Test_line("-- done %s: %s", Test_prefix(test), !section ? "???" : section);
		Log_flush();
	}

	test->err = Error_none();
	return value;
}
