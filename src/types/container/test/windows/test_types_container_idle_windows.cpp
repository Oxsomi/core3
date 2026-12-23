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

//types/container/test/windows/test_types_container_idle_windows.cpp
//Measure process CPU time while all workers are idle.

//The Windows header comes first, so its intrinsics are declared globally before the wrappers pull them into oxc::c.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include "types/base/lock.hpp"
#include "types/base/thread.hpp"
#include "types/container/job_queue.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

static Bool JobQueueTest_processTime(U64 *ticks) {

	FILETIME created{}, exited{}, kernel{}, user{};

	if(!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
		return false;

	*ticks = (((U64) kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) +
		(((U64) user.dwHighDateTime << 32) | user.dwLowDateTime);

	return true;
}

extern "C" void Test_typesContainerIdleCpu(Test *t) {

	oxc::JobQueue queue;
	U64 begin = 0, end = 0;

	if(!Test_assert(t, "init for idle check", queue.init(4, *t->alloc, &t->err)))
		return;

	if(!Test_assert(t, "wait for workers", oxc::Thread::sleep(50 * MS)))
		return;

	Test_assert(t, "idle CPU under 20 ms",
		JobQueueTest_processTime(&begin) && oxc::Thread::sleep(200 * MS) && JobQueueTest_processTime(&end) &&
		end >= begin && end - begin < 20 * MS / 100
	);
}
