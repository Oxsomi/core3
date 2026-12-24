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

//types/container/test/test_types_container_job_queue_destructor.cpp
//JobQueue_pushDestructor and the destructor argument of JobQueue_pushGroup.

#include "types/container/job_queue.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "test_types_container_shared.h"
	#include "types/base/platform_types.h"
	#include "types/container/job_queue.h"
	#include "types/base/atomic.h"
	#include "types/base/thread.h"
}}

//This TU drives the C JobQueue / Thread API directly (the oxc::JobQueue RAII wrapper is deliberately not
// used), so the whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//--- Row sizes and expected counts ------

enum { kThreadPushers = 4 };                        //enum, not const: it sizes the threads[] arrays
#if OXC3_TEST_JOBQUEUE_THREADS > 1
static const U64 kPushesPerThread = 25;             //Each pusher pushes 25 jobs: 4 x 25 = 100
static const U64 kThreadedTotal = 100;
#endif
static const U8 kMixedDestructorOrder[] = { 0, 2 }; //The destructor ids of the mixed row, in push order

//--- Destructor payloads & callbacks ------------------------------------------

//Counts destructor calls and records which job data each destructor saw.

enum { kDestructorTallySize = 8 };              //enum, not const: a const U64 is not a constant expression in C

typedef struct DestructorTally {
	AtomicI64 ran;
	U64 orderCount;
	U8 order[kDestructorTallySize];
	void *data[kDestructorTallySize];
} DestructorTally;

typedef struct DestructorJobData {
	DestructorTally *tally;
	AtomicI64 *ran;             //The callback increments this when the job runs
	U8 id;
} DestructorJobData;

static Bool jobDestructorJobCallback(void *data, U64 threadId, JobQueue *queue) {
	(void) threadId; (void) queue;
	AtomicI64_inc(((DestructorJobData*) data)->ran);
	return true;
}

static void jobDestructorJobDestructor(void *data) {

	DestructorJobData *job = (DestructorJobData*) data;
	DestructorTally *tally = job->tally;

	AtomicI64_inc(&tally->ran);

	if(tally->orderCount < (U64) kDestructorTallySize) {
		tally->order[tally->orderCount] = job->id;
		tally->data[tally->orderCount] = data;
		++tally->orderCount;
	}
}

//Ignores its data entirely, for the NULL payload rows.

static Bool jobIgnoreData(void *data, U64 threadId, JobQueue *queue) {
	(void) data; (void) threadId; (void) queue;
	return true;
}

//Counts destructor calls for jobs whose data is NULL; the destructor receives NULL,
// so it cannot record the call anywhere else.
static AtomicI64 jobNullDataDestructorRuns;

static void jobNullDataDestructor(void *data) {
	(void) data;
	AtomicI64_inc(&jobNullDataDestructorRuns);
}
//--- Group payloads & callbacks ------------------------------------------------

//Releases the group token the way an untagged group callback does, counting that it ran.

typedef struct GroupLeaveWork {
	JobGroup *group;
	AtomicI64 *ran;
} GroupLeaveWork;

static Bool jobGroupLeaveWorker(void *data, U64 threadId, JobQueue *queue) {

	(void) threadId; (void) queue;
	GroupLeaveWork *work = (GroupLeaveWork*) data;

	AtomicI64_inc(work->ran);

	return JobGroup_leave(work->group, NULL);
}

//--- Threaded push payloads ----------------------------------------------------

#if OXC3_TEST_JOBQUEUE_THREADS > 1

//Shared by every job of the threaded rows; the callback counts runs, the destructor counts discards.

typedef struct ConcurrentJobData {
	AtomicI64 *ran;
	AtomicI64 *destroyed;
} ConcurrentJobData;

static Bool jobConcurrentCallback(void *data, U64 threadId, JobQueue *queue) {
	(void) threadId; (void) queue;
	AtomicI64_inc(((ConcurrentJobData*) data)->ran);
	return true;
}

static void jobConcurrentDestructor(void *data) {
	AtomicI64_inc(((ConcurrentJobData*) data)->destroyed);
}

//Pushes 'count' destructor jobs from a dedicated thread, like an application handing work over.

typedef struct PusherArgs {
	JobQueue *queue;
	void *data;
	U64 count;
	AtomicI64 *failures;
} PusherArgs;

static void jobPusherThread(void *arg) {

	PusherArgs *args = (PusherArgs*) arg;

	for(U64 i = 0; i < args->count; ++i)
		if(!JobQueue_pushDestructor(args->queue, jobConcurrentCallback, args->data, jobConcurrentDestructor, NULL))
			AtomicI64_inc(args->failures);
}
#endif

//--- Row helpers ----------------------------------------------------------------

//Pushes the 8 destructor jobs with ids 0-7 and asserts every push was accepted.

static void jobPushEightDestructorJobs(
	Test *t, JobQueue *q, DestructorTally *tally, AtomicI64 *ran, DestructorJobData *jobs,
	const C8 *label, Error *e_rr
) {
	Bool pushed = true;

	for(U64 i = 0; i < 8; ++i) {
		jobs[i] = DestructorJobData { .tally = tally, .ran = ran, .id = (U8) i };

		pushed &= JobQueue_pushDestructor(
			q, jobDestructorJobCallback, &jobs[i], jobDestructorJobDestructor, e_rr
		);
	}

	Test_assert(t, label, pushed);
}

//Spawns the pusher threads and joins them; asserts both phases succeeded.
//OXC3_TEST_JOBQUEUE_THREADS is 1 without __EMSCRIPTEN_PTHREADS__ (web), so this block is skipped there.

#if OXC3_TEST_JOBQUEUE_THREADS > 1
static void jobRunThreadPushers(
	Test *t, const Allocator *alloc, JobQueue *q, ConcurrentJobData *shared, AtomicI64 *pushFailures,
	const C8 *createdLabel, const C8 *joinedLabel, Error *e_rr
) {
	PusherArgs args = { .queue = q, .data = shared, .count = kPushesPerThread, .failures = pushFailures };
	Thread *threads[kThreadPushers] = { 0 };

	Bool created = true;

	for(U64 i = 0; i < (U64) kThreadPushers; ++i)
		created &= Thread_create(alloc, jobPusherThread, &args, &threads[i], e_rr);

	Test_assert(t, createdLabel, created);

	Bool joined = true;

	for(U64 i = 0; i < (U64) kThreadPushers; ++i)
		joined &= Thread_waitAndCleanup(alloc, &threads[i], e_rr);

	Test_assert(t, joinedLabel, joined);
}
#endif

//--- Failing allocator ---------------------------------------------------------

static Bool jobFailAlloc(void *ptr, U64 size, Buffer *output, Error *e_rr) {

	(void) ptr; (void) size; (void) output;
	Bool s_uccess = true;

	retError(clean, Error_outOfMemory(0, "jobFailAlloc() allocation refused"));

clean:
	return s_uccess;
}

static void jobNoFree(void *ptr, Buffer buf) {
	(void) ptr; (void) buf;
}

//--- Test ---------------------------------------------------------------------

extern "C" void Test_jobQueueDestructor(Test *t) {

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "JobQueue destructor");

	//1. Eight destructor jobs discarded on free run their destructors once each, in push order

	{
		JobQueue q = { };
		DestructorTally tally{};
		AtomicI64 ran = { 0 };
		DestructorJobData jobs[8];

		if(Test_assert(t, "discard: queue", JobQueue_create(1, alloc, &q, e_rr)))
			jobPushEightDestructorJobs(t, &q, &tally, &ran, jobs, "discard: all pushed", e_rr);

		JobQueue_free(&q);

		Test_assert(t, "discard: every destructor ran once", AtomicI64_load(&tally.ran) == 8);
		Test_assert(t, "discard: no job callback ran", AtomicI64_load(&ran) == 0);

		Bool inOrder = tally.orderCount == 8;

		for(U64 i = 0; inOrder && i < 8; ++i)
			inOrder = tally.order[i] == (U8) i && tally.data[i] == &jobs[i];

		Test_assert(t, "discard: destructors saw their own data in push order", inOrder);
	}

	//2. The same eight jobs run to completion when waited on, so their destructors never run

	{
		JobQueue q = { };
		DestructorTally tally{};
		AtomicI64 ran = { 0 };
		DestructorJobData jobs[8];

		if(Test_assert(t, "run: queue", JobQueue_create(1, alloc, &q, e_rr))) {
			jobPushEightDestructorJobs(t, &q, &tally, &ran, jobs, "run: all pushed", e_rr);
			Test_assert(t, "run: queue drains", JobQueue_wait(&q, e_rr));
			Test_assert(t, "run: every callback ran once", AtomicI64_load(&ran) == 8);
		}

		JobQueue_free(&q);

		Test_assert(t, "run: no destructor ran after completion", AtomicI64_load(&tally.ran) == 0);
	}

	//3. Interleaved plain and destructor jobs: free discards only the destructor jobs, in push order

	{
		JobQueue q = { };
		DestructorTally tally{};
		AtomicI64 ran = { 0 };
		DestructorJobData jobs[4];

		if(Test_assert(t, "mixed: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			for(U64 i = 0; i < 4; ++i)
				jobs[i] = DestructorJobData { .tally = &tally, .ran = &ran, .id = (U8) i };

			//D0 P0 D1 P1
			Bool pushed = true;

			pushed &= JobQueue_pushDestructor(
				&q, jobDestructorJobCallback, &jobs[0], jobDestructorJobDestructor, e_rr
			);

			pushed &= JobQueue_push(&q, jobDestructorJobCallback, &jobs[1], e_rr);

			pushed &= JobQueue_pushDestructor(
				&q, jobDestructorJobCallback, &jobs[2], jobDestructorJobDestructor, e_rr
			);

			pushed &= JobQueue_push(&q, jobDestructorJobCallback, &jobs[3], e_rr);

			Test_assert(t, "mixed: all pushed", pushed);
		}

		JobQueue_free(&q);

		Test_assert(t, "mixed: both destructors ran", AtomicI64_load(&tally.ran) == 2);
		Test_assert(t, "mixed: no callback ran", AtomicI64_load(&ran) == 0);

		Bool inOrder = tally.orderCount == 2;

		for(U64 i = 0; inOrder && i < 2; ++i)
			inOrder = tally.order[i] == kMixedDestructorOrder[i] && tally.data[i] == &jobs[kMixedDestructorOrder[i]];

		Test_assert(t, "mixed: destructors saw their own data in push order", inOrder);
	}

	//4. Refusals: a rejected push changes nothing the queue exposes

	{
		JobQueue q = { };
		DestructorTally tally{};
		AtomicI64 ran = { 0 };
		DestructorJobData job = { .tally = &tally, .ran = &ran };
		Error err = Error_none();

		if(Test_assert(t, "refusals: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			//NULL queue: refused before anything else can touch it
			err = Error_none();
			Test_assert(t, "refusals: NULL queue refused", !JobQueue_pushDestructor(
				NULL, jobDestructorJobCallback, &job, jobDestructorJobDestructor, &err
			));

			Test_assert(t, "refusals: NULL queue reports NullPointer", err.genericError == EGenericError_NullPointer);

			//NULL callback
			err = Error_none();
			Test_assert(t, "refusals: NULL callback refused", !JobQueue_pushDestructor(
				&q, NULL, &job, jobDestructorJobDestructor, &err
			));

			Test_assert(t, "refusals: NULL callback reports NullPointer", err.genericError == EGenericError_NullPointer);

			//Shutdown queue: no public API sets shutdown before free, so the field is written directly
			AtomicI64_store(&q.shutdown, 1);

			err = Error_none();
			Test_assert(t, "refusals: shutdown queue refused", !JobQueue_pushDestructor(
				&q, jobDestructorJobCallback, &job, jobDestructorJobDestructor, &err
			));

			Test_assert(t, "refusals: shutdown queue reports InvalidState", err.genericError == EGenericError_InvalidState);

			//Nothing was ever enqueued: the queue still reports empty and healthy
			Test_assert(t, "refusals: nothing enqueued", q.jobs[EJobLane_Normal].length == 0);
			Test_assert(t, "refusals: pending stays zero", AtomicI64_load(&q.pending) == 0);
			Test_assert(t, "refusals: wait still succeeds", JobQueue_wait(&q, e_rr));
			Test_assert(t, "refusals: no job ran", AtomicI64_load(&ran) == 0);
			Test_assert(t, "refusals: no destructor ran", AtomicI64_load(&tally.ran) == 0);
		}

		JobQueue_free(&q);
	}

	//5. NULL payload: neither the code nor the header refuses NULL data, so pin what actually happens

	{
		JobQueue q = { };
		Error err = Error_none();

		if(Test_assert(t, "null data: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			//The run path: a callback that ignores its data runs fine with NULL data
			Test_assert(t, "null data: run push accepted", JobQueue_pushDestructor(
				&q, jobIgnoreData, NULL, jobNullDataDestructor, &err
			));

			Test_assert(t, "null data: queue drains", JobQueue_wait(&q, e_rr));

			//The discard path: the destructor is called with the job's data, which is NULL
			AtomicI64_store(&jobNullDataDestructorRuns, 0);

			Test_assert(t, "null data: discard push accepted", JobQueue_pushDestructor(
				&q, jobIgnoreData, NULL, jobNullDataDestructor, &err
			));
		}

		JobQueue_free(&q);

		Test_assert(t, "null data: destructor saw NULL once", AtomicI64_load(&jobNullDataDestructorRuns) == 1);
	}

	//6. JobQueue_pushGroup: a tagged job needs its token taken with JobGroup_enter before the push

	{
		JobQueue q = { };
		JobGroup group = { };
		AtomicI64 ran = { 0 };
		GroupLeaveWork work = { .group = &group, .ran = &ran };

		if(Test_assert(t, "group wait: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			Test_assert(t, "group wait: create", JobGroup_create(&group, &q, NULL, NULL, NULL, e_rr));
			Test_assert(t, "group wait: enter token", JobGroup_enter(&group, 1, e_rr));

			Test_assert(t, "group wait: tagged push accepted", JobQueue_pushGroup(
				&q, jobGroupLeaveWorker, &work, NULL, &group, e_rr
			));

			//Expected to return once the worker releases the token: if the group tag or the pending
			// bookkeeping is lost this hangs instead of printing a Failed line (a hang is a failure).
			Test_assert(t, "group wait: group drains", JobGroup_wait(&group, e_rr));
			Test_assert(t, "group wait: the tagged job ran", AtomicI64_load(&ran) == 1);
			Test_assert(t, "group wait: queue drains after", JobQueue_wait(&q, e_rr));
		}

		JobQueue_free(&q);
	}

	{
		JobQueue q = { };
		JobGroup group = { };
		DestructorTally tally{};
		AtomicI64 ran = { 0 };
		DestructorJobData job = { .tally = &tally, .ran = &ran };

		if(Test_assert(t, "group discard: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			Test_assert(t, "group discard: create", JobGroup_create(&group, &q, NULL, NULL, NULL, e_rr));
			Test_assert(t, "group discard: enter token", JobGroup_enter(&group, 1, e_rr));

			Test_assert(t, "group discard: tagged push accepted", JobQueue_pushGroup(
				&q, jobDestructorJobCallback, &job, jobDestructorJobDestructor, &group, e_rr
			));
		}

		JobQueue_free(&q);

		Test_assert(t, "group discard: destructor ran on discard", AtomicI64_load(&tally.ran) == 1);
		Test_assert(t, "group discard: no callback ran", AtomicI64_load(&ran) == 0);
	}

	{
		JobQueue q = { };
		JobGroup group = { };
		AtomicI64 ran = { 0 };
		DestructorJobData job = { .tally = NULL, .ran = &ran };

		if(Test_assert(t, "group no token: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			Test_assert(t, "group no token: create", JobGroup_create(&group, &q, NULL, NULL, NULL, e_rr));

			//Tagged but no token taken: JobGroup_wait has nothing to wait for and returns at once
			Test_assert(t, "group no token: tagged push accepted", JobQueue_pushGroup(
				&q, jobDestructorJobCallback, &job, NULL, &group, e_rr
			));

			Test_assert(t, "group no token: group wait returns at once", JobGroup_wait(&group, e_rr));
			Test_assert(t, "group no token: the tagged job did not run", AtomicI64_load(&ran) == 0);

			Test_assert(t, "group no token: queue drains", JobQueue_wait(&q, e_rr));
			Test_assert(t, "group no token: the tagged job ran then", AtomicI64_load(&ran) == 1);
		}

		JobQueue_free(&q);
	}

#if OXC3_TEST_JOBQUEUE_THREADS > 1

	//7. 100 destructor jobs pushed from 4 dedicated threads, then run: none discarded

	{
		JobQueue q = { };
		AtomicI64 ran = { 0 };
		AtomicI64 destroyed = { 0 };
		AtomicI64 pushFailures = { 0 };
		ConcurrentJobData shared = { .ran = &ran, .destroyed = &destroyed };

		if(Test_assert(t, "threaded: queue", JobQueue_create(OXC3_TEST_JOBQUEUE_THREADS, alloc, &q, e_rr))) {

			jobRunThreadPushers(t, alloc, &q, &shared, &pushFailures,
				"threaded: pushers created", "threaded: pushers joined", e_rr
			);

			Test_assert(t, "threaded: no push failed", AtomicI64_load(&pushFailures) == 0);
			Test_assert(t, "threaded: queue drains", JobQueue_wait(&q, e_rr));
			Test_assert(t, "threaded: every job ran", AtomicI64_load(&ran) == (I64) kThreadedTotal);
		}

		JobQueue_free(&q);

		Test_assert(t, "threaded: no destructor ran after completion", AtomicI64_load(&destroyed) == 0);
	}

	//8. The same 100 pushes on a single threaded queue, discarded on free: every destructor runs

	{
		JobQueue q = { };
		AtomicI64 ran = { 0 };
		AtomicI64 destroyed = { 0 };
		AtomicI64 pushFailures = { 0 };
		ConcurrentJobData shared = { .ran = &ran, .destroyed = &destroyed };

		if(Test_assert(t, "threaded discard: queue", JobQueue_create(1, alloc, &q, e_rr))) {

			jobRunThreadPushers(t, alloc, &q, &shared, &pushFailures,
				"threaded discard: pushers created", "threaded discard: pushers joined", e_rr
			);

			Test_assert(t, "threaded discard: no push failed", AtomicI64_load(&pushFailures) == 0);
		}

		JobQueue_free(&q);

		Test_assert(t, "threaded discard: every destructor ran", AtomicI64_load(&destroyed) == (I64) kThreadedTotal);
		Test_assert(t, "threaded discard: no job ran", AtomicI64_load(&ran) == 0);
	}

#endif

	//9. A refused enqueue against a failing allocator leaves the queue empty and healthy

	{
		JobQueue q = { };
		DestructorTally tally{};
		AtomicI64 ran = { 0 };
		DestructorJobData job = { .tally = &tally, .ran = &ran };
		const Allocator failAlloc = { .alloc = jobFailAlloc, .free = jobNoFree };
		Error err = Error_none();

		if(Test_assert(t, "oom: queue", JobQueue_create(1, &failAlloc, &q, e_rr))) {

			err = Error_none();
			Test_assert(t, "oom: push refused", !JobQueue_pushDestructor(
				&q, jobDestructorJobCallback, &job, jobDestructorJobDestructor, &err
			));

			Test_assert(t, "oom: push reports OutOfMemory", err.genericError == EGenericError_OutOfMemory);

			Test_assert(t, "oom: nothing enqueued", q.jobs[EJobLane_Normal].length == 0);
			Test_assert(t, "oom: pending stays zero", AtomicI64_load(&q.pending) == 0);
			Test_assert(t, "oom: wait still succeeds", JobQueue_wait(&q, e_rr));
			Test_assert(t, "oom: no job ran", AtomicI64_load(&ran) == 0);
			Test_assert(t, "oom: no destructor ran", AtomicI64_load(&tally.ran) == 0);
		}

		JobQueue_free(&q);
	}
}
