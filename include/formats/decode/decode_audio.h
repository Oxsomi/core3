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

//formats/decode/decode_audio.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"
#include "types/container/ref_ptr.h"
#include "formats/decode/decode_format.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

typedef RefPtr StreamRef;

//Bump when the shape or a contract of DecodeAudioBackend changes.
//A backend built against another version is refused by DecodeAudio_findBackend.
#define DECODE_AUDIO_INTERFACE_VERSION 1

//Every audio backend produces interleaved F32, one block of channels floats per frame, normalized to
// [-1, 1]. Float is the common output so one consumer path serves every backend, and it is what core3 audio
// takes (Mono32fExt/Stereo32fExt). PCM sources scale as in WAVFile_cvt, so full scale is exactly +-1.
//Decoders report their channel count and do not downmix; downmixing to what the audio device takes happens
// at the audio boundary. The per-sample conversion keeps the base WAV reader's per-sample WAVFile_cvt
// shape and carries no SIMD path of its own.

typedef struct DecodeAudioInfo {
	U32 sampleRate;
	U16 channels;
	Bool seekable;
	Ns duration;        //0 when unknown
	U64 totalFrames;    //Frames per channel; U64_MAX when unknown
} DecodeAudioInfo;

typedef struct DecodeAudio DecodeAudio;

//A decode backend: a small const table of function pointers, C ABI across the whole suite.
//Instances keep their state in DecodeAudio.backendData, allocated with the allocator handed to open.
//decoder->backend is already set when open is called.
typedef struct DecodeAudioBackend {
	U8 interfaceVersion;        //DECODE_AUDIO_INTERFACE_VERSION
	DecodeBackendKind kind;
	const C8 *name;             //For error messages and reporting

	Bool (*supports)(DecodeFormat format);        //Capability query

	//Opens stream[off, off+length) (length 0 = to the end) and fills decoder->info and decoder->backendData.
	//decoder->stream already holds the decoder's own reference when this is called.
	//On failure it frees everything it allocated and leaves backendData null.
	Bool (*open)(StreamRef *stream, U64 off, U64 length,
		const Allocator *alloc, DecodeAudio *decoder, Error *e_rr);

	//Reads up to maxFrames frames at the read position into out (maxFrames * channels floats) and reports
	// how many it read to *framesRead; 0 is the end. Consecutive calls continue where the last one stopped.
	Bool (*readFrames)(DecodeAudio *decoder, U64 maxFrames, F32 *out, U64 *framesRead, Error *e_rr);

	//Optional: moves the read position to frame. NULL when the backend cannot seek.
	//A position past the end is allowed; the next read reports the end.
	Bool (*seekFrame)(DecodeAudio *decoder, U64 frame, Error *e_rr);

	//Releases what backendData itself owns; DecodeAudio_close frees the backendData Buffer proper.
	void (*close)(DecodeAudio *decoder);
} DecodeAudioBackend;

//A decoder instance, owned by the caller and driven from one thread at a time.
typedef struct DecodeAudio {
	const DecodeAudioBackend *backend;
	DecodeAudioInfo info;
	DecodeFormat format;
	StreamRef *stream;        //The decoder's own reference
	const Allocator *alloc;
	Buffer backendData;        //Allocated by backend->open; freed by DecodeAudio_close
	Buffer storage;            //The DecodeAudio allocation itself, kept so close can free it
} DecodeAudio;

//The built-in backends, a const table. Extension backends join through the core3 registry in a later step.
//Either output may be NULL if unwanted.
void DecodeAudio_builtinBackends(const DecodeAudioBackend ***backends, U64 *count);

//The backend DecodeAudio_open would pick for a format, applying the preference order of
// DecodeFormat_backendOrder: the first backend whose kind comes first in that order, whose interfaceVersion
// matches and whose supports() passes. NULL when nothing registered can decode it.
const DecodeAudioBackend *DecodeAudio_findBackend(DecodeFormat format);

//Opens stream[off, off+length) (length 0 = to the end) as format; EDecodeFormat_Unknown probes it first.
//The decoder takes a reference of its own, so the caller releases its reference either way.
Bool DecodeAudio_open(
	DecodeFormat format,
	StreamRef *stream,
	U64 off,
	U64 length,
	const Allocator *alloc,
	DecodeAudio **out,
	Error *e_rr
);

//Frees the decoder and sets *decoder to NULL; NULL-safe.
void DecodeAudio_close(DecodeAudio **decoder);

//Reads up to maxFrames frames at the read position into out and reports how many it read to *framesRead;
//0 is the end, not a failure. out must hold maxFrames * channels floats (one block of channels per frame):
//the caller capacity is not passed and not checked, and backends write framesRead * channels floats into it
// unchecked. Consecutive calls continue where the last one stopped.
//On failure the contents of out are unspecified.
Bool DecodeAudio_readFrames(DecodeAudio *decoder, U64 maxFrames, F32 *out, U64 *framesRead, Error *e_rr);

//Moves the read position to frame. A position past the end is accepted; the next read then reports the end
// (0 frames). Fails when the backend cannot seek.
Bool DecodeAudio_seekFrame(DecodeAudio *decoder, U64 frame, Error *e_rr);

#ifdef __cplusplus
	}
#endif
