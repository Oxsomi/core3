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

//formats/decode/test/test_decode_probe.cpp
//
//Format probing coverage: the magic tables, ID3v2 skipping, the stream probe and the backend
//tables. A C++ TU: memory_stream.hpp comes first (it pulls the shared C dependencies into oxc::c
//and brings the oxc::RefPtr wrapper in), the remaining C headers land in oxc::c below so their
//declarations carry C linkage, and the entries keep C linkage for the C main in test_decode_main.c.
//Streams are oxc::RefPtr owned; the C API borrows through handle().

#include "types/container/memory_stream.hpp"

//The C test framework carries an extern "C" guard, so include it inside oxc::c (after the wrapper,
//which already pulled its C-header deps into oxc::c). Its declarations then live in oxc::c with C
//linkage, matching the C-compiled framework, and share the same oxc::c::Allocator / Error types.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/decode/decode_format.h"
	#include "test_decode_shared.h"
} }

using namespace oxc;

namespace {

	//The stream type has to outlive every stream made from it
	c::RefPtrType probeStreamTypeStorage;

	const c::RefPtrType *probeStreamType(c::Test *t) {

		probeStreamTypeStorage = c::MemoryStream_makeType(t->alloc);
		return &probeStreamTypeStorage;
	}

	//A memory stream holding `bytes`, writable so the test can fill it through the stream itself.
	bool bytesStream(c::Test *t, const void *bytes, c::U64 length, oxc::RefPtr<c::MemoryStream> &out) {

		out.release();

		c::MemoryStreamRef *raw = nullptr;

		if(!Test_assert(t, "stream create", c::MemoryStream_create(
			length, c::EMemoryStreamFlags_IsWritable, probeStreamType(t), &raw, &t->err
		)))
			return false;

		const oxc::RefPtr<c::MemoryStream> made = oxc::RefPtr<c::MemoryStream>::adopt(raw);

		if(length) {

			c::OxStream *s = RefPtr_data(raw, c::OxStream);

			if(!Test_assert(t, "stream fill",
				c::Stream_write(s, 0, length, c::Buffer_createRefConst(bytes, length), t->alloc, &t->err)
			))
				return false;
		}

		out = made;
		return true;
	}

	//A valid MPEG-1 Layer III frame start: 128 kbit/s at 44.1 kHz, no padding.
	const c::U8 mp3Sync[4] = { 0xFF, 0xFB, 0x90, 0x00 };
}
extern "C" void Test_DecodeProbeMagics(oxc::c::Test *t) {

	Test_setModule(t, "DecodeFormat_probe magics");

	const c::U8 wav[] = "RIFF$\x00\x00\x00WAVEfmt ";
	Test_assert(t, "wav", c::DecodeFormat_probe(wav, sizeof(wav) - 1) == c::EDecodeFormat_Wav);

	const c::U8 avi[] = "RIFF$\x00\x00\x00AVI LIST";
	Test_assert(t, "riff not wave", c::DecodeFormat_probe(avi, sizeof(avi) - 1) == c::EDecodeFormat_Unknown);

	//RIFF/WAVE with only the 8 bytes in front of the form type: the window is too small to tell

	Test_assert(t, "riff short", c::DecodeFormat_probe("RIFF\x00\x00\x00\x00", 8) == c::EDecodeFormat_Unknown);

	const c::U8 flac[] = "fLaC\x00\x00\x00\"";
	Test_assert(t, "flac", c::DecodeFormat_probe(flac, sizeof(flac) - 1) == c::EDecodeFormat_Flac);

	const c::U8 png[] = { (c::U8) 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0x00 };
	Test_assert(t, "png", c::DecodeFormat_probe(png, sizeof(png)) == c::EDecodeFormat_Png);

	const c::U8 pngShort[7] = { (c::U8) 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A };
	Test_assert(t, "png short", c::DecodeFormat_probe(pngShort, sizeof(pngShort)) == c::EDecodeFormat_Unknown);

	const c::U8 jpeg[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0x00 };
	Test_assert(t, "jpeg", c::DecodeFormat_probe(jpeg, sizeof(jpeg)) == c::EDecodeFormat_Jpeg);

	const c::U8 mp4[] = "\x00\x00\x00 ftypisom";
	Test_assert(t, "mp4", c::DecodeFormat_probe(mp4, sizeof(mp4) - 1) == c::EDecodeFormat_Mp4);

	const c::U8 mkv[] = { 0x1A, 0x45, 0xDF, 0xA3, 0x01 };
	Test_assert(t, "matroska", c::DecodeFormat_probe(mkv, sizeof(mkv)) == c::EDecodeFormat_Matroska);

	Test_assert(t, "mp3 sync", c::DecodeFormat_probe(mp3Sync, sizeof(mp3Sync)) == c::EDecodeFormat_Mp3);

	//Frame header fields a real stream never carries: free bitrate, the reserved sample rate index,
	//the reserved layer, the reserved version and the invalid bitrate index 15. Each row leaves the
	//other fields valid, so it reaches its own refusal.

	const c::U8 mp3FreeBitrate[] = { 0xFF, 0xFB, 0x00, 0x00 };
	Test_assert(t, "mp3 free bitrate", c::DecodeFormat_probe(mp3FreeBitrate, 4) == c::EDecodeFormat_Unknown);

	const c::U8 mp3ReservedRate[] = { 0xFF, 0xFB, 0x9C, 0x00 };
	Test_assert(t, "mp3 reserved rate", c::DecodeFormat_probe(mp3ReservedRate, 4) == c::EDecodeFormat_Unknown);

	//Version bits 10 are valid (MPEG 2), layer bits 00 are reserved: the layer refusal.

	const c::U8 mp3ReservedLayer[] = { 0xFF, 0xF0, 0x90, 0x00 };
	Test_assert(t, "mp3 reserved layer", c::DecodeFormat_probe(mp3ReservedLayer, 4) == c::EDecodeFormat_Unknown);

	//Version bits 01 are reserved, layer bits 01 are valid (Layer III): the version refusal.

	const c::U8 mp3ReservedVersion[] = { 0xFF, 0xEB, 0x90, 0x00 };
	Test_assert(t, "mp3 reserved version", c::DecodeFormat_probe(mp3ReservedVersion, 4) == c::EDecodeFormat_Unknown);

	//Version bits 00 are MPEG 2.5 (the low sample rates), a real stream: accepted.

	const c::U8 mp3Mpeg25[] = { 0xFF, 0xE3, 0x90, 0x00 };
	Test_assert(t, "mp3 mpeg 2.5", c::DecodeFormat_probe(mp3Mpeg25, 4) == c::EDecodeFormat_Mp3);

	//Bitrate index 15 is invalid; version, layer and sample rate bits are valid.

	const c::U8 mp3Bitrate15[] = { 0xFF, 0xFB, 0xF0, 0x00 };
	Test_assert(t, "mp3 bitrate 15", c::DecodeFormat_probe(mp3Bitrate15, 4) == c::EDecodeFormat_Unknown);

	const c::U8 garbage[] = "hello world!";
	Test_assert(t, "garbage", c::DecodeFormat_probe(garbage, sizeof(garbage) - 1) == c::EDecodeFormat_Unknown);

	Test_assert(t, "null bytes", c::DecodeFormat_probe(NULL, 16) == c::EDecodeFormat_Unknown);
	Test_assert(t, "two bytes", c::DecodeFormat_probe("RI", 2) == c::EDecodeFormat_Unknown);

	Test_assert(t, "probe window", c::DecodeFormat_probeWindow() >= 12);
}

extern "C" void Test_DecodeProbeId3(oxc::c::Test *t) {

	Test_setModule(t, "DecodeFormat_probe skips ID3v2");

	//ID3v2.3, empty tag, then an MP3 frame.

	const c::U8 tagMp3[] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFB, 0x90, 0x00 };
	Test_assert(t, "id3v2.3 mp3", c::DecodeFormat_probe(tagMp3, sizeof(tagMp3)) == c::EDecodeFormat_Mp3);

	//ID3v2.4 with a 128 byte tag (synchsafe 00 00 01 00), then fLaC.

	c::U8 tagFlac[10 + 128 + 4] = { 0 };
	tagFlac[0] = 'I'; tagFlac[1] = 'D'; tagFlac[2] = '3'; tagFlac[3] = 0x04;
	tagFlac[8] = 0x01; tagFlac[9] = 0x00;
	c::Buffer_memcpy(c::Buffer_createRef(tagFlac + 138, 4), c::Buffer_createRefConst("fLaC", 4));

	Test_assert(t, "id3v2.4 flac", c::DecodeFormat_probe(tagFlac, sizeof(tagFlac)) == c::EDecodeFormat_Flac);

	//The same file with a window that stops inside the tag: not decidable, and not a guess either.

	Test_assert(t, "id3 window too small", c::DecodeFormat_probe(tagFlac, 141) == c::EDecodeFormat_Unknown);

	//ID3v2.4 with the footer flag (bit 4): the size field excludes the footer, so the payload runs to
	//10 + size and the 10-byte "3DI" footer sits between payload and audio.

	c::U8 tagFooter[10 + 128 + 10 + 4] = { 0 };
	tagFooter[0] = 'I'; tagFooter[1] = 'D'; tagFooter[2] = '3'; tagFooter[3] = 0x04;
	tagFooter[5] = 0x10;
	tagFooter[8] = 0x01; tagFooter[9] = 0x00;
	tagFooter[10 + 128] = '3'; tagFooter[10 + 128 + 1] = 'D'; tagFooter[10 + 128 + 2] = 'I';
	c::Buffer_memcpy(c::Buffer_createRef(tagFooter + 148, 4), c::Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.4 footer mp3", c::DecodeFormat_probe(tagFooter, sizeof(tagFooter)) == c::EDecodeFormat_Mp3);

	//v2.3 has no footer flag, so bit 4 there must not shift the audio start.

	c::U8 tag3NoFooter[10 + 128 + 4] = { 0 };
	tag3NoFooter[0] = 'I'; tag3NoFooter[1] = 'D'; tag3NoFooter[2] = '3'; tag3NoFooter[3] = 0x03;
	tag3NoFooter[5] = 0x10;
	tag3NoFooter[8] = 0x01; tag3NoFooter[9] = 0x00;
	c::Buffer_memcpy(c::Buffer_createRef(tag3NoFooter + 138, 4), c::Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.3 bit4 no footer", c::DecodeFormat_probe(tag3NoFooter, sizeof(tag3NoFooter)) == c::EDecodeFormat_Mp3);

	//ID3v2.2: the same 10-byte header as v2.3 and v2.4 with a 4-byte synchsafe size, then an MP3 frame.
	//00 00 10 00 is 2048, so the audio sits at 10 + 2048 and the buffer ends exactly behind the frame.

	c::U8 tag22Mp3[10 + 2048 + 4] = { 0 };
	tag22Mp3[0] = 'I'; tag22Mp3[1] = 'D'; tag22Mp3[2] = '3'; tag22Mp3[3] = 0x02;
	tag22Mp3[8] = 0x10;
	c::Buffer_memcpy(c::Buffer_createRef(tag22Mp3 + 10 + 2048, 4), c::Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.2 mp3", c::DecodeFormat_probe(tag22Mp3, sizeof(tag22Mp3)) == c::EDecodeFormat_Mp3);

	//The same header with a size that sets the second byte: 00 01 00 00 is 16384, so the audio sits at
	//10 + 16384 and the buffer ends exactly behind the frame. A reader that still shifts the size for
	//v2.2 lands on a zero byte and answers Unknown.

	c::U8 tag22Big[10 + 16384 + 4] = { 0 };
	tag22Big[0] = 'I'; tag22Big[1] = 'D'; tag22Big[2] = '3'; tag22Big[3] = 0x02;
	tag22Big[7] = 0x01;
	c::Buffer_memcpy(c::Buffer_createRef(tag22Big + 10 + 16384, 4), c::Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.2 big size mp3", c::DecodeFormat_probe(tag22Big, sizeof(tag22Big)) == c::EDecodeFormat_Mp3);

	//The high bit of a v2.2 size byte is malformed even when the rest is valid: the tag is refused, so
	//the MP3 frame after it is not reached.

	const c::U8 tag22HighBit[] = { 'I', 'D', '3', 0x02, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0xFF, 0xFB, 0x90, 0x00 };
	Test_assert(t, "id3v2.2 high bit", c::DecodeFormat_probe(tag22HighBit, sizeof(tag22HighBit)) == c::EDecodeFormat_Unknown);

	//ID3v2.3 with a 4-byte size whose second byte is set: synchsafe 00 01 00 00 is 16384, so the audio
	//sits at 10 + 16384 and the buffer ends exactly behind the frame.

	c::U8 tag23Shift[10 + 16384 + 4] = { 0 };
	tag23Shift[0] = 'I'; tag23Shift[1] = 'D'; tag23Shift[2] = '3'; tag23Shift[3] = 0x03;
	tag23Shift[7] = 0x01; tag23Shift[8] = 0x00; tag23Shift[9] = 0x00;
	c::Buffer_memcpy(c::Buffer_createRef(tag23Shift + 10 + 16384, 4), c::Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.3 shift 14 mp3", c::DecodeFormat_probe(tag23Shift, sizeof(tag23Shift)) == c::EDecodeFormat_Mp3);

	//A synchsafe size byte with the high bit set is malformed, and what follows a tag that is neither
	//FLAC nor an MP3 frame is Unknown either way.

	const c::U8 badSynchsafe[] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0xFF, 0xFB, 0x90, 0x00 };
	Test_assert(t, "id3 bad synchsafe", c::DecodeFormat_probe(badSynchsafe, sizeof(badSynchsafe)) == c::EDecodeFormat_Unknown);

	c::U8 tagJunk[10 + 4] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	tagJunk[10] = 'j'; tagJunk[11] = 'u'; tagJunk[12] = 'n'; tagJunk[13] = 'k';
	Test_assert(t, "id3 then junk", c::DecodeFormat_probe(tagJunk, sizeof(tagJunk)) == c::EDecodeFormat_Unknown);
}

extern "C" void Test_DecodeProbeStream(oxc::c::Test *t) {

	Test_setModule(t, "DecodeFormat_probeStream");

	oxc::RefPtr<c::MemoryStream> stream;
	c::DecodeFormat format = c::EDecodeFormat_Mp3;

	//Empty stream: Unknown is the answer, not a failure.

	if(!bytesStream(t, NULL, 0, stream))
		return;

	Test_assert(t, "empty ok", c::DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
	Test_assert(t, "empty unknown", format == c::EDecodeFormat_Unknown);

	//Offset past the end is the same.

	format = c::EDecodeFormat_Wav;
	Test_assert(t, "past end ok", c::DecodeFormat_probeStream(stream.handle(), 8, 0, t->alloc, &format, &t->err));
	Test_assert(t, "past end unknown", format == c::EDecodeFormat_Unknown);

	//The same answers with e_rr NULL: a success writes nothing to the error pointer it was handed NULL.

	format = c::EDecodeFormat_Mp3;
	Test_assert(t, "empty ok null err", c::DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, NULL));
	Test_assert(t, "empty unknown null err", format == c::EDecodeFormat_Unknown);

	stream.release();

	//ID3v2.3 with a 200 byte tag, then an MP3 frame: 214 bytes, past any window, so only the stream
	//probe reads around the tag. 200 is synchsafe 00 00 01 48.

	c::U8 big[10 + 200 + 4] = { 0 };
	big[0] = 'I'; big[1] = 'D'; big[2] = '3'; big[3] = 0x03;
	big[8] = 0x01; big[9] = 0x48;
	c::Buffer_memcpy(c::Buffer_createRef(big + 210, 4), c::Buffer_createRefConst(mp3Sync, 4));

	if(!bytesStream(t, big, sizeof(big), stream))
		return;

	format = c::EDecodeFormat_Unknown;
	Test_assert(t, "big tag ok", c::DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
	Test_assert(t, "big tag mp3", format == c::EDecodeFormat_Mp3);

	//Starting inside the tag there is no magic to find.

	format = c::EDecodeFormat_Mp3;
	Test_assert(t, "mid tag ok", c::DecodeFormat_probeStream(stream.handle(), 5, 0, t->alloc, &format, &t->err));
	Test_assert(t, "mid tag unknown", format == c::EDecodeFormat_Unknown);

	//The read bound, counted by the stream itself: the tag reaches past the window, so the probe reads
	//the 16 byte window and the 4 bytes behind the tag, and nothing more.

	{
		c::OxStream *str = RefPtr_data(stream.handle(), c::OxStream);
		const c::StreamFunc read = str->read;

		c::TestDecode_countedBytes = 0;
		c::TestDecode_countedReadBase = read;
		str->read = c::TestDecode_countingRead;

		format = c::EDecodeFormat_Unknown;
		Test_assert(t, "bound ok", c::DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
		Test_assert(t, "bound bytes", c::TestDecode_countedBytes == 20);

		str->read = read;
	}

	stream.release();

	//The same with a v2.4 footer tag past the window: the extra read has to land on the audio, not on
	//the footer's "3DI". The size field excludes the footer, so the audio sits at 10 + 200 + 10.

	c::U8 bigFooter[10 + 200 + 10 + 4] = { 0 };
	bigFooter[0] = 'I'; bigFooter[1] = 'D'; bigFooter[2] = '3'; bigFooter[3] = 0x04;
	bigFooter[5] = 0x10;
	bigFooter[8] = 0x01; bigFooter[9] = 0x48;
	bigFooter[210] = '3'; bigFooter[211] = 'D'; bigFooter[212] = 'I';
	c::Buffer_memcpy(c::Buffer_createRef(bigFooter + 220, 4), c::Buffer_createRefConst(mp3Sync, 4));

	if(!bytesStream(t, bigFooter, sizeof(bigFooter), stream))
		return;

	format = c::EDecodeFormat_Unknown;
	Test_assert(t, "big footer tag ok", c::DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
	Test_assert(t, "big footer tag mp3", format == c::EDecodeFormat_Mp3);

	stream.release();

	//ID3v2.3 with a 4-byte size whose top byte is set: synchsafe 01 00 00 00 is 2 MiB, so the audio sits
	//at 10 + 2097152 and the stream ends exactly behind the frame. The stream is built on the heap from
	//two small writes: a size term that shifts lands on a zero byte and answers Unknown.

	c::MemoryStreamRef *raw21 = nullptr;

	if(!Test_assert(t, "2 MiB tag stream", c::MemoryStream_create(
		10 + 2097152 + 4, c::EMemoryStreamFlags_IsWritable, probeStreamType(t), &raw21, &t->err
	)))
		return;

	oxc::RefPtr<c::MemoryStream> big21 = oxc::RefPtr<c::MemoryStream>::adopt(raw21);
	c::OxStream *s21 = RefPtr_data(raw21, c::OxStream);

	c::U8 header21[10] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00 };
	c::U8 frame21[4] = { 0xFF, 0xFB, 0x90, 0x00 };

	if (
		Test_assert(t, "2 MiB tag header", c::Stream_write(
			s21, 0, 10, c::Buffer_createRefConst(header21, 10), t->alloc, &t->err
		)) &&
		Test_assert(t, "2 MiB tag frame", c::Stream_write(
			s21, 10 + 2097152, 4, c::Buffer_createRefConst(frame21, 4), t->alloc, &t->err
		))
	) {
		format = c::EDecodeFormat_Unknown;
		Test_assert(t, "2 MiB tag ok", c::DecodeFormat_probeStream(big21.handle(), 0, 0, t->alloc, &format, &t->err));
		Test_assert(t, "2 MiB tag mp3", format == c::EDecodeFormat_Mp3);
	}

	big21.release();

	//A region: the WAV starts at offset 8 and the region ends right after it.

	c::U8 mixed[8 + 12] = { 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA };
	c::Buffer_memcpy(c::Buffer_createRef(mixed + 8, 12), c::Buffer_createRefConst("RIFF$\x00\x00\x00WAVE", 12));

	if(!bytesStream(t, mixed, sizeof(mixed), stream))
		return;

	format = c::EDecodeFormat_Unknown;
	Test_assert(t, "region ok", c::DecodeFormat_probeStream(stream.handle(), 8, 12, t->alloc, &format, &t->err));
	Test_assert(t, "region wav", format == c::EDecodeFormat_Wav);

	//A region too small for the magic, and a region that runs past the stream (clamped, still decidable).

	format = c::EDecodeFormat_Wav;
	Test_assert(t, "short region ok", c::DecodeFormat_probeStream(stream.handle(), 8, 4, t->alloc, &format, &t->err));
	Test_assert(t, "short region unknown", format == c::EDecodeFormat_Unknown);

	format = c::EDecodeFormat_Unknown;
	Test_assert(t, "clamped region ok", c::DecodeFormat_probeStream(stream.handle(), 8, 1000, t->alloc, &format, &t->err));
	Test_assert(t, "clamped wav", format == c::EDecodeFormat_Wav);

	stream.release();

	//Bad arguments. The harness counts an assert failed while Test.err is set, so expected errors land in a local.

	if(!bytesStream(t, mixed, sizeof(mixed), stream))
		return;

	c::Error err = c::Error_none();

	Test_assert(t, "null stream",
		!c::DecodeFormat_probeStream(NULL, 0, 0, t->alloc, &format, &err) && err.genericError
	);

	//The same refusal with e_rr NULL: the null check runs before anything is written.

	Test_assert(t, "null stream null err", !c::DecodeFormat_probeStream(NULL, 0, 0, t->alloc, &format, NULL));

	err = c::Error_none();
	Test_assert(t, "null out", !c::DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, NULL, &err) && err.genericError);

	err = c::Error_none();
	Test_assert(t, "null alloc", !c::DecodeFormat_probeStream(stream.handle(), 0, 0, NULL, &format, &err) && err.genericError);

	stream.release();
}

extern "C" void Test_DecodeFormatTables(oxc::c::Test *t) {

	Test_setModule(t, "EDecodeFormat tables");

	c::U32 missingNames = 0;
	c::U32 firstMissing = c::EDecodeFormat_Count;    //The first format without a name, Count when all have one

	for (c::U32 i = 0; i < c::EDecodeFormat_Count; ++i)
		if(!c::EDecodeFormat_name[i] || !c::EDecodeFormat_name[i][0]) {
			++missingNames;

			if (firstMissing == c::EDecodeFormat_Count)
				firstMissing = i;
		}

	if (missingNames) {

		c::CharString msg = c::CharString_createNull();

		if (c::CharString_format(t->alloc, &msg, NULL, "name missing for format %u", (unsigned) firstMissing))
			c::Test_print(t, msg.ptr);

		c::CharString_free(&msg, t->alloc);
	}

	Test_assert(t, "name set", missingNames == 0);

	Test_assert(t, "wav owned", c::DecodeFormat_isOwned(c::EDecodeFormat_Wav));
	Test_assert(t, "mp3 owned", c::DecodeFormat_isOwned(c::EDecodeFormat_Mp3));
	Test_assert(t, "flac owned", c::DecodeFormat_isOwned(c::EDecodeFormat_Flac));
	Test_assert(t, "png owned", c::DecodeFormat_isOwned(c::EDecodeFormat_Png));
	Test_assert(t, "jpeg owned", c::DecodeFormat_isOwned(c::EDecodeFormat_Jpeg));
	Test_assert(t, "mp4 not owned", !c::DecodeFormat_isOwned(c::EDecodeFormat_Mp4));
	Test_assert(t, "matroska not owned", !c::DecodeFormat_isOwned(c::EDecodeFormat_Matroska));
	Test_assert(t, "unknown not owned", !c::DecodeFormat_isOwned(c::EDecodeFormat_Unknown));

	c::EDecodeBackendKind order[c::EDecodeBackendKind_Count];

	c::U8 length = c::DecodeFormat_backendOrder(c::EDecodeFormat_Wav, order);
	Test_assert(t, "wav order length", length == 3);
	Test_assert(t, "wav order own", order[0] == c::EDecodeBackendKind_Own);
	Test_assert(t, "wav order os", order[1] == c::EDecodeBackendKind_Os);
	Test_assert(t, "wav order extension", order[2] == c::EDecodeBackendKind_Extension);

	length = c::DecodeFormat_backendOrder(c::EDecodeFormat_Mp4, order);
	Test_assert(t, "mp4 order length", length == 2);
	Test_assert(t, "mp4 order os", order[0] == c::EDecodeBackendKind_Os);
	Test_assert(t, "mp4 order extension", order[1] == c::EDecodeBackendKind_Extension);

	Test_assert(t, "unknown order empty", c::DecodeFormat_backendOrder(c::EDecodeFormat_Unknown, order) == 0);
	Test_assert(t, "count order empty", c::DecodeFormat_backendOrder(c::EDecodeFormat_Count, order) == 0);
	Test_assert(t, "null order", c::DecodeFormat_backendOrder(c::EDecodeFormat_Wav, NULL) == 0);
}
