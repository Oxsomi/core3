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

//formats/tags/tags_id3v1.c

#include "tags_internal.h"

//The length of one ID3v1 text field, and the tag as a whole.
static const U64 ID3V1_FIELD = 30;

enum { ID3V1_SIZE = 128 };        //An array length, so not a const object

//A field slice with trailing spaces and NULs cut off.
static U64 trimmedLength(const U8 *field, U64 length) {
	while(length && (field[length - 1] == ' ' || !field[length - 1]))
		--length;
	return length;
}

//Reads one ISO-8859-1 field into out when out is still unset. Refused text leaves the field unset and
// the read continues; only an allocation failure fails the read.
static Bool readField(
	Tags *tags,
	const C8 **field,
	const U8 *raw,
	U64 length,
	const Allocator *alloc,
	Error *e_rr
) {

	if(*field)
		return true;

	const U64 used = trimmedLength(raw, length);

	if(!used)
		return true;

	Bool invalid = false;
	C8 *text = Tags_decodeText(tags, Id3TextEncoding_Latin1, raw, used, alloc, &invalid, e_rr);

	if(!text)
		return invalid;

	*field = text;
	return true;
}

Bool Id3v1_read(
	StreamRef *stream,
	U64 off,
	U64 regionEnd,
	const Allocator *alloc,
	Tags *out,
	Bool *present,
	Error *e_rr
) {

	Bool s_uccess = true;

	*present = false;

	//A region too small for the 128-byte slot simply has no ID3v1 trailer: the read answers "no ID3v1",
	// and whatever the ID3v2 pass found stands.

	if(regionEnd - off < ID3V1_SIZE)
		return true;

	U8 tag[ID3V1_SIZE];

	OxStream *os = RefPtr_data(stream, OxStream);

	gotoIfError3(clean, Stream_read(
		os, regionEnd - ID3V1_SIZE, ID3V1_SIZE, Buffer_createRef(tag, ID3V1_SIZE), alloc, e_rr
	));

	if(!Buffer_eq(Buffer_createRefConst(tag, 3), Buffer_createRefConst("TAG", 3)))
		return true;

	*present = true;

	gotoIfError3(clean, readField(out, &out->title, tag + 3, ID3V1_FIELD, alloc, e_rr));
	gotoIfError3(clean, readField(out, &out->artist, tag + 33, ID3V1_FIELD, alloc, e_rr));
	gotoIfError3(clean, readField(out, &out->album, tag + 63, ID3V1_FIELD, alloc, e_rr));

	//ID3v1.1: comment byte 28 zero and byte 29 non-zero means that byte is the track number and the
	// comment text stops at byte 28.

	const Bool v11 = !tag[97 + 28] && tag[97 + 29];

	if(!out->trackNumber && v11)
		out->trackNumber = tag[97 + 29];

	gotoIfError3(clean, readField(out, &out->comment, tag + 97, v11 ? 28 : ID3V1_FIELD, alloc, e_rr));

	if(!out->year) {
		C8 yearField[5] = { (C8) tag[93], (C8) tag[94], (C8) tag[95], (C8) tag[96], '\0' };
		out->year = Tags_parseYear(yearField);    //Four digits, or spaces where a tag has none
	}

	if(!out->genre)
		out->genre = Tags_id3v1Genre(tag[127]);    //NULL past the table, which is what 255 means

clean:
	return s_uccess;
}
