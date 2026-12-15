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

//types/base/platforms/windows/wthread.c

#include "types/base/thread.h"
#include "types/base/wait_address.h"
#include "types/base/error.h"
#include "types/base/buffer_base.h"
#include "types/base/mathi.h"
#include "types/base/allocator.h"
#include "types/base/constants.h"

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

void Thread_freeExt(Thread *thread) {
	if(thread->nativeHandle)
		CloseHandle(thread->nativeHandle);
}

U64 Thread_getId() { return GetCurrentThreadId(); }

Bool Thread_sleep(Ns ns) {

	const LARGE_INTEGER ft = (LARGE_INTEGER) { .QuadPart = -(I64) ((U64_min(ns, I64_MAX) + 99) / 100) };
	
	const HANDLE timer = CreateWaitableTimerExW(
		NULL,
		NULL,
		CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
		TIMER_ALL_ACCESS
	);

	if(!timer)
		return false;

	if (!SetWaitableTimer(timer, &ft, 0, NULL, NULL, 0)) {
		CloseHandle(timer);
		return false;
	}

	WaitForSingleObject(timer, INFINITE);
	CloseHandle(timer);
	return true;
}

DWORD ThreadFunc(Thread *thread) {

	if(thread && thread->callback)
		thread->callback(thread->objectHandle);

	return 0;
}

Bool Thread_create(const Allocator *alloc, ThreadCallbackFunction callback, void *objectHandle, Thread **thread, Error *e_rr) {

	Bool s_uccess = true;

	if(!thread)
		retError(clean, Error_nullPointer(2, "Thread_create()::thread is required"));

	if(*thread)
		retError(clean, Error_invalidParameter(2, 0, "Thread_create()::*thread isn't NULL, might indicate memleak"));

	if(!callback)
		retError(clean, Error_nullPointer(0, "Thread_create()::callback is required"));

	if(!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(0, "Thread_create()::alloc is required"));

	Buffer buf = Buffer_createNull();
	gotoIfError3(clean, alloc->alloc(alloc->ptr, sizeof(Thread), &buf, e_rr));

	Thread *thr = (*thread = (Thread*) buf.ptr);

	thr->callback = callback;
	thr->objectHandle = objectHandle;

	thr->nativeHandle = CreateThread(0, 0, (LPTHREAD_START_ROUTINE)ThreadFunc, thr, 0, NULL);

	if (!thr->nativeHandle) {

		const DWORD result = GetLastError();

		alloc->free(alloc->ptr, buf);
		*thread = NULL;
		retError(clean, Error_platformError(0, result, "Thread_create() couldn't create thread"));
	}

clean:
	return s_uccess;
}

Bool Thread_wait(Thread *thread, Error *e_rr) {

	Bool s_uccess = true;

	if(!thread)
		retError(clean, Error_nullPointer(0, "Thread_wait()::thread is required"));

	if(!thread->nativeHandle)
		goto clean;

	if(GetThreadId(thread->nativeHandle) == GetCurrentThreadId())
		retError(clean, Error_invalidOperation(0, "Thread_wait() cannot wait on the calling thread"));

	if(WaitForSingleObject(thread->nativeHandle, INFINITE) != WAIT_OBJECT_0)
		retError(clean, Error_platformError(0, GetLastError(), "Thread_wait() couldn't wait on thread"));

	if(!CloseHandle(thread->nativeHandle))
		retError(clean, Error_platformError(0, GetLastError(), "Thread_wait() couldn't close thread handle"));

	thread->nativeHandle = NULL;

clean:
	return s_uccess;
}

Bool Thread_setPriority(EThreadPriority priority, Error *e_rr) {

	Bool s_uccess = true;

	if((U32) priority >= EThreadPriority_Count)
		retError(clean, Error_invalidEnum(0, (U64) priority, EThreadPriority_Count, "Thread_setPriority()::priority"));

	const int level =
		priority == EThreadPriority_Critical ? THREAD_PRIORITY_ABOVE_NORMAL :
		priority == EThreadPriority_Background ? THREAD_PRIORITY_BELOW_NORMAL : THREAD_PRIORITY_NORMAL;

	if(!SetThreadPriority(GetCurrentThread(), level))
		retError(clean, Error_platformError(0, GetLastError(), "Thread_setPriority() SetThreadPriority failed"));

	//Normal inherits the process power policy; Background opts into EcoQoS and Critical opts out.

	THREAD_POWER_THROTTLING_STATE state = (THREAD_POWER_THROTTLING_STATE) {
		.Version = THREAD_POWER_THROTTLING_CURRENT_VERSION,
		.ControlMask = priority == EThreadPriority_Normal ? 0 : THREAD_POWER_THROTTLING_EXECUTION_SPEED,
		.StateMask = priority == EThreadPriority_Background ? THREAD_POWER_THROTTLING_EXECUTION_SPEED : 0
	};

	//Older Windows doesn't know the class; the priority above still applies there

	SetThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &state, sizeof(state));

clean:
	return s_uccess;
}

Bool Thread_setAffinity(const U32 *cpus, U64 count, Error *e_rr) {

	Bool s_uccess = true;

	if(count && !cpus)
		retError(clean, Error_nullPointer(0, "Thread_setAffinity()::cpus is required"));

	if(count > U32_MAX)
		retError(clean, Error_outOfBounds(1, count, U32_MAX, "Thread_setAffinity()::count"));

	if(!SetThreadSelectedCpuSets(GetCurrentThread(), (const ULONG*) cpus, (ULONG) count))
		retError(clean, Error_platformError(0, GetLastError(), "Thread_setAffinity() SetThreadSelectedCpuSets failed"));

clean:
	return s_uccess;
}

//WaitOnAddress and WakeByAddress* are Windows 8 and up; Synchronization.lib is linked in CMakeLists.

U32 WaitAddress_load(volatile U32 *word) {
	return _InterlockedCompareExchange((volatile LONG*) word, 0, 0);
}

void WaitAddress_bump(volatile U32 *word) {
	_InterlockedExchangeAdd((volatile LONG*) word, 1);
}

//QueryPerformanceCounter in ns, the monotonic clock the wait measures its timeout on; false when the clock fails.

static Bool WaitAddress_now(Ns *out) {

	LARGE_INTEGER counter, frequency;

	if(!QueryPerformanceCounter(&counter) || !QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
		return false;

	const U64 ticks = (U64) counter.QuadPart;
	const U64 perSecond = (U64) frequency.QuadPart;

	*out = ticks / perSecond * SECOND + (Ns) ((F64) (ticks % perSecond) * SECOND / perSecond);
	return true;
}

Bool WaitAddress_waitWhileEquals(volatile U32 *word, U32 expected, Ns timeout) {

	MemoryBarrier();

	//A wait shorter than the system tick can return early and WaitOnAddress can wake with the word unchanged,
	// so it waits again for what is left, rounded up to whole ms (a DWORD of ms, so ns would overflow past ~4.29 s).

	Ns start;

	if(!WaitAddress_now(&start))
		return false;

	while(WaitAddress_load(word) == expected) {

		Ns now;

		if(!WaitAddress_now(&now))
			return false;

		const Ns spent = now - start;

		if(spent >= timeout)
			break;

		const Ns left = timeout - spent;
		const U64 milliseconds = left / MS + (left % MS ? 1 : 0);

		if (
			!WaitOnAddress(word, &expected, sizeof(expected), (DWORD) U64_min(milliseconds, INFINITE - 1)) &&
			GetLastError() != ERROR_TIMEOUT
		)
			return false;
	}

	return WaitAddress_load(word) != expected;
}

void WaitAddress_wakeOne(volatile U32 *word) {
	WakeByAddressSingle((void*) word);      //Takes a plain pointer; the word is only volatile for our own reads
}

void WaitAddress_wakeAll(volatile U32 *word) {
	WakeByAddressAll((void*) word);
}
