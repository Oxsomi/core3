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

//types/container/job_queue.h

#pragma once
#include "types/container/list.h"
#include "types/base/lock.h"
#include "types/base/atomic.h"
#include "types/base/allocator.h"
#include "types/container/list_basic_types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;
typedef struct Thread Thread;
typedef struct JobQueue JobQueue;
typedef struct JobGroup JobGroup;

//A job callback executes on one of the queue's execution contexts.
//threadId is stable per executing thread and in [0, JobQueue_threadCount(queue)>,
// so it can safely be used to index per-thread resources (e.g. one Compiler per thread) without locking.
//threadId 0 is always the thread that calls JobQueue_wait (the owner); in single threaded mode it is the only context.
//Returning false marks the job (and thus the whole queue via JobQueue_isSuccess) as failed;
// it does not stop other jobs from running.
//A job is allowed to push new jobs onto its own queue (JobQueue_push), enabling fan-out
// pipelines (e.g. precompile jobs spawning compile jobs spawning link jobs).
typedef Bool (*JobCallback)(void *data, U64 threadId, JobQueue *queue);

//Optional; invoked on a job's data ONLY when the job is discarded by JobQueue_free before it ran.
//Lets owners of allocator-backed job data (e.g. the C++ push wrapper) avoid leaking on shutdown.
//A job that actually runs is responsible for its own cleanup inside its callback instead.
typedef void (*JobDestructor)(void *data);

//The shape a callback from another language has to have, mentioning no struct or enum type on purpose.
//A wrapper compiles its own callback in its own language, and a type like JobQueue only reaches it under a
// namespace (a C header included at global scope would define every C name there), which makes it a
// DIFFERENT type to the compiler even though it is the same declaration with the same layout.
//-fsanitize=function compares the type a function was defined with against the type it is called through, so
// crossing the boundary with JobQueue in the signature is reported as a call through an incorrect function
// type; builtin types carry no scope and match on both sides, which is why JobDestructor above never had to
// care and this deliberately looks like it.

typedef Bool (*JobInvoke)(void *data, U64 threadId);

//A wrapper's job data has to START with this, since the callback below reads the JobInvoke back out of it.

typedef struct JobWrapperJob {
	JobInvoke invoke;
} JobWrapperJob;

//A JobCallback that forwards to the JobInvoke at the start of data.
//Wrappers pass this (a C function, so the queue calls it with the type it was defined with) as their
// JobCallback, which leaves their own builtin-only JobInvoke as the only thing crossing languages.

Bool JobQueue_wrapperCallback(void *data, U64 threadId, JobQueue *queue);

//Which work a job is, which decides who runs it and in what order (see JobQueue).

typedef enum EJobLane {
	EJobLane_Normal,
	EJobLane_Critical,              //Work a frame waits on: taken first, and never by an efficiency worker
	EJobLane_Background,            //Work that can wait: taken last, and never by a reserved worker
	EJobLane_Count
} EJobLane;

typedef struct Job {
	JobCallback callback;
	void *data;
	JobDestructor destructor;       //May be NULL; only used for jobs discarded on shutdown
	JobGroup *group;                //May be NULL; the group JobGroup_wait runs this job for
	EJobLane lane;
	U32 padding;
} Job;

TList(Job);
TListNamed(Thread*, ListThreadHandle);

//JobQueue is a FIFO work queue per lane, built on SpinLock + Thread + AtomicI64.
//It has two modes, selected at create time:
//- threadCount <= 1: single threaded mode.
//  No worker threads are created.
//  All jobs run inline (in push order, deterministically) on the thread calling JobQueue_wait.
//  This mode exists to make debugging job-based code trivial.
//- threadCount > 1: threadCount - 1 workers are created
//  and the thread calling JobQueue_wait participates as the final execution context,
//  so there are exactly threadCount contexts.
//The struct is address stable after create (workers hold a pointer to it); don't move or copy it.
//
//One pool, so lanes share the cores instead of separate queues competing for them. A running job is never
// interrupted; what keeps Critical work from waiting is who takes what (JobQueueInfo):
//- Reserved workers take Critical, then Normal, never Background, so one is free or nearly so when Critical
//  work arrives. That only holds while Background jobs are short, so split them (about a millisecond each).
//- Other performance workers take Critical, Normal, then Background, at Normal priority throughout.
//- Efficiency workers take Normal, then Background, never Critical, at Background priority throughout.
//- The owner thread, in JobQueue_wait, takes Critical, Normal, then Background.

typedef struct JobQueue {

	ListJob jobs[EJobLane_Count];   //FIFO per lane, guarded by lock
	U64 jobsHead[EJobLane_Count];   //First unconsumed slot, guarded by lock
	U64 jobsRemoved[EJobLane_Count]; //Empty slots after the head from filtered pops, guarded by lock
	ListThreadHandle threads;       //threadCount - 1 workers, empty in single threaded mode
	U8 padding0[32];

	SpinLock lock;

	AtomicI64 pending;              //Queued + currently running jobs
	AtomicI64 shutdown;             //Set on free; workers exit once the queue is drained
	AtomicI64 failedJobs;           //Number of jobs whose callback returned false
	AtomicI64 nextThreadId;         //Used by workers to claim a stable threadId (1 .. threadCount - 1)

	const Allocator *alloc;         //Must outlive the queue (same contract as RefPtr etc.)

	U64 threadCount;                //Execution contexts (>= 1)

	U32 reservedWorkers;            //Workers 1 .. reservedWorkers
	U32 efficiencyWorkers;          //The last efficiencyWorkers workers
	ListU32 performanceCpus;        //Where the performance workers run (Thread_setAffinity), empty for anywhere
	ListU32 efficiencyCpus;
	AtomicI64 waiters;              //Threads parked on wakeSeq
	volatile U32 wakeSeq;           //Changes on push, completion and shutdown
	U8 padding1[12];

} JobQueue;

static_assert(sizeof(JobQueue) == 384, "JobQueue wait state must fit in the reserved space");

//threadCount <= 1 creates a single threaded (inline) queue; see JobQueue struct docs.
//The caller decides the count; e.g. pass Platform_getThreads() from a higher level lib.
//queue must be zero initialized or a previously freed queue.
Bool JobQueue_create(U64 threadCount, const Allocator *alloc, JobQueue *queue, Error *e_rr);

//A queue whose workers are placed by core class (see the JobQueue struct docs). The cpu lists are what Platform
// detected (Platform_instance->cpuInfo.performance.cpus, efficiency.cpus) and are copied; empty ones leave the workers
// unplaced, which still keeps the lanes and the priorities.

typedef struct JobQueueInfo {
	U64 threadCount;                //Execution contexts, the owner included, as JobQueue_create takes it
	U32 reservedWorkers;            //Performance workers that never take Background
	U32 efficiencyWorkers;          //Workers on efficiencyCpus at Background priority, never taking Critical
	const U32 *performanceCpus;
	const U32 *efficiencyCpus;
	U64 performanceCpuCount;
	U64 efficiencyCpuCount;
} JobQueueInfo;

Bool JobQueue_createInfo(const JobQueueInfo *info, const Allocator *alloc, JobQueue *queue, Error *e_rr);

//Enqueue a job.
//Safe to call from the owner thread and from within running jobs.
//data is owned by the caller and must outlive the job's execution.
Bool JobQueue_push(JobQueue *queue, JobCallback callback, void *data, Error *e_rr);

//Like JobQueue_push, but 'destructor' (if non-NULL) is invoked on data when the job is discarded
// by JobQueue_free before it ran, so allocator-backed job data isn't leaked on shutdown.
//A job that runs to completion must clean up inside its callback; destructor is not called then.
Bool JobQueue_pushDestructor(
	JobQueue *queue, JobCallback callback, void *data, JobDestructor destructor, Error *e_rr
);

//Like JobQueue_pushDestructor, but tags the job as belonging to 'group' (may be NULL), which is what
// JobGroup_wait picks jobs by.
//Tagging only selects the job; the token still has to be taken with JobGroup_enter before pushing and
// released with JobGroup_leave by the callback, exactly as for an untagged group.
Bool JobQueue_pushGroup(
	JobQueue *queue, JobCallback callback, void *data, JobDestructor destructor, JobGroup *group, Error *e_rr
);

//Like JobQueue_pushGroup, into a lane; every other push is EJobLane_Normal.

Bool JobQueue_pushLane(
	JobQueue *queue,
	EJobLane lane,
	JobCallback callback,
	void *data,
	JobDestructor destructor,
	JobGroup *group,
	Error *e_rr
);

//Run/help run jobs until the queue is fully drained (including jobs pushed by other jobs).
//Must be called by the thread that created the queue (it becomes execution context 0).
//Returns false (with e_rr untouched) only on invalid usage;
// job failures are reported through JobQueue_isSuccess instead so all jobs still run.
Bool JobQueue_wait(JobQueue *queue, Error *e_rr);

//Wait for one group instead of the whole queue, running that group's jobs on the calling thread.
//Returns once the group's last token is released and its completion bookkeeping finishes.
//The finalize or dataDestructor callback may still be running and owns data until it finishes.
//Do not wait on a group embedded in data that its completion callback frees; wait on the queue or a parent group.
//
//Only jobs tagged with this group (JobQueue_pushGroup) are run here, and that is what makes the call safe
// under a lock the queue's other jobs may also take: the caller keeps draining its own work even when
// every worker is blocked on that lock, and releases it when the group completes.
//Running the queue instead would hand the calling thread an unrelated job that wants the same lock, with
// the lock held, and neither side could proceed.
//Work the group waits on that is NOT tagged with it (a nested sub-group) still completes, but only on the
// workers, so a caller holding such a lock has to tag every job it means to drain itself, and in single
// threaded mode, where there are no workers at all, it has to tag all of them.
//
//Like JobQueue_wait this runs jobs as execution context 0, so the queue's owner thread is the one that
// may call it.
Bool JobGroup_wait(JobGroup *group, Error *e_rr);

//False if any job callback returned false since create.
Bool JobQueue_isSuccess(const JobQueue *queue);

//Number of execution contexts; the valid range of threadId in callbacks is [0, threadCount>.
U64 JobQueue_threadCount(const JobQueue *queue);

//Signals shutdown, discards jobs that haven't started yet, joins all workers and frees memory.
//Call JobQueue_wait first if all pushed jobs should complete.
void JobQueue_free(JobQueue *queue);

//JobGroup: a completion latch for fan-out on a JobQueue.
//
//No job's lifetime spans its subtree (a job finishes as soon as it has pushed its children),
// so "all work for X is done" cannot be observed by waiting on any single job.
//A JobGroup tracks that with a token count instead:
// register work with JobGroup_enter before pushing the jobs that will complete it,
// and release a token with JobGroup_leave as each unit finishes.
//When the last token drops the group is done - "last one out" fires the finalize
// (pushed as its own job, so its work, e.g. combining + writing an oiSH, overlaps other compiles).
//If any unit called JobGroup_fail, finalize is skipped instead.
//Groups nest: a group's finalize (or a plain job) can JobGroup_leave a parent group,
// giving the SHFile-latch -> output-group-latch hierarchy.
//
//A group is not required to be transient. One that lives as long as a subsystem does, entered and left by
// every job that subsystem pushes, is how a caller sharing a queue waits for its OWN work and not the
// queue's: JobGroup_wait on it drains that subsystem on shutdown while other work on the same queue keeps
// running.
//
//Counts are often not known up front (a precompile discovers how many compiles to spawn),
// so hold one token yourself while spawning: JobGroup_enter(g, 1) up front,
// JobGroup_enter(g, k) before pushing k children, JobGroup_leave(g) once you finish spawning.
//This prevents the latch from hitting 0 before all children are registered.
//
//data is the shared accumulator handed to finalize;
// it is owned by finalize on the success path (finalize frees it)
// and by dataDestructor otherwise (failure, or the finalize job being discarded on shutdown).
//group must outlive all its jobs (address stable, like JobQueue).

typedef struct JobGroup {

	JobQueue *queue;                //Where finalize is pushed
	JobCallback finalize;           //May be NULL; runs once when the group completes successfully
	void *data;                     //Shared accumulator passed to finalize
	JobDestructor dataDestructor;   //May be NULL; frees data when finalize won't run

	AtomicI64 outstanding;          //Tokens; -1 reserves completion bookkeeping, 0 publishes completion
	AtomicI64 failed;               //Sticky; set via JobGroup_fail

} JobGroup;

//finalize (may be NULL) runs once when the last token is released and nothing failed.
//dataDestructor (may be NULL) frees data when finalize won't run.
//group must be zero initialized.
//queue must be valid when finalize is set (that is where finalize is pushed) or when JobGroup_wait is used
// (that is where its jobs are run from).
Bool JobGroup_create(
	JobGroup *group, JobQueue *queue, JobCallback finalize, void *data, JobDestructor dataDestructor, Error *e_rr
);

//Register 'count' more tokens.
//Call before pushing the jobs that will release them.
Bool JobGroup_enter(JobGroup *group, U64 count, Error *e_rr);

//Release one token.
//When the last one drops: pushes finalize (success) or runs dataDestructor
// (if any JobGroup_fail happened, or there is no finalize).
//Returns false on invalid usage or if enqueueing finalize fails; dataDestructor still runs on enqueue failure.
Bool JobGroup_leave(JobGroup *group, Error *e_rr);

//Mark the group failed (sticky).
//Downstream should stop spawning; finalize will be skipped.
Bool JobGroup_fail(JobGroup *group, Error *e_rr);

//False if JobGroup_fail was called since create.
Bool JobGroup_isSuccess(const JobGroup *group);

#ifdef __cplusplus
	}
#endif
