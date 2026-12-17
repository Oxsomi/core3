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

//types/base/thread.h

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

typedef void (*ThreadCallbackFunction)(void*);

typedef struct Thread {
	ThreadCallbackFunction callback;
	void *nativeHandle, *objectHandle;
} Thread;

impl U64 Thread_getId();                    //Current thread id

impl Bool Thread_sleep(Ns ns);              //Can be in a different time unit. Ex. on Windows it's rounded up to 100ns

impl Bool Thread_create(
	const Allocator *alloc,
	ThreadCallbackFunction callback,
	void *objectHandle,
	Thread **thread,
	Error *e_rr
);

//Waits for completion before releasing storage.
//On wait failure, including a call from the thread itself, leaves *thread unchanged.
void Thread_free(const Allocator *alloc, Thread **thread);

//Repeated waits succeed after the first join; calls that wait or free the same thread must be serialized.
impl Bool Thread_wait(Thread *thread, Error *e_rr);
Bool Thread_waitAndCleanup(const Allocator *alloc, Thread **thread, Error *e_rr);

//How the OS weighs the CALLING thread: Critical for work a frame waits on, Background for work that can wait.
//On a hybrid CPU Background also asks for efficiency cores through EcoQoS on Windows and QoS classes on Apple.
//An OS refusal is reported, including restoring Normal after Background without sufficient Linux privileges.
//Normal inherits the process power policy on Windows; unsupported scheduling hints on other platforms are no-ops.

typedef enum EThreadPriority {
	EThreadPriority_Normal,
	EThreadPriority_Critical,
	EThreadPriority_Background,
	EThreadPriority_Count
} EThreadPriority;

impl Bool Thread_setPriority(EThreadPriority priority, Error *e_rr);

//Restricts the CALLING thread to cpus, as PlatformCPUInfo's lists name them (CPU set ids on Windows, cpu indices on
// Linux and Android).
//A count of 0 clears the selection, restoring the mask before the first selection on Linux and Android.
//Apple and the web don't let a thread pick its cores, so there it does nothing and succeeds.

impl Bool Thread_setAffinity(const U32 *cpus, U64 count, Error *e_rr);

//Names the CALLING thread for debuggers, profilers and crash dumps: name is UTF-8, NUL terminated, at most
// Thread_nameMaxLength bytes. The OS may keep less (Thread_nameKeptBytes): Linux and Android keep 15 bytes, cut before a
// code point that does not fit, Apple 63, Windows all of it. The web keeps none and the call does nothing.

static const U64 Thread_nameMaxLength = 255;
Bool Thread_setName(const C8 *name, Error *e_rr);

//The CALLING thread's name as the OS keeps it, NUL terminated into buffer; false with buffer untouched if it doesn't fit.
Bool Thread_getName(C8 *buffer, U64 capacity, Error *e_rr);

//How many bytes of a name the OS keeps, 0 where threads can't be named (the web).
impl U64 Thread_nameKeptBytes();

#ifdef __cplusplus
	}
#endif
