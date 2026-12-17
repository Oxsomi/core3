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

//types/base/test/test_types_base_thread_hpp.cpp

#include <utility>
#include <stdio.h>
#include "types/base/thread.hpp"
#include "types/base/error.hpp"
#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"

	#if _PLATFORM_TYPE != PLATFORM_WEB || defined(__EMSCRIPTEN_PTHREADS__)

		//A worker names itself and reads the name back, recording both results.

		struct ThreadNameProbe {
			const C8 *wanted;
			C8 name[256];
			Error setErr, getErr;
			U64 getCapacity;
			Bool setOk, getOk;
		};

		static void ThreadNameTest_name(void *object) {
			ThreadNameProbe *probe = (ThreadNameProbe*) object;
			probe->setOk = Thread_setName(probe->wanted, &probe->setErr);
			probe->getOk = Thread_getName(probe->name, probe->getCapacity, &probe->getErr);
		}

		static void ThreadNameTest_nameHpp(void *object) {
			ThreadNameProbe *probe = (ThreadNameProbe*) object;
			probe->setOk = oxc::Thread::setName(probe->wanted, &probe->setErr);
			probe->getOk = oxc::Thread::getName(probe->name, probe->getCapacity, &probe->getErr);
		}

		//One row on a worker thread: name it, read it back, and check what the OS kept.
		// Rows that fit are kept whole, cut rows as Thread_nameKeptBytes leaves them.

		static Bool ThreadNameTest_row(Test *test, const Allocator *alloc, const C8 *wanted, const C8 *kept, Bool hpp) {

			ThreadNameProbe probe = {};
			probe.wanted = wanted;
			probe.getCapacity = sizeof(probe.name);

			ThreadCallbackFunction callback = hpp ? ThreadNameTest_nameHpp : ThreadNameTest_name;

			oxc::Thread thread;
			const Bool started = oxc::Thread::init(thread, alloc, callback, &probe, &test->err);
			const Bool joined = started && thread.join(&test->err);

			return started && joined && probe.setOk && probe.getOk &&
				oxc::StringView(probe.name).equals(Thread_nameKeptBytes() == 15 ? kept : wanted);
		}

	#endif

	//One refused call: the error's kind, parameter and limit are what the row expects.

	struct ThreadNameRefusal {
		const C8 *row;
		Bool getName;
		const C8 *name;
		U64 capacity;
		EGenericError genericError;
		U32 paramId, errorSubId;
		U64 limit;
	};

	static Bool ThreadNameTest_refusal(const ThreadNameRefusal &refusal) {

		Error err = Error_none();

		const Bool ok = refusal.getName ? Thread_getName((C8 *) refusal.name, refusal.capacity, &err) :
			Thread_setName(refusal.name, &err);

		return !ok && err.genericError == refusal.genericError && err.paramId == refusal.paramId &&
			err.errorSubId == refusal.errorSubId && err.paramValue1 == refusal.limit;
	}

	static void ThreadNameTest_fill(C8 *ptr, C8 value, U64 length) {
		for(U64 i = 0; i < length; ++i)
			ptr[i] = value;
	}
} }

static void ThreadTest_callback(void *object) {
	++*(oxc::c::U64*) object;
}

extern "C" void Test_threadHpp(oxc::c::Test *test, const oxc::c::Allocator *alloc, const oxc::c::U64 *live) {

	using namespace oxc;

	c::U64 completed = 0;
	const c::Error stdErr = Error::stdError(7, "Thread C++ error header test");

	Test_assert(test, "error wrapper accepts stdio include order", stdErr.genericError == c::EGenericError_Stderr);
	Test_assert(test, "standard error wrapper preserves sub ID", stdErr.errorSubId == 7);
	Test_assert(test, "priority wrapper rejects invalid enum", !Thread::setPriority(c::EThreadPriority_Count));
	Test_assert(test, "affinity wrapper validates CPU pointer", !Thread::setAffinity(nullptr, 1));

	{

		Thread thread;

		if(!Test_assert(test, "thread init", Thread::init(thread, alloc, ThreadTest_callback, &completed, &test->err)))
			return;

		Thread *alias = &thread;

		thread = std::move(*alias);
		Test_assert(test, "join waits for callback", thread.join(&test->err) && completed == 1);
		Test_assert(test, "join releases thread storage", *live == 0);
		Test_assert(test, "joining twice succeeds", thread.join(&test->err));
	}

	Test_assert(test, "joined destructor leaves no storage", *live == 0);

	{
		Thread thread;
		Test_assert(test, "thread reinitialization", Thread::init(thread, alloc, ThreadTest_callback, &completed, &test->err));
	}

	Test_assert(test, "destructor waits and releases", completed == 2 && *live == 0);
}

extern "C" void Test_threadName(oxc::c::Test *test, const oxc::c::Allocator *alloc) {

	using namespace oxc::c;

	#if _PLATFORM_TYPE != PLATFORM_WEB || defined(__EMSCRIPTEN_PTHREADS__)

		const struct {
			const C8 *row;
			const C8 *wanted;
			const C8 *kept;
		} rows[] = {
			{ "shortName", "OxC3 worker", "OxC3 worker" },
			{ "exactFit", "123456789012345", "123456789012345" },
			{ "cutAscii", "OxC3 job queue worker 12", "OxC3 job queue " },
			{ "cutUtf8", "Worker \xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC", "Worker \xE2\x82\xAC\xE2\x82\xAC" },
			{ "emptyName", "", "" },
		};

		for(const auto &row : rows)
			Test_assert(test, row.row, ThreadNameTest_row(test, alloc, row.wanted, row.kept, false));

		Test_assert(test, "wrapper", ThreadNameTest_row(test, alloc, "OxC3 hpp", "OxC3 hpp", true));

		//255 bytes is the longest name Thread_setName accepts

		C8 longest[256];
		ThreadNameTest_fill(longest, 'a', 255);
		longest[255] = 0;

		Test_assert(test, "maxLength", ThreadNameTest_row(test, alloc, longest, "aaaaaaaaaaaaaaa", false));

		//A name that doesn't fit the caller's buffer is refused with the buffer untouched

		{
			ThreadNameProbe probe = {};
			probe.wanted = "OxC3 worker";
			probe.getCapacity = 4;
			ThreadNameTest_fill(probe.name, 'x', sizeof(probe.name));

			oxc::Thread thread;
			const Bool started = oxc::Thread::init(thread, alloc, ThreadNameTest_name, &probe, &test->err);
			const Bool joined = started && thread.join(&test->err);

			Test_assert(test, "smallBuffer",
				started && joined && !probe.getOk && probe.getErr.genericError == EGenericError_OutOfBounds &&
				probe.getErr.paramId == 1 && probe.getErr.paramValue0 == 12 &&
				probe.name[0] == 'x' && probe.name[3] == 'x'
			);
		}

	#else

		Test_print(test, "Thread name worker rows skipped: the web has no threads");
		(void) alloc;
	#endif

	C8 tooLong[257];
	ThreadNameTest_fill(tooLong, 'a', 256);
	tooLong[256] = 0;

	const ThreadNameRefusal refusals[] = {
		{ "nullName", false, NULL, 0, EGenericError_NullPointer, 0, 0, 0 },
		{ "badUtf8", false, "A\xC3" "(", 0, EGenericError_InvalidParameter, 0, 0, 0 },
		{ "cutUtf8End", false, "A\xE2\x82", 0, EGenericError_InvalidParameter, 0, 0, 0 },
		{ "tooLong", false, tooLong, 0, EGenericError_OutOfBounds, 0, 0, 255 },
		{ "nullBuffer", true, NULL, 16, EGenericError_NullPointer, 0, 0, 0 },
	};

	for(const auto &refusal : refusals)
		Test_assert(test, refusal.row, ThreadNameTest_refusal(refusal));
}
