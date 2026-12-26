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

//formats/tags/test/test_tags_read_dispatch.cpp

//The format probe dispatch across the tag readers.

#include "test_tags_shared.h"

extern "C" void Test_TagsReadDispatch(Test *t) {

	Test_setModule(t, "Tags read dispatch");

	//A tagged MP3 answering Unknown: the probe skips the ID3v2 tag and finds the MPEG frame. The region
	// is 128 bytes because Tags_readMp3 refuses a region shorter than an ID3v1 tag.
	U8 mp3[128] = { 0 };

	const U8 frame[] = { 3, 'D', 'i', 's', 'p', 'a', 't', 'c', 'h' };

	mp3[0] = 'I'; mp3[1] = 'D'; mp3[2] = '3'; mp3[3] = 3;    //ID3v2.3, no flags
	mp3[9] = 19;    //Body length: one 19-byte frame, synchsafe with the top bytes zero
	Buffer_memcpy(Buffer_createRef(mp3 + 10, 4), Buffer_createRefConst("TIT2", 4));
	putBE32(mp3 + 14, (U32) sizeof(frame));    //Frame size, big endian in v2.3
	Buffer_memcpy(Buffer_createRef(mp3 + 20, sizeof(frame)), Buffer_createRefConst(frame, sizeof(frame)));

	const U8 sync[4] = { 0xFF, 0xFB, 0x90, 0x00 };

	Buffer_memcpy(Buffer_createRef(mp3 + 29, 4), Buffer_createRefConst(sync, 4));

	oxc::RefPtr<MemoryStream> stream;
	Tags tags = {};

	if(bytesStream(t, mp3, sizeof(mp3), stream)) {

		Test_assert(t, "unknown probes mp3",
			Tags_read((DecodeFormat) EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc,
				&tags, &t->err
			)
		);

		Test_assert(t, "mp3 dispatch title", textEq(tags.title, "Dispatch"));

		Tags_clear(&tags, t->alloc);
	}

	//FLAC answering Unknown.
	U8 si[34];
	U8 flac[4 + 4 + 34] = { 0 };

	writeStreamInfo(si, 44100, 2, 16, 0);

	Buffer_memcpy(Buffer_createRef(flac, 4), Buffer_createRefConst("fLaC", 4));
	writeBlock(flac + 4, true, 0, si, 34);    //STREAMINFO ends the chain

	if(bytesStream(t, flac, sizeof(flac), stream)) {

		Test_assert(t, "unknown probes flac",
			Tags_read((DecodeFormat) EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc,
				&tags, &t->err
			)
		);

		Tags_clear(&tags, t->alloc);
	}

	//A WAV has no tag reader: the probe answers a format the tag reader does not cover.
	if(bytesStream(t, "RIFF\x00\x00\x00\x00WAVE", 12, stream)) {

		Error err = Error_none();

		Test_assert(t, "wav refused",
			!Tags_read((DecodeFormat) EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc,
				&tags, &err
			) && err.genericError
		);
	}

	//Unrecognised bytes: the probe answers Unknown, which is not a format to read tags of.
	if(bytesStream(t, "\x01\x02\x03\x04\x05\x06\x07\x08", 8, stream)) {

		Error err = Error_none();

		Test_assert(t, "junk refused",
			!Tags_read((DecodeFormat) EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc,
				&tags, &err
			) && err.genericError
		);
	}

	//Bad arguments.
	Error err = Error_none();

	Test_assert(t, "read null stream",
		!Tags_read((DecodeFormat) EDecodeFormat_Mp3, NULL, 0, 0, t->alloc, &tags, &err) &&
		err.genericError
	);

	err = Error_none();

	if(bytesStream(t, mp3, sizeof(mp3), stream))
		Test_assert(t, "read null out",
			!Tags_read((DecodeFormat) EDecodeFormat_Mp3, stream.handle(), 0, 0, t->alloc, NULL,
				&err
			) && err.genericError
		);
}
