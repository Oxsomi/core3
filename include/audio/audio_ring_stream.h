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

//audio/audio_ring_stream.h

#pragma once
#include "types/base/buffer_base.h"
#include "types/container/ref_ptr.h"
#include "types/container/stream.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Produces decoded bytes for the ring stream. Called on the ring stream's worker thread, never on a
// consumer thread, and always with at least one byte to produce.
//offset is the byte position in the stream's data space that out must start at; the callback may be
// asked for any offset (a consumer seek restarts production there), so it must be able to start cold.
//out has room for at most out.length bytes; *written is the number of bytes produced, 1..out.length
// normally. *written below out.length is fine mid-stream (production just runs smaller); 0 ends the
// data early, and reads needing bytes past the produced end fail. A *written
// above out.length is refused: the ring stores an invalid-state error and stops production.
//Returning false stops production with that error (an invalid-state error if it set none): every
// read that needs bytes past the produced end fails with it, until a consumer seek retries.
//The callback must return: consumer reads wait for production and have no timeout.
typedef Bool (*AudioRingStreamDecode)(
	void *context,
	U64 offset,
	Buffer out,
	U64 *written,
	const Allocator *alloc,
	Error *e_rr
);

//A StreamRef whose reads are served from a ring buffer that a worker thread keeps filled ahead of
// them: the reading or decoding of the real source happens on that worker, not on the thread that
// consumes the stream. Reads at the production frontier wait for the worker; a producer never
// outruns the ring.
//One consumer at a time: reads serialize against each other, and a read outside the produced window
// (a seek, forward or back, or a loop wrap) drops the window and restarts production from it.
//Ring state is guarded by a spin lock; the worker holds it only around bookkeeping, never across the
// decode call.

//type comes from AudioRingStream_makeType. *stream must be NULL on entry and is left NULL on failure.
//dataLength is the total decoded size; the stream's size is dataLength and reads beyond it fail.
//chunkBytes bounds one decode call (0 = 64 KiB); ringBytes is the ring capacity (0 = 4 chunks).
//ringBytes must be at least 2 * chunkBytes, and a chunk above U32_MAX / 4 needs an explicit ringBytes.
//A read may ask for more than the ring holds: it is served in ring-sized pieces as production advances.
//On success the worker thread is running; it is joined by the stream's release, which is also the
// only way it ends. The caller keeps owning context; it must outlive the stream.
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
);

RefPtrType AudioRingStream_makeType(const Allocator *alloc);

#ifdef __cplusplus
	}
#endif
