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

//types/base/platforms/unix/uerror.c

//dladdr and the register names of ucontext_t are not in strict C11 headers; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "types/base/platform_types.h"
#include "types/base/error.h"
#include "types/base/atomic.h"

#if _PLATFORM_TYPE == PLATFORM_WEB

	#include <emscripten/emscripten.h>

	//emscripten's sysroot has no execinfo.h and no per frame unwinding API: the whole callstack arrives as
	// one newline separated string from emscripten_get_callstack, formatted as
	// "    at <symbol> (<file>:<line>:<col>)" per line (see libstack_trace.js).
	//A frame is therefore a pointer INTO that text at the start of its line, and the printer reads to the
	// next newline (see the web branch in types/container/platforms/unix/ulog.c).
	//That keeps the void* array's contract, one entry per frame and null terminated, without owning a
	// string per frame or writing terminators into the buffer.
	//
	//The text lives in a global ring because Error is a POD returned by value with no destructor, so a per
	// Error allocation would never be freed, and because a trace outlives the thread that captured it as
	// soon as a JobQueue worker hands its Error to whoever waits on it.
	//Slots are claimed atomically rather than under a lock, so an error path never blocks and cannot
	// deadlock against a lock the failing code already holds.
	//
	//The ring recycles constantly, the tracked allocator alone capturing a trace per allocation and
	// printing them at shutdown, so no slot count keeps those alive.
	//stackTrace[0] holds the generation that owned the slot at capture and the frames start at
	// stackTrace[1], which lets a reader tell a live trace from a recycled one and say so rather than
	// print an unrelated stack.
	//It goes in the array rather than in Error because most callers pass a bare void* array and have no
	// Error at all.

	//Slots are sized for the traces that are realistically in flight at once, which is a debug build's
	// error paths rather than anything unbounded.
	//CHARS is not a tuning knob: emscripten's lines run about 100 characters
	// ("    at <module>.<symbol> (<module>-<hash>:wasm-function[N]:0xADDR)"), so STACKTRACE_SIZE frames
	// need roughly 3200 and anything smaller truncates deep stacks instead of saving memory.

	#ifdef NDEBUG
		#define WEBERROR_TRACE_SLOTS 8
	#else
		#define WEBERROR_TRACE_SLOTS 64
	#endif

	#define WEBERROR_TRACE_CHARS 4096      //Power of two slots: the claim masks instead of dividing

	static C8 WebError_traces[WEBERROR_TRACE_SLOTS][WEBERROR_TRACE_CHARS];
	static AtomicI64 WebError_slotGeneration[WEBERROR_TRACE_SLOTS];
	static AtomicI64 WebError_nextTrace;

	//A generation of 0 never validates, so a zeroed array reads as expired rather than as slot 0.

	Bool Error_webStackTraceIsLive(const void *const *stackTrace) {

		if(!stackTrace || !stackTrace[0])
			return false;

		//Owned copies outlive the ring by construction, so there is no generation to check.

		if(stackTrace[0] == ERROR_WEB_STACKTRACE_OWNED)
			return true;

		const U64 generation = (U64) stackTrace[0];
		const U64 slot = generation & (WEBERROR_TRACE_SLOTS - 1);

		return (U64) AtomicI64_load(&WebError_slotGeneration[slot]) == generation;
	}

	void Error_captureStackTrace(void **stack, U8 stackSize, U8 skip) {

		//Two entries minimum: the generation and one frame.

		if(!stack || !stackSize)
			return;

		stack[0] = NULL;

		if(stackSize < 2)
			return;

		//Generation starts at 1 so it is never 0, which Error_webStackTraceIsLive treats as "no trace".
		//Wraps on I64 overflow, which the mask handles because the cast is unsigned.

		const U64 generation = (U64) AtomicI64_inc(&WebError_nextTrace);
		const U64 slot = generation & (WEBERROR_TRACE_SLOTS - 1);
		C8 *trace = WebError_traces[slot];

		AtomicI64_store(&WebError_slotGeneration[slot], (I64) generation);

		//EM_LOG_C_STACK is a no-op now ("no longer has any effect", libstack_trace.js), and one of the two
		// stack flags has to be set or the result is empty. NO_PATHS keeps the basename instead of a URL.

		if(emscripten_get_callstack(EM_LOG_JS_STACK | EM_LOG_NO_PATHS, trace, WEBERROR_TRACE_CHARS) <= 0)
			return;

		//One pointer per line, skipping the frames the caller asked to drop.

		U64 written = 1;        //stack[0] is the generation, frames follow it

		for(const C8 *line = trace; *line && written < stackSize; ) {

			const C8 *next = line;

			while(*next && *next != '\n')
				++next;

			if(skip)
				--skip;

			else stack[written++] = (void*) line;

			line = *next ? next + 1 : next;
		}

		if(written < stackSize)
			stack[written] = NULL;

		//Published last: until this is set the array reads as expired, so a reader never follows frame
		// pointers into a slot that is still being written.

		stack[0] = (void*) generation;
	}

#elif _PLATFORM_TYPE != PLATFORM_ANDROID

	#include <execinfo.h>

	//The trace starts at the caller's return address, searched for since a sanitizer's backtrace adds a frame before it.

	NO_INLINE void Error_captureStackTrace(void **stack, U8 stackSize, U8 skipTmp) {

		if(!stack || !stackSize)
			return;

		void *tmpStack[128];
		I32 count = backtrace(tmpStack, 128);

		if(count < 0)
			count = 0;

		U64 first = 0;

		while(first < (U32) count && tmpStack[first] != __builtin_return_address(0))
			++first;

		first = (first == (U32) count ? 1 : first) + skipTmp;

		if(first >= (U32) count) {
			stack[0] = NULL;
			return;
		}

		const U64 available = (U32) count - first;
		const U64 written = available < stackSize ? available : stackSize;

		for(U64 i = 0; i < written; ++i)
			stack[i] = tmpStack[first + i];

		if(written < stackSize)
			stack[written] = NULL;
	}

#endif

#if _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS

	//The trace is the handler's: one more skipped frame passes this one

	NO_INLINE void Error_captureStackTraceFromContext(void **stack, U8 stackSize, U8 skip, const void *context) {

		if(!stack || !stackSize)
			return;

		if(!context) {
			stack[0] = NULL;
			return;
		}

		Error_captureStackTrace(stack, stackSize, skip < U8_MAX ? (U8) (skip + 1) : U8_MAX);
	}

#elif _PLATFORM_TYPE != PLATFORM_WEB

	#include <sys/ucontext.h>
	#include <dlfcn.h>
	#include <unistd.h>

	#if _ARCH == ARCH_ARM64

		#define Error_pc(uc) ((uc)->uc_mcontext.pc)
		#define Error_sp(uc) ((uc)->uc_mcontext.sp)

		//A call leaves its return address in the link register

		static Bool Error_returnFromCall(ucontext_t *uc) {
			Error_pc(uc) = uc->uc_mcontext.regs[30];
			return true;
		}

	#else

		#define Error_pc(uc) ((uc)->uc_mcontext.gregs[REG_RIP])
		#define Error_sp(uc) ((uc)->uc_mcontext.gregs[REG_RSP])

		//A call leaves its return address on top of the stack.
		//A pipe reads it, so an unreadable stack pointer fails the write instead of faulting the handler.

		static Bool Error_returnFromCall(ucontext_t *uc) {

			int pipes[2];
			U64 address = 0;

			if(pipe(pipes))
				return false;

			const Bool readable =
				write(pipes[1], (const void*) (U64) Error_sp(uc), 8) == 8 && read(pipes[0], &address, 8) == 8;

			close(pipes[0]);
			close(pipes[1]);

			if(readable) {
				Error_pc(uc) = address;
				Error_sp(uc) += 8;
			}

			return readable;
		}

	#endif

	//The walk crosses the signal frame through the registers the handler received.
	//A pc in no module can't be unwound, so the walk starts from its return address instead.

	NO_INLINE void Error_captureStackTraceFromContext(void **stack, U8 stackSize, U8 skip, const void *context) {

		if(!stack || !stackSize)
			return;

		stack[0] = NULL;

		if(!context)
			return;

		ucontext_t *uc = (ucontext_t*) context;
		const U64 pc = (U64) Error_pc(uc), sp = (U64) Error_sp(uc);

		Dl_info module;
		const Bool noFrame = (!pc || !dladdr((const void*) pc, &module)) && Error_returnFromCall(uc);

		const void *start = (const void*) (U64) Error_pc(uc);
		void *walk[128];
		Error_captureStackTrace(walk, 128, 0);

		Error_pc(uc) = pc;
		Error_sp(uc) = sp;

		U32 first = 0;

		while(first < 128 && walk[first] && walk[first] != start)
			++first;

		const Bool found = first < 128 && walk[first];
		U32 count = 0;

		//Not found starts at walk[1], the handler

		if(!found)
			first = 1;

		else if(noFrame && pc) {

			if(skip)
				--skip;

			else stack[count++] = (void*) pc;
		}

		for(U32 i = first + skip; i < 128 && walk[i] && count < stackSize; ++i)
			stack[count++] = walk[i];

		if(count < stackSize)
			stack[count] = NULL;
	}

#endif
