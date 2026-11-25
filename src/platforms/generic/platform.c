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

//platforms/generic/platform.c

#include "types/container/list_impl.h"
#include "types/container/hash_set_impl.h"
#include "types/container/buffer.h"
#include "types/container/buffer_encrypt.h"
#include "types/container/memory_stream.h"
#include "types/container/encryption_stream.h"
#include "platforms/platform.h"
#include "platforms/file.h"
#include "platforms/logx.h"
#include "formats/oiCA/ca_file.h"
#include "types/base/allocator.h"
#include "types/base/guard_alloc.h"
#include "types/base/thread.h"
#include "types/base/time.h"
#include "types/base/constants.h"
#include "types/base/mathi.h"

#include <signal.h>
#include <stdlib.h>

TListImpl(VirtualSection);

//Error handling

//Set by the first SIGINT or SIGTERM, read by Platform_interruptRequested.
//sig_atomic_t because a handler may only store to that; on Windows the CRT runs SIGINT on a thread of its own.

static volatile sig_atomic_t Platform_interrupted = 0;

//How many callers defer interrupts right now, since two loops on two threads can each defer and the first to finish
// must not undo the other's.
//An AtomicI64 rather than a sig_atomic_t because threads change it concurrently; the handler only loads it, which is
// allowed there since AtomicI64 is lock free on every supported target.

static AtomicI64 Platform_interruptsDeferred = { 0 };

Bool Platform_interruptRequested() {
	return Platform_interrupted != 0;
}

void Platform_deferInterrupts(Bool defer) {

	if(defer) {
		AtomicI64_inc(&Platform_interruptsDeferred);
		return;
	}

	//Never below zero, so an unmatched call can't cancel the next caller's defer

	for(I64 count = AtomicI64_load(&Platform_interruptsDeferred); count > 0; ) {

		const I64 prev = AtomicI64_cmpStore(&Platform_interruptsDeferred, count, count - 1);

		if(prev == count)
			break;

		count = prev;
	}
}

void sigFunc(int sig) {

	//An interrupt is a request, not a crash: exit() here would run atexit handlers and static destructors while the
	// main thread is still using what they free, which is how a Ctrl+C turned into a segfault on the way out.
	//While a loop defers interrupts, the first one only raises the flag (WindowManager_wait returns at its next step)
	// and re-arms the handler, since the CRT resets it to the default after a call: a store and nothing else, since
	// a handler may not allocate or lock, so the loop logs it. A second one, or one nothing defers, ends the process
	// at once without running either, for an application that is stuck or has no loop to unwind.

	if((sig == SIGINT || sig == SIGTERM) && AtomicI64_load(&Platform_interruptsDeferred) > 0 && !Platform_interrupted) {
		Platform_interrupted = 1;
		signal(sig, sigFunc);
		return;
	}

	//Forced: no stack trace or log, both allocate and lock, and the thread this interrupted may hold either

	if(sig == SIGINT || sig == SIGTERM)
		_Exit(sig);

	const C8 *msg = "Undefined instruction";

	switch (sig) {
		case SIGABRT:    msg = "Abort was called";                    break;
		case SIGFPE:     msg = "Floating point error occurred";       break;
		case SIGILL:     msg = "Illegal instruction";                 break;
		case SIGSEGV:    msg = "Segfault";                            break;
	}

	//Outputting to console is not technically allowed by the Windows docs
	//If this signal is triggered from the wrong thread it might cause stackoverflow, but what are you gonna do?
	//Crash again?
	//For debugging purposes however, this is very useful
	//Turn this off by defining _NO_SIGNAL_HANDLING

	CharString msgStr = CharString_createRefCStrConst(msg);

	Log_printStackTrace(Platform_instance->alloc, 1, ELogLevel_Error, ELogOptions_Default);
	Log_log(Platform_instance->alloc, ELogLevel_Error, ELogOptions_Default, &msgStr);
	exit(sig);
}

//Allocator keeps track of allocations on debug mode (and only about size/count on release)
//For these allocations, it has a special allocator that doesn't use itself.

AtomicI64 Allocator_memoryAllocationCount = { 0 };
AtomicI64 Allocator_memoryAllocationSize = { 0 };

typedef struct DebugAllocation {

	U64 location, length;
	StackTrace stack;

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
		Buffer traceText;        //Owns the callstack text stack[] points into; see Platform_ownStackTrace
	#endif

} DebugAllocation;

TList(DebugAllocation);
THashSet(DebugAllocation);
TListImpl(DebugAllocation);
THashSetImplKeyField(DebugAllocation, U64, location);

Allocator Allocator_allocationsAllocator;
Allocator Allocator_trackedAllocator;

//Keyed on the address and statically zeroed, since the tracker is live from the first allocation.
//Everything it allocates comes from Allocator_allocationsAllocator: a tracked allocation here would re-enter the
// tracker, which SpinLock_lock lets the owning thread do, and mutate the set mid growth.

HashSetDebugAllocation Allocator_allocations;
SpinLock Allocator_lock;                              //Multi threading safety

#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)

	//A web frame is a pointer into a recycled ring of callstack text, and these traces are printed at
	//shutdown, long after the ring moved on (see types/base/platforms/unix/uerror.c).
	//An allocation record has a lifetime, unlike an Error, so it can own the text instead: copy the whole
	//string once and rebase the frames onto the copy.
	//The copy comes from Allocator_allocationsAllocator, which does not route back through the tracked
	//allocator, so this cannot recurse.

	void Platform_ownStackTrace(DebugAllocation *captured) {

		captured->traceText = Buffer_createNull();

		//Every reader checks the slot's generation before following the frames, and copying is a read too:
		// the text is only this record's callstack while the ring hasn't handed the slot on.
		//A copy taken without that check holds an unrelated stack, and the OWNED stamp below would make it
		// authoritative, which is the one state a trace can no longer be checked out of.

		if(!Error_webStackTraceIsLive((const void *const *) captured->stack))
			return;

		const C8 *first = (const C8*) captured->stack[1];

		if(!first)
			return;

		U64 len = 0;

		while(first[len])
			++len;

		Buffer copy = Buffer_createNull();

		//A failed copy leaves the frames pointing at the ring, which the reader reports as expired.
		//That is a worse leak report, not a wrong one, and it must not fail the allocation itself.

		if(!Buffer_createUninitializedBytes(len + 1, &Allocator_allocationsAllocator, &copy, NULL))
			return;

		C8 *dst = (C8*) copy.ptrNonConst;

		for(U64 i = 0; i <= len; ++i)
			dst[i] = first[i];

		//Checked again now the copy is made: a recycle partway through it takes the head of one stack and
		// the tail of another, so only a slot that held its generation throughout may be owned.
		//The frames stay on the ring otherwise, which the reader reports as expired.

		if(!Error_webStackTraceIsLive((const void *const *) captured->stack)) {
			Buffer_free(&copy, &Allocator_allocationsAllocator);
			return;
		}

		for(U64 i = 1; i < STACKTRACE_SIZE && captured->stack[i]; ++i)
			captured->stack[i] = dst + ((const C8*) captured->stack[i] - first);

		captured->stack[0] = ERROR_WEB_STACKTRACE_OWNED;
		captured->traceText = copy;
	}

	void Platform_disownStackTrace(DebugAllocation *captured) {
		Buffer_free(&captured->traceText, &Allocator_allocationsAllocator);
	}

#endif

//Allocation

Bool Platform_allocNoTracking(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	if(!output)
		retError(clean, Error_nullPointer(2, "allocCallbackNoCheck()::output is required"));

	void *ptr = Platform_allocate(allocator, length);

	if(!ptr)
		retError(clean, Error_outOfMemory(0, "allocCallbackNoCheck() malloc failed"));

	*output = Buffer_createManagedPtr(ptr, length);

clean:
	return s_uccess;
}

void Platform_freeNoTracking(void *allocator, Buffer buf) {
	Platform_free(allocator, buf.ptrNonConst, Buffer_length(buf));
}

//Normal allocator

Bool Platform_allocTracked(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	Bool allocated = false;
	void *ptr = NULL;

	if(!output)
		retError(clean, Error_nullPointer(2, "allocCallback()::output is required"));

	ptr = Platform_allocate(allocator, length);
	allocated = true;

	if(!ptr)
		retError(clean, Error_outOfMemory(0, "allocCallback() malloc failed"));

	gotoIfError3(clean, Platform_onAllocate(ptr, length, e_rr));

	*output = Buffer_createManagedPtr(ptr, length);
clean:

	if(!s_uccess && allocated)
		Platform_free(allocator, ptr, length);

	return s_uccess;
}

void Platform_freeTracked(void *allocator, Buffer buf) {

	(void) allocator;

	if(Platform_onFree(buf.ptrNonConst, Buffer_length(buf)))
		Platform_free(allocator, buf.ptrNonConst, Buffer_length(buf));
}

static Bool Platform_protectTracked(void *allocator, Buffer buf, EGuardAccess access) {
	return GuardAlloc_enabled() && GuardAlloc_protect(allocator, buf, access);
}

Bool Platform_onAllocate(void *ptr, U64 length, Error *e_rr) {

	Bool s_uccess = true;
	ELockAcquire acq = ELockAcquire_Invalid;
	(void) ptr; (void) e_rr;

	AtomicI64_add(&Allocator_memoryAllocationCount, 1);
	AtomicI64_add(&Allocator_memoryAllocationSize, length);

	#ifndef NDEBUG

		DebugAllocation captured = (DebugAllocation) { 0 };
		captured.location = (U64) ptr;
		captured.length = length;

		Error_captureStackTrace(captured.stack, STACKTRACE_SIZE, 1);

		#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
			Platform_ownStackTrace(&captured);
		#endif

		acq = SpinLock_lock(&Allocator_lock, U64_MAX);

		if(acq < ELockAcquire_Success)        //Should never happen
			retError(clean, Error_invalidState(0, "Platform_onAllocate() allocator lock failed to acquire"));

		U64 existing = U64_MAX;

		gotoIfError3(clean, HashSetDebugAllocation_insert(
			&Allocator_allocations, captured, &existing, &Allocator_allocationsAllocator, e_rr
		));

		//An address that is still tracked means a free of it went unseen.
		//The new allocation takes over the record, and the stale one gives its count and bytes back.

		if (existing != U64_MAX) {

			DebugAllocation *stale = &Allocator_allocations.list.ptrNonConst[existing];

			Log_errorLn(
				&Allocator_allocationsAllocator,
				"Allocation at %p with length %"PRIu64" was allocated again with length %"PRIu64" while still tracked, "
				"so a free of it went unseen! The stale allocation was made at:",
				ptr, stale->length, length
			);

			Log_printCapturedStackTrace(&Allocator_allocationsAllocator, stale->stack, ELogLevel_Error, ELogOptions_Default);

			AtomicI64_sub(&Allocator_memoryAllocationCount, 1);
			AtomicI64_sub(&Allocator_memoryAllocationSize, stale->length);

			#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
				Platform_disownStackTrace(stale);
			#endif

			*stale = captured;
		}

	#endif

	goto clean;

clean:

	//The set owns the copied callstack text once the record lands in it, whether that was an insert or a
	// replacement, and Platform_onFree frees it together with the record.
	//A record that never got that far still owns it here.

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
		if(!s_uccess)
			Platform_disownStackTrace(&captured);
	#endif

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Allocator_lock);

	return s_uccess;
}

Bool Platform_onFree(void *ptr, U64 len) {

	(void) ptr;

	//Validate if allocation and allocation size matches.
	//If not, warn here and return false

	ELockAcquire acq = ELockAcquire_Invalid;
	Error *e_rr = NULL;
	Bool s_uccess = true;

	(void) e_rr;

	#ifndef NDEBUG

		acq = SpinLock_lock(&Allocator_lock, U64_MAX);

		if(acq < ELockAcquire_Success) {
			Log_errorLn(&Allocator_allocationsAllocator, "Platform_onFree Allocator_lock failed");
			retError(clean, Error_invalidState(0, "Platform_onFree() allocator lock failed to acquire"));
		}

		const U64 key = (U64) ptr;
		const U64 i = HashSetDebugAllocation_find(&Allocator_allocations, &key);

		if(i == U64_MAX) {

			//Only the exact address is tracked, so a free inside a live allocation lands here and is named

			for (U64 j = 0; j < Allocator_allocations.list.length; ++j) {

				const DebugAllocation *captured = &Allocator_allocations.list.ptr[j];

				if(key >= captured->location && key - captured->location < captured->length)
					Log_errorLn(
						&Allocator_allocationsAllocator,
						"Allocation at %p with length %"PRIu64" collides with free at %p with length %"PRIu64
						" this is invalid!",
						(const void*) captured->location, captured->length, ptr, len
					);
			}

			Log_errorLn(
				&Allocator_allocationsAllocator,
				"Allocation that was freed at %p with length %"PRIu64" was not found in the allocation list!",
				ptr, len
			);

			s_uccess = false;
			goto clean;
		}

		if(len != Allocator_allocations.list.ptr[i].length)        //Still erase it, but reluctantly
			Log_errorLn(
				&Allocator_allocationsAllocator,
				"Allocation at %p was allocated with length %"PRIu64" but freed with length %"PRIu64"!",
				ptr, Allocator_allocations.list.ptr[i].length, len
			);

		DebugAllocation erased = (DebugAllocation) { 0 };

		if(!HashSetDebugAllocation_eraseSwap(&Allocator_allocations, i, &erased, NULL)) {

			Log_errorLn(&Allocator_allocationsAllocator, "Platform_onFree allocation index and list disagree");
			s_uccess = false;
			goto clean;
		}

		#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
			Platform_disownStackTrace(&erased);
		#endif

		if (acq == ELockAcquire_Acquired) {
			SpinLock_unlock(&Allocator_lock);
			acq = ELockAcquire_Invalid;
		}

	#endif

	//Free from counter

	AtomicI64_sub(&Allocator_memoryAllocationCount, 1);
	AtomicI64_sub(&Allocator_memoryAllocationSize, len);

	goto clean;

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Allocator_lock);

	return s_uccess;
}

void Platform_printAllocations(U64 offset, U64 length, U64 minAllocationSize) {

	(void) offset; (void) length; (void) minAllocationSize;

	ELockAcquire acq = ELockAcquire_Invalid;
	Bool s_uccess = true;
	Error *e_rr = NULL;
	(void) s_uccess; (void) e_rr;

	#ifndef NDEBUG

		acq = SpinLock_lock(&Allocator_lock, U64_MAX);

		if(acq < ELockAcquire_Success) {
			Log_errorLn(&Allocator_allocationsAllocator, "Platform_printAllocations Allocator_lock failed");
			retError(clean, Error_invalidState(0, "Platform_printAllocations() allocator lock failed to acquire"));
		}

		if(!length)
			length = Allocator_allocations.list.length;

		Log_debugLn(
			&Allocator_allocationsAllocator, "Showing up to %"PRIu64" allocations starting at offset %"PRIu64"", length, offset
		);

		U64 capturedLength = 0;

		for(U64 i = offset; i < offset + length && i < Allocator_allocations.list.length; ++i) {

			const DebugAllocation *captured = &Allocator_allocations.list.ptr[i];

			if(captured->length < minAllocationSize)
				continue;

			Log_debugLn(
				&Allocator_allocationsAllocator,
				"Allocation %"PRIu64" at %p with length %"PRIu64" allocated at:",
				i, captured->location, captured->length
			);

			Log_printCapturedStackTrace(
				&Allocator_allocationsAllocator, captured->stack, ELogLevel_Debug, ELogOptions_Default
			);

			capturedLength += captured->length;
		}

		Log_debugLn(&Allocator_allocationsAllocator, "Showed %"PRIu64" bytes of allocations", capturedLength);

	#endif

	goto clean;

clean:
	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Allocator_lock);
}

U64 Platform_getActiveAllocations(U64 minAllocationSize) {
	
	(void) minAllocationSize;

	U64 active = 0;

	Bool s_uccess = true;
	Error *e_rr = NULL;
	(void) s_uccess; (void) e_rr;

	ELockAcquire acq = SpinLock_lock(&Allocator_lock, U64_MAX);

	if (acq < ELockAcquire_Success) {
		Log_errorLn(&Allocator_allocationsAllocator, "Platform_getActiveAllocations Allocator_lock failed");
		retError(clean, Error_invalidState(0, "Platform_getActiveAllocations() allocator lock failed to acquire"));
	}

	#ifndef NDEBUG

		for (U64 i = 0; i < Allocator_allocations.list.length; ++i) {

			const DebugAllocation* captured = &Allocator_allocations.list.ptr[i];

			if (captured->length < minAllocationSize)
				continue;

			++active;
		}

	#else
		active = AtomicI64_add(&Allocator_memoryAllocationCount, 0);
	#endif

clean:
	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Allocator_lock);

	return active;
}

void Allocator_reportLeaks() {

	const I64 memCount = AtomicI64_add(&Allocator_memoryAllocationCount, 0);
	const I64 memSize = AtomicI64_add(&Allocator_memoryAllocationSize, 0);

	if (memCount || memSize) {

		Log_warnLn(&Allocator_allocationsAllocator, "Leaked %"PRIu64" bytes in %"PRIu64" allocations.", memSize, memCount);

		#ifndef NDEBUG
			Platform_printAllocations(0, 8, 0);
		#endif
	}
}

//Platform creation

Platform *Platform_instance = 0, platformInstance = { 0 };

Bool Platform_create(int cmdArgc, const C8 *cmdArgs[], void *data, void *allocator, EPlatformCreateFlags flags, Error *e_rr) {

	Bool s_uccess = true;

	//First, and returned from directly like the check below, so a bad call never tears down a platform that exists.

	if(flags & EPlatformCreateFlags_Invalid) {

		if(e_rr)
			*e_rr = Error_invalidEnum(
				4, (U64) flags, ((U64) 1 << EPlatformCreateFlags_Count) - 1, "Platform_create()::flags has unknown bits"
			);

		return false;
	}

	//Returns directly rather than through clean, which runs Platform_cleanup() on the way out.
	//Every other failure below happens to a platform this call is building, so tearing it down is right;
	// this one happens to a platform somebody else already owns, and freeing it is the opposite of refusing.
	//platform.h documents dlls calling this defensively, and on android each suite creates and cleans its own,
	// so the old behaviour moved the symptom to whichever suite ran next.

	if(Platform_instance) {

		if(e_rr)
			*e_rr = Error_invalidOperation(0, "Platform_create() failed, platform was already initialized");

		return false;
	}

	if(cmdArgc && !cmdArgs)
		retError(clean, Error_invalidParameter(
			!cmdArgc ? 0 : 1, 0, "Platform_create()::cmdArgs are required when cmdArgc is set"
		));

	#ifndef _NO_SIGNAL_HANDLING
		signal(SIGABRT, sigFunc);
		signal(SIGFPE,    sigFunc);
		signal(SIGILL,    sigFunc);
		signal(SIGINT,    sigFunc);
		signal(SIGSEGV, sigFunc);
		signal(SIGTERM, sigFunc);
	#endif

	Allocator_allocationsAllocator = (Allocator) {
		.alloc = Platform_allocNoTracking,
		.free = Platform_freeNoTracking
	};

	Allocator_trackedAllocator = (Allocator) {
		.ptr = allocator,
		.alloc = Platform_allocTracked,
		.free = Platform_freeTracked,
		.protect = Platform_protectTracked
	};

	//Seeded before anything builds a slot array, because a table captures the seed once and keeps it.
	//Buffer_csprng can fail where there is no entropy source, and a table with a predictable seed is a weaker
	// one rather than a broken one, so the fallback only has to differ between runs.

	U64 hashSeed = 0;

	if(!Buffer_csprng(Buffer_createRef(&hashSeed, sizeof(hashSeed))))
		hashSeed = (U64) Time_now() ^ (U64) (const void*) &hashSeed;

	HashIndex_initSeed(hashSeed);

	#ifndef NDEBUG

		gotoIfError3(clean, HashSetDebugAllocation_reserve(
			&Allocator_allocations, 256, &Allocator_allocationsAllocator, e_rr
		));

	#endif

	Allocator_memoryAllocationCount = Allocator_memoryAllocationSize = (AtomicI64) { 0 };

	Platform_instance = &platformInstance;
	*Platform_instance = (Platform) {
		.platformType = _PLATFORM_TYPE,
		.cpuFeatures = Platform_detectCPUFeatures(),
		.data = data,
		.alloc = &Allocator_trackedAllocator,
		.types = (PlatformTypes) {
			.memoryStream = MemoryStream_makeType(&Allocator_trackedAllocator),
			.encryptionStream = EncryptionStream_makeType(&Allocator_trackedAllocator),
			.fileHandle = FileHandle_makeType(&Allocator_trackedAllocator),
			.fileStream = FileStream_makeType(&Allocator_trackedAllocator)
		},
		.hashSeed = hashSeed
	};

	gotoIfError3(clean, Platform_detectCPUInfo(&Platform_instance->cpuInfo, Platform_instance->alloc, e_rr));

	//After the instance exists on purpose: the SIMD backends diagnose a rejection through Log, which needs the
	// platform allocator, and nothing done above this point depends on the verdict (the failure path cleans it all up).

	if(!Platform_checkCPUSupport())
		retError(clean, Error_unsupportedOperation(
			0, "Platform_create() failed: Unsupported CPU. Please look at the minimum requirements to run OxC3"
		));

	//A failure disables AES instead of the platform: everything else still works, and the AES functions refuse with
	// an error that says why.

	if((flags & EPlatformCreateFlags_PrepareAES) && !Buffer_aesEnabled())
		Log_warnLnx("Platform_create() AES-GCM failed its known answer test on this CPU, so encryption is disabled");

	ListCharString sl = (ListCharString) { 0 };

	if(cmdArgc > 1) {

		gotoIfError3(clean, ListCharString_create(cmdArgc - 1, Platform_instance->alloc, &sl, e_rr));

		//If we're passed invalid cmdArg this could be a problem
		//But that'd happen anyways

		for(int i = 1; i < cmdArgc; ++i)
			sl.ptrNonConst[i - 1] = CharString_createRefCStrConst(cmdArgs[i]);
	}

	Platform_instance->args = sl;
	Platform_instance->useWorkingDir = !!(flags & EPlatformCreateFlags_UseWorkingDir);

	gotoIfError3(clean, Platform_initExt(e_rr));

	//Nothing writes these after the platform is up and every path resolution and job queue reads them,
	// so a stray write faults at the writer.
	//defaultDir refs workDirectory or appDirectory, so it is covered with them.

	CharString_protectDbg(Platform_instance->workDirectory, Platform_instance->alloc, EGuardAccess_Read);
	CharString_protectDbg(Platform_instance->appDirectory, Platform_instance->alloc, EGuardAccess_Read);
	ListCharString_protectDbg(Platform_instance->args, Platform_instance->alloc, EGuardAccess_Read);
	ListU32_protectDbg(Platform_instance->cpuInfo.performance.cpus, Platform_instance->alloc, EGuardAccess_Read);
	ListU32_protectDbg(Platform_instance->cpuInfo.efficiency.cpus, Platform_instance->alloc, EGuardAccess_Read);

clean:

	if(!s_uccess)
		Platform_cleanup();

	return s_uccess;
}

void Platform_cleanup() {

	if(!Platform_instance)
		return;

	CharString_free(&Platform_instance->workDirectory, Platform_instance->alloc);
	CharString_free(&Platform_instance->appDirectory, Platform_instance->alloc);
	ListCharString_free(&Platform_instance->args, Platform_instance->alloc);
	ListU32_free(&Platform_instance->cpuInfo.performance.cpus, Platform_instance->alloc);
	ListU32_free(&Platform_instance->cpuInfo.efficiency.cpus, Platform_instance->alloc);

	SpinLock_lock(&Platform_instance->virtualSectionsLock, U64_MAX);

	for (U64 i = 0; i < Platform_instance->virtualSections.length; ++i) {
		VirtualSection *sect = &Platform_instance->virtualSections.ptrNonConst[i];
		CharString_free(&sect->path, Platform_instance->alloc);
	}

	for(U64 i = 0; i < Platform_instance->archives.length; ++i)
		CAFile_free(&Platform_instance->archives.ptrNonConst[i], Platform_instance->alloc);

	ListCAFile_free(&Platform_instance->archives, Platform_instance->alloc);
	ListVirtualSection_free(&Platform_instance->virtualSections, Platform_instance->alloc);

	Allocator_reportLeaks();

	#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(NDEBUG)
		for(U64 i = 0; i < Allocator_allocations.list.length; ++i)
			Platform_disownStackTrace(&Allocator_allocations.list.ptrNonConst[i]);
	#endif

	HashSetDebugAllocation_free(&Allocator_allocations, &Allocator_allocationsAllocator);

	Platform_cleanupExt();

	*Platform_instance = (Platform) { 0 };
	Platform_instance = NULL;
}
