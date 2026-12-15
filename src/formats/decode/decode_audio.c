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

//formats/decode/decode_audio.c

#include "formats/decode/decode_audio.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/container/stream.h"
#include "types/container/ref_ptr.h"

//The WAV backend lives in decode_wav.c. Extension backends join this table through the core3 registry in a
// later step; until then every backend is a compile-time constant and the layer needs no locking.
extern const DecodeAudioBackend DecodeWav_backend;

//Not `*const` on the array itself: DecodeAudio_builtinBackends hands out a `const DecodeAudioBackend **`
// and the extra qualifier on the elements would not survive the assignment.
static const DecodeAudioBackend *builtinBackends[] = {
	&DecodeWav_backend
};

#define DECODE_AUDIO_BUILTIN_COUNT (sizeof(builtinBackends) / sizeof(builtinBackends[0]))

void DecodeAudio_builtinBackends(const DecodeAudioBackend ***backends, U64 *count) {

	if(backends)
		*backends = builtinBackends;

	if(count)
		*count = DECODE_AUDIO_BUILTIN_COUNT;
}

const DecodeAudioBackend *DecodeAudio_findBackend(DecodeFormat format) {

	if (format == EDecodeFormat_Unknown || format >= EDecodeFormat_Count)
		return NULL;

	EDecodeBackendKind order[EDecodeBackendKind_Count];
	const U8 orderLength = DecodeFormat_backendOrder(format, order);

	for (U8 i = 0; i < orderLength; ++i) {

		for (U64 j = 0; j < DECODE_AUDIO_BUILTIN_COUNT; ++j) {

			const DecodeAudioBackend *backend = builtinBackends[j];

			if (
				backend->interfaceVersion == DECODE_AUDIO_INTERFACE_VERSION && backend->kind == order[i] &&
				backend->supports && backend->supports(format)
			)
				return backend;
		}
	}

	return NULL;
}

Bool DecodeAudio_open(
	DecodeFormat format,
	StreamRef *stream,
	U64 off,
	U64 length,
	const Allocator *alloc,
	DecodeAudio **out,
	Error *e_rr
) {

	Bool s_uccess = true;

	DecodeAudio *decoder = NULL;
	Buffer storage = Buffer_createNull();

	if(!out)
		retError(clean, Error_nullPointer(5, "DecodeAudio_open()::out is required"));

	if(!stream)
		retError(clean, Error_nullPointer(1, "DecodeAudio_open()::stream is required"));

	if (!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(4, "DecodeAudio_open()::alloc is required"));

	if(format >= EDecodeFormat_Count)
		retError(clean, Error_invalidEnum(
			0, (U64) format, EDecodeFormat_Count, "DecodeAudio_open()::format is not an EDecodeFormat"
		));

	if (format == EDecodeFormat_Unknown) {

		gotoIfError3(clean, DecodeFormat_probeStream(stream, off, length, alloc, &format, e_rr));

		if (format == EDecodeFormat_Unknown)
			retError(clean, Error_invalidParameter(1, 0, "DecodeAudio_open()::stream is not a recognized format"));
	}

	const DecodeAudioBackend *backend = DecodeAudio_findBackend(format);

	if(!backend)
		retError(clean, Error_invalidState(0, "DecodeAudio_open()::no backend is registered for this format"));

	gotoIfError3(clean, alloc->alloc(alloc->ptr, sizeof(DecodeAudio), &storage, e_rr));

	decoder = (DecodeAudio*) storage.ptrNonConst;

	*decoder = (DecodeAudio) {
		.backend = backend,
		.format = format,
		.alloc = alloc,
		.backendData = Buffer_createNull(),
		.storage = storage
	};

	if(!RefPtr_inc(stream))
		retError(clean, Error_invalidState(1, "DecodeAudio_open()::stream can't be referenced"));

	decoder->stream = stream;    //Owned from here on; the clean path below drops it again

	gotoIfError3(clean, backend->open(stream, off, length, alloc, decoder, e_rr));

	*out = decoder;
	decoder = NULL;

clean:

	if(!s_uccess) {

		if (decoder && decoder->stream)
			RefPtr_dec(&decoder->stream);

		if(storage.ptr)
			alloc->free(alloc->ptr, storage);
	}

	return s_uccess;
}

void DecodeAudio_close(DecodeAudio **decoder) {

	if (!decoder || !*decoder)
		return;

	DecodeAudio *d = *decoder;
	*decoder = NULL;

	if (d->backend && d->backend->close)
		d->backend->close(d);

	if(d->backendData.ptr)
		d->alloc->free(d->alloc->ptr, d->backendData);

	if(d->stream)
		RefPtr_dec(&d->stream);

	if(d->storage.ptr)
		d->alloc->free(d->alloc->ptr, d->storage);
}

Bool DecodeAudio_readFrames(DecodeAudio *decoder, U64 maxFrames, F32 *out, U64 *framesRead, Error *e_rr) {

	Bool s_uccess = true;

	if (!decoder || !decoder->backend || !decoder->backend->readFrames)
		retError(clean, Error_nullPointer(0, "DecodeAudio_readFrames()::decoder is required"));

	if (!out || !framesRead)
		retError(clean, Error_nullPointer(2, "DecodeAudio_readFrames()::out and framesRead are required"));

	gotoIfError3(clean, decoder->backend->readFrames(decoder, maxFrames, out, framesRead, e_rr));

clean:
	return s_uccess;
}

Bool DecodeAudio_seekFrame(DecodeAudio *decoder, U64 frame, Error *e_rr) {

	Bool s_uccess = true;

	if (!decoder || !decoder->backend)
		retError(clean, Error_nullPointer(0, "DecodeAudio_seekFrame()::decoder is required"));

	if(!decoder->backend->seekFrame)
		retError(clean, Error_unimplemented(0, "DecodeAudio_seekFrame()::this backend cannot seek"));

	gotoIfError3(clean, decoder->backend->seekFrame(decoder, frame, e_rr));

clean:
	return s_uccess;
}
