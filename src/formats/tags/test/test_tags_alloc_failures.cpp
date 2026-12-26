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

//formats/tags/test/test_tags_alloc_failures.cpp
//Every allocation of a read fails once, past the point where the picture array and the ledger grow.

#include "test_tags_shared.h"

static Bool readFailing(MemoryStreamRef *stream, Bool isFlac, const Allocator *alloc, Tags *tags, Error *err) {
	if(isFlac)
		return Tags_readFlac(stream, 0, 0, alloc, tags, NULL, err);
	return Tags_readMp3(stream, 0, 0, alloc, tags, err);
}

static void failEveryAllocation(Test *t, const U8 *file, U64 length, Bool isFlac) {

	oxc::RefPtr<MemoryStream> stream;

	if(!bytesStream(t, file, length, stream))
		return;

	FailingAllocator failing;
	TestTags_failingInit(&failing, t->alloc);

	Bool refusedClean = true, read = false, swallowed = false;

	for(U64 failAt = 1; failAt < 256 && !read; ++failAt) {

		failing.calls = 0;
		failing.failAt = failAt;

		Tags tags = {};
		Error err = Error_none();

		if(!readFailing(stream.handle(), isFlac, &failing.alloc, &tags, &err)) {
			refusedClean = refusedClean && err.genericError == EGenericError_OutOfMemory &&
				Tags_isEmpty(&tags) && !failing.live;
			continue;
		}

		read = failing.calls < failAt;
		swallowed = swallowed || !read;    //A success with a failed allocation
		Test_assert(t, "six pictures", tags.pictures.length == 6);
		Tags_clear(&tags, &failing.alloc);
	}

	Test_assert(t, "every failure refused clean", refusedClean);
	Test_assert(t, "no failure swallowed", !swallowed);
	Test_assert(t, "read once nothing fails", read);
	Test_assert(t, "nothing left allocated", !failing.live);
}

extern "C" void Test_TagsAllocFailures(Test *t) {

	Test_setModule(t, "Tags allocation failures");

	const U8 img[4] = { 1, 2, 3, 4 };

	//Six pictures of three allocations each, so the picture list and the ledger both grow several times

	U8 flac[1024] = { 'f', 'L', 'a', 'C' };
	U64 q = 4;

	U8 info[34];
	writeStreamInfo(info, 44100, 2, 16, 0);
	q += writeBlock(flac + q, false, 0, info, sizeof(info));

	for(U64 i = 0; i < 6; ++i) {
		U8 body[128];
		const U64 bodyLength = writePicture(body, 3, "image/png", "cover", 1, 1, 8, 0, img, sizeof(img));
		q += writeBlock(flac + q, i == 5, 6, body, bodyLength);
	}

	failEveryAllocation(t, flac, q, true);

	//The same through ID3v2 APIC frames: encoding, MIME, type, description, image

	const U8 apic[] = { 0, 'i','m','a','g','e','/','p','n','g', 0, 3, 'c','o','v','e','r', 0, 1, 2, 3, 4 };

	U8 mp3[1024] = {};
	q = 10;

	for(U64 i = 0; i < 6; ++i)
		q += writeFrame(mp3 + q, "APIC", apic, sizeof(apic), false, 0);

	writeTagHeader(mp3, 3, 0, q - 10);
	Buffer_memcpy(Buffer_createRef(mp3 + q, sizeof(mp3Sync)), Buffer_createRefConst(mp3Sync, sizeof(mp3Sync)));

	failEveryAllocation(t, mp3, paddedRegion(q + sizeof(mp3Sync)), false);
}
