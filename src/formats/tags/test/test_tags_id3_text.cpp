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

//formats/tags/test/test_tags_id3_text.cpp

//ID3v2 text frames, encodings, the genre table, track and disc parsing and the ID3v1 region.

#include "test_tags_shared.h"

extern "C" void Test_TagsGenreTable(Test *t) {

	Test_setModule(t, "Tags ID3v1 genre table");

	Test_assert(t, "0 blues", textEq(Tags_id3v1Genre(0), "Blues"));
	Test_assert(t, "17 rock", textEq(Tags_id3v1Genre(17), "Rock"));
	Test_assert(t, "79 hard rock", textEq(Tags_id3v1Genre(79), "Hard Rock"));
	Test_assert(t, "80 folk", textEq(Tags_id3v1Genre(80), "Folk"));
	Test_assert(t, "148 abstract", textEq(Tags_id3v1Genre(148), "Abstract"));
	Test_assert(t, "191 psybient", textEq(Tags_id3v1Genre(191), "Psybient"));
	Test_assert(t, "192 past the table", Tags_id3v1Genre(192) == NULL);
	Test_assert(t, "255 unset", Tags_id3v1Genre(255) == NULL);
}

extern "C" void Test_TagsMp3Id3v2Frames(Test *t) {

	Test_setModule(t, "Tags ID3v2.3 frames");

	U8 file[512] = { 0 };
	U64 body = 0;

	body += writeTextFrame(file + 10 + body, "TIT2", 3, "Rapture", false);
	body += writeTextFrame(file + 10 + body, "TPE1", 3, "Miya", false);
	body += writeTextFrame(file + 10 + body, "TPE2", 3, "The Miya", false);
	body += writeTextFrame(file + 10 + body, "TALB", 3, "Isolation", false);
	body += writeTextFrame(file + 10 + body, "TCOM", 3, "Composer X", false);
	body += writeTextFrame(file + 10 + body, "TCON", 3, "(17)", false);
	body += writeTextFrame(file + 10 + body, "TYER", 3, "1997", false);
	body += writeTextFrame(file + 10 + body, "TRCK", 3, "12/14", false);
	body += writeTextFrame(file + 10 + body, "TPOS", 3, "2 of 3", false);

	//A second TIT2: the first frame wins.

	body += writeTextFrame(file + 10 + body, "TIT2", 3, "Second", false);

	//An unknown frame is skipped, not a failure.

	const U8 txxx[] = { 3, 'd', 'e', 's', 'c', 0x00, 'v', 'a', 'l', 'u', 'e' };

	body += writeFrame(file + 10 + body, "TXXX", txxx, sizeof(txxx), false, 0);

	writeTagHeader(file, 3, 0, body);
	Buffer_memcpy(Buffer_createRef(file + 10 + body, 4), Buffer_createRefConst(mp3Sync, 4));

	Tags tags = {};

	if(readMp3Bytes(t, "v23 read", file, paddedRegion(10 + body + 4), &tags, false)) {

		Test_assert(t, "title", textEq(tags.title, "Rapture"));
		Test_assert(t, "artist", textEq(tags.artist, "Miya"));
		Test_assert(t, "album artist", textEq(tags.albumArtist, "The Miya"));
		Test_assert(t, "album", textEq(tags.album, "Isolation"));
		Test_assert(t, "composer", textEq(tags.composer, "Composer X"));
		Test_assert(t, "genre from table", textEq(tags.genre, "Rock"));
		Test_assert(t, "year", tags.year == 1997);
		Test_assert(t, "track", tags.trackNumber == 12 && tags.trackTotal == 14);
		Test_assert(t, "disc of", tags.discNumber == 2 && tags.discTotal == 3);
		Test_assert(t, "no pictures", tags.pictureCount == 0);
		Test_assert(t, "not empty", !Tags_isEmpty(&tags));

		Tags_clear(&tags, t->alloc);
		Test_assert(t, "cleared", Tags_isEmpty(&tags));
	}

	//A genre that is not a reference is kept as text.

	body = 0;
	body += writeTextFrame(file + 10 + body, "TCON", 3, "Post-metal", false);
	writeTagHeader(file, 3, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v23 genre text", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "genre text", textEq(tags.genre, "Post-metal"));
		Tags_clear(&tags, t->alloc);
	}

	//Padding after the frames: the walk stops at the first zero frame id, the rest of the tag is zeroes.

	body = 0;
	body += writeTextFrame(file + 10 + body, "TIT2", 3, "Padded", false);
	body += 6;

	writeTagHeader(file, 3, 0, body);

	tags = {};

	if(readMp3Bytes(t, "v23 padding", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "padding title", textEq(tags.title, "Padded"));
		Test_assert(t, "padding no second frame", tags.album == NULL);
		Tags_clear(&tags, t->alloc);
	}

	//A v2.3 tag with an extended header: the size covers the extension, the frames start behind it.
	//The v2.3 extended header size excludes its own four bytes.

	U8 extBody[4 + 6 + 32];

	putBE32(extBody, 6);

	const U64 extFrame = writeTextFrame(extBody + 4 + 6, "TIT2", 3, "After Ext", false);

	writeTagHeader(file, 3, 0x40, 4 + 6 + extFrame);
	Buffer_memcpy(Buffer_createRef(file + 10, 4 + 6 + extFrame),
		Buffer_createRefConst(extBody, 4 + 6 + extFrame)
	);

	tags = {};

	if(readMp3Bytes(t, "v23 extended header", file, paddedRegion(10 + 4 + 6 + extFrame), &tags, false)) {

		Test_assert(t, "title past ext", textEq(tags.title, "After Ext"));
		Tags_clear(&tags, t->alloc);
	}

	//Track numbers are U16 fields: a value past 65535 stays unset, like an unparsable one, the total too.

	const struct { const C8 *text; U16 number, total; } tracks[] = {

		{ "65535", 65535, 0 },
		{ "65536", 0, 0 },
		{ "70000", 0, 0 },
		{ "3/65535", 3, 65535 },
		{ "3/65536", 3, 0 },
		{ "3/70000", 3, 0 },
	};

	U64 badCount = 0;

	for (U64 i = 0; i < sizeof(tracks) / sizeof(tracks[0]); ++i) {

		body = 0;
		body += writeTextFrame(file + 10 + body, "TRCK", 3, tracks[i].text, false);
		writeTagHeader(file, 3, 0, body);

		tags = {};

		if(readMp3Bytes(t, tracks[i].text, file, paddedRegion(10 + body), &tags, false)) {

			if (tags.trackNumber != tracks[i].number)
				++badCount;

			if (tags.trackTotal != tracks[i].total)
				++badCount;

			Tags_clear(&tags, t->alloc);
		}
	}

	Test_assert(t, "track numbers parsed", badCount == 0);

	//First-wins is by the explicit set flag, not by 0 or NULL: an empty TIT2, a TRCK "0" or garbage
	// and an unparsable year still count as the first of their kind, so a later duplicate is skipped.

	const struct { const C8 *id, *first, *second; U64 check; } firstWins[] = {

		{ "TIT2", "", "Second", 0 },
		{ "TRCK", "0", "5", 1 },
		{ "TRCK", "abc", "5", 1 },
		{ "TYER", "abcd", "1999", 2 },
	};

	badCount = 0;

	for (U64 i = 0; i < sizeof(firstWins) / sizeof(firstWins[0]); ++i) {

		body = 0;
		body += writeTextFrame(file + 10 + body, firstWins[i].id, 3, firstWins[i].first, false);
		body += writeTextFrame(file + 10 + body, firstWins[i].id, 3, firstWins[i].second, false);
		writeTagHeader(file, 3, 0, body);

		tags = {};

		if(readMp3Bytes(t, firstWins[i].first, file, paddedRegion(10 + body), &tags, false)) {

			switch (firstWins[i].check) {

				case 0: if (!textEq(tags.title, ""))
					++badCount;
				break;

				case 1: if (tags.trackNumber != 0)
					++badCount;
				break;

				default: if (tags.year != 0)
					++badCount;
				break;
			}

			Tags_clear(&tags, t->alloc);
		}
	}

	Test_assert(t, "first of its kind wins", badCount == 0);

	//A frame past the 16 MiB reader limit: the walk skips it on size alone and keeps going, so the frames
	// behind it are read. The fixture lives on the heap; the suite leak check covers the buffer.

	const U64 hugeData = 16 * 1024 * 1024 + 1;    //one byte past the reader limit, see tags_internal.h
	const U64 hugeTotal = 10 + 10 + hugeData + 17 + 21;

	Buffer hugeBuf = Buffer_createNull();
	Error hugeErr = Error_none();

	if(!Test_assert(t, "huge frame alloc", t->alloc->alloc(t->alloc->ptr, hugeTotal, &hugeBuf, &hugeErr)))
		return;

	U8 *huge = (U8*) hugeBuf.ptrNonConst;
	U64 pos = 0;

	writeFrameHeader(huge + 10, "TIT2", hugeData, false, 0);
	pos += 10 + hugeData;    //header plus the data area the size claims; never looked at

	pos += writeTextFrame(huge + 10 + pos, "TIT2", 3, "Second", false);
	pos += writeTextFrame(huge + 10 + pos, "TCOM", 3, "Composer X", false);

	writeTagHeader(huge, 3, 0, pos);

	Tags hugeTags = {};

	if(readMp3Bytes(t, "frame past 16 MiB skipped", huge, hugeTotal, &hugeTags, false)) {

		Test_assert(t, "huge frame skipped", textEq(hugeTags.title, "Second"));
		Test_assert(t, "frame after the cap read", textEq(hugeTags.composer, "Composer X"));

		Tags_clear(&hugeTags, t->alloc);
	}

	t->alloc->free(t->alloc->ptr, hugeBuf);
}

extern "C" void Test_TagsMp3ManyFrames(Test *t) {

	Test_setModule(t, "Tags ID3v2.3 many frames");

	//10000 TIT2 frames: the first title wins, the walk survives every one of them, and the frame behind
	// the last one is still read. The fixture lives on the heap; the suite leak check covers the buffer.

	const U64 count = 10000;
	const U64 body = 16 + (count - 1) * 15 + 21;    //First, 9999 times Rest, then Composer X
	const U64 total = 10 + body;

	Buffer fileBuf = Buffer_createNull();
	Error fileErr = Error_none();

	if(!Test_assert(t, "many frames alloc", t->alloc->alloc(t->alloc->ptr, total, &fileBuf, &fileErr)))
		return;

	U8 *file = (U8*) fileBuf.ptrNonConst;
	U64 pos = 0;

	pos += writeTextFrame(file + 10 + pos, "TIT2", 3, "First", false);

	for (U64 i = 1; i < count; ++i)
		pos += writeTextFrame(file + 10 + pos, "TIT2", 3, "Rest", false);

	pos += writeTextFrame(file + 10 + pos, "TCOM", 3, "Composer X", false);

	writeTagHeader(file, 3, 0, pos);

	Tags tags = {};

	if(readMp3Bytes(t, "ten thousand frames", file, total, &tags, false)) {

		Test_assert(t, "first of ten thousand wins", textEq(tags.title, "First"));
		Test_assert(t, "frame after ten thousand read", textEq(tags.composer, "Composer X"));

		Tags_clear(&tags, t->alloc);
	}

	t->alloc->free(t->alloc->ptr, fileBuf);
}

extern "C" void Test_TagsMp3Encodings(Test *t) {

	Test_setModule(t, "Tags ID3 text encodings");

	//One row per encoding check: a TIT2 carrying the payload below, read back through its encoding byte.
	//Every row decodes to caf + U+00E9, except the pair row (an astral character plus ASCII) and the BOM-less row.

	const U8 encLatin1[] = { 0, 'c', 'a', 'f', 0xE9 };
	const U8 encUtf16LeBom[] = { 1, 0xFF, 0xFE, 'c', 0, 'a', 0, 'f', 0, 0xE9, 0 };
	const U8 encUtf16BeBom[] = { 1, 0xFE, 0xFF, 0, 'c', 0, 'a', 0, 'f', 0, 0xE9 };
	const U8 encUtf16Be[] = { 2, 0, 'c', 0, 'a', 0, 'f', 0, 0xE9 };
	const U8 encSurrogates[] = { 1, 0xFF, 0xFE, 0x3D, 0xD8, 0x49, 0xDE, 'x', 0 };
	const U8 encUtf16NoBom[] = { 1, 'c', 0, 'a', 0 };

	const struct { const C8 *name; const U8 *payload; U64 payloadLength; const C8 *expected; } encodings[] = {

		{ "latin1", encLatin1, sizeof(encLatin1), "caf\xC3\xA9" },
		{ "utf16 bom le", encUtf16LeBom, sizeof(encUtf16LeBom), "caf\xC3\xA9" },
		{ "utf16 bom be", encUtf16BeBom, sizeof(encUtf16BeBom), "caf\xC3\xA9" },
		{ "utf16 be", encUtf16Be, sizeof(encUtf16Be), "caf\xC3\xA9" },
		{ "utf16 surrogate pair", encSurrogates, sizeof(encSurrogates), "\xF0\x9F\x99\x89x" },
		{ "utf16 no bom", encUtf16NoBom, sizeof(encUtf16NoBom), "ca" },
	};

	U8 file[512] = { 0 };
	Tags tags = {};

	U64 badCount = 0;

	for (U64 i = 0; i < sizeof(encodings) / sizeof(encodings[0]); ++i) {

		const U64 written = writeFrame(file + 10, "TIT2",
			encodings[i].payload, encodings[i].payloadLength, false, 0
		);

		writeTagHeader(file, 3, 0, written);

		tags = {};

		if(!readMp3Bytes(t, encodings[i].name, file, paddedRegion(10 + written), &tags, false))
			continue;

		if (!textEq(tags.title, encodings[i].expected))
			++badCount;

		Tags_clear(&tags, t->alloc);
	}

	Test_assert(t, "titles decoded", badCount == 0);

	//A bad text frame is skipped, not refused: the frame is absent, the tag keeps walking and the
	// fields behind it are read. One row per refusal reason, the same rule in all four encodings.

	const U8 loneSurrogate[] = { 1, 0xFF, 0xFE, 0x3D, 0xD8, 'x', 0 };
	const U8 oddUtf16[] = { 2, 0, 'c', 'd' };
	const U8 utf16Control[] = { 1, 0xFF, 0xFE, 'c', 0, 0x01, 0, 0 };
	const U8 unknownEncoding[] = { 4, 'c', 0 };
	const U8 latin1Control[] = { 0, 'a', 0x01, 'b' };
	const U8 utf8Control[] = { 3, 'a', 0x01, 'b' };

	const struct { const C8 *name; const U8 *payload; U64 payloadLength; } refusals[] = {

		{ "lone surrogate skipped", loneSurrogate, sizeof(loneSurrogate) },
		{ "odd utf16 skipped", oddUtf16, sizeof(oddUtf16) },
		{ "utf16 control skipped", utf16Control, sizeof(utf16Control) },
		{ "unknown encoding skipped", unknownEncoding, sizeof(unknownEncoding) },
		{ "latin1 control skipped", latin1Control, sizeof(latin1Control) },
		{ "utf8 control skipped", utf8Control, sizeof(utf8Control) },
	};

	badCount = 0;

	for (U64 i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i) {

		const U64 bad = writeFrame(file + 10, "TIT2", refusals[i].payload, refusals[i].payloadLength, false, 0);
		const U64 album = writeTextFrame(file + 10 + bad, "TALB", 3, "Isolation", false);

		writeTagHeader(file, 3, 0, bad + album);

		tags = {};

		if(readMp3Bytes(t, refusals[i].name, file, paddedRegion(10 + bad + album), &tags, false)) {

			if (tags.title != NULL)
				++badCount;

			if (!textEq(tags.album, "Isolation"))
				++badCount;

			Tags_clear(&tags, t->alloc);
		}
	}

	Test_assert(t, "refused frames skipped", badCount == 0);
}

extern "C" void Test_TagsMp3Id3v1(Test *t) {

	Test_setModule(t, "Tags ID3v1");

	//A v1.1 tag: comment byte 28 zero and byte 29 non-zero carries the track number.

	U8 file[128] = { 0 };

	for (U64 i = 0; i < 128; ++i)
		file[i] = ' ';

	Buffer_memcpy(Buffer_createRef(file, 3), Buffer_createRefConst("TAG", 3));
	Buffer_memcpy(Buffer_createRef(file + 3, 5), Buffer_createRefConst("Title", 5));
	Buffer_memcpy(Buffer_createRef(file + 33, 6), Buffer_createRefConst("Artist", 6));
	Buffer_memcpy(Buffer_createRef(file + 63, 5), Buffer_createRefConst("Album", 5));
	Buffer_memcpy(Buffer_createRef(file + 93, 4), Buffer_createRefConst("1985", 4));
	Buffer_memcpy(Buffer_createRef(file + 97, 5), Buffer_createRefConst("Great", 5));
	file[97 + 28] = 0x00;
	file[97 + 29] = 7;
	file[127] = 17;

	Tags tags = {};

	if(readMp3Bytes(t, "v1.1 read", file, 128, &tags, false)) {

		Test_assert(t, "v1 title", textEq(tags.title, "Title"));
		Test_assert(t, "v1 artist", textEq(tags.artist, "Artist"));
		Test_assert(t, "v1 album", textEq(tags.album, "Album"));
		Test_assert(t, "v1 comment trimmed", textEq(tags.comment, "Great"));
		Test_assert(t, "v1 year", tags.year == 1985);
		Test_assert(t, "v1.1 track", tags.trackNumber == 7 && tags.trackTotal == 0);
		Test_assert(t, "v1 genre", textEq(tags.genre, "Rock"));

		Tags_clear(&tags, t->alloc);
	}

	//Genre 255 means unset; without the v1.1 marker the whole comment field stays text and there is no track.

	file[127] = 255;
	file[97 + 28] = 'x';

	tags = {};

	if(readMp3Bytes(t, "v1.0 read", file, 128, &tags, false)) {

		Test_assert(t, "v1 genre unset", tags.genre == NULL);
		Test_assert(t, "v1.0 no track", tags.trackNumber == 0);

		Tags_clear(&tags, t->alloc);
	}

	//A region shorter than 128 bytes has no ID3v1 trailer: the read answers success with no fields rather
	// than refusing, a region with no tag at all is a success with an empty Tags.

	oxc::RefPtr<MemoryStream> stream;

	if(bytesStream(t, file, 128, stream)) {

		Tags later = {};
		Error err = Error_none();

		const Bool ok = Tags_readMp3(stream.handle(), 64, 64, t->alloc, &later, &err);

		Test_assert(t, "v1 short region untagged", ok && Tags_isEmpty(&later));
	}

	//An ID3v2 tag in a region below the 128-byte slot: the tag is read, the region simply carries no ID3v1.

	U8 small[100] = { 0 };

	const U64 smallFrame = writeTextFrame(small + 10, "TIT2", 3, "Small Region", false);
	writeTagHeader(small, 3, 0, smallFrame);

	Tags smallTags = {};

	if(readMp3Bytes(t, "v2 in 100 byte region", small, sizeof(small), &smallTags, false)) {

		Test_assert(t, "small region title", textEq(smallTags.title, "Small Region"));

		Tags_clear(&smallTags, t->alloc);
	}

	//An empty space-filled tag: every field trims away and the tag reads as empty.

	for (U64 i = 3; i < 128; ++i)
		file[i] = ' ';

	file[127] = 255;    //Genre unset: a space here is genre 32, which is a real entry

	tags = {};

	if(readMp3Bytes(t, "v1 empty fields", file, 128, &tags, false)) {

		Test_assert(t, "v1 empty", Tags_isEmpty(&tags));
		Tags_clear(&tags, t->alloc);
	}

	//v2 first, v1 fills the gaps: the v2 title wins, the rest comes from v1.

	U8 both[10 + 32 + 128] = { 0 };

	const U64 frame = writeTextFrame(both + 10, "TIT2", 3, "V2Title", false);
	writeTagHeader(both, 3, 0, frame);

	for (U64 i = 0; i < 128; ++i)
		both[10 + frame + i] = ' ';

	U8 *v1 = both + 10 + frame;

	Buffer_memcpy(Buffer_createRef(v1, 3), Buffer_createRefConst("TAG", 3));
	Buffer_memcpy(Buffer_createRef(v1 + 3, 7), Buffer_createRefConst("V1Title", 7));
	Buffer_memcpy(Buffer_createRef(v1 + 33, 8), Buffer_createRefConst("V1Artist", 8));
	Buffer_memcpy(Buffer_createRef(v1 + 93, 4), Buffer_createRefConst("1977", 4));
	v1[127] = 0;

	Tags merged = {};

	if(readMp3Bytes(t, "v2 v1 merge", both, 10 + frame + 128, &merged, false)) {

		Test_assert(t, "v2 title wins", textEq(merged.title, "V2Title"));
		Test_assert(t, "v1 fills artist", textEq(merged.artist, "V1Artist"));
		Test_assert(t, "v1 fills year", merged.year == 1977);
		Test_assert(t, "v1 fills genre", textEq(merged.genre, "Blues"));

		Tags_clear(&merged, t->alloc);
	}

	//An ID3v2 tag that reaches into the 128-byte ID3v1 slot: the trailer would overlap the tag, so it is
	// skipped and none of its fields surface.

	U8 overlap[200] = { 0 };

	writeTagHeader(overlap, 3, 0, 80);    //the tag covers [0, 90); the trailer slot starts at 72

	overlap[200 - 128] = 'T'; overlap[200 - 128 + 1] = 'A'; overlap[200 - 128 + 2] = 'G';
	Buffer_memcpy(Buffer_createRef(overlap + 200 - 128 + 3, 7), Buffer_createRefConst("V1Title", 7));

	Tags overlapTags = {};

	if(readMp3Bytes(t, "v1 skipped on overlap", overlap, sizeof(overlap), &overlapTags, false)) {

		Test_assert(t, "overlap tag empty", Tags_isEmpty(&overlapTags));
		Tags_clear(&overlapTags, t->alloc);
	}
}
