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

//formats/tags/tags_internal.h

#pragma once
#include "formats/tags/tags.h"
#include "types/base/endianness.h"
#include "types/base/c8.h"
#include "types/base/error.h"
#include "types/base/string_base.h"
#include "types/base/string_read_helper.h"
#include "types/container/buffer.h"
#include "types/container/stream.h"

//A block or frame claiming more than this is refused; 16 MiB is the FLAC block maximum and well past any
// real cover art, so a bigger number is a corrupt or hostile file either way.
static const U64 TAGS_MAX_BLOCK = 16 * 1024 * 1024;

//The reader's limit on an ID3v2 tag body; the size field is synchsafe 28-bit (256 MiB format ceiling),
// this reader stops at 32 MiB, past any real tag. A tag past it fails the read.
static const U64 ID3V2_MAX_TAG = 32 * 1024 * 1024;

//An ID3 text encoding byte, as carried by every text frame and by the text parts of COMM and APIC.
enum Id3TextEncoding {
	Id3TextEncoding_Latin1 = 0,
	Id3TextEncoding_Utf16Bom = 1,
	Id3TextEncoding_Utf16Be = 2,
	Id3TextEncoding_Utf8 = 3,
	Id3TextEncoding_Count
};

//Which fields a reader has set, one bit each: an empty or zero value still counts as the first of its kind
enum TagField {
	TagField_Title = 1ULL << 0,
	TagField_Artist = 1ULL << 1,
	TagField_AlbumArtist = 1ULL << 2,
	TagField_Album = 1ULL << 3,
	TagField_Genre = 1ULL << 4,
	TagField_Composer = 1ULL << 5,
	TagField_Comment = 1ULL << 6,
	TagField_Year = 1ULL << 7,
	TagField_TrackNumber = 1ULL << 8,
	TagField_TrackTotal = 1ULL << 9,
	TagField_DiscNumber = 1ULL << 10,
	TagField_DiscTotal = 1ULL << 11
};

//A NUL-terminated copy of bytes recorded in the ledger. NULL on failure.
C8 *Tags_dupTracked(Tags *tags, const U8 *bytes, U64 length, const Allocator *alloc, Error *e_rr);

//Whether bytes[0, length) is text by one rule: valid UTF-8 without control characters;
// a NUL byte refuses too.
Bool Tags_textIsValidUtf8(const U8 *bytes, U64 length);

//Decodes an ID3 text field to a NUL-terminated UTF-8 string recorded in the ledger; a multi-value field
// yields its first value. A refused text sets *invalidOut with e_rr clear; only an allocation failure sets e_rr.
C8 *Tags_decodeText(
	Tags *tags,
	U8 encoding,
	const U8 *bytes,
	U64 length,
	const Allocator *alloc,
	Bool *invalidOut,
	Error *e_rr
);

//Parses "12", "12/14" and "12 of 14" into number and total; a missing part stays 0.
void Tags_parseNumbered(const C8 *text, U16 *number, U16 *total);

//Parses a year out of text: the first run of four or more decimal digits, its first four digits.
// "Jun 14 1977" gives 1977; a run below four digits is not a year. 0 when absent.
U16 Tags_parseYear(const C8 *text);

//Case-insensitive ASCII compare of a key slice against a NUL-terminated name, for Vorbis comment keys.
Bool Tags_keyEquals(const U8 *key, U64 length, const C8 *name);

//ID3 synchsafe: four bytes, seven bits each, four shifts. The spec requires the top bit of every byte
// to be zero; a set top bit makes the integer malformed, which callers refuse rather than mask.
static inline Bool Tags_readSynchsafe(const U8 *b, U32 *out, Error *e_rr) {

	Bool s_uccess = true;

	if((b[0] | b[1] | b[2] | b[3]) & 0x80)
		retError(clean, Error_invalidParameter(0, 0, "Id3v2 synchsafe integer has a top bit set"));

	*out = ((U32) b[0] << 21) | ((U32) b[1] << 14) | ((U32) b[2] << 7) | (U32) b[3];
	return s_uccess;

clean:
	return false;
}

//ID3 unsynchronisation in place: 0xFF 0x00 collapses to 0xFF. Scans for 0xFF with memchr and copies the
// runs between them, so the work is per-run, not per-byte. Returns the new length.
U64 Tags_unsync(U8 *bytes, U64 length);

//Reads an ID3v2.3/2.4 tag at off of stream[off, regionEnd): no tag is a success with *present false,
// a broken tag fails. *tagEnd receives the offset just past the tag, 0 when none is present.
Bool Id3v2_read(
	StreamRef *stream,
	U64 off,
	U64 regionEnd,
	const Allocator *alloc,
	Tags *out,
	Bool *present,
	U64 *tagEnd,
	Error *e_rr
);

//Reads the ID3v1 tag at the end of the region, filling only the fields out has left unset. A region under
// 128 bytes has no ID3v1 trailer; otherwise no tag is a success with *present false.
Bool Id3v1_read(StreamRef *stream, U64 off, U64 regionEnd, const Allocator *alloc, Tags *out, Bool *present, Error *e_rr);

//Allocates length bytes and records the Buffer in tags->allocations, so Tags_clear frees it with its exact
// length. out may be NULL when the caller only wants the recording (it still fails if the alloc fails).
Bool Tags_recordAlloc(Tags *tags, const Allocator *alloc, U64 length, Buffer *out, Error *e_rr);

//Grows the pictures array to hold one more entry and returns the new (zeroed) slot. NULL on failure.
TagPicture *Tags_addPicture(Tags *tags, const Allocator *alloc, Error *e_rr);
