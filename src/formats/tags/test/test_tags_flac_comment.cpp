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

//formats/tags/test/test_tags_flac_comment.cpp

//FLAC STREAMINFO, Vorbis comment and PICTURE blocks.

#include "test_tags_shared.h"

extern "C" void Test_TagsFlacStreamInfo(Test *t) {

	Test_setModule(t, "Tags FLAC STREAMINFO");

	//A STREAMINFO carrying 44100 Hz, stereo, 16 bit, and the 36-bit sample count 0xFEDCBA987.
	U8 file[4 + 4 + 34] = { 0 };

	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));
	writeBlockHeader(file + 4, true, 0, 34);
	writeStreamInfo(file + 8, 44100, 2, 16, 0xFEDCBA987ULL);

	FlacStreamInfo info = {};
	Tags tags = {};

	if(readFlacBytes(t, "streaminfo read", file, sizeof(file), &tags, &info, false)) {

		Test_assert(t, "sample rate", info.sampleRate == 44100);
		Test_assert(t, "channels", info.channels == 2);
		Test_assert(t, "bits", info.bitsPerSample == 16);
		Test_assert(t, "total samples", info.totalSamples == 0xFEDCBA987ULL);
		Test_assert(t, "no tags", Tags_isEmpty(&tags));

		Tags_clear(&tags, t->alloc);
	}

	//The 36-bit maximum of total samples, six channels of 24 bit, and a NULL infoOut.
	writeStreamInfo(file + 8, 48000, 6, 24, 0xFFFFFFFFFULL);

	if(readFlacBytes(t, "streaminfo wide", file, sizeof(file), &tags, NULL, false)) {
		Test_assert(t, "null infoOut leaves info alone", info.totalSamples == 0xFEDCBA987ULL);
		Test_assert(t, "wide tags empty", Tags_isEmpty(&tags));
		Tags_clear(&tags, t->alloc);
	}

	//A too-small STREAMINFO block is refused rather than read past.
	U8 tiny[4 + 4 + 10] = { 0 };

	Buffer_memcpy(Buffer_createRef(tiny, 4), Buffer_createRefConst("fLaC", 4));
	writeBlockHeader(tiny + 4, true, 0, 10);

	readFlacBytes(t, "streaminfo too small", tiny, sizeof(tiny), &tags, NULL, true);

	//infoOut is written only on success: a read that refuses mid-walk leaves the caller's info zeroed,
	// never a half-filled struct.

	U8 badInfo[4 + 4 + 34 + 4] = { 0 };

	Buffer_memcpy(Buffer_createRef(badInfo, 4), Buffer_createRefConst("fLaC", 4));
	writeBlockHeader(badInfo + 4, false, 0, 34);    //Not last: the walk must reach the block below
	writeStreamInfo(badInfo + 8, 44100, 2, 16, 1000);
	writeBlockHeader(badInfo + 42, true, 4, 100);    //A block that claims 100 bytes the file lacks

	FlacStreamInfo badOut = { 0 };
	badOut.sampleRate = 12345;    //Garbage a refused read must zero

	Tags badTags = {};

	readFlacBytes(t, "info zeroed on refusal", badInfo, sizeof(badInfo), &badTags, &badOut, true);

	Test_assert(t, "info zero after refusal", badOut.sampleRate == 0);
}

extern "C" void Test_TagsFlacVorbisComment(Test *t) {

	Test_setModule(t, "Tags FLAC Vorbis comment");

	U8 si[34];

	writeStreamInfo(si, 44100, 2, 16, 1000);

	//Vendor "OxC3" and fourteen entries: the known keys, a lowercase key, a duplicate (first wins),
	// two malformed entries (skipped) and one unknown key (ignored).
	U8 vc[512] = { 0 };
	U64 v = 0;

	putLE32(vc, 4);    //Vendor length
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;

	const U64 countPos = v;

	v += 4;    //Comment count, filled below

	v += writeCommentEntry(vc + v, "TITLE=Song");
	v += writeCommentEntry(vc + v, "ARTIST=Band");
	v += writeCommentEntry(vc + v, "ALBUMARTIST=Album Band");
	v += writeCommentEntry(vc + v, "ALBUM=Album");
	v += writeCommentEntry(vc + v, "genre=Rock");    //Keys are case insensitive
	v += writeCommentEntry(vc + v, "COMPOSER=Comp");
	v += writeCommentEntry(vc + v, "comment=Hi");
	v += writeCommentEntry(vc + v, "DATE=1999-01-01");
	v += writeCommentEntry(vc + v, "TRACKNUMBER=5/11");
	v += writeCommentEntry(vc + v, "DISCNUMBER=1 of 2");
	v += writeCommentEntry(vc + v, "TITLE=Second");    //Duplicate: the first entry wins
	v += writeCommentEntry(vc + v, "NOEQUALSIGN");    //Malformed: skipped
	v += writeCommentEntry(vc + v, "=novalue");    //Empty key: skipped
	v += writeCommentEntry(vc + v, "UNKNOWNKEY=whatever");    //Unknown to this struct: ignored

	putLE32(vc + countPos, 14);

	//A padding block and an application block sit between STREAMINFO and the comment; both are skipped.
	const U8 app[] = { 'O', 'x', 'C', '3', 0, 0 };

	U8 file[1024] = { 0 };

	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));

	U64 pos = 4;

	pos += writeBlock(file + pos, false, 0, si, 34);
	pos += writeBlock(file + pos, false, 1, NULL, 16);    //PADDING
	pos += writeBlock(file + pos, false, 2, app, sizeof(app));    //APPLICATION
	pos += writeBlock(file + pos, true, 4, vc, v);    //VORBIS_COMMENT

	Tags tags = {};

	if(readFlacBytes(t, "comment read", file, pos, &tags, NULL, false)) {

		Test_assert(t, "title", textEq(tags.title, "Song"));
		Test_assert(t, "artist", textEq(tags.artist, "Band"));
		Test_assert(t, "album artist", textEq(tags.albumArtist, "Album Band"));
		Test_assert(t, "album", textEq(tags.album, "Album"));
		Test_assert(t, "genre lowercase key", textEq(tags.genre, "Rock"));
		Test_assert(t, "composer", textEq(tags.composer, "Comp"));
		Test_assert(t, "comment lowercase key", textEq(tags.comment, "Hi"));
		Test_assert(t, "date year", tags.year == 1999);
		Test_assert(t, "track", tags.trackNumber == 5 && tags.trackTotal == 11);
		Test_assert(t, "disc of", tags.discNumber == 1 && tags.discTotal == 2);
		Test_assert(t, "no pictures", tags.pictures.length == 0);
		Test_assert(t, "not empty", !Tags_isEmpty(&tags));

		Tags_clear(&tags, t->alloc);
		Test_assert(t, "cleared", Tags_isEmpty(&tags));
	}

	//Track numbers are U16 fields: a value past 65535 stays unset, like an unparsable one, the total too.

	const struct { const C8 *text; U16 number, total; } tracks[] = {

		{ "TRACKNUMBER=65535", 65535, 0 },
		{ "TRACKNUMBER=65536", 0, 0 },
		{ "TRACKNUMBER=70000", 0, 0 },
		{ "TRACKNUMBER=3/65535", 3, 65535 },
		{ "TRACKNUMBER=3/65536", 3, 0 },
		{ "TRACKNUMBER=3/70000", 3, 0 },
	};

	U64 badCount = 0;

	for(U64 i = 0; i < sizeof(tracks) / sizeof(tracks[0]); ++i) {

		v = 0;
		putLE32(vc, 0);    //No vendor
		v += 4;
		putLE32(vc + v, 1);
		v += 4;
		v += writeCommentEntry(vc + v, tracks[i].text);

		writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

		tags = {};

		if(readFlacBytes(t, tracks[i].text, file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {

			if(tags.trackNumber != tracks[i].number)
				++badCount;
			if(tags.trackTotal != tracks[i].total)
				++badCount;

			Tags_clear(&tags, t->alloc);
		}
	}

	Test_assert(t, "track numbers parsed", badCount == 0);

	//YEAR as the only date key, written over the padding block: STREAMINFO now ends the chain.
	v = 0;
	putLE32(vc, 0);    //No vendor
	v += 4;
	putLE32(vc + v, 1);
	v += 4;
	v += writeCommentEntry(vc + v, "YEAR=2020");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "year only", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "year from YEAR", tags.year == 2020);
		Test_assert(t, "nothing else", tags.title == NULL && tags.artist == NULL);
		Tags_clear(&tags, t->alloc);
	}

	//A comment block that only carries a vendor: empty tags, still success.
	v = 0;
	putLE32(vc + v, 2);    //Vendor length
	v += 4;
	vc[v++] = 'o';
	vc[v++] = 'k';
	putLE32(vc + v, 0);    //No entries
	v += 4;

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "vendor only", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "vendor only empty", Tags_isEmpty(&tags));
		Tags_clear(&tags, t->alloc);
	}

	//A comment count that promises more entries than the block carries: once the entries are spent the
	// block is out of room for the next count field, so the walk refuses instead of reading past.
	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 3);    //Count says three
	v += 4;
	v += writeCommentEntry(vc + v, "TITLE=x");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	readFlacBytes(t, "comment count past block", file, 4 + 4 + 34 + 4 + v, &tags, NULL, true);

	//An entry length that runs past the block is refused rather than read past.
	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 1);    //One entry
	v += 4;
	putLE32(vc + v, 0xFFFF);    //Entry length far past the block
	v += 4;

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	readFlacBytes(t, "entry length past block", file, 4 + 4 + 34 + 4 + v, &tags, NULL, true);

	//TRACKTOTAL and TOTALTRACKS map to the track total, the first one wins; DISCTOTAL maps to the disc total.

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 5);    //Five entries
	v += 4;
	v += writeCommentEntry(vc + v, "TRACKNUMBER=3");
	v += writeCommentEntry(vc + v, "TRACKTOTAL=9");
	v += writeCommentEntry(vc + v, "TOTALTRACKS=12");
	v += writeCommentEntry(vc + v, "DISCNUMBER=1");
	v += writeCommentEntry(vc + v, "DISCTOTAL=3");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "disc and track totals", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "track total first wins", tags.trackNumber == 3 && tags.trackTotal == 9);
		Test_assert(t, "disc total mapped", tags.discNumber == 1 && tags.discTotal == 3);
		Tags_clear(&tags, t->alloc);
	}

	//A value that is not valid UTF-8: the field is skipped, the rest of the block is read.

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 2);    //Two entries
	v += 4;
	v += writeCommentEntry(vc + v, "TITLE=Real");
	v += writeCommentEntry(vc + v, "COMMENT=\xFF");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "invalid utf8 value skipped", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "invalid value skipped", tags.comment == NULL);
		Test_assert(t, "valid value read", textEq(tags.title, "Real"));
		Tags_clear(&tags, t->alloc);
	}

	//Length fields of 0xFFFFFFFF: every one is refused cleanly rather than wrapping or reading past.

	v = 0;
	putLE32(vc, 0xFFFFFFFF);    //Vendor length
	v += 4;

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	readFlacBytes(t, "vendor length ffffffff refused", file, 4 + 4 + 34 + 4 + v, &tags, NULL, true);

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 0xFFFFFFFF);    //Comment count
	v += 4;

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	readFlacBytes(t, "comment count ffffffff refused", file, 4 + 4 + 34 + 4 + v, &tags, NULL, true);

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 1);    //One entry
	v += 4;
	putLE32(vc + v, 0xFFFFFFFF);    //Entry length
	v += 4;

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	readFlacBytes(t, "entry length ffffffff refused", file, 4 + 4 + 34 + 4 + v, &tags, NULL, true);

	//A total written before its number: the bare number entry must not clear the total already set.

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 4);    //Four entries
	v += 4;
	v += writeCommentEntry(vc + v, "TRACKTOTAL=12");
	v += writeCommentEntry(vc + v, "TRACKNUMBER=3");
	v += writeCommentEntry(vc + v, "DISCTOTAL=2");
	v += writeCommentEntry(vc + v, "DISCNUMBER=1");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "totals before numbers kept", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "track kept with total", tags.trackNumber == 3 && tags.trackTotal == 12);
		Test_assert(t, "disc kept with total", tags.discNumber == 1 && tags.discTotal == 2);
		Tags_clear(&tags, t->alloc);
	}

	//The same pair the other way round: the number first, the total after.

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 4);    //Four entries
	v += 4;
	v += writeCommentEntry(vc + v, "TRACKNUMBER=3");
	v += writeCommentEntry(vc + v, "TRACKTOTAL=12");
	v += writeCommentEntry(vc + v, "DISCNUMBER=1");
	v += writeCommentEntry(vc + v, "DISCTOTAL=2");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "numbers before totals kept", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "track kept with total", tags.trackNumber == 3 && tags.trackTotal == 12);
		Test_assert(t, "disc kept with total", tags.discNumber == 1 && tags.discTotal == 2);
		Tags_clear(&tags, t->alloc);
	}

	//First-wins by the set flag, not by the value: a track number of zero is still the first of its
	// kind, so the later entry is not decoded.

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 2);    //Two entries
	v += 4;
	v += writeCommentEntry(vc + v, "TRACKNUMBER=0");
	v += writeCommentEntry(vc + v, "TRACKNUMBER=5");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "first track number wins", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "track zero kept", tags.trackNumber == 0);
		Tags_clear(&tags, t->alloc);
	}

	//An unparsable date is still the first of its kind: the set flag counts, so the parsable
	// duplicate after it is not decoded.

	v = 0;
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 2);    //Two entries
	v += 4;
	v += writeCommentEntry(vc + v, "DATE=abcd");
	v += writeCommentEntry(vc + v, "DATE=1999");

	writeBlock(file + 4 + 4 + 34, true, 4, vc, v);

	if(readFlacBytes(t, "first date wins", file, 4 + 4 + 34 + 4 + v, &tags, NULL, false)) {
		Test_assert(t, "year zero kept", tags.year == 0);
		Tags_clear(&tags, t->alloc);
	}
}

extern "C" void Test_TagsFlacPicture(Test *t) {

	Test_setModule(t, "Tags FLAC PICTURE");

	//The picture bodies: Media with PNG data, CoverFront with JPEG data, a "-->" reference (not embedded
	// art) and a picture with no data bytes.
	const U8 png[] = { 0x89, 'P', 'N', 'G' };
	const U8 jpg[] = { 0xFF, 0xD8 };
	U8 si[34];
	U8 pic[256] = { 0 };
	U8 pic2[64] = { 0 };
	U8 picRef[64] = { 0 };
	U8 picEmpty[64] = { 0 };

	writeStreamInfo(si, 44100, 2, 16, 0);

	const U64 p = writePicture(pic, 6, "image/png", "cover", 100, 200, 8, 0, png, sizeof(png));
	const U64 p2 = writePicture(pic2, 3, "image/jpeg", "", 0, 0, 0, 0, jpg, sizeof(jpg));
	const U64 pr = writePicture(picRef, 3, "-->", "", 0, 0, 0, 0, "\x00", 1);
	const U64 pe = writePicture(picEmpty, 3, "image/png", "", 16, 16, 0, 0, NULL, 0);

	U8 file[1024] = { 0 };

	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));

	U64 pos = 4;

	pos += writeBlock(file + pos, false, 0, si, 34);
	pos += writeBlock(file + pos, false, 6, pic, p);
	pos += writeBlock(file + pos, false, 6, pic2, p2);
	pos += writeBlock(file + pos, true, 6, picRef, pr);

	Tags tags = {};

	if(readFlacBytes(t, "pictures read", file, pos, &tags, NULL, false)) {

		Test_assert(t, "two pictures", tags.pictures.length == 2);    //The "-->" reference is skipped

		if(tags.pictures.length == 2) {

			Test_assert(t, "picture 0 type", tags.pictures.ptr[0].type == ETagPictureType_Media);
			Test_assert(t, "picture 0 mime", textEq(tags.pictures.ptr[0].mime, "image/png"));
			Test_assert(t, "picture 0 desc", textEq(tags.pictures.ptr[0].description, "cover"));
			Test_assert(t, "picture 0 geometry",
				tags.pictures.ptr[0].width == 100 && tags.pictures.ptr[0].height == 200 &&
				tags.pictures.ptr[0].colorDepth == 8 && tags.pictures.ptr[0].colorsUsed == 0
			);

			Test_assert(t, "picture 0 size", Buffer_length(tags.pictures.ptr[0].data) == 4);

			if(Buffer_length(tags.pictures.ptr[0].data) == 4) {
				const U8 *img = (const U8 *) tags.pictures.ptr[0].data.ptr;
				Test_assert(t, "picture 0 bytes", img[0] == 0x89 && img[1] == 'P' && img[2] == 'N' && img[3] == 'G');
			}

			Test_assert(t, "picture 1 type", tags.pictures.ptr[1].type == ETagPictureType_CoverFront);
			Test_assert(t, "picture 1 empty desc", textEq(tags.pictures.ptr[1].description, ""));
			Test_assert(t, "picture 1 size", Buffer_length(tags.pictures.ptr[1].data) == 2);
		}

		Tags_clear(&tags, t->alloc);
		Test_assert(t, "cleared after pictures", Tags_isEmpty(&tags));
	}

	//One PICTURE block per file below: the magic, a STREAMINFO, then the crafted block. Every declared
	// length that runs past the block is an error, not a skip.
	U8 badFile[4 + 4 + 34 + 4 + 256] = { 0 };

	//The data length sits after type, MIME, description and the four geometry numbers.
	putBE32(pic + 42, 0xFFFF);

	pos = 4;
	Buffer_memcpy(Buffer_createRef(badFile, 4), Buffer_createRefConst("fLaC", 4));
	pos += writeBlock(badFile + pos, false, 0, si, 34);
	pos += writeBlock(badFile + pos, true, 6, pic, p);

	readFlacBytes(t, "picture data past block", badFile, pos, &tags, NULL, true);

	//The MIME length sits right after the picture type.
	putBE32(pic + 4, 0xFFFF);

	pos = 4;
	Buffer_memcpy(Buffer_createRef(badFile, 4), Buffer_createRefConst("fLaC", 4));
	pos += writeBlock(badFile + pos, false, 0, si, 34);
	pos += writeBlock(badFile + pos, true, 6, pic, p);

	readFlacBytes(t, "picture mime past block", badFile, pos, &tags, NULL, true);

	//A PICTURE block with no data bytes: the picture is kept, its Buffer stays empty.
	pos = 4;
	Buffer_memcpy(Buffer_createRef(badFile, 4), Buffer_createRefConst("fLaC", 4));
	pos += writeBlock(badFile + pos, false, 0, si, 34);
	pos += writeBlock(badFile + pos, true, 6, picEmpty, pe);

	if(readFlacBytes(t, "empty picture", badFile, pos, &tags, NULL, false)) {

		Test_assert(t, "empty picture kept", tags.pictures.length == 1);

		if(tags.pictures.length == 1) {
			Test_assert(t, "empty picture no data", Buffer_length(tags.pictures.ptr[0].data) == 0);
			Test_assert(t, "empty picture mime", textEq(tags.pictures.ptr[0].mime, "image/png"));
		}

		Tags_clear(&tags, t->alloc);
	}

	//A picture whose description is not valid UTF-8: the picture is skipped, the read stays a success.

	U8 picBad[64] = { 0 };

	const U64 pb = writePicture(picBad, 3, "image/png", "\xFF", 16, 16, 0, 0, NULL, 0);

	U8 badDescFile[4 + 4 + 34 + 4 + 256] = { 0 };

	Buffer_memcpy(Buffer_createRef(badDescFile, 4), Buffer_createRefConst("fLaC", 4));

	U64 bpos = 4;
	bpos += writeBlock(badDescFile + bpos, false, 0, si, 34);
	bpos += writeBlock(badDescFile + bpos, true, 6, picBad, pb);

	if(readFlacBytes(t, "bad description picture skipped", badDescFile, bpos, &tags, NULL, false)) {
		Test_assert(t, "bad description skipped", tags.pictures.length == 0);
		Tags_clear(&tags, t->alloc);
	}

	//A picture whose MIME is not valid UTF-8: the picture is skipped, the read stays a success.

	U8 picBadMime[64] = { 0 };

	const U64 pm = writePicture(picBadMime, 3, "\xE9", "", 16, 16, 0, 0, NULL, 0);

	U8 badMimeFile[4 + 4 + 34 + 4 + 256] = { 0 };

	Buffer_memcpy(Buffer_createRef(badMimeFile, 4), Buffer_createRefConst("fLaC", 4));

	U64 mpos = 4;
	mpos += writeBlock(badMimeFile + mpos, false, 0, si, 34);
	mpos += writeBlock(badMimeFile + mpos, true, 6, picBadMime, pm);

	if(readFlacBytes(t, "bad mime picture skipped", badMimeFile, mpos, &tags, NULL, false)) {
		Test_assert(t, "bad mime skipped", tags.pictures.length == 0);
		Tags_clear(&tags, t->alloc);
	}

	//Pictures past TAGS_MAX_PICTURES are skipped and the read succeeds; picture i holds the byte i + 1

	U8 capFlac[4 + 4 + 34 + 65 * 37] = { 0 };

	Buffer_memcpy(Buffer_createRef(capFlac, 4), Buffer_createRefConst("fLaC", 4));

	U64 cpos = 4;
	cpos += writeBlock(capFlac + cpos, false, 0, si, 34);

	for(U64 i = 0; i < 65; ++i) {

		const U8 capByte = (U8) (i + 1);
		U8 capPicBody[33];
		const U64 capBody = writePicture(capPicBody, 3, "", "", 0, 0, 0, 0, &capByte, 1);
		cpos += writeBlock(capFlac + cpos, i == 64, 6, capPicBody, capBody);
	}

	Tags capTags = {};

	if(readFlacBytes(t, "65th picture skipped", capFlac, cpos, &capTags, NULL, false)) {

		Test_assert(t, "cap at 64 pictures", capTags.pictures.length == 64);

		//Content of the first, a middle and the last slot: type, size and the image byte written to
		// that block. The grow only zeroes the slots it adds, so a wiped earlier slot fails these.

		Test_assert(t, "cap picture 0 content", capTags.pictures.ptr[0].type == ETagPictureType_CoverFront &&
			Buffer_length(capTags.pictures.ptr[0].data) == 1 &&
			((const U8 *) capTags.pictures.ptr[0].data.ptr)[0] == 1
		);

		Test_assert(t, "cap picture 4 content", capTags.pictures.ptr[4].type == ETagPictureType_CoverFront &&
			Buffer_length(capTags.pictures.ptr[4].data) == 1 &&
			((const U8 *) capTags.pictures.ptr[4].data.ptr)[0] == 5
		);

		Test_assert(t, "cap picture 63 content", capTags.pictures.ptr[63].type == ETagPictureType_CoverFront &&
			Buffer_length(capTags.pictures.ptr[63].data) == 1 &&
			((const U8 *) capTags.pictures.ptr[63].data.ptr)[0] == 64
		);

		Tags_clear(&capTags, t->alloc);
	}
}
