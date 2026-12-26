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

//types/container/test/unix/test_types_container_idle_unix.cpp
//Measure process CPU time while all workers are idle.

#include "types/container/job_queue.hpp"
#include "types/base/thread.hpp"

#if _PLATFORM_TYPE == PLATFORM_LINUX
	#include <time.h>
#endif

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_typesContainerIdleCpu(Test *t) {

#if _PLATFORM_TYPE == PLATFORM_LINUX

	oxc::JobQueue queue;

	if(!Test_assert(t, "JobQueue: init for idle check", queue.init(4, *t->alloc, &t->err)))
		return;

	if(!Test_assert(t, "wait for workers", oxc::Thread::sleep(50 * MS)))
		return;

	struct timespec cpu0 = {};
	struct timespec cpu1 = {};

	const Bool clock0 = !clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu0);
	const Bool slept = oxc::Thread::sleep(200 * MS);
	const Bool clock1 = !clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu1);
	const I64 cpuUs = (I64) (cpu1.tv_sec - cpu0.tv_sec) * 1000000 + (cpu1.tv_nsec - cpu0.tv_nsec) / 1000;

	Test_assert(t, "JobQueue: idle CPU under 20 ms", clock0 && slept && clock1 && cpuUs >= 0 && cpuUs < 20 * 1000);

#else

	(void) t;

#endif
}
