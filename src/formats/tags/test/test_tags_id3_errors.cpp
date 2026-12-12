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

//formats/tags/test/test_tags_id3_errors.cpp

//MP3 tag read errors, refusals and the truncation sweep.

#include "test_tags_shared.h"

extern "C" void Test_TagsMp3Errors(Test *t) {

	Test_setModule(t, "Tags MP3 errors");

	U8 file[256] = { 0 };
	U64 body = 0;

	//ID3v2.2 is refused: it is a different frame format, not an older size of the same one.

	file[0] = 'I'; file[1] = 'D'; file[2] = '3'; file[3] = 2;

	Tags tags = {};
	readMp3Bytes(t, "v2.2 refused", file, paddedRegion(10), &tags, true);

	//An unknown major version.

	body = 0;
	body += writeTextFrame(file + 10 + body, "TIT2", 3, "x", false);
	writeTagHeader(file, 5, 0, body);

	tags = {};
	readMp3Bytes(t, "version 5 refused", file, paddedRegion(10 + body), &tags, true);

	//A tag size that reaches past the region.

	writeTagHeader(file, 3, 0, 1000);

	tags = {};
	readMp3Bytes(t, "tag past region", file, paddedRegion(10 + body), &tags, true);

	//A synchsafe size of zero: a tag that is present with nothing to parse, success with empty fields.

	writeTagHeader(file, 3, 0, 0);

	tags = {};
	readMp3Bytes(t, "empty tag ok", file, paddedRegion(10), &tags, false);
	Test_assert(t, "empty tag fields", Tags_isEmpty(&tags));

	//A tag that runs past the region: the stream is larger than the region and the region is at least an
	// ID3v1 slot, so only the tag-size check can catch it; the read refuses and the output stays zero.

	C8 longTitle[180];

	for (U64 i = 0; i < 179; ++i)
		longTitle[i] = 'T';

	longTitle[179] = '\0';

	U8 cutBuf[300] = { 0 };
	U64 cutBody = writeTextFrame(cutBuf + 64 + 10, "TIT2", 3, longTitle, false);    //A 190-byte frame

	cutBody += 10;                                                     //Zero padding fills the 200-byte tag
	writeTagHeader(cutBuf + 64, 3, 0, cutBody);

	oxc::RefPtr<MemoryStream> cutStream;
	Tags cutTags = {};
	Error cutErr = Error_none();

	if(bytesStream(t, cutBuf, sizeof(cutBuf), cutStream)) {

		const Bool ok = Tags_readMp3(cutStream.handle(), 64, 150, t->alloc, &cutTags, &cutErr);

		Test_assert(t, "tag past region refused", !ok && cutErr.genericError == EGenericError_OutOfBounds);
		Test_assert(t, "tag past region untouched", Tags_isEmpty(&cutTags));
	}

	//A frame size that reaches past the tag.

	body = 0;
	body += writeTextFrame(file + 10 + body, "TIT2", 3, "x", false);
	writeTagHeader(file, 3, 0, body);
	putBE32(file + 14, 1000);    //first frame claims 1000 bytes

	tags = {};
	readMp3Bytes(t, "frame past tag", file, paddedRegion(10 + body), &tags, true);

	//A tag size past the 32 MiB reader limit: the cap is checked on the declared size before the region is
	// touched, so a small region with an oversized header is enough to see the refusal.

	writeTagHeader(file, 3, 0, 33 * 1024 * 1024);

	tags = {};
	readMp3Bytes(t, "tag past 32 MiB refused", file, paddedRegion(10), &tags, true);

	//Bad arguments: these fail before the region is touched, so the four-byte stream is enough.

	Error err = Error_none();
	oxc::RefPtr<MemoryStream> smallStream;

	if(bytesStream(t, mp3Sync, sizeof(mp3Sync), smallStream)) {

		Test_assert(t, "null stream",
			!Tags_readMp3(NULL, 0, 0, t->alloc, &tags, &err) && err.genericError
		);

		err = Error_none();

		Test_assert(t, "null out",
			!Tags_readMp3(smallStream.handle(), 0, 0, t->alloc, NULL, &err) && err.genericError
		);

		err = Error_none();

		Test_assert(t, "null alloc",
			!Tags_readMp3(smallStream.handle(), 0, 0, NULL, &tags, &err) && err.genericError
		);

		err = Error_none();

		Test_assert(t, "off past end",
			!Tags_readMp3(smallStream.handle(), 8, 0, t->alloc, &tags, &err) && err.genericError
		);
	}

	//A real MP3 with no tags at all: success, empty, nothing to free. The region still has to hold an
	// ID3v1 slot: the probe refuses a region shorter than 128 bytes.

	U8 noTags[128] = { 0 };
	Buffer_memcpy(Buffer_createRef(noTags, 4), Buffer_createRefConst(mp3Sync, 4));

	oxc::RefPtr<MemoryStream> stream;

	if(bytesStream(t, noTags, 128, stream)) {

		tags = {};
		Test_assert(t, "no tags ok", Tags_readMp3(stream.handle(), 0, 0, t->alloc, &tags, &t->err));
		Test_assert(t, "no tags empty", Tags_isEmpty(&tags));
	}

	//Tags_read rejects formats without a tag reader.

	if(bytesStream(t, "RIFF\x00\x00\x00\x00WAVE", 12, stream)) {

		Tags wavTags = {};
		Error wavErr = Error_none();

		Test_assert(t, "wav has no tag reader",
			!Tags_read(EDecodeFormat_Wav, stream.handle(), 0, 0, t->alloc, &wavTags, &wavErr) &&
			wavErr.genericError
		);

		Test_assert(t, "wav output untouched", Tags_isEmpty(&wavTags));
	}
}

extern "C" void Test_TagsMp3Truncation(Test *t) {

	Test_setModule(t, "Tags MP3 truncation sweep");

	//One ID3v2.4 file with an ID3v1 trailer, cut to every length from zero to the full size on exact-size
	// heap buffers. Every cut must read or refuse; none may crash or leak; the loop asserts once after.

	U8 file[300] = { 0 };
	U64 body = 0;

	body += writeTextFrame(file + 10, "TIT2", 3, "Truncation", true);
	body += writeTextFrame(file + 10 + body, "TALB", 3, "Sweep", true);
	writeTagHeader(file, 4, 0, body);

	Buffer_memcpy(Buffer_createRef(file + 10 + body, 4), Buffer_createRefConst(mp3Sync, 4));

	file[300 - 128] = 'T'; file[300 - 128 + 1] = 'A'; file[300 - 128 + 2] = 'G';
	Buffer_memcpy(Buffer_createRef(file + 300 - 128 + 3, 7), Buffer_createRefConst("V1Sweep", 7));

	const U64 full = sizeof(file);
	U64 badCount = 0;
	U64 firstBad = 0;
	Bool haveBad = false;

	for (U64 length = 0; length <= full; ++length) {

		Bool bad = false;
		Buffer cut = Buffer_createNull();
		Error aerr = Error_none();

		//A zero-length cut stays a null Buffer: the allocator hands back a managed pointer for a zero
		// length, and Buffer_free bails on zero-length buffers, so the counter would never come back down.

		if(length && !t->alloc->alloc(t->alloc->ptr, length, &cut, &aerr))
			bad = true;

		if(!bad) {

			if(length)
				Buffer_memcpy(cut, Buffer_createRefConst(file, length));

			MemoryStreamRef *raw = nullptr;

			if(MemoryStream_createFromBuffer(
				&cut, EMemoryStreamFlags_IsWritable, streamType(t), &raw, &aerr
			)) {

				//The stream took ownership of the cut buffer and frees it on close.

				oxc::RefPtr<MemoryStream> stream = oxc::RefPtr<MemoryStream>::adopt(raw);
				Tags tags = {};
				Error rerr = Error_none();

				const Bool ok = Tags_readMp3(stream.handle(), 0, 0, t->alloc, &tags, &rerr);

				if(ok)
					Tags_clear(&tags, t->alloc);

				else if(!Tags_isEmpty(&tags) || !rerr.genericError)
					bad = true;
			}

			else {
				if(cut.ptr)
					t->alloc->free(t->alloc->ptr, cut);    //the transfer did not happen: free it here
				bad = true;
			}
		}

		if(bad) {
			++badCount;

			if(!haveBad) {
				firstBad = length;
				haveBad = true;
			}
		}
	}

	Test_assert(t, "truncation sweep", badCount == 0);

	if(haveBad)
		Log_debugLn(t->alloc, "first bad truncation length: %u", (U32) firstBad);
}
