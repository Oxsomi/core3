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

//audio/test/interface/test_audio_ring_stream.cpp
//
//Covers AudioRingStream_create and the reads a ring stream serves: create refusals, exact-fit and
//frontier reads, seeks (gap, wrap-range, tail), out of bounds, oversize reads served in pieces,
//zero-length reads at both ends, a read of a full ring at readEnd, the worker on its own thread,
//decode failures propagated with the bytes below them kept readable and retried once lifted, an
//overflowing decoder refused, a seek discarding an in-flight decode, a ring-wrap read, and close
//landing mid-decode. Needs no device: the ring is fed by a decode callback, not by audio.

#include "types/base/lock.hpp"    //First: <atomic> and the intrinsics at global scope before atomic.h
#include "types/base/thread.hpp"
#include "types/container/buffer.hpp"
#include "types/container/memory_stream.hpp"
#include "types/container/ref_ptr.hpp"

namespace oxc { namespace c {
	#include "audio/audio_ring_stream.h"
	#include "types/base/atomic.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/base/mathi.h"
	#include "types/container/memory_stream.h"
	#include "types/container/stream.h"
	#include "types/test/test.h"
} }

using namespace oxc::c;    //The C types go unqualified; the wrappers keep their oxc:: prefix (oxc::Buffer is not c::Buffer)

//A pass-through decoder: it serves bytes from a source stream, which is what a real decoder looks
//like from the ring's side (produce at any offset, fail if you can't). The counters record what
//the worker did: how often it ran, and the id of the thread it ran on. The flags are atomics: the
//test thread writes them while the worker may read them at any time.

struct RingTestSrc {

	RefPtr *source;
	AtomicI64 calls;
	AtomicI64 workerThreadId;
	AtomicI64 failFrom;      //(I64) U64_MAX = never; decodes at or past this offset fail
	AtomicI64 gateFrom;      //(I64) U64_MAX = never; decodes at or past this offset wait in the bounded spin
	AtomicI64 overflow;      //1 = the decode reports one byte more than it wrote
	AtomicI64 inFlight;      //1 while a gated decode is spinning
	AtomicI64 reached;       //1 once a gated decode has been entered; never cleared again
	AtomicI64 release;       //set to let a gated decode through early
};

#define RingTest_gateSpins 5000    //the gate holds at most 5 s: 5000 spins of the 1 ms poll below
#define RingTest_gatePollNs (1 * MS)
#define RingTest_waitSpins 5000

static Bool _decodeSource(
	void *context,
	U64 offset,
	Buffer out,
	U64 *written,
	const Allocator *alloc,
	Error *e_rr
) {

	RingTestSrc *src = (RingTestSrc *) context;

	AtomicI64_inc(&src->calls);
	AtomicI64_store(&src->workerThreadId, (I64) Thread_getId());

	//A bounded gate: hold a decode in flight so a seek can be issued while the worker is still
	//producing, or so a close can land mid-decode, or so a failure past it is certain only after
	//the bytes below it were read. The gate runs before the failure check, so a failure at the
	//gated offset lands only once the gate is released. The spin is bounded, so the callback
	//always returns even if release is never set; consumer reads have no timeout, so it must.

	const I64 gateFrom = AtomicI64_load(&src->gateFrom);

	if(gateFrom != (I64) U64_MAX && offset >= (U64) gateFrom) {

		//reached is the durable "the worker got here" signal: inFlight goes back to 0 when the gate
		//lets go, so a row that waits on inFlight can miss the window. reached is set once and kept.
		AtomicI64_store(&src->inFlight, 1);
		AtomicI64_store(&src->reached, 1);

		for(U64 spin = 0; spin < RingTest_gateSpins; ++spin) {

			if(AtomicI64_load(&src->release))
				break;

			Thread_sleep(RingTest_gatePollNs);
		}

		AtomicI64_store(&src->inFlight, 0);
	}

	//A distinctive error kind so the read tests can tell a propagated decode failure apart from
	//the ring's own errors.

	const I64 failFrom = AtomicI64_load(&src->failFrom);

	if(failFrom != (I64) U64_MAX && offset >= (U64) failFrom) {

		if(e_rr)
			*e_rr = Error_unsupportedOperation(0, "RingTestSrc::injected decode failure");

		return false;
	}

	OxStream *raw = RefPtr_data(src->source, OxStream);
	const U64 size = raw->size;
	const U64 len = offset >= size ? 0 : U64_min(Buffer_length(out), size - offset);

	if(!len)
		return true;    //written stays 0: the data ends here

	if(!Stream_read(raw, offset, len, out, alloc, e_rr))
		return false;

	//The overflow mode reports one byte more than it wrote: the ring refuses the inflated count
	//instead of letting haveEnd run past what was written.

	*written = AtomicI64_load(&src->overflow) ? len + 1 : len;
	return true;
}
//A byte pattern over the whole source, so every position of every read is checked against what the
//source would have produced there. One Buffer_cmp per read, not per byte.

static U8 _patternByte(U64 pos) { return (U8) (pos * 31u + (pos >> 8) * 17u + (pos >> 16) * 7u); }

static void _checkPattern(Test *t, const char *name, oxc::Buffer &pattern, U64 offset, const U8 *bytes, U64 length) {

	Test_assert(t, name, Buffer_cmp(
		Buffer_createRefConst(pattern.handle().ptr + offset, length),
		Buffer_createRefConst(bytes, length)
	) == ECompareResult_Eq);
}

//A bounded wait on a decoder-set flag. The ring's own reads have no timeout (a read waits for
//production by design), so the only wait a test controls is the one on a flag the decoder sets:
//if it never arrives, the wait gives up and the following assert fails rather than hanging.

static Bool _waitFlag(AtomicI64 *flag, I64 value) {

	for(U64 spin = 0; spin < RingTest_waitSpins; ++spin) {

		if(AtomicI64_load(flag) == value)
			return true;

		Thread_sleep(RingTest_gatePollNs);
	}

	return AtomicI64_load(flag) == value;
}

//The create + assert + adopt block every ring scope repeats. A refused create asserts under its
//own name and the wrapper stays invalid; the caller returns on an invalid wrapper.

static oxc::RefPtr<OxStream> _ringCreate(
	Test *t,
	const char *name,
	RingTestSrc *src,
	U64 dataLength,
	U32 chunkBytes,
	U32 ringBytes,
	const Allocator *alloc,
	const RefPtrType *type,
	Error *err
) {

	RefPtr *raw = NULL;

	if(!Test_assert(t, name, AudioRingStream_create(
		_decodeSource, src, dataLength, chunkBytes, ringBytes, alloc, type, &raw, err
	)))
		return oxc::RefPtr<OxStream>();

	return oxc::RefPtr<OxStream>::adopt(raw);
}

extern "C" void Test_audioRingStreamRead(oxc::c::Test *t) {

	Test_setModule(t, "AudioRingStream_read");

	const Allocator *alloc = t->alloc;
	const U64 dataLen = 100000;

	Error err = Error_none();
	U8 out[20000];

	//One pattern and one source for every ring below: the source is read-only, and each ring's
	//worker joins before the next scope starts.

	oxc::Buffer pattern(*alloc);

	if(!Test_assert(t, "pattern buffer", pattern.createUninitializedBytes(dataLen, &err)))
		return;

	for(U64 i = 0; i < dataLen; ++i)
		pattern.handle().ptrNonConst[i] = _patternByte(i);

	oxc::MemoryStreamType memTypes(alloc);
	oxc::MemoryStream source;

	if(!Test_assert(t, "source stream", oxc::MemoryStream::fromBufferRegion(pattern, memTypes, source, 0, 0, &err)))
		return;

	RingTestSrc src = {};
	src.source = source.handle();
	AtomicI64_store(&src.failFrom, (I64) U64_MAX);
	AtomicI64_store(&src.gateFrom, (I64) U64_MAX);

	RefPtrType ringType = AudioRingStream_makeType(alloc);

	//Create refuses everything it cannot serve, and each refusal names its own reason. The last
	//assert is the one the caller cares about: the stream pointer stays NULL.

	{
		RefPtr *ref = NULL;

		Test_assert(t, "create refused without a decoder", !AudioRingStream_create(
			NULL, &src, dataLen, 4096, 8192, alloc, &ringType, &ref, NULL
		));

		Test_assert(t, "create refused without a stream pointer", !AudioRingStream_create(
			_decodeSource, NULL, dataLen, 4096, 8192, alloc, &ringType, NULL, NULL
		));

		Test_assert(t, "create refused without a type", !AudioRingStream_create(
			_decodeSource, &src, dataLen, 4096, 8192, alloc, NULL, &ref, NULL
		));

		Test_assert(t, "create refused with a memory stream type", !AudioRingStream_create(
			_decodeSource, &src, dataLen, 4096, 8192, alloc, &memTypes.type, &ref, NULL
		));

		Test_assert(t, "create refused with a zero data length", !AudioRingStream_create(
			_decodeSource, &src, 0, 4096, 8192, alloc, &ringType, &ref, NULL
		));

		Test_assert(t, "create refused with a ring smaller than two chunks", !AudioRingStream_create(
			_decodeSource, &src, dataLen, 4096, 4096, alloc, &ringType, &ref, NULL
		));

		Test_assert(t, "the stream pointer stays NULL", ref == NULL);
	}

	//The smallest ring the create accepts, served with a NULL error pointer: the success line for
	//e_rr, and a ring exactly two chunks big.

	{
		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "exact-fit create", &src, dataLen, 4096, 8192, alloc, &ringType, NULL
		);

		if(!ring.valid())
			return;

		if(Test_assert(t, "exact-fit frontier read", Stream_read(
			ring.data(), 0, 4096, Buffer_createRef(out, 4096), alloc, &err
		)))
			_checkPattern(t, "exact-fit pattern", pattern, 0, out, 4096);
	}

	//The main ring: reads at every position of the data, then oversize reads, then the failure and
	//retry behaviour. Each ring below gets its own scope so the wrapper releases it on the way out.

	{
		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "create", &src, dataLen, 4096, 16384, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		Test_assert(t, "size is the data length", ring->size == dataLen);

		//Sequential frontier reads: the producer runs ahead of every read.

		if(Test_assert(t, "frontier read", Stream_read(
			ring.data(), 0, 4096, Buffer_createRef(out, 4096), alloc, &err
		)))
			_checkPattern(t, "frontier pattern", pattern, 0, out, 4096);

		if(Test_assert(t, "second frontier read", Stream_read(
			ring.data(), 4096, 4096, Buffer_createRef(out, 4096), alloc, &err
		)))
			_checkPattern(t, "second frontier pattern", pattern, 4096, out, 4096);

		//A gap jump restarts production at the new offset; correct bytes there are only possible if
		//it did (the produced window ended before the gap).

		if(Test_assert(t, "gap read", Stream_read(
			ring.data(), 20000, 4000, Buffer_createRef(out, 4000), alloc, &err
		)))
			_checkPattern(t, "gap pattern", pattern, 20000, out, 4000);

		//A read that wraps around the end of the ring storage.

		if(Test_assert(t, "wrap read", Stream_read(
			ring.data(), 40000, 9500, Buffer_createRef(out, 9500), alloc, &err
		)))
			_checkPattern(t, "wrap pattern", pattern, 40000, out, 9500);

		if(Test_assert(t, "tail read", Stream_read(
			ring.data(), dataLen - 10, 10, Buffer_createRef(out, 10), alloc, &err
		)))
			_checkPattern(t, "tail pattern", pattern, dataLen - 10, out, 10);

		//Empty state: a zero-length read takes no bytes at either end of the data. It succeeds and
		//leaves the window alone, so the read after it still sees the bytes the worker produced.

		Test_assert(t, "zero-length read at 0", Stream_read(
			ring.data(), 0, 0, Buffer_createRef(out, 1), alloc, &err
		));

		Test_assert(t, "zero-length read at size", Stream_read(
			ring.data(), dataLen, 0, Buffer_createRef(out, 1), alloc, &err
		));

		if(Test_assert(t, "read after the zero-length reads", Stream_read(
			ring.data(), dataLen - 10, 10, Buffer_createRef(out, 10), alloc, &err
		)))
			_checkPattern(t, "pattern after the zero-length reads", pattern, dataLen - 10, out, 10);

		err = Error_none();
		Test_assert(t, "read past the end refused", !Stream_read(
			ring.data(), dataLen - 5, 10, Buffer_createRef(out, 10), alloc, &err
		));

		Test_assert(t, "the refusal is out of bounds", err.genericError == EGenericError_OutOfBounds);

		//Oversize reads are served in ring-sized pieces as production advances: exactly one ring's
		//worth, one byte more, and one more starting off the ring boundary so a piece boundary lands
		//inside the ring, not at its start.

		if(Test_assert(t, "exact-fit oversize read streams", Stream_read(
			ring.data(), 3000, 16384, Buffer_createRef(out, 16384), alloc, &err
		)))
			_checkPattern(t, "exact-fit oversize pattern", pattern, 3000, out, 16384);

		if(Test_assert(t, "read bigger than the ring streams", Stream_read(
			ring.data(), 0, 16385, Buffer_createRef(out, 16385), alloc, &err
		)))
			_checkPattern(t, "oversize pattern", pattern, 0, out, 16385);

		if(Test_assert(t, "unaligned oversize read streams", Stream_read(
			ring.data(), 7000, 16385, Buffer_createRef(out, 16385), alloc, &err
		)))
			_checkPattern(t, "unaligned oversize pattern", pattern, 7000, out, 16385);

		Test_assert(t, "the worker ran", AtomicI64_load(&src.calls) > 0);
		Test_assert(t, "the worker is another thread",
			AtomicI64_load(&src.workerThreadId) != (I64) Thread_getId() &&
			AtomicI64_load(&src.workerThreadId) != 0
		);

		//An injected decode failure fails the reads that need those bytes; a seek retries the
		//producer, so bytes below the failure stay readable and the failure itself keeps failing.

		AtomicI64_store(&src.failFrom, 50000);

		err = Error_none();
		Test_assert(t, "read into the failure fails", !Stream_read(
			ring.data(), 50000, 1000, Buffer_createRef(out, 1000), alloc, &err
		));

		Test_assert(t, "the decode failure reached the reader", err.genericError == EGenericError_UnsupportedOperation);

		if(Test_assert(t, "seek below the failure succeeds", Stream_read(
			ring.data(), 1000, 1000, Buffer_createRef(out, 1000), alloc, &err
		)))
			_checkPattern(t, "retry pattern", pattern, 1000, out, 1000);

		err = Error_none();
		Test_assert(t, "the failure keeps failing", !Stream_read(
			ring.data(), 50000, 1000, Buffer_createRef(out, 1000), alloc, &err
		));

		Test_assert(t, "still the decode failure", err.genericError == EGenericError_UnsupportedOperation);

		//The stored error outlives the lift until a seek: a read that starts exactly at the old
		//failure point does not seek (the window still starts there), so it keeps failing with the
		//stored error. The header documents the error as persistent until a consumer seek retries.

		AtomicI64_store(&src.failFrom, (I64) U64_MAX);

		err = Error_none();
		Test_assert(t, "the stored error outlives the lift", !Stream_read(
			ring.data(), 50000, 1000, Buffer_createRef(out, 1000), alloc, &err
		));

		Test_assert(t, "the error kind survives the lift", err.genericError == EGenericError_UnsupportedOperation);

		//The retry that works: once the failure is lifted, a read that crosses the old failure
		//point seeks back below it, production restarts, and the bytes come out right.

		if(Test_assert(t, "retry after the failure is lifted", Stream_read(
			ring.data(), 49000, 2000, Buffer_createRef(out, 2000), alloc, &err
		)))
			_checkPattern(t, "lifted pattern", pattern, 49000, out, 2000);

		//Releasing joins the worker; the leak check at the end of the suite catches anything left behind.
	}

	//Bytes produced before a later decode failure stay readable, deterministically: the gate holds
	//the decode at 4096 in flight while the bytes below it are read, so the failure is certain
	//(failFrom) but lands only when the gate is released. After the error is stored the read below
	//the failure still succeeds; the read at the frontier fails with the error.

	{
		RingTestSrc asrc = {};
		asrc.source = source.handle();
		AtomicI64_store(&asrc.failFrom, 4096);
		AtomicI64_store(&asrc.gateFrom, 4096);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "failure-row create", &asrc, dataLen, 2048, 4096, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		if(!Test_assert(t, "read below the in-flight decode", Stream_read(
			ring.data(), 0, 2048, Buffer_createRef(out, 2048), alloc, &err
		)))
			return;

		if(!Test_assert(t, "the worker reached the failure gate", _waitFlag(&asrc.reached, 1)))
			return;

		AtomicI64_store(&asrc.release, 1);

		if(!Test_assert(t, "the gate released", _waitFlag(&asrc.inFlight, 0)))
			return;

		err = Error_none();
		Test_assert(t, "the frontier read past the failure fails", !Stream_read(
			ring.data(), 4096, 100, Buffer_createRef(out, 100), alloc, &err
		));

		Test_assert(t, "the failure is the decode error", err.genericError == EGenericError_UnsupportedOperation);

		if(Test_assert(t, "bytes below the failure stay readable", Stream_read(
			ring.data(), 2048, 2048, Buffer_createRef(out, 2048), alloc, &err
		)))
			_checkPattern(t, "bytes below the failure pattern", pattern, 2048, out, 2048);
	}

	//A ring that declares more data than the source holds: the decoder reports the end, and the
	//reads that need bytes past it fail instead of hanging.

	{
		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "early-end create", &src, dataLen + 1000, 4096, 16384, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		if(Test_assert(t, "early-end read within the source", Stream_read(
			ring.data(), 0, 1000, Buffer_createRef(out, 1000), alloc, &err
		)))
			_checkPattern(t, "early-end pattern", pattern, 0, out, 1000);

		err = Error_none();
		Test_assert(t, "read past the source end fails", !Stream_read(
			ring.data(), dataLen - 10, 1010, Buffer_createRef(out, 1010), alloc, &err
		));

		Test_assert(t, "the early end is an invalid state", err.genericError == EGenericError_InvalidState);
	}

	//Full state: a small ring whose worker has filled it and gone idle, and a read exactly at
	//readEnd of the full window. The wait bounds how long the test gives the worker to fill the
	//ring; the calls counter reaching its fill value is what "full and idle" means here.

	{
		RingTestSrc fsrc = {};
		fsrc.source = source.handle();
		AtomicI64_store(&fsrc.failFrom, (I64) U64_MAX);
		AtomicI64_store(&fsrc.gateFrom, (I64) U64_MAX);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "full-ring create", &fsrc, dataLen, 2048, 4096, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		if(!Test_assert(t, "first read fills the window", Stream_read(
			ring.data(), 0, 2048, Buffer_createRef(out, 2048), alloc, &err
		)))
			return;

		//Three chunk decodes fill the ring: at 0 and 2048 ahead of the read, then at 4096 once the
		//read freed the space behind it. After that the window is a full ring and the worker has
		//nothing left to do until the next read moves readEnd.

		Bool filled = false;

		for(U64 spin = 0; spin < RingTest_waitSpins && !filled; ++spin) {

			filled = AtomicI64_load(&fsrc.calls) == 3;
			Thread_sleep(RingTest_gatePollNs);
		}

		if(!Test_assert(t, "the ring fills and the worker goes idle", filled))
			return;

		//Settle one poll interval and re-check: "goes idle" means the counter stops at 3, not that
		//it happened to read 3 once on the way there.
		Thread_sleep(RingTest_gatePollNs);

		if(!Test_assert(t, "the idle counter held at three", AtomicI64_load(&fsrc.calls) == 3))
			return;

		if(Test_assert(t, "read at readEnd of the full ring", Stream_read(
			ring.data(), 2048, 2048, Buffer_createRef(out, 2048), alloc, &err
		)))
			_checkPattern(t, "full-ring pattern", pattern, 2048, out, 2048);
	}

	//A zero-length read takes no bytes, so it must leave the window the worker filled exactly as it
	//was: the calls counter does not move and the filled bytes stay readable. This is the row that
	//pins the zero-length case of the read's restart guard -- a read that takes no bytes must never
	//collapse the window back down to its own offset and wake the worker.

	{
		RingTestSrc zsrc = {};
		zsrc.source = source.handle();
		AtomicI64_store(&zsrc.failFrom, (I64) U64_MAX);
		AtomicI64_store(&zsrc.gateFrom, (I64) U64_MAX);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "zero-restart create", &zsrc, dataLen, 4096, 16384, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		//The worker fills the ring on its own: four 4096-byte decodes fill the 16384-byte ring, then
		//there is no space left and the worker goes idle. Wait for that fill before touching it.

		Bool filled = false;

		for(U64 spin = 0; spin < RingTest_waitSpins && !filled; ++spin) {

			filled = AtomicI64_load(&zsrc.calls) == 4;
			Thread_sleep(RingTest_gatePollNs);
		}

		if(!Test_assert(t, "the worker fills the ring and goes idle", filled))
			return;

		Thread_sleep(RingTest_gatePollNs * 100);    //settle: any stray production would show up here

		if(!Test_assert(t, "the idle worker produced nothing more", AtomicI64_load(&zsrc.calls) == 4))
			return;

		//A zero-length read at an offset that is inside the data but outside the filled window
		//[0,16384): it takes no bytes, so it must not restart production at that offset.

		Test_assert(t, "zero-length read outside the window", Stream_read(
			ring.data(), 50000, 0, Buffer_createRef(out, 1), alloc, &err
		));

		Thread_sleep(RingTest_gatePollNs * 100);    //settle: with a collapsed window the worker restarts here

		if(!Test_assert(t, "the zero-length read did not restart production", AtomicI64_load(&zsrc.calls) == 4))
			return;

		//The window survived: the bytes the worker filled are still exactly where it put them.

		if(Test_assert(t, "the filled window is intact", Stream_read(
			ring.data(), 8192, 4096, Buffer_createRef(out, 4096), alloc, &err
		)))
			_checkPattern(t, "intact window pattern", pattern, 8192, out, 4096);
	}

	//The ring-wrap memcpy, served deterministically: a gated decoder holds the ring exactly one
	//ring-full ahead of the read point, so the frontier read of one ring's worth has to cross the
	//ring boundary inside a single piece.

	{
		RingTestSrc wsrc = {};
		wsrc.source = source.handle();
		AtomicI64_store(&wsrc.failFrom, (I64) U64_MAX);
		AtomicI64_store(&wsrc.gateFrom, 4096);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "wrap create", &wsrc, dataLen, 2048, 4096, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		if(!Test_assert(t, "wrap frontier read", Stream_read(
			ring.data(), 0, 2048, Buffer_createRef(out, 2048), alloc, &err
		)))
			return;

		if(!Test_assert(t, "the worker reached the gate", _waitFlag(&wsrc.reached, 1)))
			return;

		AtomicI64_store(&wsrc.release, 1);

		if(!Test_assert(t, "the gate released", _waitFlag(&wsrc.inFlight, 0)))
			return;

		if(Test_assert(t, "wrap read", Stream_read(
			ring.data(), 2048, 4096, Buffer_createRef(out, 4096), alloc, &err
		)))
			_checkPattern(t, "wrap pattern", pattern, 2048, out, 4096);
	}

	//A seek while the worker is mid-decode: the in-flight piece is discarded (the generation moved)
	//and production restarts at the seek target. This is also the row for the threading contract:
	//the read is issued while the worker is still inside a decode, and the two meet only under the
	//ring's lock. A two-reader row is not added: the contract is one consumer at a time, and a
	//second reader would only serialize against the first under that same lock.

	{
		RingTestSrc ksrc = {};
		ksrc.source = source.handle();
		AtomicI64_store(&ksrc.failFrom, (I64) U64_MAX);
		AtomicI64_store(&ksrc.gateFrom, 6144);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "seek create", &ksrc, dataLen, 2048, 4096, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		if(!Test_assert(t, "seek frontier read", Stream_read(
			ring.data(), 0, 2048, Buffer_createRef(out, 2048), alloc, &err
		)))
			return;

		if(!Test_assert(t, "seek fills the ring", Stream_read(
			ring.data(), 2048, 4096, Buffer_createRef(out, 4096), alloc, &err
		)))
			return;

		if(!Test_assert(t, "the worker reached the seek gate", _waitFlag(&ksrc.reached, 1)))
			return;

		if(Test_assert(t, "seek below the in-flight decode", Stream_read(
			ring.data(), 3500, 1000, Buffer_createRef(out, 1000), alloc, &err
		)))
			_checkPattern(t, "seek pattern", pattern, 3500, out, 1000);

		//Let the gated decode go before the wrapper releases the ring, so the join at the scope end
		//is not held for the whole gate bound.
		AtomicI64_store(&ksrc.release, 1);
	}

	//Close landing mid-decode: the join waits for the bounded spin, and the stream is gone when
	//release returns.

	{
		RingTestSrc msrc = {};
		msrc.source = source.handle();
		AtomicI64_store(&msrc.failFrom, (I64) U64_MAX);
		AtomicI64_store(&msrc.gateFrom, 2048);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "close create", &msrc, dataLen, 2048, 4096, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		if(!Test_assert(t, "the worker reached the close gate", _waitFlag(&msrc.reached, 1)))
			return;

		//Let the gated decode go before the close joins the worker, so the join is bounded by the
		//poll interval rather than by the whole gate bound.
		AtomicI64_store(&msrc.release, 1);

		ring.release();

		Test_assert(t, "close during a decode", !ring.valid());
	}

	//Overflow: a decoder that reports more bytes than the room it was given is refused with an
	//invalid state, instead of the ring letting haveEnd run past what was written.

	{
		RingTestSrc osrc = {};
		osrc.source = source.handle();
		AtomicI64_store(&osrc.failFrom, (I64) U64_MAX);
		AtomicI64_store(&osrc.gateFrom, (I64) U64_MAX);
		AtomicI64_store(&osrc.overflow, 1);

		oxc::RefPtr<OxStream> ring = _ringCreate(
			t, "overflow create", &osrc, dataLen, 4096, 8192, alloc, &ringType, &err
		);

		if(!ring.valid())
			return;

		err = Error_none();
		Test_assert(t, "read of the overflowed ring fails", !Stream_read(
			ring.data(), 0, 4096, Buffer_createRef(out, 4096), alloc, &err
		));

		Test_assert(t, "the overflow is an invalid state", err.genericError == EGenericError_InvalidState);
	}
}
