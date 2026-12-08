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

//types/container/test/test_types_container_job_queue_wrapper_callback.cpp
//JobQueue_wrapperCallback, which forwards a job's data pointer and threadId to a JobWrapperJob's invoke.

#include "types/container/job_queue.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/job_queue.h"
	#include "types/base/atomic.h"
}}

//This TU drives the C JobQueue API directly (the oxc::JobQueue RAII wrapper is deliberately not
// used), so the whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//--- Wrapper payloads & callbacks ----------------------------------------------

//A JobWrapperJob followed by the fields the test reads back, proving the wrapper forwards
// the whole data pointer rather than the JobWrapperJob header.

typedef struct WrapperPayload {
	JobWrapperJob job;          //invoke is set by the test
	AtomicI64 *ran;
	U64 *lastThreadId;
	Bool fail;
	AtomicI64 *destroyed;       //Counted by jobWrapperDestructor when the job is discarded
} WrapperPayload;

static Bool jobWrapperInvoke(void *data, U64 threadId) {

	WrapperPayload *payload = (WrapperPayload*) data;

	AtomicI64_inc(payload->ran);
	*payload->lastThreadId = threadId;

	return !payload->fail;
}

//Counts a discarded wrapper job; the destructor receives the same data the invoke would.

static void jobWrapperDestructor(void *data) {

	WrapperPayload *payload = (WrapperPayload*) data;

	if(payload->destroyed)
		AtomicI64_inc(payload->destroyed);
}

//--- Test ---------------------------------------------------------------------

extern "C" void Test_jobQueueWrapperCallback(Test *t) {

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "JobQueue wrapper callback");

	//1. Direct calls: the wrapper refuses NULL data and a NULL invoke, forwards the rest

	{
		AtomicI64 ran = { 0 };
		U64 threadId = 0;
		WrapperPayload payload = { .ran = &ran, .lastThreadId = &threadId };

		Test_assert(t, "wrapper: NULL data refused", !JobQueue_wrapperCallback(NULL, 0, NULL));

		Test_assert(t, "wrapper: NULL invoke refused", !JobQueue_wrapperCallback(&payload, 0, NULL));

		payload.job.invoke = jobWrapperInvoke;

		//The invoke result is forwarded, and the whole data pointer plus threadId reach it
		AtomicI64_store(&ran, 0);
		threadId = 0;
		payload.fail = false;

		Test_assert(t, "wrapper: true forwarded", JobQueue_wrapperCallback(&payload, 7, NULL));
		Test_assert(t, "wrapper: invoke ran once", AtomicI64_load(&ran) == 1);
		Test_assert(t, "wrapper: threadId forwarded", threadId == 7);

		payload.fail = true;

		Test_assert(t, "wrapper: false forwarded", !JobQueue_wrapperCallback(&payload, 9, NULL));
		Test_assert(t, "wrapper: invoke ran twice", AtomicI64_load(&ran) == 2);
		Test_assert(t, "wrapper: threadId forwarded again", threadId == 9);
	}

	//2. End to end through a single threaded queue: the wrapper is the job callback

	{
		JobQueue q = { };
		AtomicI64 ran = { 0 };
		U64 threadId = 0;
		WrapperPayload payload = { .job = { .invoke = jobWrapperInvoke }, .ran = &ran, .lastThreadId = &threadId };

		if (Test_assert(t, "wrapper queue: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			Test_assert(t, "wrapper queue: push accepted", JobQueue_push(
				&q, JobQueue_wrapperCallback, &payload, e_rr
			));

			Test_assert(t, "wrapper queue: queue drains", JobQueue_wait(&q, e_rr));
			Test_assert(t, "wrapper queue: the invoke ran", AtomicI64_load(&ran) == 1);
			Test_assert(t, "wrapper queue: single threaded threadId", threadId == 0);
			Test_assert(t, "wrapper queue: success", JobQueue_isSuccess(&q));
		}

		JobQueue_free(&q);
	}

	//3. A failing invoke makes the job fail, reported through JobQueue_isSuccess

	{
		JobQueue q = { };
		AtomicI64 ran = { 0 };
		U64 threadId = 0;

		WrapperPayload payload = {
			.job = { .invoke = jobWrapperInvoke }, .ran = &ran, .lastThreadId = &threadId, .fail = true
		};

		if (Test_assert(t, "wrapper fail: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			Test_assert(t, "wrapper fail: push accepted", JobQueue_push(
				&q, JobQueue_wrapperCallback, &payload, e_rr
			));

			Test_assert(t, "wrapper fail: queue drains", JobQueue_wait(&q, e_rr));
			Test_assert(t, "wrapper fail: the invoke ran", AtomicI64_load(&ran) == 1);
			Test_assert(t, "wrapper fail: failure reported", !JobQueue_isSuccess(&q));
		}

		JobQueue_free(&q);
	}

	//4. A wrapper job with a destructor is discarded on free without the invoke ever running

	{
		JobQueue q = { };
		AtomicI64 ran = { 0 };
		AtomicI64 destroyed = { 0 };
		U64 threadId = 0;

		WrapperPayload payload = {
			.job = { .invoke = jobWrapperInvoke }, .ran = &ran, .lastThreadId = &threadId, .destroyed = &destroyed
		};

		if (Test_assert(t, "wrapper destructor: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			//The wrapper is the callback and the payload is the data; the destructor counts the discard.
			Test_assert(t, "wrapper destructor: push accepted", JobQueue_pushDestructor(
				&q, JobQueue_wrapperCallback, &payload, jobWrapperDestructor, e_rr
			));
		}

		JobQueue_free(&q);

		Test_assert(t, "wrapper destructor: destructor ran once", AtomicI64_load(&destroyed) == 1);
		Test_assert(t, "wrapper destructor: invoke never ran", AtomicI64_load(&ran) == 0);
	}
}
