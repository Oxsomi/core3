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

//types/base/test/shared/unix/ufault.c

//sigaction and sigaltstack are not in strict C11 headers; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "types/test/test.h"
#include "types/base/platform_types.h"

#if _PLATFORM_TYPE != PLATFORM_WEB

	#include <signal.h>
	#include <setjmp.h>
	#include <sys/mman.h>
	#include <unistd.h>

	static sigjmp_buf Test_faultJump;
	static void **Test_faultStack;

	static void Test_faultHandler(int sig, siginfo_t *info, void *context) {

		(void) sig;
		(void) info;

		if(Test_faultStack)
			Error_captureStackTraceFromContext(Test_faultStack, STACKTRACE_SIZE, 0, context);

		siglongjmp(Test_faultJump, 1);
	}

	//Whether running fn takes a fault, handled on an alternate stack as the crash report's are.
	//The handlers and the alternate stack that were there are put back, which keeps the crash report.

	static Bool Test_faults(TestFaultFunc fn, void *ctx, volatile U8 *ptr, void **stack) {

		static C8 altStack[64 * 1024];
		stack_t alt = { .ss_sp = altStack, .ss_size = sizeof(altStack) }, oldAlt;

		struct sigaction action = { 0 }, oldSegv, oldBus;
		action.sa_sigaction = Test_faultHandler;
		action.sa_flags = SA_SIGINFO | SA_ONSTACK;
		sigemptyset(&action.sa_mask);

		Test_faultStack = stack;
		sigaltstack(&alt, &oldAlt);
		sigaction(SIGSEGV, &action, &oldSegv);
		sigaction(SIGBUS, &action, &oldBus);

		volatile Bool faulted = false;

		if(sigsetjmp(Test_faultJump, 1))
			faulted = true;

		else fn(ctx, ptr);

		sigaction(SIGSEGV, &oldSegv, NULL);
		sigaction(SIGBUS, &oldBus, NULL);
		sigaltstack(&oldAlt, NULL);
		Test_faultStack = NULL;
		return faulted;
	}

	static void Test_readByte(void *ctx, volatile U8 *ptr) {
		(void) ctx;
		const U8 value = *ptr;
		(void) value;
	}

	static void Test_writeByte(void *ctx, volatile U8 *ptr) {
		(void) ctx;
		*ptr = *ptr;
	}

	Bool Test_readFaults(const void *ptr) { return Test_faults(Test_readByte, NULL, (volatile U8*) ptr, NULL); }
	Bool Test_writeFaults(void *ptr) { return Test_faults(Test_writeByte, NULL, (volatile U8*) ptr, NULL); }

	Bool Test_captureFault(TestFaultFunc fn, void *ctx, StackTrace stack) {

		if(!fn || !stack)
			return false;

		const U64 pageSize = (U64) sysconf(_SC_PAGESIZE);
		U8 *page = (U8*) mmap(NULL, pageSize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

		if(page == MAP_FAILED)
			return false;

		const Bool faulted = Test_faults(fn, ctx, page, stack);
		munmap(page, pageSize);
		return faulted;
	}

#else

	Bool Test_readFaults(const void *ptr) { (void) ptr; return false; }
	Bool Test_writeFaults(void *ptr) { (void) ptr; return false; }

	Bool Test_captureFault(TestFaultFunc fn, void *ctx, StackTrace stack) {
		(void) fn; (void) ctx; (void) stack;
		return false;
	}

#endif
