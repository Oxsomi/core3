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

//formats/tags/tags.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"
#include "formats/decode/decode_format.h"        //StreamRef comes from here

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

//The sub ids that tell the reader refusals apart; a refusal names itself through genericError and the
// sub id, so callers and tests never match on errorStr.
typedef enum ETagsRefusal {
	ETagsRefusal_FlacRegionTooSmall = 1     //A FLAC region below the four byte magic
} ETagsRefusal;

//A tag carries at most this many pictures; a file past the cap keeps the first 64 and the walk goes on.
//ID3 has 21 picture types and FLAC files carry a few, so 64 is past any real cover set.
#define TAGS_MAX_PICTURES 64

//Reader caps, restated in docs/formats.md: 16 MiB per ID3v2 frame or FLAC block, 32 MiB per ID3v2 tag,
// and TAGS_MAX_PICTURES pictures per tag. Past a cap: a frame over 16 MiB inside a walkable tag is
// skipped like a refused frame and the walk continues; a tag over 32 MiB fails the read; a tag carrying
// more pictures than the cap keeps the first TAGS_MAX_PICTURES and the walk continues. A FLAC block
// length is 24 bits wide, so it cannot pass the block cap; the check stays so the cap is one rule for
// both formats.

//Picture types, the ID3 APIC numbering; FLAC PICTURE blocks use the same table.
typedef enum ETagPictureType {
	ETagPictureType_Other = 0,
	ETagPictureType_FileIcon = 1,
	ETagPictureType_OtherFileIcon = 2,
	ETagPictureType_CoverFront = 3,
	ETagPictureType_CoverBack = 4,
	ETagPictureType_Leaflet = 5,
	ETagPictureType_Media = 6,
	ETagPictureType_LeadArtist = 7,
	ETagPictureType_ArtistOrBand = 8,
	ETagPictureType_Conductor = 9,
	ETagPictureType_GroupOrBand = 10,
	ETagPictureType_Composer = 11,
	ETagPictureType_Lyricist = 12,
	ETagPictureType_RecordingLocation = 13,
	ETagPictureType_DuringRecording = 14,
	ETagPictureType_DuringPerformance = 15,
	ETagPictureType_ScreenCapture = 16,
	ETagPictureType_Fish = 17,
	ETagPictureType_Illustration = 18,
	ETagPictureType_BandLogo = 19,
	ETagPictureType_PublisherLogo = 20,
	ETagPictureType_Count
} ETagPictureType;

typedef U8 TagPictureType;

//An embedded picture: the encoded image bytes plus what the tag says about them.
typedef struct TagPicture {
	TagPictureType type;
	const C8 *mime;            //UTF-8, e.g. "image/jpeg"; "image/png" is the only other common one
	const C8 *description;     //UTF-8, "" when the tag carried none
	U32 width, height;         //0 when the source block does not carry them (ID3 APIC does not)
	U32 colorDepth, colorsUsed;
	Buffer data;               //The encoded image bytes, allocated with the reader's allocator
} TagPicture;

//The tag fields a music library runs on. Every string is UTF-8 and NUL-terminated, NULL when unset.
//Numbers are 0 when unset; "12/14" splits into number 12 and total 14, a bare "12" leaves the total 0.
//Keys beyond these fields (the less common Vorbis comments, ID3 TXXX pairs) are not carried; a later change
// can widen this struct when it needs them.
//Within one read the first frame or comment entry for a field wins, and an empty value counts: fieldsSet
// records which fields were set, so a later duplicate frame never decodes over it.
//The two Buffers and the counts below are the readers' bookkeeping: allocations holds every allocation the
// readers made (as the exact Buffers alloc returned) and pictureStorage holds the pictures array, so
// Tags_clear can hand each allocation back with its own length. Nothing outside the readers touches them.
typedef struct Tags {
	const C8 *title, *artist, *albumArtist, *album, *genre, *composer, *comment;
	U16 year;
	U16 trackNumber, trackTotal, discNumber, discTotal;
	U64 fieldsSet;             //Readers only: which fields above an earlier frame or entry set
	TagPicture *pictures;        //Alias into pictureStorage
	U64 pictureCount;
	Buffer pictureStorage;
	U64 pictureCapacity;        //Slots in pictureStorage
	Buffer allocations;        //A list of Buffers, the ledger
	U64 allocationCount, allocationsCapacity;    //Entries in the ledger
} Tags;

//STREAMINFO, the first FLAC block. Returned by Tags_readFlac so callers (the FLAC decoder included) do not
// need a second pass over the block chain.
typedef struct FlacStreamInfo {
	U32 sampleRate;
	U16 channels, bitsPerSample;
	U64 totalSamples;
} FlacStreamInfo;

//Frees everything the reader allocated into tags and zeroes it. Safe on a zeroed or partly filled struct.
void Tags_clear(Tags *tags, const Allocator *alloc);

//True when the struct carries no field and no picture.
Bool Tags_isEmpty(const Tags *tags);

//The readers keep no state and are reentrant; a Tags value is not shared between threads while one of them
// writes it, and the stream must not be used concurrently during the call.

//Text rule, one for all four ID3 encodings (Latin-1, UTF-16 with BOM, UTF-16BE, UTF-8) and for every
// text frame, comment and APIC description: the same characters are kept whatever the encoding byte says.
//Kept: printable ASCII plus tab, LF and CR; 0x80-0xFF as the Latin-1 code points they name; and every
// valid Unicode code point above that. Refused, and the frame skipped while the read continues: a
// control character in text, an unpaired surrogate, an odd length in UTF-16, invalid UTF-8, and an
// unknown encoding byte (4 and above). A NUL ends an ID3 text field structurally; a NUL inside a Vorbis
// comment value or FLAC picture description is invalid and refuses that comment or picture. Only an
// allocation failure fails the read.

//Reads the tags of stream[off, off+length) (length 0 = to the end). format Unknown probes the stream first.
//Only the formats with a tag reader are accepted; the probe answering a format without one is a failure.
//Reads into a zeroed Tags; on failure every field is back to NULL.
Bool Tags_read(DecodeFormat format, StreamRef *stream, U64 off, U64 length,
	const Allocator *alloc, Tags *out, Error *e_rr);

//MP3: an ID3v2 tag (2.3 or 2.4) when present, then ID3v1 at the region end filling only the fields ID3v2
// left unset. A stream with neither reads as success with an empty Tags; a valid MP3 may carry no tags.
//A region shorter than an ID3v1 tag (128 bytes) has no ID3v1 trailer to read: the ID3v2 result stands.
//When the 128 trailer bytes overlap the ID3v2 tag, the trailer is skipped as corrupt and the ID3v2
// result stands alone.
Bool Tags_readMp3(StreamRef *stream, U64 off, U64 length, const Allocator *alloc, Tags *out, Error *e_rr);

//FLAC: walks the metadata blocks after the "fLaC" magic, reading VORBIS_COMMENT and PICTURE. A leading
// ID3v2 tag is skipped and the FLAC stream after it is read; its ID3 frames are not merged into the
// result. infoOut optionally receives STREAMINFO and only on success: a failed read zeroes it; NULL when
// unwanted.
Bool Tags_readFlac(StreamRef *stream, U64 off, U64 length,
	const Allocator *alloc, Tags *out, FlacStreamInfo *infoOut, Error *e_rr);

//The ID3v1 genre table, which ID3v2 "(NN)" genre references index too. NULL for an index past the table.
const C8 *Tags_id3v1Genre(U8 index);

#ifdef __cplusplus
	}
#endif
