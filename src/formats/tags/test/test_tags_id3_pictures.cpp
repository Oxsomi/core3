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

//formats/tags/test/test_tags_id3_pictures.cpp

//ID3 APIC pictures and COMM comments, the picture cap and the MIME check.

#include "test_tags_shared.h"

extern "C" void Test_TagsMp3PicturesAndComments(Test *t) {

	Test_setModule(t, "Tags ID3 APIC and COMM");

	U8 file[512] = { 0 };
	U64 body = 0;

	//APIC: encoding 0, MIME NUL-terminated, one type byte, description in the encoding, then the image.
	const U8 apic[] = { 0, 'i', 'm', 'a', 'g', 'e', '/', 'j', 'p', 'e', 'g', 0x00, 3,
		'f', 'r', 'o', 'n', 't', 0x00, 0x01, 0x02, 0x03, 0x04 };

	body += writeFrame(file + 10 + body, "APIC", apic, sizeof(apic), false, 0);

	//A second picture to fill the array.
	const U8 apic2[] = { 0, 'i', 'm', 'a', 'g', 'e', '/', 'p', 'n', 'g', 0x00, 4,
		0x00, 0x89, 'P', 'N', 'G' };

	body += writeFrame(file + 10 + body, "APIC", apic2, sizeof(apic2), false, 0);

	//A "-->" reference is not embedded art and is skipped.
	const U8 apicRef[] = { 0, '-', '-', '>', 0x00, 3, 0x00, 0x01 };

	body += writeFrame(file + 10 + body, "APIC", apicRef, sizeof(apicRef), false, 0);

	//COMM: encoding, three language bytes, an empty description, then the text.
	const U8 comm[] = { 3, 'e', 'n', 'g', 0x00, 'h', 'e', 'l', 'l', 'o' };

	body += writeFrame(file + 10 + body, "COMM", comm, sizeof(comm), false, 0);

	writeTagHeader(file, 3, 0, body);

	Tags tags = {};

	if(readMp3Bytes(t, "apic and comm", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "two pictures", tags.pictures.length == 2);

		if(tags.pictures.length == 2) {

			Test_assert(t, "picture 0 type", tags.pictures.ptr[0].type == ETagPictureType_CoverFront);
			Test_assert(t, "picture 0 mime", textEq(tags.pictures.ptr[0].mime, "image/jpeg"));
			Test_assert(t, "picture 0 desc", textEq(tags.pictures.ptr[0].description, "front"));
			Test_assert(t, "picture 0 size", Buffer_length(tags.pictures.ptr[0].data) == 4);

			if(Buffer_length(tags.pictures.ptr[0].data) == 4) {
				const U8 *img = (const U8*) tags.pictures.ptr[0].data.ptr;
				Test_assert(t, "picture 0 bytes", img[0] == 1 && img[1] == 2 && img[2] == 3 && img[3] == 4);
			}

			Test_assert(t, "picture 1 type", tags.pictures.ptr[1].type == ETagPictureType_CoverBack);
			Test_assert(t, "picture 1 empty desc", textEq(tags.pictures.ptr[1].description, ""));
			Test_assert(t, "picture 1 no dimensions",
				tags.pictures.ptr[1].width == 0 && tags.pictures.ptr[1].height == 0
			);
		}

		Test_assert(t, "comment", textEq(tags.comment, "hello"));

		Tags_clear(&tags, t->alloc);
		Test_assert(t, "cleared after pictures", Tags_isEmpty(&tags));
	}

	//A picture type past the table: the reader clamps it to Other rather than refusing the tag.

	body = 0;

	const U8 apicOdd[] = { 0, 'i', 'm', 'a', 'g', 'e', '/', 'p', 'n', 'g', 0x00, 25, 0x00, 0x01 };

	body += writeFrame(file + 10, "APIC", apicOdd, sizeof(apicOdd), false, 0);
	writeTagHeader(file, 3, 0, body);

	tags = {};

	if(readMp3Bytes(t, "apic type past table", file, paddedRegion(10 + body), &tags, false)) {

		Test_assert(t, "odd type clamped", tags.pictures.length == 1 &&
			tags.pictures.ptr[0].type == ETagPictureType_Other
		);

		Tags_clear(&tags, t->alloc);
	}

	//A MIME that is not valid UTF-8: the picture is skipped and the read goes on.

	body = 0;

	const U8 apicBadMime[] = { 0, 0xE9, 0, 3, 0, 7 };

	body += writeFrame(file + 10, "APIC", apicBadMime, sizeof(apicBadMime), false, 0);
	writeTagHeader(file, 3, 0, body);

	tags = {};

	if(readMp3Bytes(t, "bad mime skipped", file, paddedRegion(10 + body), &tags, false)) {
		Test_assert(t, "bad mime skipped", tags.pictures.length == 0);
		Tags_clear(&tags, t->alloc);
	}

	//Pictures past TAGS_MAX_PICTURES are skipped and the read succeeds; picture i holds the byte i + 1

	U8 capFile[10 + 65 * 16 + 4] = { 0 };

	U64 capBody = 0;

	for(U64 i = 0; i < 64; ++i) {
		const U8 capPic[] = { 0, 'i', 0, 3, 0, (U8) (i + 1) };
		capBody += writeFrame(capFile + 10 + capBody, "APIC", capPic, sizeof(capPic), false, 0);
	}

	writeTagHeader(capFile, 3, 0, capBody);

	Tags capTags = {};

	if(readMp3Bytes(t, "cap at 64", capFile, 10 + capBody, &capTags, false)) {

		Test_assert(t, "64 pictures", capTags.pictures.length == 64);

		//Content of the first, a middle and the last slot: type, size and the image byte written to
		// that frame. The grow only zeroes the slots it adds, so a wiped earlier slot fails these.

		Test_assert(t, "cap picture 0 content", capTags.pictures.ptr[0].type == ETagPictureType_CoverFront &&
			Buffer_length(capTags.pictures.ptr[0].data) == 1 &&
			((const U8*) capTags.pictures.ptr[0].data.ptr)[0] == 1
		);

		Test_assert(t, "cap picture 4 content", capTags.pictures.ptr[4].type == ETagPictureType_CoverFront &&
			Buffer_length(capTags.pictures.ptr[4].data) == 1 &&
			((const U8*) capTags.pictures.ptr[4].data.ptr)[0] == 5
		);

		Test_assert(t, "cap picture 63 content", capTags.pictures.ptr[63].type == ETagPictureType_CoverFront &&
			Buffer_length(capTags.pictures.ptr[63].data) == 1 &&
			((const U8*) capTags.pictures.ptr[63].data.ptr)[0] == 64
		);

		Tags_clear(&capTags, t->alloc);
	}

	const U8 capPic65[] = { 0, 'i', 0, 3, 0, (U8) 65 };

	capBody += writeFrame(capFile + 10 + capBody, "APIC", capPic65, sizeof(capPic65), false, 0);
	writeTagHeader(capFile, 3, 0, capBody);

	Tags capMore = {};

	if(readMp3Bytes(t, "65th picture skipped", capFile, 10 + capBody, &capMore, false)) {
		Test_assert(t, "cap holds at 64", capMore.pictures.length == 64);
		Tags_clear(&capMore, t->alloc);
	}
}
