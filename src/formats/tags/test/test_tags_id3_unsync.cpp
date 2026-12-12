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

//formats/tags/test/test_tags_id3_unsync.cpp

//ID3v2.4 frames and format flags, unsynchronisation and the extended header.

#include "test_tags_shared.h"

extern "C" void Test_TagsMp3Id3v24(Test *t) {

	Test_setModule(t, "Tags ID3v2.4");

	U8 file[512] = { 0 };
	U64 body = 0;

	//Synchsafe frame sizes, TDRC for the year, a multi-valued title where the first value wins, and an
	// album name past 127 bytes so its size needs all four synchsafe bytes.

	C8 longAlbum[151];

	for (U64 i = 0; i <= 150; ++i)
		longAlbum[i] = i < 150 ? (C8) ('a' + (i % 26)) : '\0';

	body += writeTextFrame(file + 10 + body, "TALB", 3, longAlbum, true);
	body += writeTextFrame(file + 10 + body, "TIT2", 3, "First", true);
	body += writeTextFrame(file + 10 + body, "TDRC", 3, "2001-06-14", true);
	body += writeTextFrame(file + 10 + body, "TRCK", 3, "3", true);

	//A multi-valued TPE1: "One" NUL "Two", the first value is kept.
	const U8 multi[] = { 3, 'O', 'n', 'e', 0x00, 'T', 'w', 'o' };

	body += writeFrame(file + 10 + body, "TPE1", multi, sizeof(multi), true, 0);

	writeTagHeader(file, 4, 0, body);

	Tags tags = {};

	if(readMp3Bytes(t, "v24 read", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 title", textEq(tags.title, "First"));
		Test_assert(t, "v24 long album", textEq(tags.album, longAlbum));
		Test_assert(t, "v24 tdrc year", tags.year == 2001);
		Test_assert(t, "v24 track no total", tags.trackNumber == 3 && tags.trackTotal == 0);
		Test_assert(t, "v24 multi value", textEq(tags.artist, "One"));

		Tags_clear(&tags, t->alloc);
	}

	//A v2.4 footer: the tag size covers the frames only, the footer sits right behind them and repeats
	// the size; it is not a frame and must not be parsed as one.
	body = 0;
	body += writeTextFrame(file + 10 + body, "TIT2", 3, "With Footer", true);

	file[10 + body] = '3'; file[10 + body + 1] = 'D'; file[10 + body + 2] = 'I';    //footer magic
	putSynchsafe(file + 10 + body + 6, body);    //a real footer repeats the tag size

	writeTagHeader(file, 4, 0x10, body);

	tags = {};

	if(readMp3Bytes(t, "v24 footer", file, paddedRegion(10 + body + 10), &tags, false)) {

		Test_assert(t, "v24 footer title", textEq(tags.title, "With Footer"));
		Test_assert(t, "v24 footer no junk", tags.album == NULL && tags.pictureCount == 0);

		Tags_clear(&tags, t->alloc);
	}

	//The region ends before the footer: the tag plus footer does not fit, the read refuses.

	writeTagHeader(file, 4, 0x10, body);

	tags = {};
	readMp3Bytes(t, "v24 footer past region", file, 10 + body, &tags, true);
	Tags_clear(&tags, t->alloc);

	//Per-frame unsynchronisation: frame flag bit 1, 0xFF 0x00 in the payload collapses to 0xFF. Latin-1
	// text: 0xFF is a valid Latin-1 byte and decodes to the two UTF-8 bytes below.

	body = 0;

	const U8 unsynced[] = { 0, 'a', 0xFF, 0x00, 'b' };

	body += writeFrame(file + 10 + body, "TIT2", unsynced, sizeof(unsynced), true, 0x02);
	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 frame unsync", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "unsync collapsed", textEq(tags.title, "a\xC3\xBF" "b"));
		Tags_clear(&tags, t->alloc);
	}

	//Format flags: the data length indicator (bit 0) sits between header and data and counts towards the
	// frame size, the grouping identity (bit 6) adds one byte there too, and compression (bit 3) is skipped.
	body = 0;

	writeFrameHeader(file + 10 + body, "TIT2", 8, true, 0x01);    //data length indicator
	putSynchsafe(file + 10 + body + 10, 4);                       //the real data is 4 bytes
	file[10 + body + 14] = 3;
	file[10 + body + 15] = 'D'; file[10 + body + 16] = 'L'; file[10 + body + 17] = 'I';
	body += 10 + 8;

	writeFrameHeader(file + 10 + body, "TALB", 5, true, 0x40);    //grouping identity
	file[10 + body + 10] = 7;                                     //the group byte
	file[10 + body + 11] = 3;
	file[10 + body + 12] = 'G'; file[10 + body + 13] = 'r'; file[10 + body + 14] = 'p';
	body += 10 + 5;

	body += writeFrame(file + 10 + body, "TPE1", "\x03" "junk", 5, true, 0x08);    //compressed: skipped
	body += writeTextFrame(file + 10 + body, "TPE1", 3, "After", true);

	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 format flags", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 dli title", textEq(tags.title, "DLI"));
		Test_assert(t, "v24 grouping album", textEq(tags.album, "Grp"));
		Test_assert(t, "v24 compressed skipped", textEq(tags.artist, "After"));

		Tags_clear(&tags, t->alloc);
	}

	//A synchsafe integer with its top bit set: v2.4 ends the frame walk there and keeps the fields read
	// so far (tags.h), so the frames before it survive and the read stays a success.
	const U64 tit2 = writeTextFrame(file + 10, "TIT2", 3, "Kept", true);

	body = tit2 + writeTextFrame(file + 10 + tit2, "TALB", 3, "Lost", true);
	file[10 + tit2 + 4] |= 0x80;    //the TALB size field sits at its frame offset 4

	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 synchsafe top bit ends the walk", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 fields before the top bit kept", textEq(tags.title, "Kept") && tags.album == NULL);
		Tags_clear(&tags, t->alloc);
	}

	//A v2.4 extended header declares its size synchsafely and must be at least six bytes: below that the
	// tag is broken and the read refuses. The frame sits behind the size field.

	body = writeTextFrame(file + 10 + 4, "TIT2", 3, "After", true);

	putSynchsafe(file + 10, 0);
	writeTagHeader(file, 4, 0x40, 4 + body);

	tags = {};
	readMp3Bytes(t, "v24 ext size 0 refused", file, paddedRegion(10 + 4 + body), &tags, true);

	putSynchsafe(file + 10, 5);
	writeTagHeader(file, 4, 0x40, 4 + body);

	tags = {};
	readMp3Bytes(t, "v24 ext size 5 refused", file, paddedRegion(10 + 4 + body), &tags, true);
	Tags_clear(&tags, t->alloc);

	//A bare TCON number maps through the genre table like the parenthesised form does.

	body = writeTextFrame(file + 10, "TCON", 3, "17", true);
	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 tcon bare", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 bare genre", textEq(tags.genre, "Rock"));
		Tags_clear(&tags, t->alloc);
	}

	body = writeTextFrame(file + 10, "TCON", 3, "(17)", true);
	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 tcon paren", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 paren genre", textEq(tags.genre, "Rock"));
		Tags_clear(&tags, t->alloc);
	}

	//A parenthesised genre number the table has no name for (192-255): the frame keeps its own text, and
	// a later TCON cannot win over it (tags.h).
	body = writeTextFrame(file + 10, "TCON", 3, "(200)", true);
	body += writeTextFrame(file + 10 + body, "TCON", 3, "(17)", true);
	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 tcon past the table", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 genre past the table kept", textEq(tags.genre, "(200)"));
		Tags_clear(&tags, t->alloc);
	}

	//A year text that is not a plain number: the year is the first run of four digits in it.

	body = writeTextFrame(file + 10, "TDRC", 3, "Jun 14 1977", true);
	writeTagHeader(file, 4, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v24 tdrc year text", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "v24 year from text", tags.year == 1977);
		Tags_clear(&tags, t->alloc);
	}
}

//The encoder direction of the unsynchronisation scheme: a 0x00 gains a place behind every 0xFF.
static U64 syncBytes(const U8 *src, U64 length, U8 *dst) {

	U64 j = 0;

	for (U64 i = 0; i < length; ++i) {

		dst[j++] = src[i];

		if(src[i] == 0xFF)
			dst[j++] = 0x00;
	}

	return j;
}

extern "C" void Test_TagsMp3Unsync(Test *t) {

	Test_setModule(t, "Tags ID3v2.3 unsynchronisation");

	//v2.3 unsynchronises the whole body and its frame sizes are the pre-unsynchronisation sizes: per-frame
	// unsynchronisation truncates the title and misreads the second frame header.
	U8 synced[128] = { 0 };
	U64 syncedLength = 0;

	syncedLength += writeTextFrame(synced + syncedLength, "TIT2", 0, "x\xFF" "y", false);
	syncedLength += writeTextFrame(synced + syncedLength, "TALB", 3, "Album", false);

	U8 file[256] = { 0 };

	const U64 stored = syncBytes(synced, syncedLength, file + 10);

	writeTagHeader(file, 3, 0x80, stored);

	Tags tags = {};

	if(readMp3Bytes(t, "v23 unsync", file, paddedRegion(10 + stored), &tags, false)) {

		Test_assert(t, "unsync title", textEq(tags.title, "x\xC3\xBF" "y"));
		Test_assert(t, "unsync second frame", textEq(tags.album, "Album"));

		Tags_clear(&tags, t->alloc);
	}

	//v2.3 compression and encryption flags make a frame unreadable: the frame is skipped, the tag is not.
	U64 body = 0;

	body += writeFrame(file + 10 + body, "TALB", "\x03" "junk", 5, false, 0x80);    //compressed
	body += writeTextFrame(file + 10 + body, "TIT2", 3, "Still Read", false);
	writeTagHeader(file, 3, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v23 compressed skipped", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "compressed frame no album", tags.album == NULL);
		Test_assert(t, "frame after compressed read", textEq(tags.title, "Still Read"));

		Tags_clear(&tags, t->alloc);
	}

	//A v2.3 tag with both flags: the extended header is part of the unsynchronised body, and the 0xFF 0x00
	// pair inside it collapses before the extended header and the frames are read.
	U8 extSem[64] = { 0 };

	putBE32(extSem, 6);    //Extended header size, excluding its own four bytes
	extSem[4] = 0;                       //Flag bytes
	extSem[5] = 0; extSem[6] = 2;        //Padding size
	extSem[7] = 0xFF; extSem[8] = 'A';   //The padding carries the 0xFF the sync stuffs behind

	const U64 extSemFrame = writeTextFrame(extSem + 10, "TIT2", 3, "After Unsync", false);

	body = 0;
	body += syncBytes(extSem, 10 + extSemFrame, file + 10);

	writeTagHeader(file, 3, 0xC0, body);

	tags = {};

	if(readMp3Bytes(t, "v23 unsync ext header", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "unsync ext title", textEq(tags.title, "After Unsync"));

		Tags_clear(&tags, t->alloc);
	}
}
