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

//formats/tags/tags_id3v2.c

#include "tags_internal.h"

#include <string.h>

//The ID3v2.3 and ID3v2.4 frame ids this reader maps; everything else is skipped.
enum Id3FrameId {
	Id3FrameId_TIT2,    //Title
	Id3FrameId_TPE1,    //Artist
	Id3FrameId_TPE2,    //Album artist
	Id3FrameId_TALB,    //Album
	Id3FrameId_TCOM,    //Composer
	Id3FrameId_TCON,    //Genre
	Id3FrameId_TYER,    //Year (v2.3)
	Id3FrameId_TDRC,    //Recording date (v2.4, the year is its first four digits)
	Id3FrameId_TRCK,    //Track number/total
	Id3FrameId_TPOS,    //Disc number/total
	Id3FrameId_COMM,    //Comment
	Id3FrameId_APIC,    //Attached picture
	Id3FrameId_Unknown
};

static U8 Id3v2_frameId(const U8 *id) {

	for (U64 i = 0; i < 4; ++i)
		if(id[i] < 0x20 || id[i] > 0x7E)
			return Id3FrameId_Unknown;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TIT2", 4)))
		return Id3FrameId_TIT2;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TPE1", 4)))
		return Id3FrameId_TPE1;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TPE2", 4)))
		return Id3FrameId_TPE2;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TALB", 4)))
		return Id3FrameId_TALB;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TCOM", 4)))
		return Id3FrameId_TCOM;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TCON", 4)))
		return Id3FrameId_TCON;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TYER", 4)))
		return Id3FrameId_TYER;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TDRC", 4)))
		return Id3FrameId_TDRC;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TRCK", 4)))
		return Id3FrameId_TRCK;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("TPOS", 4)))
		return Id3FrameId_TPOS;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("COMM", 4)))
		return Id3FrameId_COMM;

	if(Buffer_eq(Buffer_createRefConst(id, 4), Buffer_createRefConst("APIC", 4)))
		return Id3FrameId_APIC;

	return Id3FrameId_Unknown;
}

//The index of the terminator of an encoded string slice, or U64_MAX when there is none; a 16-bit
// terminator sits at an even offset with both of its bytes zero.
static U64 findTerminator(const U8 *bytes, U64 length, U8 encoding) {

	if (encoding == Id3TextEncoding_Utf16Bom || encoding == Id3TextEncoding_Utf16Be) {

		U64 i = 0;

		while(i + 1 < length) {

			const C8 *hit = memchr(bytes + i, 0, length - i);

			if(!hit)
				return U64_MAX;

			const U64 offset = (U64) (hit - (const C8 *) bytes);

			if(!(offset & 1) && offset + 1 < length && !bytes[offset + 1])
				return offset;

			i = offset + 1;
		}
	}

	else {

		const C8 *hit = memchr(bytes, 0, length);

		if(hit)
			return (U64) (hit - (const C8 *) bytes);
	}

	return U64_MAX;
}

//"(17)" and a bare "17" become the table name when the table has one for the number; a number past
// the table (192-255), and any text that is not a number, stay the text itself.
static void setGenre(Tags *tags, const C8 *text) {

	const Bool paren = text[0] == '(';

	U32 index = 0;
	U64 digits = 0;
	U64 i = paren ? 1 : 0;

	while (C8_isDec(text[i]) && index < 1000) {
		index = index * 10 + (U32) (text[i++] - '0');
		++digits;
	}

	//The parenthesised form must close after its digits; the bare form must end there, so "17 Rock"
	// and "(17" stay text, and a form without digits is not a number at all.

	const Bool form = digits && (paren ? text[i] == ')' : !text[i]);

	//A number the table has no name for (192-255) keeps the frame's own text, so genre is never left
	// unset by a numeric frame and a later TCON cannot win over it.

	const C8 *named = form && index < 256 ? Tags_id3v1Genre((U8) index) : NULL;

	tags->genre = named ? named : text;
}

//Whether the frame's target field is already set: first wins is about the set, not the value, so an
// empty TIT2 or a TRCK "0" still counts. The check happens before the decode so a duplicate frame
// never allocates. The cases mirror the assign switch in handleTextFrame.
static Bool textFrameFieldSet(const Tags *tags, U8 frame) {

	switch (frame) {

		case Id3FrameId_TIT2: return (tags->fieldsSet & TagField_Title) != 0;
		case Id3FrameId_TPE1: return (tags->fieldsSet & TagField_Artist) != 0;
		case Id3FrameId_TPE2: return (tags->fieldsSet & TagField_AlbumArtist) != 0;
		case Id3FrameId_TALB: return (tags->fieldsSet & TagField_Album) != 0;
		case Id3FrameId_TCOM: return (tags->fieldsSet & TagField_Composer) != 0;
		case Id3FrameId_TCON: return (tags->fieldsSet & TagField_Genre) != 0;
		case Id3FrameId_TYER: case Id3FrameId_TDRC: return (tags->fieldsSet & TagField_Year) != 0;
		case Id3FrameId_TRCK: return (tags->fieldsSet & TagField_TrackNumber) != 0;
		case Id3FrameId_TPOS: return (tags->fieldsSet & TagField_DiscNumber) != 0;
		default: return false;
	}
}

static Bool handleTextFrame(Tags *tags, U8 frame, const U8 *data, U64 length,
	const Allocator *alloc, Error *e_rr) {

	if(!length)
		return true;

	//An unknown encoding byte makes the frame unreadable but not the tag: skip it.

	if(data[0] >= Id3TextEncoding_Count)
		return true;

	//First wins, and the check happens before the decode: a duplicate frame never allocates.

	if(textFrameFieldSet(tags, frame))
		return true;

	const U8 encoding = data[0];
	Bool invalid = false;
	const C8 *text = Tags_decodeText(tags, encoding, data + 1, length - 1, alloc, &invalid, e_rr);

	//Refused text skips the frame; only an allocation failure fails the read.

	if(!text)
		return invalid;

	switch (frame) {

		case Id3FrameId_TIT2: tags->title = text; tags->fieldsSet |= TagField_Title; break;
		case Id3FrameId_TPE1: tags->artist = text; tags->fieldsSet |= TagField_Artist; break;
		case Id3FrameId_TPE2: tags->albumArtist = text; tags->fieldsSet |= TagField_AlbumArtist; break;
		case Id3FrameId_TALB: tags->album = text; tags->fieldsSet |= TagField_Album; break;
		case Id3FrameId_TCOM: tags->composer = text; tags->fieldsSet |= TagField_Composer; break;
		case Id3FrameId_TCON: setGenre(tags, text); tags->fieldsSet |= TagField_Genre; break;
		case Id3FrameId_TYER: case Id3FrameId_TDRC: tags->year = Tags_parseYear(text); tags->fieldsSet |= TagField_Year; break;

		case Id3FrameId_TRCK:
			Tags_parseNumbered(text, &tags->trackNumber, &tags->trackTotal);
			tags->fieldsSet |= TagField_TrackNumber;

			if(tags->trackTotal)
				tags->fieldsSet |= TagField_TrackTotal;

			break;

		case Id3FrameId_TPOS:
			Tags_parseNumbered(text, &tags->discNumber, &tags->discTotal);
			tags->fieldsSet |= TagField_DiscNumber;

			if(tags->discTotal)
				tags->fieldsSet |= TagField_DiscTotal;

			break;

		default: break;
	}

	return true;
}

static Bool handleCommentFrame(Tags *tags, const U8 *data, U64 length,
	const Allocator *alloc, Error *e_rr) {

	//Encoding byte, three language bytes, a short description in the encoding, then the value.

	if ((tags->fieldsSet & TagField_Comment) != 0 || length < 4)
		return true;

	const U8 encoding = data[0];

	if(encoding >= Id3TextEncoding_Count)
		return true;    //Unreadable frame, not an unreadable tag

	const U64 terminator = findTerminator(data + 4, length - 4, encoding);

	if(terminator == U64_MAX)
		return true;

	const U64 valueStart = 4 + terminator + (encoding == Id3TextEncoding_Utf16Bom ||
		encoding == Id3TextEncoding_Utf16Be ? 2 : 1);

	if(valueStart >= length)
		return true;

	Bool invalid = false;
	const C8 *comment = Tags_decodeText(tags, encoding, data + valueStart, length - valueStart, alloc, &invalid, e_rr);

	//Refused text skips the frame; only an allocation failure fails the read.

	if(!comment)
		return invalid;

	tags->comment = comment;
	tags->fieldsSet |= TagField_Comment;
	return true;
}

static Bool handlePictureFrame(Tags *tags, const U8 *data, U64 length,
	const Allocator *alloc, Error *e_rr) {

	//Encoding byte, MIME as NUL-terminated ISO-8859-1, one picture type byte, a description in the
	// encoding, then the image bytes.

	if (length < 4)
		return true;

	//Pictures past the cap are skipped and the walk goes on; the first TAGS_MAX_PICTURES are kept
	// (tags.h), so a 65th picture never fails the read.

	if (tags->pictureCount >= TAGS_MAX_PICTURES)
		return true;

	const U8 encoding = data[0];

	if(encoding >= Id3TextEncoding_Count)
		return true;    //Unreadable frame, not an unreadable tag

	//The MIME runs to its NUL; memchr finds it rather than walking byte by byte.

	const C8 *mimeNul = memchr(data + 1, 0, length - 1);

	if(!mimeNul)
		return true;    //The MIME has no terminator: skip the frame

	const U64 mimeEnd = (U64) (mimeNul - (const C8 *) data);

	if(mimeEnd + 1 >= length)
		return true;    //No room left for the picture type byte

	//The MIME goes through the same text rule as every other string: Latin-1 bytes at or above 0x80
	// are invalid UTF-8, and a NUL or control refuses, so a bad MIME skips the picture (tags.h).

	if(!Tags_textIsValidUtf8(data + 1, mimeEnd - 1))
		return true;

	//A "-->" MIME is a reference to an external file, not embedded art.

	if (mimeEnd - 1 == 3 && Buffer_eq(Buffer_createRefConst(data + 1, 3), Buffer_createRefConst("-->", 3)))
		return true;

	const U64 descStart = mimeEnd + 2;
	const U64 terminator = findTerminator(data + descStart, length - descStart, encoding);

	if(terminator == U64_MAX)
		return true;

	const U64 imageStart = descStart + terminator + (encoding == Id3TextEncoding_Utf16Bom ||
		encoding == Id3TextEncoding_Utf16Be ? 2 : 1);

	if(imageStart >= length)
		return true;

	//Decode the description before taking a picture slot: refused text skips the frame without
	// consuming one.

	const C8 *description = "";
	Bool invalid = false;

	if(terminator) {

		description = Tags_decodeText(tags, encoding, data + descStart, terminator, alloc, &invalid, e_rr);

		if(!description)
			return invalid;
	}

	TagPicture *picture = Tags_addPicture(tags, alloc, e_rr);

	if(!picture)
		return false;

	picture->type = (ETagPictureType) (data[mimeEnd + 1] < ETagPictureType_Count ? data[mimeEnd + 1] : ETagPictureType_Other);
	picture->mime = Tags_dupTracked(tags, data + 1, mimeEnd - 1, alloc, e_rr);

	if(!picture->mime)
		return false;

	picture->description = description;    //"" when the frame carried none

	const U64 imageLength = length - imageStart;

	if(!Tags_recordAlloc(tags, alloc, imageLength, &picture->data, e_rr)) {

		picture->data = Buffer_createNull();
		--tags->pictureCount;
		return false;
	}

	Buffer_memcpy(picture->data, Buffer_createRefConst(data + imageStart, imageLength));
	return true;
}

Bool Id3v2_read(StreamRef *stream, U64 off, U64 regionEnd,
	const Allocator *alloc, Tags *out, Bool *present, U64 *tagEnd, Error *e_rr) {

	Bool s_uccess = true;

	Buffer body = Buffer_createNull();

	OxStream *os = RefPtr_data(stream, OxStream);

	*present = false;
	*tagEnd = 0;

	if (regionEnd - off < 10)
		return true;

	U8 header[10];

	gotoIfError3(clean, Stream_read(os, off, 10, Buffer_createRef(header, 10), alloc, e_rr));

	if(!Buffer_eq(Buffer_createRefConst(header, 3), Buffer_createRefConst("ID3", 3)))
		return true;

	*present = true;

	const U8 version = header[3];

	if(version == 2)
		retError(clean, Error_unimplemented(0, "Id3v2_read()::ID3v2.2 tags are not supported"));

	if (version != 3 && version != 4)
		retError(clean, Error_invalidParameter(0, version, "Id3v2_read()::unknown ID3v2 version"));

	const U8 flags = header[5];

	//The tag size is a synchsafe integer; a top bit set anywhere in it makes the integer malformed.

	U32 tagSizeField = 0;

	gotoIfError3(clean, Tags_readSynchsafe(header + 6, &tagSizeField, e_rr));

	const U64 tagSize = tagSizeField;

	if(tagSize > ID3V2_MAX_TAG)
		retError(clean, Error_invalidParameter(0, (U32) tagSize, "Id3v2_read()::tag exceeds the reader limit"));

	//The tag size excludes the header and, when the v2.4 footer flag is set, the footer: the region has
	// to hold the header, the tag and the footer together.

	const U64 footerSize = (version == 4 && (flags & 0x10)) ? 10 : 0;

	if (tagSize + footerSize > regionEnd - off - 10)
		retError(clean, Error_outOfBounds(
			0, off + 10 + tagSize + footerSize, regionEnd, "Id3v2_read()::tag extends past the region"
		));

	//The tag ends here; Tags_readMp3 skips the ID3v1 trailer when it would overlap this end.

	*tagEnd = off + 10 + tagSize + footerSize;

	//The body is parsed from memory: v2.3 unsynchronisation covers the whole of it.

	//A synchsafe size of zero is a tag that is present with nothing to parse: no body, no frames.

	if (tagSize) {

		gotoIfError3(clean, alloc->alloc(alloc->ptr, tagSize, &body, e_rr));
		gotoIfError3(clean, Stream_read(os, off + 10, tagSize, body, alloc, e_rr));
	}

	U64 pos = 0;

	//v2.3 declares unsynchronisation over the whole body, extended header and frame headers included,
	// and its sizes are the ones before unsynchronisation: reverse the scheme over the body first, so
	// the extended header and the frame walk both read the unsynchronised bytes.
	//v2.4 sizes are the stored sizes and its unsynchronisation is per frame.

	U64 framesEnd = tagSize;

	if (version == 3 && (flags & 0x80))
		framesEnd = Tags_unsync((U8*) body.ptrNonConst, tagSize);

	if(flags & 0x40) {

		if(framesEnd < 4)
			retError(clean, Error_outOfBounds(0, 0, framesEnd, "Id3v2_read()::tag truncated in the extended header"));

		//v2.3 sizes the extended header without its own size bytes and is not synchsafe, v2.4 includes them.

		if(version == 3)
			pos = 4 + U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body.ptr, 4), 0, NULL, NULL));

		else {

			U32 extSize = 0;

			gotoIfError3(clean, Tags_readSynchsafe((const U8*) body.ptr, &extSize, e_rr));

			//A v2.4 extended header is at least its own six size bytes; below that the tag is broken.

			if(extSize < 6)
				retError(clean, Error_invalidParameter(0, extSize, "Id3v2_read()::extended header smaller than six bytes"));

			pos = extSize;
		}

		if(pos > framesEnd)
			retError(clean, Error_outOfBounds(0, pos, framesEnd, "Id3v2_read()::extended header past the tag"));
	}

	while (pos + 10 <= framesEnd) {

		const U8 *frame = (const U8*) body.ptr + pos;

		if(!frame[0])
			break;    //Padding starts here, the rest of the tag is zeroes

		//The frame size is big endian in v2.3 and synchsafe in v2.4; a top bit set in the synchsafe
		// integer ends the walk there and the fields read so far are kept (tags.h).

		U64 frameSize = 0;

		if(version == 3)
			frameSize = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(frame + 4, 4), 0, NULL, NULL));

		else {

			U32 sizeField = 0;

			if(!Tags_readSynchsafe(frame + 4, &sizeField, NULL))
				break;

			frameSize = sizeField;
		}

		//A frame past the tag is broken and fails the read; a frame past the reader's 16 MiB cap is
		// skipped like refused text, so a walkable tag keeps walking (the rule is in tags.h).

		if (frameSize > framesEnd - pos - 10)
			retError(clean, Error_outOfBounds(0, pos, framesEnd, "Id3v2_read()::frame size past the tag"));

		//Format flags: compression (v2.4 bit 3, v2.3 second flag byte bit 7) and encryption (v2.4 bit 2,
		// v2.3 bit 6) change the data itself and this reader does not undo them, so those frames are
		// skipped. The v2.4 data length indicator (bit 0) prepends a synchsafe 32-bit length and either
		// grouping identity (v2.4 bit 6, v2.3 bit 5) a byte; both sit between header and data and count
		// towards the frame size.

		U64 extra = 0;
		Bool skipFrame = frameSize > TAGS_MAX_BLOCK;    //Past the cap: skipped like refused text

		if(version == 4) {

			if(frame[9] & 0x0C)
				skipFrame = true;

			if(frame[9] & 0x01)
				extra = 4;

			if(frame[9] & 0x40)
				++extra;
		}

		else {

			if(frame[9] & 0xC0)
				skipFrame = true;

			if(frame[9] & 0x20)
				extra = 1;
		}

		if (!skipFrame && extra <= frameSize) {

			U8 *data = (U8*) body.ptrNonConst + pos + 10 + extra;
			U64 dataLength = frameSize - extra;

			//v2.4 unsynchronises per frame; the v2.3 scheme was already reversed over the whole body.

			if (dataLength && version == 4 && (frame[9] & 0x02))
				dataLength = Tags_unsync(data, dataLength);

			const U8 id = Id3v2_frameId(frame);

			if (id == Id3FrameId_COMM)
				gotoIfError3(clean, handleCommentFrame(out, data, dataLength, alloc, e_rr));

			else if (id == Id3FrameId_APIC)
				gotoIfError3(clean, handlePictureFrame(out, data, dataLength, alloc, e_rr));

			else if(id != Id3FrameId_Unknown)
				gotoIfError3(clean, handleTextFrame(out, id, data, dataLength, alloc, e_rr));
		}

		pos += 10 + frameSize;
	}

clean:

	if(body.ptr)
		alloc->free(alloc->ptr, body);

	return s_uccess;
}

Bool Tags_readMp3(StreamRef *stream, U64 off, U64 length, const Allocator *alloc, Tags *out, Error *e_rr) {

	Bool s_uccess = true;

	if(!out)
		retError(clean, Error_nullPointer(4, "Tags_readMp3()::out is required"));

	*out = (Tags) { 0 };

	if(!stream)
		retError(clean, Error_nullPointer(1, "Tags_readMp3()::stream is required"));

	if (!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(3, "Tags_readMp3()::alloc is required"));

	OxStream *os = RefPtr_data(stream, OxStream);

	if(off > os->size)
		retError(clean, Error_outOfBounds(1, off, os->size, "Tags_readMp3()::stream out of bounds"));

	if(!length)
		length = os->size - off;

	if(length > os->size - off)
		retError(clean, Error_outOfBounds(1, off + length, os->size, "Tags_readMp3()::stream out of bounds"));

	const U64 regionEnd = off + length;
	Bool present = false;
	U64 tagEnd = 0;

	gotoIfError3(clean, Id3v2_read(stream, off, regionEnd, alloc, out, &present, &tagEnd, e_rr));

	//The ID3v1 trailer is the last 128 bytes of the region; when the ID3v2 tag reaches into them the
	// trailer is skipped, so a region holding only an ID3v2 tag reads no ID3v1 fields (tags.h).

	Bool overlap = present && regionEnd >= off + 128 && tagEnd > regionEnd - 128;

	if(!overlap)
		gotoIfError3(clean, Id3v1_read(stream, off, regionEnd, alloc, out, &present, e_rr));

clean:

	if(!s_uccess)
		Tags_clear(out, alloc);

	return s_uccess;
}
