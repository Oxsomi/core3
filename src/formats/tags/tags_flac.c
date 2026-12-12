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

//formats/tags/tags_flac.c

#include "tags_internal.h"

#include <string.h>

//STREAMINFO is exactly 34 bytes (RFC 9639 section 8.2).
#define FLAC_STREAMINFO_SIZE 34

//The metadata block types this reader acts on; everything else is skipped.
enum FlacBlockType {
	FlacBlockType_StreamInfo = 0,
	FlacBlockType_VorbisComment = 4,
	FlacBlockType_Picture = 6
};

//Vorbis comment values are UTF-8 already: stored as they stand, NUL-terminated.
static Bool setCommentField(Tags *tags, const U8 *key, U64 keyLength, const U8 *value, U64 valueLength,
	const Allocator *alloc, Error *e_rr) {

	//A value that is not valid UTF-8 is refused like a bad ID3 frame: the entry is skipped and the
	// rest of the block still reads (the rule is in tags.h). A NUL inside the value refuses too.

	if(!Tags_textIsValidUtf8(value, valueLength))
		return true;

	const C8 **field = NULL;
	U64 mask = 0;

	if(Tags_keyEquals(key, keyLength, "TITLE")) {
		field = &tags->title;
		mask = TagField_Title;
	}

	else if(Tags_keyEquals(key, keyLength, "ARTIST")) {
		field = &tags->artist;
		mask = TagField_Artist;
	}

	else if(Tags_keyEquals(key, keyLength, "ALBUMARTIST")) {
		field = &tags->albumArtist;
		mask = TagField_AlbumArtist;
	}

	else if(Tags_keyEquals(key, keyLength, "ALBUM")) {
		field = &tags->album;
		mask = TagField_Album;
	}

	else if(Tags_keyEquals(key, keyLength, "GENRE")) {
		field = &tags->genre;
		mask = TagField_Genre;
	}

	else if(Tags_keyEquals(key, keyLength, "COMPOSER")) {
		field = &tags->composer;
		mask = TagField_Composer;
	}

	else if(Tags_keyEquals(key, keyLength, "COMMENT")) {
		field = &tags->comment;
		mask = TagField_Comment;
	}

	if(field) {

		if((tags->fieldsSet & mask) != 0)
			return true;

		*field = Tags_dupTracked(tags, value, valueLength, alloc, e_rr);

		if(*field)
			tags->fieldsSet |= mask;

		return *field != NULL;
	}

	//DATE and YEAR both carry the year; DATE is the standard name, YEAR the common one.

	if (Tags_keyEquals(key, keyLength, "DATE") || Tags_keyEquals(key, keyLength, "YEAR")) {

		if((tags->fieldsSet & TagField_Year) != 0)
			return true;

		C8 *text = Tags_dupTracked(tags, value, valueLength, alloc, e_rr);

		if(!text)
			return false;

		tags->year = Tags_parseYear(text);
		tags->fieldsSet |= TagField_Year;
		return true;
	}

	//"12/14" and "12 of 14" split into number and total.

	if(Tags_keyEquals(key, keyLength, "TRACKNUMBER")) {

		if((tags->fieldsSet & TagField_TrackNumber) != 0)
			return true;

		C8 *text = Tags_dupTracked(tags, value, valueLength, alloc, e_rr);

		if(!text)
			return false;

		U16 number = 0;
		U16 total = 0;

		Tags_parseNumbered(text, &number, &total);

		tags->trackNumber = number;
		tags->fieldsSet |= TagField_TrackNumber;

		if(total && (tags->fieldsSet & TagField_TrackTotal) == 0) {
			tags->trackTotal = total;
			tags->fieldsSet |= TagField_TrackTotal;
		}

		return true;
	}

	if(Tags_keyEquals(key, keyLength, "DISCNUMBER")) {

		if((tags->fieldsSet & TagField_DiscNumber) != 0)
			return true;

		C8 *text = Tags_dupTracked(tags, value, valueLength, alloc, e_rr);

		if(!text)
			return false;

		U16 number = 0;
		U16 total = 0;

		Tags_parseNumbered(text, &number, &total);

		tags->discNumber = number;
		tags->fieldsSet |= TagField_DiscNumber;

		if(total && (tags->fieldsSet & TagField_DiscTotal) == 0) {
			tags->discTotal = total;
			tags->fieldsSet |= TagField_DiscTotal;
		}

		return true;
	}

	//"TRACKTOTAL" and "TOTALTRACKS" carry the track total, "DISCTOTAL" the disc total; the value is a
	// plain number and first wins.

	if(Tags_keyEquals(key, keyLength, "TRACKTOTAL") || Tags_keyEquals(key, keyLength, "TOTALTRACKS")) {

		if((tags->fieldsSet & TagField_TrackTotal) != 0)
			return true;

		C8 *text = Tags_dupTracked(tags, value, valueLength, alloc, e_rr);

		if(!text)
			return false;

		U16 number = 0;
		U16 total = 0;

		Tags_parseNumbered(text, &number, &total);

		if(number) {
			tags->trackTotal = number;
			tags->fieldsSet |= TagField_TrackTotal;
		}

		return true;
	}

	if(Tags_keyEquals(key, keyLength, "DISCTOTAL")) {

		if((tags->fieldsSet & TagField_DiscTotal) != 0)
			return true;

		C8 *text = Tags_dupTracked(tags, value, valueLength, alloc, e_rr);

		if(!text)
			return false;

		U16 number = 0;
		U16 total = 0;

		Tags_parseNumbered(text, &number, &total);

		if(number) {
			tags->discTotal = number;
			tags->fieldsSet |= TagField_DiscTotal;
		}

		return true;
	}

	return true;    //A field this struct does not carry is not a problem
}

static Bool readVorbisComment(Tags *tags, const U8 *body, U64 length, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	//Vendor length and vendor are read but not kept; the field lengths here are little endian.

	if(length < 4)
		retError(clean, Error_outOfBounds(0, length, 4, "readVorbisComment()::block too small for vendor"));

	const U64 vendorLength = Buffer_readU32(Buffer_createRefConst(body, 4), 0, NULL, NULL);

	if(vendorLength > length - 4)
		retError(clean, Error_outOfBounds(0, vendorLength, length - 4, "readVorbisComment()::vendor past block"));

	U64 pos = 4 + vendorLength;

	if(length - pos < 4)
		retError(clean, Error_outOfBounds(0, length - pos, 4, "readVorbisComment()::block too small for count"));

	const U32 commentCount = Buffer_readU32(Buffer_createRefConst(body + pos, 4), 0, NULL, NULL);

	pos += 4;

	for (U32 i = 0; i < commentCount; ++i) {

		if(length - pos < 4)
			retError(clean, Error_outOfBounds(0, length - pos, 4, "readVorbisComment()::entry size past block"));

		const U64 entryLength = Buffer_readU32(Buffer_createRefConst(body + pos, 4), 0, NULL, NULL);

		pos += 4;

		if(entryLength > length - pos)
			retError(clean, Error_outOfBounds(0, entryLength, length - pos, "readVorbisComment()::entry past block"));

		const U8 *entry = body + pos;

		//The key runs to the '=' separator; memchr finds it rather than walking byte by byte.

		const C8 *eqHit = memchr(entry, '=', entryLength);
		const U64 eq = eqHit ? (U64) (eqHit - (const C8 *) entry) : entryLength;

		//An entry without a key is malformed: skip it, the rest of the block is still readable.

		if(eq > 0 && eq < entryLength)
			gotoIfError3(clean, setCommentField(
				tags, entry, eq, entry + eq + 1, entryLength - eq - 1, alloc, e_rr
			));

		pos += entryLength;
	}

clean:
	return s_uccess;
}

static Bool readPicture(Tags *tags, const U8 *body, U64 length, const Allocator *alloc, Error *e_rr) {

	//All lengths here are big endian: picture type, MIME, description, four geometry numbers, data.
	//A block that does not hold its own fields is corrupt: every structural overrun is an error, not
	// a skip, so the reader refuses it rather than guessing where the fields end.

	Bool s_uccess = true;

	U64 pos = 0;

	//Pictures past the cap are skipped and the block walk goes on; the first TAGS_MAX_PICTURES are
	// kept (tags.h), so a 65th picture never fails the read.

	if(tags->pictureCount >= TAGS_MAX_PICTURES)
		return true;

	if(length < 4)
		retError(clean, Error_outOfBounds(0, length, 4, "readPicture()::block too small for picture type"));

	const U32 pictureType = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body, 4), 0, NULL, NULL));

	pos = 4;

	if(length - pos < 4)
		retError(clean, Error_outOfBounds(0, length - pos, 4, "readPicture()::block too small for mime length"));

	const U64 mimeLength = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos, 4), 0, NULL, NULL));

	pos += 4;

	if(mimeLength > length - pos)
		retError(clean, Error_outOfBounds(0, mimeLength, length - pos, "readPicture()::mime past block"));

	//A "-->" MIME is a reference to an external file, not embedded art: skip it.

	if (mimeLength == 3 && Buffer_eq(Buffer_createRefConst(body + pos, 3), Buffer_createRefConst("-->", 3)))
		return true;

	const U64 mimeStart = pos;

	//The MIME goes through the same text rule as every other string: invalid UTF-8, a NUL or a
	// control character refuses, so a bad MIME skips the picture (tags.h).

	if(mimeLength && !Tags_textIsValidUtf8(body + mimeStart, mimeLength))
		return true;

	pos += mimeLength;

	if(length - pos < 4)
		retError(clean, Error_outOfBounds(0, length - pos, 4, "readPicture()::block too small for description length"));

	const U64 descLength = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos, 4), 0, NULL, NULL));

	pos += 4;

	if(descLength > length - pos)
		retError(clean, Error_outOfBounds(0, descLength, length - pos, "readPicture()::description past block"));

	//A description that is not valid UTF-8 refuses the picture: the block is skipped, not stored with
	// a hole in it (the rule is in tags.h).

	if(descLength && !Tags_textIsValidUtf8(body + pos, descLength))
		return true;

	const U64 descStart = pos;

	pos += descLength;

	if(length - pos < 16)
		retError(clean, Error_outOfBounds(0, length - pos, 16, "readPicture()::block too small for geometry"));

	const U32 width = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos, 4), 0, NULL, NULL));
	const U32 height = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos + 4, 4), 0, NULL, NULL));
	const U32 colorDepth = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos + 8, 4), 0, NULL, NULL));
	const U32 colorsUsed = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos + 12, 4), 0, NULL, NULL));

	pos += 16;

	if(length - pos < 4)
		retError(clean, Error_outOfBounds(0, length - pos, 4, "readPicture()::block too small for data length"));

	const U64 dataLength = U32_swapEndianness(Buffer_readU32(Buffer_createRefConst(body + pos, 4), 0, NULL, NULL));

	pos += 4;

	if(dataLength > length - pos)
		retError(clean, Error_outOfBounds(0, dataLength, length - pos, "readPicture()::data past block"));

	TagPicture *picture = Tags_addPicture(tags, alloc, e_rr);

	if(!picture)
		return false;

	picture->type = pictureType < (U32) ETagPictureType_Count ? (TagPictureType) pictureType : ETagPictureType_Other;
	picture->width = width;
	picture->height = height;
	picture->colorDepth = colorDepth;
	picture->colorsUsed = colorsUsed;

	picture->mime = Tags_dupTracked(tags, body + mimeStart, mimeLength, alloc, e_rr);

	if(!picture->mime)
		return false;

	picture->description = descLength
		? Tags_dupTracked(tags, body + descStart, descLength, alloc, e_rr) : "";    //Already UTF-8

	if(!picture->description)
		return false;

	if(dataLength) {

		if(!Tags_recordAlloc(tags, alloc, dataLength, &picture->data, e_rr)) {

			picture->data = Buffer_createNull();
			--tags->pictureCount;
			return false;
		}

		Buffer_memcpy(picture->data, Buffer_createRefConst(body + pos, dataLength));
	}

	return true;

clean:
	return s_uccess;
}

Bool Tags_readFlac(StreamRef *stream, U64 off, U64 length,
	const Allocator *alloc, Tags *out, FlacStreamInfo *infoOut, Error *e_rr) {

	Bool s_uccess = true;

	Buffer body = Buffer_createNull();
	FlacStreamInfo streamInfo = { 0 };

	if(!out)
		retError(clean, Error_nullPointer(5, "Tags_readFlac()::out is required"));

	*out = (Tags) { 0 };

	if(!stream)
		retError(clean, Error_nullPointer(1, "Tags_readFlac()::stream is required"));

	if (!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(3, "Tags_readFlac()::alloc is required"));

	OxStream *os = RefPtr_data(stream, OxStream);

	if(off > os->size)
		retError(clean, Error_outOfBounds(1, off, os->size, "Tags_readFlac()::stream out of bounds"));

	if(!length)
		length = os->size - off;

	if(length > os->size - off)
		retError(clean, Error_outOfBounds(1, off + length, os->size, "Tags_readFlac()::stream out of bounds"));

	//A region below the magic cannot hold a stream; the magic read needs its four bytes.

	if(length < 4)
		retError(clean, Error_invalidParameter(
			0, ETagsRefusal_FlacRegionTooSmall, "Tags_readFlac()::region is below the FLAC magic"
		));

	const U64 regionEnd = off + length;

	//A leading ID3v2 tag is common in real files: skip it and read the FLAC stream after it; its ID3
	// frames are not merged into the result (the rule is in tags.h and docs/formats.md).

	U8 head[4];

	gotoIfError3(clean, Stream_read(os, off, 4, Buffer_createRef(head, 4), alloc, e_rr));

	U64 pos = off;

	if(Buffer_eq(Buffer_createRefConst(head, 3), Buffer_createRefConst("ID3", 3))) {

		if(regionEnd - pos < 10)
			retError(clean, Error_outOfBounds(0, pos, regionEnd, "Tags_readFlac()::ID3v2 header past region"));

		U8 id3Header[10];

		gotoIfError3(clean, Stream_read(os, pos, 10, Buffer_createRef(id3Header, 10), alloc, e_rr));

		//The skip only steps over the tag: version 2.2 frames are never read, so all three versions
		// are skippable; anything else is not a tag this reader can step over.

		const U8 version = id3Header[3];

		if(version != 2 && version != 3 && version != 4)
			retError(clean, Error_invalidParameter(0, version, "Tags_readFlac()::unknown ID3v2 version"));

		U32 tagSizeField = 0;

		gotoIfError3(clean, Tags_readSynchsafe(id3Header + 6, &tagSizeField, e_rr));

		if(tagSizeField > ID3V2_MAX_TAG)
			retError(clean, Error_invalidParameter(
				0, (U32) tagSizeField, "Tags_readFlac()::ID3v2 tag exceeds the reader limit"
			));

		const U64 footerSize = (version == 4 && (id3Header[5] & 0x10)) ? 10 : 0;

		if(tagSizeField + footerSize > regionEnd - pos - 10)
			retError(clean, Error_outOfBounds(
				0, pos + 10 + tagSizeField + footerSize, regionEnd,
				"Tags_readFlac()::ID3v2 tag extends past the region"
			));

		pos += 10 + tagSizeField + footerSize;
	}

	if(regionEnd - pos < 4)
		retError(clean, Error_invalidParameter(
			0, ETagsRefusal_FlacRegionTooSmall, "Tags_readFlac()::region is below the FLAC magic"
		));

	gotoIfError3(clean, Stream_read(os, pos, 4, Buffer_createRef(head, 4), alloc, e_rr));

	if(!Buffer_eq(Buffer_createRefConst(head, 4), Buffer_createRefConst("fLaC", 4)))
		retError(clean, Error_invalidParameter(0, 0, "Tags_readFlac()::not a FLAC stream"));

	pos += 4;
	Bool last = false;
	Bool haveStreamInfo = false;

	while(!last) {

		if(regionEnd - pos < 4)
			retError(clean, Error_outOfBounds(0, pos, regionEnd, "Tags_readFlac()::block header past region"));

		U8 header[4];

		gotoIfError3(clean, Stream_read(os, pos, 4, Buffer_createRef(header, 4), alloc, e_rr));

		//The last-block flag sits on top of the seven-bit type, then a 24-bit big endian length.

		last = (header[0] & 0x80) != 0;

		const U8 type = header[0] & 0x7F;
		const U64 blockLength = ((U64) header[1] << 16) | ((U64) header[2] << 8) | (U64) header[3];

		if(blockLength > TAGS_MAX_BLOCK)
			retError(clean, Error_invalidParameter(0, (U32) blockLength, "Tags_readFlac()::block exceeds the reader limit"));

		if(blockLength > regionEnd - pos - 4)
			retError(clean, Error_outOfBounds(0, pos, regionEnd, "Tags_readFlac()::block past region"));

		pos += 4;

		if (
			type == FlacBlockType_StreamInfo || type == FlacBlockType_VorbisComment || type == FlacBlockType_Picture
		) {

			if(blockLength) {

				//One scratch buffer for the walk: release the previous block before the next lands in it.

				if(body.ptr)
					alloc->free(alloc->ptr, body);

				body = Buffer_createNull();

				gotoIfError3(clean, alloc->alloc(alloc->ptr, blockLength, &body, e_rr));
				gotoIfError3(clean, Stream_read(os, pos, blockLength, body, alloc, e_rr));
			}

			if(type == FlacBlockType_StreamInfo) {

				if(blockLength < FLAC_STREAMINFO_SIZE)
					retError(clean, Error_invalidState(0, "Tags_readFlac()::STREAMINFO block is too small"));

				const U8 *si = (const U8*) body.ptr;

				//The parameters are packed across bytes 10 to 17: sample rate 20 bits, channels 3 bits
				// stored minus one, bits per sample 5 bits stored minus one, total samples 36 bits.

				streamInfo.sampleRate = ((U32) si[10] << 12) | ((U32) si[11] << 4) | (U32) (si[12] >> 4);
				streamInfo.channels = (U16) (((si[12] >> 1) & 7) + 1);
				streamInfo.bitsPerSample = (U16) ((((si[12] & 1) << 4) | (si[13] >> 4)) + 1);
				streamInfo.totalSamples = ((U64) (si[13] & 0x0F) << 32) | ((U64) si[14] << 24) |
					((U64) si[15] << 16) | ((U64) si[16] << 8) | (U64) si[17];

				haveStreamInfo = true;
			}

			else if(type == FlacBlockType_VorbisComment)
				gotoIfError3(clean, readVorbisComment(out, (const U8*) body.ptr, blockLength, alloc, e_rr));

			else
				gotoIfError3(clean, readPicture(out, (const U8*) body.ptr, blockLength, alloc, e_rr));
		}

		pos += blockLength;
	}

	//A FLAC stream must carry STREAMINFO; without it there is nothing trustworthy left.

	if(!haveStreamInfo)
		retError(clean, Error_invalidState(0, "Tags_readFlac()::no STREAMINFO block"));

clean:

	if(body.ptr)
		alloc->free(alloc->ptr, body);

	//infoOut receives the stream info only on success; on failure it is zeroed, so a refused read
	// never leaves a half-filled struct behind (tags.h).

	if(!s_uccess) {

		if(infoOut)
			*infoOut = (FlacStreamInfo) { 0 };

		Tags_clear(out, alloc);
	}

	else if(infoOut)
		*infoOut = streamInfo;

	return s_uccess;
}
