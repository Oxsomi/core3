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

//types/base/platforms/unix/uthread.c

//glibc declares cpu_set_t and sched_setaffinity as GNU extensions; before any include, since the first one decides

#ifndef _GNU_SOURCE
	#define _GNU_SOURCE
#endif

#include "types/base/thread.h"
#include "types/base/wait_address.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/base/platform_types.h"

#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>

#if _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID
	#include <sched.h>
	#include <sys/resource.h>
	#include <sys/syscall.h>
	#include <linux/futex.h>
	#include <limits.h>
#elif _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS
	#include <pthread/qos.h>
#elif defined(__EMSCRIPTEN_PTHREADS__)
	#include <emscripten/emscripten.h>
	#include <emscripten/threading.h>
	#include <limits.h>
#endif

//Nothing to do for uthread, unlike wthread.
void Thread_freeExt(Thread *thread) { (void) thread; }

U64 Thread_getId() { return (U64) (uintptr_t) pthread_self(); }

Bool Thread_sleep(Ns ns) {

	struct timespec remaining, request = { (time_t)(ns / SECOND), (long) (ns % SECOND) };

	while(true) {

		errno = 0;
		int ret = nanosleep(&request, &remaining);

		if(!ret)
			return true;

		if(errno == EINTR) {
			request = remaining;
			continue;
		}

		return false;
	}
}

void *ThreadFunc(void *t) {

	Thread *thread = (Thread*) t;

	if(thread && thread->callback)
		thread->callback(thread->objectHandle);

	return NULL;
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

	Buffer buf = (Buffer) { 0 };
	gotoIfError3(clean, alloc->alloc(alloc->ptr, sizeof(Thread), &buf, e_rr));

	Thread *thr = (*thread = (Thread*) buf.ptr);

	thr->callback = callback;
	thr->objectHandle = objectHandle;
	thr->nativeHandle = NULL;

	const int result = pthread_create((pthread_t*) &thr->nativeHandle, NULL, ThreadFunc, thr);

	if(result) {

		alloc->free(alloc->ptr, buf);
		*thread = NULL;
		retError(clean, Error_platformError(0, (U64) result, "Thread_create() couldn't create thread"));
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

	const int result = pthread_join((pthread_t) thread->nativeHandle, NULL);

	if(result)
		retError(clean, Error_platformError(0, (U64) result, "Thread_wait() couldn't wait on thread"));

	thread->nativeHandle = NULL;

clean:
	return s_uccess;
}

Bool Thread_setPriority(EThreadPriority priority, Error *e_rr) {

	Bool s_uccess = true;

	if((U32) priority >= EThreadPriority_Count)
		retError(clean, Error_invalidEnum(0, (U64) priority, EThreadPriority_Count, "Thread_setPriority()::priority"));

	#if _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID

		//Raising priority, including restoring Normal after Background, can require CAP_SYS_NICE.

		const int nice = priority == EThreadPriority_Critical ? -5 : priority == EThreadPriority_Background ? 10 : 0;
		const pid_t tid = (pid_t) syscall(SYS_gettid);

		if(setpriority(PRIO_PROCESS, (id_t) tid, nice))
			retError(clean, Error_platformError(0, (U64) errno, "Thread_setPriority() setpriority failed"));

	#elif _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS

		//QoS is what Apple's scheduler places by: utility goes to the efficiency cores

		const qos_class_t qos =
			priority == EThreadPriority_Critical ? QOS_CLASS_USER_INTERACTIVE :
			priority == EThreadPriority_Background ? QOS_CLASS_UTILITY : QOS_CLASS_USER_INITIATED;

		const int err = pthread_set_qos_class_self_np(qos, 0);

		if(err)
			retError(clean, Error_platformError(0, (U64) err, "Thread_setPriority() pthread_set_qos_class_self_np failed"));

	#endif

clean:
	return s_uccess;
}

Bool Thread_setAffinity(const U32 *cpus, U64 count, Error *e_rr) {

	Bool s_uccess = true;

	if(count && !cpus)
		retError(clean, Error_nullPointer(0, "Thread_setAffinity()::cpus is required"));

	#if _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID

		static _Thread_local cpu_set_t originalSet;
		static _Thread_local Bool hasOriginalSet;

		cpu_set_t set;
		CPU_ZERO(&set);

		for(U64 i = 0; i < count; ++i) {

			if(cpus[i] >= CPU_SETSIZE)
				retError(clean, Error_outOfBounds(0, cpus[i], CPU_SETSIZE, "Thread_setAffinity()::cpus[i]"));

			CPU_SET(cpus[i], &set);
		}

		//Keep the inherited restriction so clearing our selection restores it, including process CPU limits.

		if(!count && !hasOriginalSet)
			goto clean;

		cpu_set_t previousSet;

		if(count && !hasOriginalSet && sched_getaffinity(0, sizeof(previousSet), &previousSet))
			retError(clean, Error_platformError(0, (U64) errno, "Thread_setAffinity() sched_getaffinity failed"));

		if(!count)
			set = originalSet;

		if(sched_setaffinity((pid_t) syscall(SYS_gettid), sizeof(set), &set))
			retError(clean, Error_platformError(0, (U64) errno, "Thread_setAffinity() sched_setaffinity failed"));

		if(count && !hasOriginalSet)
			originalSet = previousSet;

		hasOriginalSet = count != 0;

	#endif

clean:
	return s_uccess;
}

U32 WaitAddress_load(volatile U32 *word) {
	return __atomic_load_n(word, __ATOMIC_ACQUIRE);
}

void WaitAddress_bump(volatile U32 *word) {
	__atomic_fetch_add(word, 1, __ATOMIC_SEQ_CST);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
}

#if _PLATFORM_TYPE != PLATFORM_WEB

	//'timeout' from now on 'clock', as the absolute monotonic deadline both unix waits measure against.

	static Bool WaitAddress_deadline(clockid_t clock, Ns timeout, struct timespec *out) {

		struct timespec deadline;

		if(clock_gettime(clock, &deadline))
			return false;

		deadline.tv_sec += (time_t) (timeout / SECOND);
		deadline.tv_nsec += (long) (timeout % SECOND);

		if(deadline.tv_nsec >= (long) SECOND) {
			deadline.tv_nsec -= (long) SECOND;
			++deadline.tv_sec;
		}

		*out = deadline;
		return true;
	}

#endif

#if _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID

	Bool WaitAddress_waitWhileEquals(volatile U32 *word, U32 expected, Ns timeout) {

		__atomic_thread_fence(__ATOMIC_SEQ_CST);

		//FUTEX_WAIT_BITSET sleeps until an absolute CLOCK_MONOTONIC deadline, so an early wake or EINTR waits for the rest.

		struct timespec deadline;

		if(!WaitAddress_deadline(CLOCK_MONOTONIC, timeout, &deadline))
			return false;

		while(__atomic_load_n(word, __ATOMIC_ACQUIRE) == expected) {

			const long res = syscall(
				SYS_futex, word, FUTEX_WAIT_BITSET | FUTEX_PRIVATE_FLAG, expected, &deadline, NULL, FUTEX_BITSET_MATCH_ANY
			);

			if(!res)
				continue;

			const int error = errno;

			//Only EINTR and EAGAIN are transient; ETIMEDOUT ends the wait, any other error refuses at once.

			if(error == ETIMEDOUT)
				break;

			if(error != EINTR && error != EAGAIN)
				return false;
		}

		return __atomic_load_n(word, __ATOMIC_ACQUIRE) != expected;
	}

	void WaitAddress_wakeOne(volatile U32 *word) {
		syscall(SYS_futex, word, FUTEX_WAKE | FUTEX_PRIVATE_FLAG, 1, NULL, NULL, 0);
	}

	void WaitAddress_wakeAll(volatile U32 *word) {
		syscall(SYS_futex, word, FUTEX_WAKE | FUTEX_PRIVATE_FLAG, INT_MAX, NULL, NULL, 0);
	}

#elif _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS

	//Apple keeps __ulock_wait undocumented, so the wait is a condition variable; the wake calls take the mutex
	// so a waiter about to sleep can't miss the bump that already happened.
	//The mutex and condvar stay process-wide: a wait primitive has no object to live in.

	static pthread_mutex_t waitMutex = PTHREAD_MUTEX_INITIALIZER;
	static pthread_cond_t waitCond = PTHREAD_COND_INITIALIZER;

	Bool WaitAddress_waitWhileEquals(volatile U32 *word, U32 expected, Ns timeout) {

		__atomic_thread_fence(__ATOMIC_SEQ_CST);

		struct timespec deadline;

		if(!WaitAddress_deadline(CLOCK_MONOTONIC, timeout, &deadline))
			return false;

		pthread_mutex_lock(&waitMutex);

		Bool failed = false;

		while(__atomic_load_n(word, __ATOMIC_ACQUIRE) == expected) {

			struct timespec now;

			if(clock_gettime(CLOCK_MONOTONIC, &now)) {
				failed = true;
				break;
			}

			if(now.tv_sec >= deadline.tv_sec && (now.tv_sec > deadline.tv_sec || now.tv_nsec >= deadline.tv_nsec))
				break;

			//pthread_cond_timedwait_relative_np takes a duration, so the monotonic deadline becomes the time left.

			struct timespec left = { deadline.tv_sec - now.tv_sec, deadline.tv_nsec - now.tv_nsec };

			if(left.tv_nsec < 0) {
				left.tv_nsec += (long) SECOND;
				--left.tv_sec;
			}

			const int waitResult = pthread_cond_timedwait_relative_np(&waitCond, &waitMutex, &left);

			if(waitResult && waitResult != ETIMEDOUT) {
				failed = true;
				break;
			}
		}

		const Bool woken = !failed && __atomic_load_n(word, __ATOMIC_ACQUIRE) != expected;

		pthread_mutex_unlock(&waitMutex);
		return woken;
	}

	void WaitAddress_wakeOne(volatile U32 *word) {
		//waitCond is shared by every word, so a signal can wake a waiter of another word; broadcast instead.
		WaitAddress_wakeAll(word);
	}

	void WaitAddress_wakeAll(volatile U32 *word) {
		(void) word;
		pthread_mutex_lock(&waitMutex);
		pthread_cond_broadcast(&waitCond);
		pthread_mutex_unlock(&waitMutex);
	}

#else

	#if defined(__EMSCRIPTEN_PTHREADS__)

		//The threaded web flavor blocks on emscripten's futexes, like Linux does.

		Bool WaitAddress_waitWhileEquals(volatile U32 *word, U32 expected, Ns timeout) {

			__atomic_thread_fence(__ATOMIC_SEQ_CST);

			//Both emscripten_get_now (monotonic) and emscripten_futex_wait's timeout are in ms.

			const double deadline = emscripten_get_now() + (double) timeout / (double) MS;

			while(__atomic_load_n(word, __ATOMIC_ACQUIRE) == expected) {

				const double left = deadline - emscripten_get_now();

				if(left <= 0)
					break;

				emscripten_futex_wait(word, expected, left);
			}

			return __atomic_load_n(word, __ATOMIC_ACQUIRE) != expected;
		}

		void WaitAddress_wakeOne(volatile U32 *word) { emscripten_futex_wake(word, 1); }

		void WaitAddress_wakeAll(volatile U32 *word) { emscripten_futex_wake(word, INT_MAX); }

	#else

		//Web has no threads to wake; the wait never blocks and the wakes do nothing.

		Bool WaitAddress_waitWhileEquals(volatile U32 *word, U32 expected, Ns timeout) {
			(void) timeout;
			return __atomic_load_n(word, __ATOMIC_ACQUIRE) != expected;
		}

		void WaitAddress_wakeOne(volatile U32 *word) { (void) word; }

		void WaitAddress_wakeAll(volatile U32 *word) { (void) word; }

	#endif

#endif
