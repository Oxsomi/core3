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

//formats/decode/decode_format.c

#include "formats/decode/decode_format.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/container/stream.h"
#include "types/container/buffer.h"
#include "types/container/container_types.h"

const C8 *EDecodeFormat_name[EDecodeFormat_Count] = {
	"Unknown",
	"Wav",
	"Mp3",
	"Flac",
	"Png",
	"Jpeg",
	"Mp4",
	"Matroska"
};

//Every fixed magic fits in 12 bytes. An ID3v2 prefix needs its own size on top of this, see DecodeFormat_probe.
enum { DECODE_FORMAT_PROBE_WINDOW = 12 };

Bool DecodeFormat_isOwned(DecodeFormat format) {

	switch(format) {

		case EDecodeFormat_Wav:
		case EDecodeFormat_Mp3:
		case EDecodeFormat_Flac:
		case EDecodeFormat_Png:
		case EDecodeFormat_Jpeg:
			return true;

		default:
			return false;
	}
}

U8 DecodeFormat_backendOrder(DecodeFormat format, EDecodeBackendKind *order) {

	if(!order)
		return 0;

	if(DecodeFormat_isOwned(format)) {
		order[0] = EDecodeBackendKind_Own;
		order[1] = EDecodeBackendKind_Os;
		order[2] = EDecodeBackendKind_Extension;
		return 3;
	}

	if(format == EDecodeFormat_Unknown || format >= EDecodeFormat_Count)
		return 0;

	order[0] = EDecodeBackendKind_Os;
	order[1] = EDecodeBackendKind_Extension;
	return 2;
}

static Bool hasMagic(const U8 *bytes, U64 length, U64 off, const U8 *magic, U64 magicLength) {

	return off <= length && length - off >= magicLength && Buffer_eq(
		Buffer_createRefConst(bytes + off, magicLength), Buffer_createRefConst(magic, magicLength)
	);
}

//A leading ID3v2 tag: returns its total size (header plus payload), or 0 when these bytes are not a
// well-formed ID3v2 header. Every version from 2 to 4 carries the same 10-byte header: "ID3", version,
// revision, flags and a 4-byte synchsafe size; only the frame headers inside differ, which this does
// not read. Of the flags only v2.4's footer bit matters for the size: a footer of 10 bytes sits after
// the payload, so the audio starts behind it.
static U64 id3v2TagSize(const U8 *bytes, U64 length) {

	if(length < 8 || bytes[0] != 'I' || bytes[1] != 'D' || bytes[2] != '3')
		return 0;

	const U8 version = bytes[3];

	if(version < 2 || version > 4)
		return 0;

	if(length < 10)
		return 0;

	for(U8 i = 6; i < 10; ++i)
		if(bytes[i] & 0x80)
			return 0;

	const U64 tagSize = 10 + ((((U64) bytes[6] & 0x7F) << 21) | (((U64) bytes[7] & 0x7F) << 14) |
		(((U64) bytes[8] & 0x7F) << 7) | (U64) (bytes[9] & 0x7F));

	return version == 4 && (bytes[5] & 0x10) ? tagSize + 10 : tagSize;
}

//An MPEG audio frame start: 11 set sync bits, then a version, layer, bitrate and sample rate index a real
// stream uses. Reserved and invalid combinations are refused so random data rarely reads as MP3.
static Bool isMp3FrameSync(const U8 *bytes, U64 length) {

	if(length < 4 || bytes[0] != 0xFF || (bytes[1] & 0xE0) != 0xE0)
		return false;

	//Bits 4-3 are the MPEG version: 00 is MPEG 2.5, 01 is reserved, 10 is MPEG 2 and 11 is MPEG 1.
	//Layer III is encoded as 01.

	if(((bytes[1] >> 3) & 3) == 1 || ((bytes[1] >> 1) & 3) != 1)
		return false;

	const U8 bitrateIndex = bytes[2] >> 4;

	//The probe excludes free-format frames and the reserved index.

	if(bitrateIndex == 0 || bitrateIndex == 15)
		return false;

	if(((bytes[2] >> 2) & 3) == 3)    //Reserved sample rate index
		return false;

	return true;
}

DecodeFormat DecodeFormat_probe(const void *bytes, U64 length) {

	if(!bytes || length < 3)
		return EDecodeFormat_Unknown;

	const U8 *b = (const U8*) bytes;

	if(b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF)
		return EDecodeFormat_Jpeg;

	if(length < 4)
		return EDecodeFormat_Unknown;

	static const U8 pngMagic[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };

	if(hasMagic(b, length, 0, pngMagic, sizeof(pngMagic)))
		return EDecodeFormat_Png;

	if(hasMagic(b, length, 0, (const U8*) "fLaC", 4))
		return EDecodeFormat_Flac;

	if(hasMagic(b, length, 4, (const U8*) "ftyp", 4))
		return EDecodeFormat_Mp4;

	if(b[0] == 0x1A && b[1] == 0x45 && b[2] == 0xDF && b[3] == 0xA3)
		return EDecodeFormat_Matroska;

	if(hasMagic(b, length, 0, (const U8*) "RIFF", 4) && hasMagic(b, length, 8, (const U8*) "WAVE", 4))
		return EDecodeFormat_Wav;

	const U64 tagSize = id3v2TagSize(b, length);

	if(tagSize) {

		//What follows the tag decides, and the window may not reach that far.

		if(length < tagSize + 4)
			return EDecodeFormat_Unknown;

		if(hasMagic(b, length, tagSize, (const U8*) "fLaC", 4))
			return EDecodeFormat_Flac;

		return isMp3FrameSync(b + tagSize, length - tagSize) ? EDecodeFormat_Mp3 : EDecodeFormat_Unknown;
	}

	if(isMp3FrameSync(b, length))
		return EDecodeFormat_Mp3;

	return EDecodeFormat_Unknown;
}

U64 DecodeFormat_probeWindow() {
	return DECODE_FORMAT_PROBE_WINDOW;
}

Bool DecodeFormat_probeStream(
	StreamRef *stream,
	U64 off,
	U64 length,
	const Allocator *alloc,
	DecodeFormat *out,
	Error *e_rr
) {

	Bool s_uccess = true;

	DecodeFormat format = EDecodeFormat_Unknown;
	U8 window[DECODE_FORMAT_PROBE_WINDOW + 4];    //The window plus the magic that can follow an ID3v2 tag

	if (
		!stream || !stream->refPtrType || stream->refPtrType->typeId != (TypeId) EContainerTypeId_Stream ||
		RefPtrType_length(stream->refPtrType) < sizeof(OxStream)
	)
		retError(clean, Error_nullPointer(0, "DecodeFormat_probeStream()::stream is required"));

	if(!out)
		retError(clean, Error_nullPointer(4, "DecodeFormat_probeStream()::out is required"));

	if(!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(3, "DecodeFormat_probeStream()::alloc is required"));

	OxStream *os = RefPtr_data(stream, OxStream);

	if(!os->read)
		retError(clean, Error_invalidState(0, "DecodeFormat_probeStream()::stream must be readable"));

	//The region is [off, off+length), length 0 the rest of the stream, clamped to the stream.

	U64 regionEnd = !length ? os->size : off + length;

	if(length && regionEnd < off)    //addition overflow
		regionEnd = os->size;

	if(regionEnd > os->size)
		regionEnd = os->size;

	if(off >= regionEnd)
		goto clean;    //Empty region: Unknown is the answer

	U64 windowLength = regionEnd - off;

	if(windowLength > sizeof(window))
		windowLength = sizeof(window);

	gotoIfError3(clean, Stream_read(
		os, off, windowLength, Buffer_createRef(window, windowLength), alloc, e_rr
	));

	const U64 tagSize = id3v2TagSize(window, windowLength);

	//An ID3v2 tag the window does not reach past: read the four bytes that decide MP3 or FLAC.

	if(tagSize && windowLength < tagSize + 4 && tagSize + 4 <= regionEnd - off) {

		U8 tail[4];
		gotoIfError3(clean, Stream_read(os, off + tagSize, 4, Buffer_createRef(tail, 4), alloc, e_rr));

		if(Buffer_eq(Buffer_createRef(tail, 4), Buffer_createRefConst("fLaC", 4)))
			format = EDecodeFormat_Flac;
		else if(isMp3FrameSync(tail, 4))
			format = EDecodeFormat_Mp3;
	}

	else format = DecodeFormat_probe(window, windowLength);

clean:

	if(out && s_uccess)
		*out = format;

	return s_uccess;
}
