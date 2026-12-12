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

//formats/decode/decode_format.h

#pragma once
#include "types/base/types.h"
#include "types/container/ref_ptr.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

typedef RefPtr StreamRef;

//Media formats the decode layer knows. The value may be stored in records and logs, so append only.
typedef enum EDecodeFormat {
	EDecodeFormat_Unknown,
	EDecodeFormat_Wav,
	EDecodeFormat_Mp3,
	EDecodeFormat_Flac,
	EDecodeFormat_Png,
	EDecodeFormat_Jpeg,
	EDecodeFormat_Mp4,            //ISOBMFF: identified by the ftyp box at offset 4
	EDecodeFormat_Matroska,       //EBML; WebM shares the id, its DocType is read by the demuxer
	EDecodeFormat_Count
} EDecodeFormat;

typedef U8 DecodeFormat;

extern const C8 *EDecodeFormat_name[EDecodeFormat_Count];

//Who implements a decode. Formats we own use our own code first, on every platform, so output and behaviour
// are the same everywhere and the OS decoder is only a fallback. Formats we do not own prefer the OS decoder,
// then hardware video decode, then an extension.
typedef enum EDecodeBackendKind {
	EDecodeBackendKind_Own,
	EDecodeBackendKind_Os,
	EDecodeBackendKind_Extension,
	EDecodeBackendKind_Count
} EDecodeBackendKind;

typedef U8 DecodeBackendKind;

//True for the formats with decoders of our own; see EDecodeBackendKind.
Bool DecodeFormat_isOwned(DecodeFormat format);

//The backend kinds tried for a format, most preferred first. Writes at most EDecodeBackendKind_Count entries
// and returns how many it wrote. An Unknown format has no order and gets 0.
U8 DecodeFormat_backendOrder(DecodeFormat format, EDecodeBackendKind *order);

//Identifies a format from its leading bytes. A definite answer on every known format needs
// DecodeFormat_probeWindow() bytes, plus the whole size of a leading ID3v2 tag when one is present;
//a shorter window answers where the magic already fits and returns EDecodeFormat_Unknown where it does not.
//An ID3v2 tag is skipped: the answer comes from what follows it, which is what separates tagged MP3 from
// tagged FLAC. Identification only, not validation; opening a decoder still validates the whole header.
DecodeFormat DecodeFormat_probe(const void *bytes, U64 length);

//Bytes DecodeFormat_probe needs besides a possible ID3v2 tag: enough for every fixed magic.
U64 DecodeFormat_probeWindow();

//Reads the probe window (plus what it has to skip past an ID3v2 tag) from stream[off, off+length), where
// length 0 means the rest of the stream, and identifies it. Unknown is a result, not a failure:
//e_rr only reports stream read errors. It reads the window, at most DecodeFormat_probeWindow() + 4 bytes,
// and up to 4 more for the bytes behind a leading ID3v2 tag the window does not reach past:
//DecodeFormat_probeWindow() + 8 bytes in all.
Bool DecodeFormat_probeStream(StreamRef *stream, U64 off, U64 length, const Allocator *alloc,
	DecodeFormat *out, Error *e_rr);

#ifdef __cplusplus
	}
#endif
