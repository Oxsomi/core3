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

//formats/tags/test/test_tags_flac_errors.cpp

//FLAC leading ID3, read errors and the truncation sweep.

#include "test_tags_shared.h"

extern "C" void Test_TagsFlacLeadingId3(Test *t) {

	Test_setModule(t, "Tags FLAC leading ID3v2");

	//An ID3v2 tag in front of the FLAC stream: the tag is skipped, the FLAC after it is read, and the
	// ID3 frames are not merged into the tags. The TIT2 frame below carries a title that must not surface.

	U8 si[34];
	U8 vc[64] = { 0 };
	U8 id3[64] = { 0 };
	U64 v = 0;

	writeStreamInfo(si, 44100, 2, 16, 1000);

	//An ID3v2.3 tag: header, then one TIT2 frame with the eight-byte UTF-8 payload "Ignored".
	//The tag body is 18 bytes, so the synchsafe size fits in one byte.
	id3[0] = 'I'; id3[1] = 'D'; id3[2] = '3'; id3[3] = 3; id3[4] = 0; id3[5] = 0;
	id3[6] = 0; id3[7] = 0; id3[8] = 0; id3[9] = 18;

	Buffer_memcpy(Buffer_createRef(id3 + 10, 4), Buffer_createRefConst("TIT2", 4));
	putBE32(id3 + 14, 8);
	id3[18] = 3;
	Buffer_memcpy(Buffer_createRef(id3 + 19, 8), Buffer_createRefConst("Ignored", 8));

	U8 file[28 + 4 + 4 + 34 + 4 + 64] = { 0 };

	Buffer_memcpy(Buffer_createRef(file, 28), Buffer_createRefConst(id3, 28));
	Buffer_memcpy(Buffer_createRef(file + 28, 4), Buffer_createRefConst("fLaC", 4));

	U64 pos = 28 + 4;
	pos += writeBlock(file + pos, false, 0, si, 34);

	//Vorbis comment with one entry: the title the reader must surface.
	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 1);    //One entry
	v += 4;
	v += writeCommentEntry(vc + v, "TITLE=Real");

	pos += writeBlock(file + pos, true, 4, vc, v);

	Tags tags = {};

	if(readFlacBytes(t, "leading id3 skipped", file, pos, &tags, NULL, false)) {

		Test_assert(t, "flac title read", textEq(tags.title, "Real"));    //Not "Ignored": no merge

		Tags_clear(&tags, t->alloc);
	}
}

extern "C" void Test_TagsFlacErrors(Test *t) {

	Test_setModule(t, "Tags FLAC errors");

	U8 si[34];

	writeStreamInfo(si, 44100, 2, 16, 1000);

	//No "fLaC" magic.
	U8 file[64] = { 0 };

	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("OggS", 4));

	Tags tags = {};

	readFlacBytes(t, "no magic", file, 4, &tags, NULL, true);

	//The magic with no blocks at all: no header to read.
	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));

	readFlacBytes(t, "no blocks", file, 4, &tags, NULL, true);

	//A comment block but no STREAMINFO.
	U8 vc[16] = { 0 };

	putLE32(vc, 0);
	putLE32(vc + 4, 0);

	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));
	writeBlock(file + 4, true, 4, vc, 8);

	readFlacBytes(t, "no streaminfo", file, 16, &tags, NULL, true);

	//A block length that reaches past the region.
	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));
	writeBlockHeader(file + 4, true, 0, 1000);

	readFlacBytes(t, "block past region", file, 4 + 4 + 34, &tags, NULL, true);

	//A block chain that never sets the last flag: the region ends inside the chain.
	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));
	writeBlock(file + 4, false, 0, si, 34);

	readFlacBytes(t, "unterminated chain", file, 4 + 4 + 34, &tags, NULL, true);

	//A truncated block header.
	readFlacBytes(t, "truncated header", file, 4 + 2, &tags, NULL, true);

	//Bad arguments.
	Error err = Error_none();
	oxc::RefPtr<MemoryStream> stream;

	Test_assert(t, "null stream",
		!Tags_readFlac(NULL, 0, 0, t->alloc, &tags, NULL, &err) && err.genericError
	);

	err = Error_none();

	if(bytesStream(t, file, 4 + 4 + 34, stream)) {

		Test_assert(t, "null out",
			!Tags_readFlac(stream.handle(), 0, 0, t->alloc, NULL, NULL, &err) && err.genericError
		);

		err = Error_none();

		Test_assert(t, "null alloc",
			!Tags_readFlac(stream.handle(), 0, 0, NULL, &tags, NULL, &err) && err.genericError
		);

		err = Error_none();

		Test_assert(t, "off past end",
			!Tags_readFlac(stream.handle(), 100, 0, t->alloc, &tags, NULL, &err) && err.genericError
		);
	}

	//A region below the four byte magic is refused before the magic read; region four is the magic with
	// no blocks; a region-limited read refuses the block that runs past the region.
	U8 big[128] = { 0 };

	Buffer_memcpy(Buffer_createRef(big, 4), Buffer_createRefConst("fLaC", 4));
	writeBlock(big + 4, true, 0, si, 34);

	//A second copy behind the first, for the region-limited row with a non-zero off.
	Buffer_memcpy(Buffer_createRef(big + 64, 4), Buffer_createRefConst("fLaC", 4));
	writeBlock(big + 68, true, 0, si, 34);

	oxc::RefPtr<MemoryStream> bigStream;

	if(bytesStream(t, big, sizeof(big), bigStream)) {

		Test_assert(t, "region 2 refused",
			!Tags_readFlac(bigStream.handle(), 0, 2, t->alloc, &tags, NULL, &err) &&
			err.genericError == EGenericError_InvalidParameter &&
			err.errorSubId == ETagsRefusal_FlacRegionTooSmall
		);

		Test_assert(t, "region 2 untouched", Tags_isEmpty(&tags));

		err = Error_none();

		Test_assert(t, "region 3 refused",
			!Tags_readFlac(bigStream.handle(), 0, 3, t->alloc, &tags, NULL, &err) &&
			err.genericError == EGenericError_InvalidParameter &&
			err.errorSubId == ETagsRefusal_FlacRegionTooSmall
		);

		Test_assert(t, "region 3 untouched", Tags_isEmpty(&tags));

		err = Error_none();

		Test_assert(t, "region 4 no blocks",
			!Tags_readFlac(bigStream.handle(), 0, 4, t->alloc, &tags, NULL, &err) &&
			err.genericError == EGenericError_OutOfBounds
		);

		Test_assert(t, "region 4 untouched", Tags_isEmpty(&tags));

		err = Error_none();

		Test_assert(t, "block past region refused",
			!Tags_readFlac(bigStream.handle(), 64, 20, t->alloc, &tags, NULL, &err) &&
			err.genericError == EGenericError_OutOfBounds
		);

		Test_assert(t, "block past region untouched", Tags_isEmpty(&tags));
	}
}

extern "C" void Test_TagsFlacTruncation(Test *t) {

	Test_setModule(t, "Tags FLAC truncation sweep");

	//One FLAC file, cut to every length from zero to the full size on exact-size heap buffers. Every cut
	// must read or refuse; none may crash or leak. The loop counts unexpected outcomes and asserts once.

	U8 si[34];
	U8 vc[64] = { 0 };

	writeStreamInfo(si, 44100, 2, 16, 1000);

	U64 v = 0;

	putLE32(vc, 4);    //Vendor "OxC3"
	v += 4;
	Buffer_memcpy(Buffer_createRef(vc + v, 4), Buffer_createRefConst("OxC3", 4));
	v += 4;
	putLE32(vc + v, 1);    //One entry
	v += 4;
	v += writeCommentEntry(vc + v, "TITLE=Sweep");

	U8 file[4 + 4 + 34 + 4 + 64] = { 0 };

	Buffer_memcpy(Buffer_createRef(file, 4), Buffer_createRefConst("fLaC", 4));

	U64 pos = 4;

	pos += writeBlock(file + pos, false, 0, si, 34);
	pos += writeBlock(file + pos, true, 4, vc, v);

	const U64 full = pos;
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

				const Bool ok = Tags_readFlac(stream.handle(), 0, 0, t->alloc, &tags, NULL, &rerr);

				if(ok)
					Tags_clear(&tags, t->alloc);

				else if(!Tags_isEmpty(&tags) || !rerr.genericError)
					bad = true;
			}

			else {
				if(cut.ptr)
					t->alloc->free(t->alloc->ptr, cut);    //The transfer did not happen: free it here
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

	Test_assert(t, "flac truncation sweep", badCount == 0);

	if(haveBad)
		Log_debugLn(t->alloc, "first bad flac truncation length: %u", (U32) firstBad);
}
