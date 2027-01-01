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

//audio/audio_stream.c

#include "audio/audio_stream.h"
#include "audio/audio_interface.h"
#include "audio/audio_device.h"
#include "formats/wav/wav_file.h"
#include "types/container/buffer.h"
#include "types/container/ref_ptr.h"
#include "types/container/stream.h"
#include "types/container/container_types.h"
#include "types/base/error.h"
#include "types/base/constants.h"
#include "types/base/mathi.h"
#include "types/base/mathf.h"

Bool AudioStreamRef_seekTime(AudioStreamRef *streamRef, Ns offset, Error *e_rr) {

	Bool s_uccess = true;

	if (!streamRef || streamRef->refPtrType->typeId != (TypeId)EAudioTypeId_AudioStream)
		retError(clean, Error_nullPointer(0, "AudioStreamRef_seekTime()::stream is required"));

	AudioStream *stream = AudioStreamRef_ptr(streamRef);

	if(offset > stream->info.duration)
		retError(clean, Error_invalidParameter(1, 0, "AudioStreamRef_seekTime() duration offset out of bounds"));

	stream->timeOffset = offset;
	stream->seekPending = true;

	//A stream that isn't playing starts over, so a later play makes every pass again.

	if(!stream->isPlaying)
		stream->loops = 0;

	//The frame size isn't always a power of two (24 bit), so it rounds by division.

	U64 stride = EAudioStreamFormat_getSize(AudioStreamInfo_format(&stream->info));

	U64 streamOffset = offset / SECOND * stream->info.bytesPerSecond;
	streamOffset += (Ns) ((offset % SECOND) * (stream->info.bytesPerSecond / (F64) SECOND));
	streamOffset = (streamOffset + stride - 1) / stride * stride;

	//Rounding up can pass the end if the data doesn't end on a frame, and update subtracts this from the data length.

	stream->streamOffset = U64_min(streamOffset, AudioStreamInfo_dataLength(&stream->info));

clean:
	return s_uccess;
}

impl Bool AudioStream_playExt(AudioStream *stream, Error *e_rr);

Bool AudioStreamRef_play(AudioStreamRef *streamRef, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	Bool listed = false;
	ELockAcquire acq = ELockAcquire_Invalid;
	AudioDevice *dev = NULL;

	if (!streamRef || streamRef->refPtrType->typeId != (TypeId)EAudioTypeId_AudioStream)
		retError(clean, Error_nullPointer(0, "AudioStreamRef_play()::stream is required"));
		
	AudioStream *stream = AudioStreamRef_ptr(streamRef);

	dev = AudioDeviceRef_ptr(stream->device);
	acq = SpinLock_lock(&dev->pendingUpdateLock, SECOND);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "AudioStreamRef_play() couldn't acquire device lock in time"));

	if(stream->isPlaying)
		goto clean;

	//A stream is listed once, and only while it plays: if the backend can't start it, it's unlisted again.

	if(ListWeakRefPtr_findFirst(dev->streams, streamRef, 0, NULL) == U64_MAX) {
		gotoIfError3(clean, ListWeakRefPtr_pushBack(&dev->streams, streamRef, alloc, e_rr));
		listed = true;
	}

	gotoIfError3(clean, AudioStream_playExt(stream, e_rr));
	stream->isPlaying = true;

clean:

	if(listed && !s_uccess) {

		U64 id = ListWeakRefPtr_findFirst(dev->streams, streamRef, 0, NULL);

		if(id != U64_MAX)
			ListWeakRefPtr_erase(&dev->streams, id, NULL);
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&dev->pendingUpdateLock);

	return s_uccess;
}

impl Bool AudioStream_stopExt(AudioStream *stream, Error *e_rr);

Bool AudioStreamRef_stop(AudioStreamRef *streamRef, Error *e_rr) {

	Bool s_uccess = true;
	ELockAcquire acq = ELockAcquire_Invalid;
	AudioDevice *dev = NULL;

	if (!streamRef || streamRef->refPtrType->typeId != (TypeId)EAudioTypeId_AudioStream)
		retError(clean, Error_nullPointer(0, "AudioStreamRef_stop()::stream is required"));
		
	AudioStream *stream = AudioStreamRef_ptr(streamRef);

	dev = AudioDeviceRef_ptr(stream->device);
	acq = SpinLock_lock(&dev->pendingUpdateLock, SECOND);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "AudioStreamRef_stop() couldn't acquire device lock in time"));

	if(!stream->isPlaying)
		goto clean;

	//Unlisted only once the backend stopped it, so a failed stop leaves a stream that still updates.

	gotoIfError3(clean, AudioStream_stopExt(stream, e_rr));

	U64 id = ListWeakRefPtr_findFirst(dev->streams, streamRef, 0, NULL);

	if(id != U64_MAX)
		ListWeakRefPtr_erase(&dev->streams, id, NULL);

	stream->isPlaying = false;
	stream->loops = 0;

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&dev->pendingUpdateLock);

	return s_uccess;
}

impl extern U32 AudioStream_sizeExt;
impl Bool AudioStream_createExt(AudioStream *stream, const Allocator *alloc, Error *e_rr);
impl void AudioStream_freeExt(AudioStream *stream, const Allocator *alloc);

void AudioStream_free(void *streamGeneric, const Allocator *alloc) {

	AudioStream *stream = (AudioStream*) streamGeneric;

	if(!stream)
		return;

	//Unlisted before the backend objects go, so an update never sees a stream without them.
	//The lock is held through the backend release because update uses the same context.

	AudioStreamRef *streamRef = (AudioStreamRef*)stream - 1;

	AudioDevice *dev = AudioDeviceRef_ptr(stream->device);
	ELockAcquire acq = SpinLock_lock(&dev->pendingUpdateLock, U64_MAX);

	if (acq >= ELockAcquire_Success) {

		U64 id = ListWeakRefPtr_findFirst(dev->streams, streamRef, 0, NULL);

		if (id != U64_MAX)
			ListWeakRefPtr_erase(&dev->streams, id, NULL);
	}

	AudioStream_freeExt(stream, alloc);

	if (acq == ELockAcquire_Acquired)
		SpinLock_unlock(&dev->pendingUpdateLock);

	RefPtr_dec(&stream->info.stream);
	RefPtr_dec(&stream->device);
}

RefPtrType AudioStream_makeType(const Allocator *alloc) {
	return (RefPtrType) {
		.typeId = (TypeId) EAudioTypeId_AudioStream,
		.lengthAndAlignment = RefPtrType_pack(sizeof(AudioStream) + AudioStream_sizeExt, alignof(AudioStream)),
		.alloc = alloc,
		.free = AudioStream_free
	};
}

Bool AudioDeviceRef_createStream(
	AudioDeviceRef *device,
	AudioStreamInfo *info,
	Ns startOffset,
	const Allocator *alloc,
	const RefPtrType *type,
	AudioStreamRef **stream,
	Error *e_rr
) {

	Bool s_uccess = true;
	Bool madeRef = false;

	if (!device || device->refPtrType->typeId != (TypeId)EAudioTypeId_AudioDevice)
		retError(clean, Error_nullPointer(0, "AudioDeviceRef_createStream()::device is required"));

	if(!info)
		retError(clean, Error_nullPointer(1, "AudioDeviceRef_createStream()::info is required"));

	//Without IsLoop a stream plays once, so loops can only say 1. Looping wraps with a modulo of the data length.

	if(info->loops != 1 && !AudioStreamInfo_isLoop(info))
		retError(clean, Error_invalidParameter(
			1, 0, "AudioDeviceRef_createStream()::info.loops must be 1 without IsLoop"
		));

	if(!info->sampleRate || !info->bytesPerSecond)
		retError(clean, Error_invalidParameter(
			1, 0, "AudioDeviceRef_createStream()::info.sampleRate and bytesPerSecond are required"
		));

	EAudioStreamFormat format = AudioStreamInfo_format(info);

	if(format >= EAudioStreamFormat_Count)
		retError(clean, Error_outOfBounds(
			0, format, EAudioStreamFormat_Count, "AudioDeviceRef_createStream()::info->formatId is invalid"
		));
	
	U8 bytesPerBlock = EAudioStreamFormat_getSize(format);

	//The data is whole frames, so a trailing partial frame is never queued. A length under one frame is empty.

	U64 dataLength = AudioStreamInfo_dataLength(info);
	dataLength -= dataLength % bytesPerBlock;
	info->dataLengthLo32 = (U32) dataLength;
	info->dataLengthHi8 = (U8) (dataLength >> 32);

	if(!dataLength)
		retError(clean, Error_invalidParameter(1, 0, "AudioDeviceRef_createStream()::info.dataLength is required"));

	if((U64) info->sampleRate * bytesPerBlock != info->bytesPerSecond)
		retError(clean, Error_invalidParameter(
			1, 0, "AudioDeviceRef_createStream()::info.sampleRate is invalid"
		));

	if(!info->stream || info->stream->refPtrType->typeId != (TypeId) EContainerTypeId_Stream)
		retError(clean, Error_invalidParameter(1, 0, "AudioDeviceRef_createStream()::info.stream is required"));

	OxStream *underlyingStream = RefPtr_data(info->stream, OxStream);

	if(!underlyingStream->read)
		retError(clean, Error_invalidParameter(1, 0, "AudioDeviceRef_createStream()::info.stream must be readable"));

	if(info->dataStart > underlyingStream->size || dataLength > underlyingStream->size - info->dataStart)
		retError(clean, Error_outOfBounds(
			0, info->dataStart, underlyingStream->size,
			"AudioDeviceRef_createStream()::info dataStart + dataLength out of bounds"
		));

	if(info->streamLength && info->streamLength < 64 * KIBI)
		retError(clean, Error_invalidParameter(
			1, 0, "AudioDeviceRef_createStream()::info.streamLength is too small"
		));

	if(!info->streamLength)
		info->streamLength = info->bytesPerSecond;

	//The backend takes the buffer size as a signed int. A buffer holds whole frames, which aren't always a power of two.

	if(info->streamLength > (U32) I32_MAX)
		retError(clean, Error_invalidParameter(
			1, 0, "AudioDeviceRef_createStream()::info.streamLength is too large"
		));

	info->streamLength -= info->streamLength % bytesPerBlock;

	if(!info->pitch)
		info->pitch = 1;

	if(!F32_isValid(info->pitch) || info->pitch < 0)
		retError(clean, Error_invalidParameter(
			1, 0, "AudioDeviceRef_createStream() pitch must be finite and non-negative"
		));
		
	if (
		!type ||
		type->typeId != (TypeId)EAudioTypeId_AudioStream ||
		RefPtrType_length(type) != sizeof(AudioStream) + AudioStream_sizeExt ||
		type->free != AudioStream_free ||
		type->alloc != alloc
	)
		retError(clean, Error_invalidParameter(4, 0, "AudioDeviceRef_create()::type is invalid"));

	gotoIfError3(clean, RefPtr_create(type, stream, e_rr));
	madeRef = true;
	RefPtr_inc(device);

	*AudioStreamRef_ptr(*stream) = (AudioStream) {
		.device = device,
		.info = *info
	};

	*info = (AudioStreamInfo) { 0 };

	gotoIfError3(clean, AudioStreamRef_seekTime(*stream, startOffset, e_rr));
	gotoIfError3(clean, AudioStream_createExt(AudioStreamRef_ptr(*stream), alloc, e_rr));

clean:

	if(madeRef && !s_uccess)
		RefPtr_dec(stream);

	return s_uccess;
}

Bool AudioDeviceRef_createFromFile(
	AudioDeviceRef *device,
	StreamRef *inputStream,
	U64 inputStreamOffset,
	U16 loops,
	Ns startOffset,
	F32 pitch,
	Bool flattenSound,
	const Allocator *alloc,
	const RefPtrType *type,
	AudioStreamRef **outStream,
	Error *e_rr
) {

	Bool s_uccess = true;

	AudioStreamInfo streamInfo = (AudioStreamInfo) { 0 };
	U32 magic = 0;

	if(!F32_isValid(pitch) || pitch < 0)
		retError(clean, Error_invalidState(0, "AudioDeviceRef_createFromFile() invalid or negative pitch"));    //TODO:

	if (!inputStream || inputStream->refPtrType->typeId != (TypeId)EContainerTypeId_Stream)
		retError(clean, Error_nullPointer(0, "AudioDeviceRef_createFromFile()::inputStream is required"));

	OxStream *stream = RefPtr_data(inputStream, OxStream);

	if(!stream->read)
		retError(clean, Error_nullPointer(0, "AudioDeviceRef_createFromFile()::stream must be readable"));

	gotoIfError3(clean, stream->read(
		stream, inputStreamOffset, sizeof(magic), Buffer_createRef(&magic, sizeof(magic)), alloc, e_rr
	));

	//The stream keeps its own reference, so the caller's is never taken over, whatever the result.

	if(!RefPtr_inc(inputStream))
		retError(clean, Error_invalidState(0, "AudioDeviceRef_createFromFile()::inputStream can't be referenced"));

	streamInfo.stream = inputStream;
	streamInfo.pitch = !pitch ? 1 : pitch;
	streamInfo.loops = loops;
	streamInfo.flags4_format4 =
		(loops != 1 ? EAudioStreamInfoFlags_IsLoop : EAudioStreamInfoFlags_None) |
		(flattenSound ? EAudioStreamInfoFlags_FlattenSound : EAudioStreamInfoFlags_None);

	switch (magic) {

		case RIFFHeader_magic: {

			WAVFile file = (WAVFile) { 0 };
			gotoIfError3(clean, WAV_read(streamInfo.stream, inputStreamOffset, 0, alloc, &file, e_rr));

			U64 seconds = file.dataLength / file.fmt.bytesPerSecond;
			F64 nanos = (F64) (file.dataLength % file.fmt.bytesPerSecond) / ((F64) file.fmt.bytesPerSecond / SECOND);

			EAudioStreamFormat format;

			if(file.fmt.stride == 24)
				format = file.fmt.channels == 2 ? EAudioStreamFormat_Stereo24Ext : EAudioStreamFormat_Mono24Ext;

			else {

				if(file.fmt.stride == 32 && file.fmt.format == ERIFFAudioFormat_PCM)
					format = file.fmt.channels == 2 ? EAudioStreamFormat_Stereo32Ext : EAudioStreamFormat_Mono32Ext;

				else format = (AudioStreamFormat) EAudioStreamFormat_create(file.fmt.channels, file.fmt.stride >> 3);
			}

			streamInfo.flags4_format4 |= format << 4;

			streamInfo.duration = seconds * SECOND + (U64) nanos;
			streamInfo.sampleRate = file.fmt.frequency;
			streamInfo.dataStart = file.dataStart;
			streamInfo.dataLengthLo32 = file.dataLength;
			streamInfo.dataLengthHi8 = 0;                    //Standard WAV is 32-bit (for now)
			streamInfo.bytesPerSecond = file.fmt.bytesPerSecond;
			break;
		}

		//TODO: case OGGHeader_MAGIC:
		//TODO: case MP3Header_MAGIC:
		//TODO: case WMAHeader_MAGIC:
		//TODO: FLAC/M4A/AAC/AIFF?

		default:
			retError(clean, Error_invalidParameter(1, 0, "AudioDeviceRef_createFromFile() file format unsupported"));
	}

	gotoIfError3(clean, AudioDeviceRef_createStream(device, &streamInfo, startOffset, alloc, type, outStream, e_rr));

clean:
	if(!s_uccess)
		RefPtr_dec(&streamInfo.stream);

	return s_uccess;
}
