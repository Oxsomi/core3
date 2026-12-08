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

//tools/oxc3_cli/profile_atomics.c
//
//`OxC3 profile atomics`: the atomic operations of AtomicI64 in operations per second, every thread on one
// counter (contended) and one counter per thread (uncontended), at 1, 2, 4, ... up to -threads threads.
//-length is the operations each thread runs per measurement.

#include "tools/oxc3_cli/cli.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "types/container/buffer.h"
#include "types/container/string.h"
#include "types/container/log.h"
#include "types/base/atomic.h"
#include "types/base/string_read.h"
#include "types/base/thread.h"
#include "types/base/time.h"
#include "types/base/error.h"
#include "types/base/constants.h"

typedef enum EProfileAtomicsOp {
	EProfileAtomicsOp_Load,
	EProfileAtomicsOp_Store,
	EProfileAtomicsOp_Add,
	EProfileAtomicsOp_Or,
	EProfileAtomicsOp_And,
	EProfileAtomicsOp_Xor,
	EProfileAtomicsOp_CmpStore,        //Counts the compare exchanges that stored, retrying the ones that lost
	EProfileAtomicsOp_Count
} EProfileAtomicsOp;

//Each loop returns a sum of what its operations returned, so no call is dead code and none gets a cheaper discarded form.

typedef U64 (*ProfileAtomicsLoop)(AtomicI64 *counter, U64 iterations);

static U64 CLI_profileAtomics_Load(AtomicI64 *counter, U64 iterations) {
	U64 sink = 0;
	for(U64 i = 0; i < iterations; ++i) sink += (U64) AtomicI64_load(counter);
	return sink;
}

static U64 CLI_profileAtomics_Store(AtomicI64 *counter, U64 iterations) {
	U64 sink = 0;
	for(U64 i = 0; i < iterations; ++i) sink += (U64) AtomicI64_store(counter, (I64) i);
	return sink;
}

static U64 CLI_profileAtomics_Add(AtomicI64 *counter, U64 iterations) {
	U64 sink = 0;
	for(U64 i = 0; i < iterations; ++i) sink += (U64) AtomicI64_add(counter, 1);
	return sink;
}

static U64 CLI_profileAtomics_Or(AtomicI64 *counter, U64 iterations) {
	U64 sink = 0;
	for(U64 i = 0; i < iterations; ++i) sink += (U64) AtomicI64_or(counter, (I64) ((U64) 1 << (i & 63)));
	return sink;
}

static U64 CLI_profileAtomics_And(AtomicI64 *counter, U64 iterations) {
	U64 sink = 0;
	for(U64 i = 0; i < iterations; ++i) sink += (U64) AtomicI64_and(counter, (I64) ~((U64) 1 << (i & 63)));
	return sink;
}

static U64 CLI_profileAtomics_Xor(AtomicI64 *counter, U64 iterations) {
	U64 sink = 0;
	for(U64 i = 0; i < iterations; ++i) sink += (U64) AtomicI64_xor(counter, (I64) ((U64) 1 << (i & 63)));
	return sink;
}

static U64 CLI_profileAtomics_CmpStore(AtomicI64 *counter, U64 iterations) {

	U64 sink = 0;
	I64 expected = AtomicI64_load(counter);

	for(U64 i = 0; i < iterations; ++i)
		for(;;) {

			const I64 old = AtomicI64_cmpStore(counter, expected, expected + 1);
			sink += (U64) old;

			if(old == expected) {
				++expected;
				break;
			}

			expected = old;
		}

	return sink;
}

static const ProfileAtomicsLoop CLI_profileAtomicsTable[EProfileAtomicsOp_Count] = {
	[EProfileAtomicsOp_Load]     = CLI_profileAtomics_Load,
	[EProfileAtomicsOp_Store]    = CLI_profileAtomics_Store,
	[EProfileAtomicsOp_Add]      = CLI_profileAtomics_Add,
	[EProfileAtomicsOp_Or]       = CLI_profileAtomics_Or,
	[EProfileAtomicsOp_And]      = CLI_profileAtomics_And,
	[EProfileAtomicsOp_Xor]      = CLI_profileAtomics_Xor,
	[EProfileAtomicsOp_CmpStore] = CLI_profileAtomics_CmpStore
};

//Counters and thread state sit on lines of their own: the contended run measures one counter's line moving between
// cores, not a neighbor's.

#define PROFILE_ATOMICS_LINE BUFFER_ALIGN_MAX
#define PROFILE_ATOMICS_DEFAULT_OPS MIBI
#define PROFILE_ATOMICS_MAX_COUNTS 16
#define PROFILE_ATOMICS_MAX_THREADS 1024

static const C8 *CLI_profileAtomicsNames[EProfileAtomicsOp_Count] = { "load", "store", "add", "or", "and", "xor", "cmpStore" };

typedef struct ProfileAtomicsThread {
	AtomicI64 *counter, *ready, *gate;
	ProfileAtomicsLoop loop;
	U64 iterations, sink;
	Thread *handle;
} ProfileAtomicsThread;

static void CLI_profileAtomicsThread(void *ptr) {

	ProfileAtomicsThread *t = (ProfileAtomicsThread*) ptr;

	AtomicI64_inc(t->ready);

	while(!AtomicI64_load(t->gate)) { }

	t->sink = t->loop(t->counter, t->iterations);
}

static AtomicI64 *CLI_profileAtomicsLine(U8 *lines, U64 line) {
	return (AtomicI64*) (lines + line * PROFILE_ATOMICS_LINE);
}

static ProfileAtomicsThread *CLI_profileAtomicsThreadAt(U8 *lines, U64 maxThreads, U64 i) {
	return (ProfileAtomicsThread*) CLI_profileAtomicsLine(lines, 3 + maxThreads + i);
}

//ns is the time from the release until the last thread finishes.
//A counting loop (add, cmpStore) ends with every counter at its operation count, which a lost update would miss.

static Bool CLI_profileAtomicsRun(
	U8 *lines, U64 maxThreads, U64 threads, Bool contended,
	ProfileAtomicsLoop loop, Bool counts, U64 iterations, U64 *ns, U64 *sink, Error *e_rr
) {

	Bool s_uccess = true, failed = false;
	const Allocator *alloc = Platform_instance->alloc;

	AtomicI64 *ready = CLI_profileAtomicsLine(lines, 0), *gate = CLI_profileAtomicsLine(lines, 1);
	AtomicI64 *shared = CLI_profileAtomicsLine(lines, 2);

	AtomicI64_store(ready, 0);
	AtomicI64_store(gate, 0);
	AtomicI64_store(shared, 0);

	U64 spawned = 0;

	for(U64 i = 0; i < threads; ++i) {

		AtomicI64 *own = CLI_profileAtomicsLine(lines, 3 + i);
		AtomicI64_store(own, 0);

		ProfileAtomicsThread *t = CLI_profileAtomicsThreadAt(lines, maxThreads, i);

		*t = (ProfileAtomicsThread) {
			.counter = contended ? shared : own, .ready = ready, .gate = gate, .loop = loop, .iterations = iterations
		};

		if(!Thread_create(alloc, CLI_profileAtomicsThread, t, &t->handle, e_rr)) {
			failed = true;
			break;
		}

		++spawned;
	}

	//A thread that couldn't start leaves the others nothing to run, so they are released with no work and joined

	for(U64 i = 0; failed && i < spawned; ++i)
		CLI_profileAtomicsThreadAt(lines, maxThreads, i)->iterations = 0;

	while(!failed && AtomicI64_load(ready) != (I64) spawned) { }

	const Ns then = Time_now();
	AtomicI64_store(gate, 1);

	for(U64 i = 0; i < spawned; ++i)
		Thread_waitAndCleanup(alloc, &CLI_profileAtomicsThreadAt(lines, maxThreads, i)->handle, NULL);

	const Ns now = Time_now();

	if(failed) {
		s_uccess = false;        //Thread_create filled e_rr
		goto clean;
	}

	if(counts) {

		const I64 expected = (I64) (contended ? iterations * spawned : iterations);

		for(U64 i = 0; i < (contended ? 1 : spawned); ++i)
			if(AtomicI64_load(contended ? shared : CLI_profileAtomicsLine(lines, 3 + i)) != expected)
				retError(clean, Error_invalidState(0, "CLI_profileAtomicsRun() a counter lost updates"));
	}

	for(U64 i = 0; i < spawned; ++i)
		*sink += CLI_profileAtomicsThreadAt(lines, maxThreads, i)->sink;

	*ns = now - then;

clean:
	return s_uccess;
}

//Thread counts of the sweep: the powers of two below max, then max.

static U64 CLI_profileAtomicsCounts(U64 max, U64 counts[PROFILE_ATOMICS_MAX_COUNTS]) {

	U64 n = 0;

	for(U64 c = 1; c < max; c *= 2)
		counts[n++] = c;

	counts[n++] = max;
	return n;
}

Bool CLI_profileAtomics(const ParsedArgs *args) {

	if(!args)
		return false;

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	const Allocator *alloc = Platform_instance->alloc;

	Buffer linesBuf = Buffer_createNull();

	U64 maxThreads = 0, iterations = PROFILE_ATOMICS_DEFAULT_OPS, sink = 0;

	gotoIfError3(clean, CLI_parseU64Arg(args, EOperationHasParameter_ThreadCountShift, 0, &maxThreads, e_rr));
	gotoIfError3(clean, CLI_parseU64Arg(
		args, EOperationHasParameter_LengthShift, PROFILE_ATOMICS_DEFAULT_OPS, &iterations, e_rr
	));

	if(!iterations)
		retError(clean, Error_invalidState(0, "CLI_profileAtomics() -length must be a non-zero operation count"));

	if(!maxThreads)
		maxThreads = Platform_getThreads();

	if(!maxThreads)
		maxThreads = 1;

	if(maxThreads > PROFILE_ATOMICS_MAX_THREADS)
		retError(clean, Error_invalidState(0, "CLI_profileAtomics() -threads is at most 1024"));

	U64 counts[PROFILE_ATOMICS_MAX_COUNTS];
	const U64 countCount = CLI_profileAtomicsCounts(maxThreads, counts);

	gotoIfError3(clean, Buffer_createEmptyBytesAligned(
		(3 + 2 * maxThreads) * PROFILE_ATOMICS_LINE, PROFILE_ATOMICS_LINE, 0, alloc, &linesBuf, e_rr
	));

	U8 *lines = linesBuf.ptrNonConst;

	//Cores clock up and caches fill on the first runs, so one goes untimed

	U64 ns = 0;

	gotoIfError3(clean, CLI_profileAtomicsRun(
		lines, maxThreads, maxThreads, true, CLI_profileAtomicsTable[EProfileAtomicsOp_Add], true,
		iterations / 8 + 1, &ns, &sink, e_rr
	));

	for(U8 mode = 0; mode < 2; ++mode) {

		const Bool contended = mode == 0;

		for(U64 op = 0; op < EProfileAtomicsOp_Count; ++op)
			for(U64 c = 0; c < countCount; ++c) {

				gotoIfError3(clean, CLI_profileAtomicsRun(
					lines, maxThreads, counts[c], contended, CLI_profileAtomicsTable[op],
					op == EProfileAtomicsOp_Add || op == EProfileAtomicsOp_CmpStore, iterations, &ns, &sink, e_rr
				));

				C8 label[64];
				gotoIfError3(clean, CharString_formatFixed(
					Buffer_createRef(label, sizeof(label)), NULL, NULL, e_rr, "%s, %s, %"PRIu64" thread%s",
					CLI_profileAtomicsNames[op], contended ? "contended" : "uncontended", counts[c], counts[c] == 1 ? "" : "s"
				));

				Profile_report(label, (F64) (iterations * counts[c]), ns, "ops/s");
			}
	}

	Log_debugLnx("\t\tsink %"PRIu64, sink);

clean:

	if(err.genericError)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	Buffer_free(&linesBuf, alloc);
	return s_uccess;
}
