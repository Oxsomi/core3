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

//formats/decode/decode_wav.c

#include "formats/decode/decode_audio.h"
#include "formats/wav/wav_file.h"
#include "formats/wav/wav_headers.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/base/constants.h"
#include "types/container/stream.h"
#include "types/container/buffer.h"
#include "types/math/type_cast.h"

//One read through the scratch. A bigger request is served in chunks of this size, so the scratch stays small
// however large the caller asks.
static const U32 DECODE_WAV_CHUNK_FRAMES = 4096;

typedef struct WavDecode {
	WAVFile file;
	U64 framePos;        //Next frame to read
	U64 scratchFrames;    //Capacity of scratch in frames, 0 when unallocated
	Buffer scratch;
	U8 strideBytes;        //fmt.stride >> 3: 1, 2, 3, 4 or 8
	Bool isFloat;
} WavDecode;

static Bool WavDecode_supports(DecodeFormat format) {
	return format == EDecodeFormat_Wav;
}

static Bool WavDecode_open(
	StreamRef *stream,
	U64 off,
	U64 length,
	const Allocator *alloc,
	DecodeAudio *decoder,
	Error *e_rr
) {

	Bool s_uccess = true;

	WAVFile file = (WAVFile) { 0 };

	gotoIfError3(clean, WAV_read(stream, off, length, alloc, &file, e_rr));

	//WAV_read guarantees the rest: a positive frequency, 1 or 2 channels, a stride of 8, 16, 24, 32 or 64,
	// bytesPerBlock matching them and a dataLength that is a whole number of blocks.

	gotoIfError3(clean, alloc->alloc(alloc->ptr, sizeof(WavDecode), &decoder->backendData, e_rr));

	WavDecode *wav = (WavDecode*) decoder->backendData.ptrNonConst;

	*wav = (WavDecode) {
		.file = file,
		.scratch = Buffer_createNull(),
		.strideBytes = (U8) (file.fmt.stride >> 3),
		.isFloat = file.fmt.format == ERIFFAudioFormat_IEEE754
	};

	const U64 totalFrames = file.dataLength / file.fmt.bytesPerBlock;

	decoder->info = (DecodeAudioInfo) {
		.sampleRate = file.fmt.frequency,
		.channels = file.fmt.channels,
		.seekable = true,
		.duration = totalFrames * SECOND / file.fmt.frequency,
		.totalFrames = totalFrames
	};

clean:

	if(!s_uccess && decoder->backendData.ptr) {
		alloc->free(alloc->ptr, decoder->backendData);
		decoder->backendData = Buffer_createNull();
	}

	return s_uccess;
}

static Bool WavDecode_readFrames(DecodeAudio *decoder, U64 maxFrames, F32 *out, U64 *framesRead, Error *e_rr) {

	Bool s_uccess = true;

	WavDecode *wav = (WavDecode*) decoder->backendData.ptrNonConst;
	const Allocator *alloc = decoder->alloc;

	const U64 channels = decoder->info.channels;
	const U64 blockSize = channels * wav->strideBytes;
	const U64 remaining = decoder->info.totalFrames > wav->framePos ?
		decoder->info.totalFrames - wav->framePos : 0;
	const U64 frames = maxFrames < remaining ? maxFrames : remaining;

	*framesRead = 0;

	if(!frames)
		return true;    //The end is a result, not an error

	U64 chunkFrames = frames < DECODE_WAV_CHUNK_FRAMES ? frames : DECODE_WAV_CHUNK_FRAMES;

	if(chunkFrames > wav->scratchFrames) {

		if(wav->scratch.ptr)
			alloc->free(alloc->ptr, wav->scratch);

		wav->scratch = Buffer_createNull();
		wav->scratchFrames = 0;

		gotoIfError3(clean, alloc->alloc(alloc->ptr, chunkFrames * blockSize, &wav->scratch, e_rr));

		wav->scratchFrames = chunkFrames;
	}

	OxStream *stream = RefPtr_data(decoder->stream, OxStream);

	for(U64 done = 0; done < frames; ) {

		const U64 chunk = frames - done < wav->scratchFrames ? frames - done : wav->scratchFrames;
		const U64 byteLength = chunk * blockSize;

		gotoIfError3(clean, Stream_read(
			stream, wav->file.dataStart + (wav->framePos + done) * blockSize,
			byteLength, Buffer_createRef(wav->scratch.ptrNonConst, byteLength), alloc, e_rr
		));

		const U64 samples = chunk * channels;

		for(U64 s = 0; s < samples; ++s)
			out[done * channels + s] = F32_fromU32Bits((U32)
				WAVFile_cvt(wav->scratch.ptr, wav->strideBytes, 4, s, !wav->isFloat, false)
			);

		done += chunk;
	}

	wav->framePos += frames;
	*framesRead = frames;

clean:
	return s_uccess;
}

static Bool WavDecode_seekFrame(DecodeAudio *decoder, U64 frame, Error *e_rr) {

	Bool s_uccess = true;

	if(!decoder->backendData.ptr)
		retError(clean, Error_invalidState(0, "WavDecode_seekFrame()::decoder has no open state"));

	WavDecode *wav = (WavDecode*) decoder->backendData.ptrNonConst;

	wav->framePos = frame;

clean:
	return s_uccess;
}

static void WavDecode_close(DecodeAudio *decoder) {

	if(!decoder->backendData.ptr)
		return;

	WavDecode *wav = (WavDecode*) decoder->backendData.ptrNonConst;

	if(wav->scratch.ptr) {
		decoder->alloc->free(decoder->alloc->ptr, wav->scratch);
		wav->scratch = Buffer_createNull();
		wav->scratchFrames = 0;
	}
}

const DecodeAudioBackend DecodeWav_backend = {
	.interfaceVersion = DECODE_AUDIO_INTERFACE_VERSION,
	.kind = EDecodeBackendKind_Own,
	.name = "wav",
	.supports = WavDecode_supports,
	.open = WavDecode_open,
	.readFrames = WavDecode_readFrames,
	.seekFrame = WavDecode_seekFrame,
	.close = WavDecode_close
};
