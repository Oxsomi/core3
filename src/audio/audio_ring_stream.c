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

//audio/audio_ring_stream.c

#include "audio/audio_ring_stream.h"
#include "audio_ring_stream_internal.h"
#include "types/base/constants.h"
#include "types/base/error.h"
#include "types/base/lock.h"
#include "types/base/mathi.h"
#include "types/base/thread.h"
#include "types/container/buffer.h"
#include "types/container/container_types.h"
#include "types/container/ref_ptr.h"
#include "types/container/stream.h"

//The interval of the two polls: the worker sleeps it when there is no chunk to decode, and a read
// sleeps it between re-checks while it waits for production; both sleeps happen outside the lock.
static const Ns RingStream_pollNs = 1000000;        //1 ms

typedef struct AudioRingStream {

	OxStream parent;

	AudioRingStreamDecode decode;
	void *context;
	const Allocator *alloc;

	Buffer ring;
	U32 ringBytes;
	U32 chunkBytes;

	//All fields below are guarded by lock, except the struct itself being read after join.
	//The ring holds the produced window [readEnd, haveEnd): bytes below readEnd have been handed to
	// the consumer and may be overwritten, haveEnd is what the worker has decoded. A read outside
	// the window (a seek, a loop wrap, or the first read) restarts production from its offset:
	// gen bumps, and a decode the worker had already in flight is discarded when its gen is stale.
	//The worker never exits on end or error, only on stop, so a later seek resumes it.

	SpinLock lock;
	U64 readEnd;
	U64 haveEnd;
	U64 gen;
	Bool done;        //production stopped: end of data or a failure; a seek clears it
	Bool stop;
	Error error;

	Thread *thread;

} AudioRingStream;

static void AudioRingStream_worker(void *objectHandle) {

	AudioRingStream *ring = (AudioRingStream *) objectHandle;

	for(;;) {

		Bool work = false;
		U64 target = 0, slot = 0, slotLen = 0, gen = 0;

		if(SpinLock_lock(&ring->lock, U64_MAX) < ELockAcquire_Success)
			return;

		if(ring->stop) {
			SpinLock_unlock(&ring->lock);
			return;
		}

		if(ring->error.genericError == EGenericError_None && ring->haveEnd < ring->parent.size) {

			const U64 space = ring->ringBytes - (ring->haveEnd - ring->readEnd);

			if(space) {

				U64 n = U64_min(ring->chunkBytes, space);
				n = U64_min(n, ring->parent.size - ring->haveEnd);

				slot = ring->haveEnd % ring->ringBytes;
				slotLen = U64_min(n, ring->ringBytes - slot);
				target = ring->haveEnd;
				gen = ring->gen;
				work = true;
			}
		}

		else if(ring->haveEnd >= ring->parent.size)
			ring->done = true;

		SpinLock_unlock(&ring->lock);

		if(!work) {
			Thread_sleep(RingStream_pollNs);
			continue;
		}

		U64 written = 0;
		Error local = Error_none();

		const Bool ok = ring->decode(
			ring->context,
			target,
			Buffer_createRef(ring->ring.ptrNonConst + slot, slotLen),
			&written,
			ring->alloc,
			&local
		);

		if(SpinLock_lock(&ring->lock, U64_MAX) < ELockAcquire_Success)
			return;

		if(ring->stop) {
			SpinLock_unlock(&ring->lock);
			return;
		}

		if(gen == ring->gen) {

			if(!ok) {

				ring->error = local.genericError ? local : Error_invalidState(
					0, "AudioRingStream worker::the decoder failed without an error"
				);

				ring->done = true;
			}

			else if(written > slotLen) {
				ring->error = Error_invalidState(0, "AudioRingStream worker::the decoder wrote more than out.length bytes");
				ring->done = true;
			}

			else if(written)
				ring->haveEnd += written;

			else {
				ring->error = Error_invalidState(0, "AudioRingStream worker::the decoder produced 0 bytes before the end");
				ring->done = true;
			}
		}

		SpinLock_unlock(&ring->lock);
	}
}

static Bool AudioRingStream_read(
	OxStream *parent,
	U64 offset,
	U64 length,
	Buffer buf,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	Bool locked = false;
	AudioRingStream *ring = (AudioRingStream *) parent;

	(void) alloc;

	if(offset > parent->size || parent->size - offset < length)
		retError(clean, Error_outOfBounds(
			1, offset + length, parent->size, "AudioRingStream_read()::out of bounds"
		));

	if(SpinLock_lock(&ring->lock, U64_MAX) < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "AudioRingStream_read()::lock unavailable"));

	locked = true;

	if(AudioRingStream_shouldRestart(ring->readEnd, ring->haveEnd, ring->ringBytes, offset, length)) {

		ring->gen++;
		ring->readEnd = ring->haveEnd = offset;
		ring->done = false;
		ring->error = Error_none();
	}

	//A read longer than the ring is served in ring-sized pieces: the producer never runs more than
	// a ring ahead of readEnd, and every piece copied out advances readEnd to free the space behind
	// it, so the window slides under the read until it completes.

	for(U64 done = 0; done < length; ) {

		while(!ring->done && ring->haveEnd <= offset + done) {

			SpinLock_unlock(&ring->lock);
			locked = false;

			Thread_sleep(RingStream_pollNs);

			if(SpinLock_lock(&ring->lock, U64_MAX) < ELockAcquire_Success)
				retError(clean, Error_invalidState(0, "AudioRingStream_read()::lock unavailable"));

			locked = true;
		}

		//Bytes inside the window are served first: the stored error, or the end of production,
		// is reported only to a read that needs bytes production never produced.

		const U64 avail = U64_min(length - done, ring->haveEnd - (offset + done));

		if(!avail) {
			if(ring->error.genericError != EGenericError_None)
				retError(clean, ring->error);
			retError(clean, Error_invalidState(0, "AudioRingStream_read()::production ended before the requested bytes"));
		}

		const U64 slot = (offset + done) % ring->ringBytes;
		const U64 first = U64_min(avail, ring->ringBytes - slot);

		Buffer_memcpy(
			Buffer_createRef(buf.ptrNonConst + done, first),
			Buffer_createRefConst(ring->ring.ptr + slot, first)
		);

		if(avail > first)
			Buffer_memcpy(
				Buffer_createRef(buf.ptrNonConst + done + first, avail - first),
				Buffer_createRefConst(ring->ring.ptr, avail - first)
			);

		done += avail;
		ring->readEnd = offset + done;
	}

clean:

	if(locked)
		SpinLock_unlock(&ring->lock);

	return s_uccess;
}

static void AudioRingStream_close(OxStream *parent, const Allocator *alloc) {

	AudioRingStream *ring = (AudioRingStream *) parent;

	if(ring->thread) {

		if(SpinLock_lock(&ring->lock, U64_MAX) >= ELockAcquire_Success) {
			ring->stop = true;
			SpinLock_unlock(&ring->lock);
		}

		//The worker polls with the lock free, so the join is bounded by one poll interval.
		//A failed join (this thread is the worker itself) can't happen: close runs on the consumer
		// thread that released the last reference.

		Thread_waitAndCleanup(alloc, &ring->thread, NULL);
	}

	Buffer_free(&ring->ring, alloc);
}

static void AudioRingStream_free(void *streamGeneric, const Allocator *alloc) {

	OxStream *stream = (OxStream *) streamGeneric;

	if(!stream)
		return;

	if(stream->close)
		stream->close(stream, alloc);

	*stream = (OxStream) { 0 };
}

RefPtrType AudioRingStream_makeType(const Allocator *alloc) {

	return (RefPtrType) {
		.typeId = (TypeId) EContainerTypeId_Stream,
		.lengthAndAlignment = RefPtrType_pack(sizeof(AudioRingStream), alignof(AudioRingStream)),
		.alloc = alloc,
		.free = AudioRingStream_free
	};
}

Bool AudioRingStream_create(
	AudioRingStreamDecode decode,
	void *context,
	U64 dataLength,
	U32 chunkBytes,
	U32 ringBytes,
	const Allocator *alloc,
	const RefPtrType *type,
	StreamRef **stream,
	Error *e_rr
) {

	Bool s_uccess = true;
	Bool madeRef = false;

	if(!decode)
		retError(clean, Error_nullPointer(0, "AudioRingStream_create()::decode is required"));

	if(!stream)
		retError(clean, Error_nullPointer(7, "AudioRingStream_create()::stream is required"));

	if(!type)
		retError(clean, Error_nullPointer(6, "AudioRingStream_create()::type is required"));

	if (
		type->typeId != (TypeId) EContainerTypeId_Stream ||
		RefPtrType_length(type) != sizeof(AudioRingStream) ||
		type->alloc != alloc
	)
		retError(clean, Error_invalidParameter(6, 1, "AudioRingStream_create()::type does not match the ring or allocator"));

	if(!dataLength)
		retError(clean, Error_invalidParameter(2, 0, "AudioRingStream_create()::dataLength must be at least 1"));

	if(!chunkBytes)
		chunkBytes = (U32) (64 * KIBI);

	if(!ringBytes) {

		if(chunkBytes > U32_MAX / 4)
			retError(clean, Error_invalidParameter(
				3, 0, "AudioRingStream_create()::chunkBytes is too large for the default ring size"
			));

		ringBytes = chunkBytes * 4;
	}

	if(ringBytes < (U64) chunkBytes * 2)
		retError(clean, Error_invalidParameter(
			4, 0, "AudioRingStream_create()::ringBytes must be at least 2 * chunkBytes"
		));

	gotoIfError3(clean, Stream_create(
		AudioRingStream_read,
		NULL,        //write
		NULL,        //reserve
		AudioRingStream_close,
		dataLength,
		EStreamType_Memory,
		type,
		stream,
		e_rr
	));

	madeRef = true;

	AudioRingStream *ring = RefPtr_data(*stream, AudioRingStream);

	ring->decode = decode;
	ring->context = context;
	ring->alloc = alloc;
	ring->chunkBytes = chunkBytes;
	ring->ringBytes = ringBytes;

	gotoIfError3(clean, Buffer_createUninitializedBytes(ringBytes, alloc, &ring->ring, e_rr));

	gotoIfError3(clean, Thread_create(alloc, AudioRingStream_worker, ring, &ring->thread, e_rr));

clean:

	if(madeRef && !s_uccess)
		RefPtr_dec(stream);

	return s_uccess;
}
