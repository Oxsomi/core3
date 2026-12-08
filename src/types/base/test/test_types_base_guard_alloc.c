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

//types/base/test/test_types_base_guard_alloc.c

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "test_types_base_shared.h"
#include "types/base/guard_alloc.h"
#include "types/base/buffer_base.h"
#include "types/base/platform_types.h"

//The guard allocator is also driven directly here, so nothing below depends on OXC3_GUARD_ALLOC being set.
//Web has no inaccessible pages, and release builds don't carry the allocator.

#if _PLATFORM_TYPE != PLATFORM_WEB && !defined(NDEBUG)

	#if _PLATFORM_TYPE == PLATFORM_WINDOWS

		#include <signal.h>
		#include <setjmp.h>
		#include <stdlib.h>

		typedef void (*GuardFaultFunc)(void *ctx);

		//Whether running fn(ctx) ends in abort(), which a handler that leaves through longjmp stands in for

		static jmp_buf Test_guardAbortJump;

		static void Test_guardAbortHandler(int sig) {
			(void) sig;
			longjmp(Test_guardAbortJump, 1);
		}

		static Bool Test_guardAborts(GuardFaultFunc fn, void *ctx) {

			void (*previous)(int) = signal(SIGABRT, Test_guardAbortHandler);
			volatile Bool aborted = false;

			if(setjmp(Test_guardAbortJump))
				aborted = true;

			else fn(ctx);

			signal(SIGABRT, previous);
			return aborted;
		}

	#else

		#include <signal.h>
		#include <setjmp.h>
		#include <stdlib.h>

		typedef void (*GuardFaultFunc)(void *ctx);

		static sigjmp_buf Test_guardJump;

		static void Test_guardHandler(int sig) {
			(void) sig;
			siglongjmp(Test_guardJump, 1);
		}

		static Bool Test_guardAborts(GuardFaultFunc fn, void *ctx) {

			struct sigaction action = { 0 }, old;
			action.sa_handler = Test_guardHandler;
			sigemptyset(&action.sa_mask);
			sigaction(SIGABRT, &action, &old);

			volatile Bool aborted = false;

			if(sigsetjmp(Test_guardJump, 1))
				aborted = true;

			else fn(ctx);

			sigaction(SIGABRT, &old, NULL);
			return aborted;
		}

	#endif

	//Every byte of a block is reachable and the byte past it is not, for a block of this length

	static void Test_guardBlock(Test *test, U64 length, Bool pastEndFaults) {

		U8 *block = (U8*) GuardAlloc_alloc(length);

		if(!Test_assert(test, "alloc", block != NULL))
			return;

		Test_assert(test, "16 byte aligned", !((U64) block & 15));

		if(length) {
			Test_assert(test, "first byte reads", !Test_readFaults(block));
			Test_assert(test, "first byte writes", !Test_writeFaults(block));
			Test_assert(test, "last byte reads", !Test_readFaults(block + length - 1));
			Test_assert(test, "last byte writes", !Test_writeFaults(block + length - 1));
		}

		if(pastEndFaults) {
			Test_assert(test, "one past the end reads", Test_readFaults(block + length));
			Test_assert(test, "one past the end writes", Test_writeFaults(block + length));
		}

		GuardAlloc_free(block, length);

		if(length) {
			Test_assert(test, "freed first byte reads", Test_readFaults(block));
			Test_assert(test, "freed first byte writes", Test_writeFaults(block));
			Test_assert(test, "freed last byte reads", Test_readFaults(block + length - 1));
		}
	}

	//The frees below abort on purpose, and each reports through Log.

	typedef struct GuardFreeCall {
		void *ptr;
		U64 length;
	} GuardFreeCall;

	static void Test_guardFree(void *ctx) {
		const GuardFreeCall *call = (const GuardFreeCall*) ctx;
		GuardAlloc_free(call->ptr, call->length);
	}

	//The header sits at the start of the block's first page, magic first, so a search for the magic from the fill ends there.

	#define GUARD_TEST_MAGIC 0x4F7843335F475244

	static volatile U64 *Test_guardHeader(void *block) {

		volatile U64 *header = (volatile U64*) block - 1;

		while(*header != GUARD_TEST_MAGIC)
			--header;

		return header;
	}

	//A header write that leaves the magic alone is caught at free, and the block frees once it is put back

	static void Test_guardHeaderCheck(Test *test) {

		U8 *block = (U8*) GuardAlloc_alloc(100), *other = (U8*) GuardAlloc_alloc(100);

		if(!Test_assert(test, "alloc header blocks", block && other)) {
			GuardAlloc_free(block, 100);
			GuardAlloc_free(other, 100);
			return;
		}

		volatile U64 *header = Test_guardHeader(block), *otherHeader = Test_guardHeader(other);
		GuardFreeCall call = (GuardFreeCall) { block, 100 };

		Test_assert(test, "magic found", header != otherHeader);

		for(U8 field = 1; field < 3; ++field) {
			header[field] ^= 1;
			Test_assert(test, "damaged header aborts at free", Test_guardAborts(Test_guardFree, &call));
			header[field] ^= 1;
		}

		//A header copied from a block of the same length is wrong for the address it ends up at

		const U64 saved[3] = { otherHeader[0], otherHeader[1], otherHeader[2] };

		for(U8 field = 0; field < 3; ++field)
			otherHeader[field] = header[field];

		call = (GuardFreeCall) { other, 100 };
		Test_assert(test, "copied header aborts at free", Test_guardAborts(Test_guardFree, &call));

		for(U8 field = 0; field < 3; ++field)
			otherHeader[field] = saved[field];

		GuardAlloc_free(block, 100);
		GuardAlloc_free(other, 100);
	}

	//A write into the fill before the block or after its end, which no fault reports, is caught at free

	static void Test_guardFillCheck(Test *test) {

		volatile U8 *block = (volatile U8*) GuardAlloc_alloc(13);

		if(!Test_assert(test, "alloc fill block", block != NULL))
			return;

		GuardFreeCall call = (GuardFreeCall) { (void*) block, 13 };
		const I8 offsets[2] = { -1, 13 };

		for(U8 i = 0; i < 2; ++i) {

			const U8 saved = block[offsets[i]];

			block[offsets[i]] = (U8) ~saved;
			Test_assert(test, "damaged fill aborts at free", Test_guardAborts(Test_guardFree, &call));
			block[offsets[i]] = saved;
		}

		GuardAlloc_free((void*) block, 13);
	}

	//A free that finds a write after the block ends the process after reporting it.
	//That is a process of its own: OXC3_TEST_GUARD_FATAL runs the suite as only this, and its ctest entry matches the report.

	#if _PLATFORM_TYPE != PLATFORM_WINDOWS

		//ctest fails a process a signal ends whatever it printed, so the abort exits with the code it has on Windows

		static void Test_guardFatalExit(int sig) {
			(void) sig;
			_Exit(3);
		}

	#endif

	int Test_guardAllocFatal() {

		#if _PLATFORM_TYPE == PLATFORM_WINDOWS
			_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);        //No dialog or crash report from the abort
		#else
			signal(SIGABRT, Test_guardFatalExit);
		#endif

		volatile U8 *block = (volatile U8*) GuardAlloc_alloc(13);

		if(!block)
			return 1;

		block[13] = 0;
		GuardAlloc_free((void*) block, 13);
		return 1;
	}

	//A protected block's pages refuse writes, from its header to its last byte, while reads and the free carry on.
	//The one next to it is its own pages, so it stays writable.

	static void Test_guardProtectBlock(Test *test, U64 length) {

		U8 *block = (U8*) GuardAlloc_alloc(length), *neighbour = (U8*) GuardAlloc_alloc(length);

		if(!Test_assert(test, "alloc protect blocks", block && neighbour)) {
			GuardAlloc_free(block, length);
			GuardAlloc_free(neighbour, length);
			return;
		}

		for(U64 i = 0; i < length; ++i)
			block[i] = (U8) i;

		const Buffer buf = Buffer_createManagedPtr(block, length);

		Test_assert(test, "protect Read", GuardAlloc_protect(NULL, buf, EGuardAccess_Read));
		Test_assert(test, "first byte reads", !Test_readFaults(block));
		Test_assert(test, "last byte reads", !Test_readFaults(block + length - 1));
		Test_assert(test, "first byte write faults", Test_writeFaults(block));
		Test_assert(test, "last byte write faults", Test_writeFaults(block + length - 1));
		Test_assert(test, "fill write faults", Test_writeFaults(block - 1));
		Test_assert(test, "neighbour writes", !Test_writeFaults(neighbour));

		Bool intact = true;

		for(U64 i = 0; i < length; ++i)
			intact &= block[i] == (U8) i;

		Test_assert(test, "contents kept", intact);

		Test_assert(test, "protect ReadWrite", GuardAlloc_protect(NULL, buf, EGuardAccess_ReadWrite));
		Test_assert(test, "first byte writes again", !Test_writeFaults(block));
		Test_assert(test, "last byte writes again", !Test_writeFaults(block + length - 1));

		block[0] = 0x5A;
		Test_assert(test, "write landed", block[0] == 0x5A);

		//Free needs no unprotect, and the address faults afterwards like any freed block

		Test_assert(test, "protect Read again", GuardAlloc_protect(NULL, buf, EGuardAccess_Read));
		GuardAlloc_free(block, length);
		Test_assert(test, "freed block reads fault", Test_readFaults(block));
		GuardAlloc_free(neighbour, length);
	}

	//A NoAccess block can't be read at all, so free and protect find it by pointer. The next block is its own pages.

	static void Test_guardNoAccessBlock(Test *test, U64 length) {

		U8 *block = (U8*) GuardAlloc_alloc(length), *neighbour = (U8*) GuardAlloc_alloc(length);

		if(!Test_assert(test, "alloc NoAccess blocks", block && neighbour)) {
			GuardAlloc_free(block, length);
			GuardAlloc_free(neighbour, length);
			return;
		}

		for(U64 i = 0; i < length; ++i)
			block[i] = (U8) i;

		const Buffer buf = Buffer_createManagedPtr(block, length);

		Test_assert(test, "protect NoAccess", GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
		Test_assert(test, "first byte read faults", Test_readFaults(block));
		Test_assert(test, "first byte write faults", Test_writeFaults(block));
		Test_assert(test, "last byte read faults", Test_readFaults(block + length - 1));
		Test_assert(test, "last byte write faults", Test_writeFaults(block + length - 1));
		Test_assert(test, "fill read faults", Test_readFaults(block - 1));
		Test_assert(test, "fill write faults", Test_writeFaults(block - 1));
		Test_assert(test, "neighbour reads", !Test_readFaults(neighbour));
		Test_assert(test, "neighbour writes", !Test_writeFaults(neighbour));

		Test_assert(test, "protect ReadWrite", GuardAlloc_protect(NULL, buf, EGuardAccess_ReadWrite));
		Test_assert(test, "first byte writes again", !Test_writeFaults(block));
		Test_assert(test, "last byte writes again", !Test_writeFaults(block + length - 1));

		Bool intact = true;

		for(U64 i = 0; i < length; ++i)
			intact &= block[i] == (U8) i;

		Test_assert(test, "contents kept", intact);

		//From NoAccess to Read and back, which re-parks the block

		Test_assert(test, "protect NoAccess again", GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
		Test_assert(test, "protect Read", GuardAlloc_protect(NULL, buf, EGuardAccess_Read));
		Test_assert(test, "Read from NoAccess reads", !Test_readFaults(block + length - 1));
		Test_assert(test, "Read from NoAccess write faults", Test_writeFaults(block + length - 1));
		Test_assert(test, "protect NoAccess from Read", GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
		Test_assert(test, "NoAccess from Read read faults", Test_readFaults(block));
		Test_assert(test, "protect NoAccess twice", GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
		Test_assert(test, "NoAccess twice read faults", Test_readFaults(block));

		//Free needs no unprotect, and the address faults afterwards like any freed block

		GuardAlloc_free(block, length);
		Test_assert(test, "freed block reads fault", Test_readFaults(block));
		Test_assert(test, "freed block writes fault", Test_writeFaults(block));
		GuardAlloc_free(neighbour, length);
	}

	typedef struct GuardProtectCall {
		void *ptr;
		U64 length;
	} GuardProtectCall;

	static void Test_guardProtectCall(void *ctx) {
		const GuardProtectCall *call = (const GuardProtectCall*) ctx;
		GuardAlloc_protect(NULL, Buffer_createManagedPtr(call->ptr, call->length), EGuardAccess_Read);
	}

	//A parked block is judged by the length it was parked with, by free and by protect

	static void Test_guardNoAccessLength(Test *test) {

		U8 *block = (U8*) GuardAlloc_alloc(100);

		if(!Test_assert(test, "alloc parked block", block != NULL))
			return;

		Test_assert(test, "park block", GuardAlloc_protect(NULL, Buffer_createManagedPtr(block, 100), EGuardAccess_NoAccess));

		GuardProtectCall protectCall = (GuardProtectCall) { block, 99 };
		GuardFreeCall freeCall = (GuardFreeCall) { block, 99 };

		Test_assert(test, "wrong length protect aborts", Test_guardAborts(Test_guardProtectCall, &protectCall));
		Test_assert(test, "wrong length free aborts", Test_guardAborts(Test_guardFree, &freeCall));
		Test_assert(test, "still parked", Test_readFaults(block));

		GuardAlloc_free(block, 100);
	}

	//Protect declines once GUARD_ALLOC_PARKED_COUNT blocks are parked, and the block it declined keeps its access

	static void Test_guardNoAccessFull(Test *test) {

		static U8 *parked[GUARD_ALLOC_PARKED_COUNT];
		U8 *extra = (U8*) GuardAlloc_alloc(32);
		Bool allocated = extra != NULL, allParked = true;
		U64 count = 0;

		for(; count < GUARD_ALLOC_PARKED_COUNT; ++count) {

			parked[count] = (U8*) GuardAlloc_alloc(16);

			if(!parked[count]) {
				allocated = false;
				break;
			}
		}

		if(Test_assert(test, "alloc parked blocks", allocated)) {

			for(U64 i = 0; i < count; ++i)
				allParked &= GuardAlloc_protect(NULL, Buffer_createManagedPtr(parked[i], 16), EGuardAccess_NoAccess);

			const Buffer buf = Buffer_createManagedPtr(extra, 32);

			Test_assert(test, "table fills", allParked);
			Test_assert(test, "protect declines when full", !GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
			Test_assert(test, "declined block reads", !Test_readFaults(extra));
			Test_assert(test, "declined block writes", !Test_writeFaults(extra));
			Test_assert(test, "Read still works when full", GuardAlloc_protect(NULL, buf, EGuardAccess_Read));
			Test_assert(test, "parked block still parked", Test_readFaults(parked[0]));

			GuardAlloc_free(parked[0], 16);
			parked[0] = NULL;
			Test_assert(test, "protect fits after a free", GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
			Test_assert(test, "parked after a free", Test_readFaults(extra));
		}

		for(U64 i = 0; i < count; ++i)
			if(parked[i])
				GuardAlloc_free(parked[i], 16);

		GuardAlloc_free(extra, 32);
	}

	void Test_guardProtect(Test *test) {

		Test_setModule(test, "GuardAlloc: protect makes a block read only or unreadable");

		Test_guardProtectBlock(test, 16);
		Test_guardProtectBlock(test, 100);
		Test_guardProtectBlock(test, 65536 * 3);                //Spans pages of any size

		Test_guardNoAccessBlock(test, 16);
		Test_guardNoAccessBlock(test, 100);
		Test_guardNoAccessBlock(test, 65536 * 3);
		Test_guardNoAccessLength(test);
		Test_guardNoAccessFull(test);

		U8 *block = (U8*) GuardAlloc_alloc(100);

		if(Test_assert(test, "alloc declined block", block != NULL)) {

			const Buffer buf = Buffer_createManagedPtr(block, 100);

			Test_assert(test, "out of range access declines", !GuardAlloc_protect(NULL, buf, EGuardAccess_Count));
			Test_assert(test, "null buffer declines", !GuardAlloc_protect(NULL, Buffer_createNull(), EGuardAccess_Read));
			Test_assert(test, "declined block writes", !Test_writeFaults(block));

			//A protect judges its pointer like a free does

			GuardProtectCall call = (GuardProtectCall) { block, 99 };
			Test_assert(test, "wrong length aborts", Test_guardAborts(Test_guardProtectCall, &call));

			U8 notABlock[256] = { 0 };
			call = (GuardProtectCall) { notABlock, sizeof(notABlock) };
			Test_assert(test, "not a block aborts", Test_guardAborts(Test_guardProtectCall, &call));

			GuardAlloc_free(block, 100);
		}
	}

	void Test_guardAlloc(Test *test) {

		Test_setModule(test, "GuardAlloc: access past a block or after its free faults");

		Test_guardBlock(test, 64, true);                    //A multiple of 16 ends on the guard page
		Test_guardBlock(test, 16, true);
		Test_guardBlock(test, 65536 * 3, true);             //Spans pages of any size
		Test_guardBlock(test, 1, false);                    //Ends short of the guard page, which free's fill check covers
		Test_guardBlock(test, 13, false);

		//A block of no length has no byte to reach

		U8 *empty = (U8*) GuardAlloc_alloc(0);

		if(Test_assert(test, "empty alloc", empty != NULL)) {
			Test_assert(test, "empty reads fault", Test_readFaults(empty));
			GuardAlloc_free(empty, 0);
		}

		//The freed address stays out of reach while later frees come in, and is not handed out again meanwhile

		U8 *first = (U8*) GuardAlloc_alloc(32);

		if(Test_assert(test, "alloc first", first != NULL)) {

			GuardAlloc_free(first, 32);
			Bool reused = false;
			U8 allocated = 0;

			for(; allocated < 100; ++allocated) {

				U8 *other = (U8*) GuardAlloc_alloc(32);

				if(!other)
					break;

				reused |= other == first;
				GuardAlloc_free(other, 32);
			}

			Test_assert(test, "allocs after the free", allocated == 100);
			Test_assert(test, "freed address not reused", !reused);
			Test_assert(test, "freed block still faults", Test_readFaults(first));
		}

		//Contents survive between the allocation and the free

		U8 *data = (U8*) GuardAlloc_alloc(100);

		if(Test_assert(test, "alloc data", data != NULL)) {

			for(U8 i = 0; i < 100; ++i)
				data[i] = i;

			Bool intact = true;

			for(U8 i = 0; i < 100; ++i)
				intact &= data[i] == i;

			Test_assert(test, "contents kept", intact);
			GuardAlloc_free(data, 100);
		}

		Test_guardHeaderCheck(test);
		Test_guardFillCheck(test);
	}

#else
	int Test_guardAllocFatal() { return 1; }

	void Test_guardAlloc(Test *test) {
		Test_setModule(test, "GuardAlloc: access past a block or after its free faults");
	}

	//Nothing is protected without the allocator, so the call has to decline rather than touch the buffer

	void Test_guardProtect(Test *test) {

		Test_setModule(test, "GuardAlloc: protect makes a block read only or unreadable");

		U8 data[16] = { 0 };
		const Buffer buf = Buffer_createRef(data, sizeof(data));

		Test_assert(test, "protect declines", !GuardAlloc_protect(NULL, buf, EGuardAccess_Read));
		Test_assert(test, "NoAccess declines", !GuardAlloc_protect(NULL, buf, EGuardAccess_NoAccess));
		Test_assert(test, "memory stays readable", !Test_readFaults(data));
		Test_assert(test, "memory stays writable", !Test_writeFaults(data));
	}
#endif
