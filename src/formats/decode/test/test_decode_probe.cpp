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

//Format probing coverage: the magic tables, ID3v2 skipping, the stream probe and the backend tables.

#include "types/container/memory_stream.hpp"

//Inside oxc::c the C headers declare with C linkage, matching the C-compiled framework and the C main.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/decode/decode_format.h"
	#include "test_decode_shared.h"
} }

using namespace oxc::c;

namespace {

	//The stream type has to outlive every stream made from it
	RefPtrType probeStreamTypeStorage;

	const RefPtrType *probeStreamType(Test *t) {

		probeStreamTypeStorage = MemoryStream_makeType(t->alloc);
		return &probeStreamTypeStorage;
	}

	//A memory stream holding `bytes`, writable so the test can fill it through the stream itself.
	bool bytesStream(Test *t, const void *bytes, U64 length, oxc::RefPtr<MemoryStream> &out) {

		out.release();

		MemoryStreamRef *raw = nullptr;

		if(!Test_assert(t, "stream create", MemoryStream_create(
			length, EMemoryStreamFlags_IsWritable, probeStreamType(t), &raw, &t->err
		)))
			return false;

		const oxc::RefPtr<MemoryStream> made = oxc::RefPtr<MemoryStream>::adopt(raw);

		if(length) {

			OxStream *s = RefPtr_data(raw, OxStream);

			if(!Test_assert(t, "stream fill",
				Stream_write(s, 0, length, Buffer_createRefConst(bytes, length), t->alloc, &t->err)
			))
				return false;
		}

		out = made;
		return true;
	}

	//A valid MPEG-1 Layer III frame start: 128 kbit/s at 44.1 kHz, no padding.
	const U8 mp3Sync[4] = { 0xFF, 0xFB, 0x90, 0x00 };
}
extern "C" void Test_DecodeProbeMagics(Test *t) {

	Test_setModule(t, "DecodeFormat_probe magics");

	const U8 wav[] = "RIFF$\x00\x00\x00WAVEfmt ";
	Test_assert(t, "wav", DecodeFormat_probe(wav, sizeof(wav) - 1) == EDecodeFormat_Wav);

	const U8 avi[] = "RIFF$\x00\x00\x00AVI LIST";
	Test_assert(t, "riff not wave", DecodeFormat_probe(avi, sizeof(avi) - 1) == EDecodeFormat_Unknown);

	//RIFF/WAVE with only the 8 bytes in front of the form type: the window is too small to tell

	Test_assert(t, "riff short", DecodeFormat_probe("RIFF\x00\x00\x00\x00", 8) == EDecodeFormat_Unknown);

	const U8 flac[] = "fLaC\x00\x00\x00\"";
	Test_assert(t, "flac", DecodeFormat_probe(flac, sizeof(flac) - 1) == EDecodeFormat_Flac);

	const U8 png[] = { (U8) 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0x00 };
	Test_assert(t, "png", DecodeFormat_probe(png, sizeof(png)) == EDecodeFormat_Png);

	const U8 pngShort[7] = { (U8) 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A };
	Test_assert(t, "png short", DecodeFormat_probe(pngShort, sizeof(pngShort)) == EDecodeFormat_Unknown);

	const U8 jpeg[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0x00 };
	Test_assert(t, "jpeg", DecodeFormat_probe(jpeg, sizeof(jpeg)) == EDecodeFormat_Jpeg);

	const U8 mp4[] = "\x00\x00\x00 ftypisom";
	Test_assert(t, "mp4", DecodeFormat_probe(mp4, sizeof(mp4) - 1) == EDecodeFormat_Mp4);

	const U8 mkv[] = { 0x1A, 0x45, 0xDF, 0xA3, 0x01 };
	Test_assert(t, "matroska", DecodeFormat_probe(mkv, sizeof(mkv)) == EDecodeFormat_Matroska);

	Test_assert(t, "mp3 sync", DecodeFormat_probe(mp3Sync, sizeof(mp3Sync)) == EDecodeFormat_Mp3);

	//Frame header fields a real stream never carries: free bitrate, the reserved sample rate index,
	// the reserved layer, the reserved version and the invalid bitrate index 15; each leaves the rest valid.

	const U8 mp3FreeBitrate[] = { 0xFF, 0xFB, 0x00, 0x00 };
	Test_assert(t, "mp3 free bitrate", DecodeFormat_probe(mp3FreeBitrate, 4) == EDecodeFormat_Unknown);

	const U8 mp3ReservedRate[] = { 0xFF, 0xFB, 0x9C, 0x00 };
	Test_assert(t, "mp3 reserved rate", DecodeFormat_probe(mp3ReservedRate, 4) == EDecodeFormat_Unknown);

	//Version bits 10 are valid (MPEG 2), layer bits 00 are reserved: the layer refusal.

	const U8 mp3ReservedLayer[] = { 0xFF, 0xF0, 0x90, 0x00 };
	Test_assert(t, "mp3 reserved layer", DecodeFormat_probe(mp3ReservedLayer, 4) == EDecodeFormat_Unknown);

	//Version bits 01 are reserved, layer bits 01 are valid (Layer III): the version refusal.

	const U8 mp3ReservedVersion[] = { 0xFF, 0xEB, 0x90, 0x00 };
	Test_assert(t, "mp3 reserved version", DecodeFormat_probe(mp3ReservedVersion, 4) == EDecodeFormat_Unknown);

	//Version bits 00 are MPEG 2.5 (the low sample rates), a real stream: accepted.

	const U8 mp3Mpeg25[] = { 0xFF, 0xE3, 0x90, 0x00 };
	Test_assert(t, "mp3 mpeg 2.5", DecodeFormat_probe(mp3Mpeg25, 4) == EDecodeFormat_Mp3);

	//Bitrate index 15 is invalid; version, layer and sample rate bits are valid.

	const U8 mp3Bitrate15[] = { 0xFF, 0xFB, 0xF0, 0x00 };
	Test_assert(t, "mp3 bitrate 15", DecodeFormat_probe(mp3Bitrate15, 4) == EDecodeFormat_Unknown);

	const U8 garbage[] = "hello world!";
	Test_assert(t, "garbage", DecodeFormat_probe(garbage, sizeof(garbage) - 1) == EDecodeFormat_Unknown);

	Test_assert(t, "null bytes", DecodeFormat_probe(NULL, 16) == EDecodeFormat_Unknown);
	Test_assert(t, "two bytes", DecodeFormat_probe("RI", 2) == EDecodeFormat_Unknown);

	Test_assert(t, "probe window", DecodeFormat_probeWindow() >= 12);
}

extern "C" void Test_DecodeProbeId3(Test *t) {

	Test_setModule(t, "DecodeFormat_probe skips ID3v2");

	//ID3v2.3, empty tag, then an MP3 frame.

	const U8 tagMp3[] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFB, 0x90, 0x00 };
	Test_assert(t, "id3v2.3 mp3", DecodeFormat_probe(tagMp3, sizeof(tagMp3)) == EDecodeFormat_Mp3);

	//ID3v2.4 with a 128 byte tag (synchsafe 00 00 01 00), then fLaC.

	U8 tagFlac[10 + 128 + 4] = { 0 };
	tagFlac[0] = 'I'; tagFlac[1] = 'D'; tagFlac[2] = '3'; tagFlac[3] = 0x04;
	tagFlac[8] = 0x01; tagFlac[9] = 0x00;
	Buffer_memcpy(Buffer_createRef(tagFlac + 138, 4), Buffer_createRefConst("fLaC", 4));

	Test_assert(t, "id3v2.4 flac", DecodeFormat_probe(tagFlac, sizeof(tagFlac)) == EDecodeFormat_Flac);

	//The same file with a window that stops inside the tag: not decidable, and not a guess either.

	Test_assert(t, "id3 window too small", DecodeFormat_probe(tagFlac, 141) == EDecodeFormat_Unknown);

	//ID3v2.4 with the footer flag (bit 4): the size field excludes the footer, so the payload runs to
	// 10 + size and the 10-byte "3DI" footer sits between payload and audio.

	U8 tagFooter[10 + 128 + 10 + 4] = { 0 };
	tagFooter[0] = 'I'; tagFooter[1] = 'D'; tagFooter[2] = '3'; tagFooter[3] = 0x04;
	tagFooter[5] = 0x10;
	tagFooter[8] = 0x01; tagFooter[9] = 0x00;
	tagFooter[10 + 128] = '3'; tagFooter[10 + 128 + 1] = 'D'; tagFooter[10 + 128 + 2] = 'I';
	Buffer_memcpy(Buffer_createRef(tagFooter + 148, 4), Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.4 footer mp3", DecodeFormat_probe(tagFooter, sizeof(tagFooter)) == EDecodeFormat_Mp3);

	//v2.3 has no footer flag, so bit 4 there must not shift the audio start.

	U8 tag3NoFooter[10 + 128 + 4] = { 0 };
	tag3NoFooter[0] = 'I'; tag3NoFooter[1] = 'D'; tag3NoFooter[2] = '3'; tag3NoFooter[3] = 0x03;
	tag3NoFooter[5] = 0x10;
	tag3NoFooter[8] = 0x01; tag3NoFooter[9] = 0x00;
	Buffer_memcpy(Buffer_createRef(tag3NoFooter + 138, 4), Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.3 bit4 no footer", DecodeFormat_probe(tag3NoFooter, sizeof(tag3NoFooter)) == EDecodeFormat_Mp3);

	//ID3v2.2: the same 10-byte header as v2.3 and v2.4 with a 4-byte synchsafe size, then an MP3 frame.
	//00 00 10 00 is 2048, so the audio sits at 10 + 2048 and the buffer ends exactly behind the frame.

	U8 tag22Mp3[10 + 2048 + 4] = { 0 };
	tag22Mp3[0] = 'I'; tag22Mp3[1] = 'D'; tag22Mp3[2] = '3'; tag22Mp3[3] = 0x02;
	tag22Mp3[8] = 0x10;
	Buffer_memcpy(Buffer_createRef(tag22Mp3 + 10 + 2048, 4), Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.2 mp3", DecodeFormat_probe(tag22Mp3, sizeof(tag22Mp3)) == EDecodeFormat_Mp3);

	//The same header with a size that sets the second byte: 00 01 00 00 is 16384, so the audio sits at
	// 10 + 16384; a reader that still shifts the size for v2.2 lands on a zero byte and answers Unknown.

	U8 tag22Big[10 + 16384 + 4] = { 0 };
	tag22Big[0] = 'I'; tag22Big[1] = 'D'; tag22Big[2] = '3'; tag22Big[3] = 0x02;
	tag22Big[7] = 0x01;
	Buffer_memcpy(Buffer_createRef(tag22Big + 10 + 16384, 4), Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.2 big size mp3", DecodeFormat_probe(tag22Big, sizeof(tag22Big)) == EDecodeFormat_Mp3);

	//The high bit of a v2.2 size byte is malformed even when the rest is valid: the tag is refused, so
	// the MP3 frame after it is not reached.

	const U8 tag22HighBit[] = { 'I', 'D', '3', 0x02, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0xFF, 0xFB, 0x90, 0x00 };
	Test_assert(t, "id3v2.2 high bit", DecodeFormat_probe(tag22HighBit, sizeof(tag22HighBit)) == EDecodeFormat_Unknown);

	//ID3v2.3 with a 4-byte size whose second byte is set: synchsafe 00 01 00 00 is 16384, so the audio
	// sits at 10 + 16384 and the buffer ends exactly behind the frame.

	U8 tag23Shift[10 + 16384 + 4] = { 0 };
	tag23Shift[0] = 'I'; tag23Shift[1] = 'D'; tag23Shift[2] = '3'; tag23Shift[3] = 0x03;
	tag23Shift[7] = 0x01; tag23Shift[8] = 0x00; tag23Shift[9] = 0x00;
	Buffer_memcpy(Buffer_createRef(tag23Shift + 10 + 16384, 4), Buffer_createRefConst(mp3Sync, 4));

	Test_assert(t, "id3v2.3 shift 14 mp3", DecodeFormat_probe(tag23Shift, sizeof(tag23Shift)) == EDecodeFormat_Mp3);

	//A synchsafe size byte with the high bit set is malformed, and what follows a tag that is neither
	// FLAC nor an MP3 frame is Unknown either way.

	const U8 badSynchsafe[] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0xFF, 0xFB, 0x90, 0x00 };
	Test_assert(t, "id3 bad synchsafe", DecodeFormat_probe(badSynchsafe, sizeof(badSynchsafe)) == EDecodeFormat_Unknown);

	U8 tagJunk[10 + 4] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	tagJunk[10] = 'j'; tagJunk[11] = 'u'; tagJunk[12] = 'n'; tagJunk[13] = 'k';
	Test_assert(t, "id3 then junk", DecodeFormat_probe(tagJunk, sizeof(tagJunk)) == EDecodeFormat_Unknown);
}

extern "C" void Test_DecodeProbeStream(Test *t) {

	Test_setModule(t, "DecodeFormat_probeStream");

	oxc::RefPtr<MemoryStream> stream;
	DecodeFormat format = EDecodeFormat_Mp3;

	//Empty stream: Unknown is the answer, not a failure.

	if(!bytesStream(t, NULL, 0, stream))
		return;

	Test_assert(t, "empty ok", DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
	Test_assert(t, "empty unknown", format == EDecodeFormat_Unknown);

	//Offset past the end is the same.

	format = EDecodeFormat_Wav;
	Test_assert(t, "past end ok", DecodeFormat_probeStream(stream.handle(), 8, 0, t->alloc, &format, &t->err));
	Test_assert(t, "past end unknown", format == EDecodeFormat_Unknown);

	//The same answers with e_rr NULL: a success writes nothing to the error pointer it was handed NULL.

	format = EDecodeFormat_Mp3;
	Test_assert(t, "empty ok null err", DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, NULL));
	Test_assert(t, "empty unknown null err", format == EDecodeFormat_Unknown);

	stream.release();

	//ID3v2.3 with a 200 byte tag, then an MP3 frame: 214 bytes, past any window, so only the stream
	// probe reads around the tag. 200 is synchsafe 00 00 01 48.

	U8 big[10 + 200 + 4] = { 0 };
	big[0] = 'I'; big[1] = 'D'; big[2] = '3'; big[3] = 0x03;
	big[8] = 0x01; big[9] = 0x48;
	Buffer_memcpy(Buffer_createRef(big + 210, 4), Buffer_createRefConst(mp3Sync, 4));

	if(!bytesStream(t, big, sizeof(big), stream))
		return;

	format = EDecodeFormat_Unknown;
	Test_assert(t, "big tag ok", DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
	Test_assert(t, "big tag mp3", format == EDecodeFormat_Mp3);

	//Starting inside the tag there is no magic to find.

	format = EDecodeFormat_Mp3;
	Test_assert(t, "mid tag ok", DecodeFormat_probeStream(stream.handle(), 5, 0, t->alloc, &format, &t->err));
	Test_assert(t, "mid tag unknown", format == EDecodeFormat_Unknown);

	//The read bound, counted by the stream itself: the tag reaches past the window, so the probe reads
	// the 16 byte window and the 4 bytes behind the tag, and nothing more.

	{
		OxStream *str = RefPtr_data(stream.handle(), OxStream);
		const StreamFunc read = str->read;

		TestDecode_countedBytes = 0;
		TestDecode_countedReadBase = read;
		str->read = TestDecode_countingRead;

		format = EDecodeFormat_Unknown;
		Test_assert(t, "bound ok", DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
		Test_assert(t, "bound bytes", TestDecode_countedBytes == 20);

		str->read = read;
	}

	stream.release();

	//The same with a v2.4 footer tag past the window: the extra read has to land on the audio, not on
	// the footer's "3DI". The size field excludes the footer, so the audio sits at 10 + 200 + 10.

	U8 bigFooter[10 + 200 + 10 + 4] = { 0 };
	bigFooter[0] = 'I'; bigFooter[1] = 'D'; bigFooter[2] = '3'; bigFooter[3] = 0x04;
	bigFooter[5] = 0x10;
	bigFooter[8] = 0x01; bigFooter[9] = 0x48;
	bigFooter[210] = '3'; bigFooter[211] = 'D'; bigFooter[212] = 'I';
	Buffer_memcpy(Buffer_createRef(bigFooter + 220, 4), Buffer_createRefConst(mp3Sync, 4));

	if(!bytesStream(t, bigFooter, sizeof(bigFooter), stream))
		return;

	format = EDecodeFormat_Unknown;
	Test_assert(t, "big footer tag ok", DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, &format, &t->err));
	Test_assert(t, "big footer tag mp3", format == EDecodeFormat_Mp3);

	stream.release();

	//ID3v2.3 with a 4-byte size whose top byte is set: synchsafe 01 00 00 00 is 2 MiB, so the audio sits
	// at 10 + 2097152; a size term that shifts lands on a zero byte and answers Unknown.

	MemoryStreamRef *raw21 = nullptr;

	if(!Test_assert(t, "2 MiB tag stream", MemoryStream_create(
		10 + 2097152 + 4, EMemoryStreamFlags_IsWritable, probeStreamType(t), &raw21, &t->err
	)))
		return;

	oxc::RefPtr<MemoryStream> big21 = oxc::RefPtr<MemoryStream>::adopt(raw21);
	OxStream *s21 = RefPtr_data(raw21, OxStream);

	U8 header21[10] = { 'I', 'D', '3', 0x03, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00 };
	U8 frame21[4] = { 0xFF, 0xFB, 0x90, 0x00 };

	if (
		Test_assert(t, "2 MiB tag header", Stream_write(
			s21, 0, 10, Buffer_createRefConst(header21, 10), t->alloc, &t->err
		)) &&
		Test_assert(t, "2 MiB tag frame", Stream_write(
			s21, 10 + 2097152, 4, Buffer_createRefConst(frame21, 4), t->alloc, &t->err
		))
	) {
		format = EDecodeFormat_Unknown;
		Test_assert(t, "2 MiB tag ok", DecodeFormat_probeStream(big21.handle(), 0, 0, t->alloc, &format, &t->err));
		Test_assert(t, "2 MiB tag mp3", format == EDecodeFormat_Mp3);
	}

	big21.release();

	//A region: the WAV starts at offset 8 and the region ends right after it.

	U8 mixed[8 + 12] = { 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA };
	Buffer_memcpy(Buffer_createRef(mixed + 8, 12), Buffer_createRefConst("RIFF$\x00\x00\x00WAVE", 12));

	if(!bytesStream(t, mixed, sizeof(mixed), stream))
		return;

	format = EDecodeFormat_Unknown;
	Test_assert(t, "region ok", DecodeFormat_probeStream(stream.handle(), 8, 12, t->alloc, &format, &t->err));
	Test_assert(t, "region wav", format == EDecodeFormat_Wav);

	//A region too small for the magic, and a region that runs past the stream (clamped, still decidable).

	format = EDecodeFormat_Wav;
	Test_assert(t, "short region ok", DecodeFormat_probeStream(stream.handle(), 8, 4, t->alloc, &format, &t->err));
	Test_assert(t, "short region unknown", format == EDecodeFormat_Unknown);

	format = EDecodeFormat_Unknown;
	Test_assert(t, "clamped region ok", DecodeFormat_probeStream(stream.handle(), 8, 1000, t->alloc, &format, &t->err));
	Test_assert(t, "clamped wav", format == EDecodeFormat_Wav);

	stream.release();

	//Bad arguments. The harness counts an assert failed while Test.err is set, so expected errors land in a local.

	if(!bytesStream(t, mixed, sizeof(mixed), stream))
		return;

	Error err = Error_none();

	format = EDecodeFormat_Wav;
	Test_assert(t, "null stream",
		!DecodeFormat_probeStream(NULL, 0, 0, t->alloc, &format, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0 &&
		format == EDecodeFormat_Wav
	);

	//The same refusal with e_rr NULL: the null check runs before anything is written.

	format = EDecodeFormat_Wav;
	Test_assert(t, "null stream null err", (
		!DecodeFormat_probeStream(NULL, 0, 0, t->alloc, &format, NULL) && format == EDecodeFormat_Wav
	));

	err = Error_none();
	Test_assert(t, "null out",
		!DecodeFormat_probeStream(stream.handle(), 0, 0, t->alloc, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 4 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "null alloc",
		!DecodeFormat_probeStream(stream.handle(), 0, 0, NULL, &format, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 3 && err.errorSubId == 0
	);

	//An empty region past the end is a success that publishes Unknown.

	format = EDecodeFormat_Wav;
	Test_assert(t, "empty region ok",
		DecodeFormat_probeStream(stream.handle(), sizeof(mixed), 0, t->alloc, &format, NULL) &&
		format == EDecodeFormat_Unknown
	);

	stream.release();
}

extern "C" void Test_DecodeFormatTables(Test *t) {

	Test_setModule(t, "EDecodeFormat tables");

	U32 missingNames = 0;
	U32 firstMissing = EDecodeFormat_Count;    //The first format without a name, Count when all have one

	for (U32 i = 0; i < EDecodeFormat_Count; ++i)
		if(!EDecodeFormat_name[i] || !EDecodeFormat_name[i][0]) {
			++missingNames;

			if (firstMissing == EDecodeFormat_Count)
				firstMissing = i;
		}

	if (missingNames) {

		CharString msg = CharString_createNull();

		if (CharString_format(t->alloc, &msg, NULL, "name missing for format %u", (unsigned) firstMissing))
			Test_print(t, msg.ptr);

		CharString_free(&msg, t->alloc);
	}

	Test_assert(t, "name set", missingNames == 0);

	Test_assert(t, "wav owned", DecodeFormat_isOwned(EDecodeFormat_Wav));
	Test_assert(t, "mp3 owned", DecodeFormat_isOwned(EDecodeFormat_Mp3));
	Test_assert(t, "flac owned", DecodeFormat_isOwned(EDecodeFormat_Flac));
	Test_assert(t, "png owned", DecodeFormat_isOwned(EDecodeFormat_Png));
	Test_assert(t, "jpeg owned", DecodeFormat_isOwned(EDecodeFormat_Jpeg));
	Test_assert(t, "mp4 not owned", !DecodeFormat_isOwned(EDecodeFormat_Mp4));
	Test_assert(t, "matroska not owned", !DecodeFormat_isOwned(EDecodeFormat_Matroska));
	Test_assert(t, "unknown not owned", !DecodeFormat_isOwned(EDecodeFormat_Unknown));

	EDecodeBackendKind order[EDecodeBackendKind_Count];

	U8 length = DecodeFormat_backendOrder(EDecodeFormat_Wav, order);
	Test_assert(t, "wav order length", length == 3);
	Test_assert(t, "wav order own", order[0] == EDecodeBackendKind_Own);
	Test_assert(t, "wav order os", order[1] == EDecodeBackendKind_Os);
	Test_assert(t, "wav order extension", order[2] == EDecodeBackendKind_Extension);

	length = DecodeFormat_backendOrder(EDecodeFormat_Mp4, order);
	Test_assert(t, "mp4 order length", length == 2);
	Test_assert(t, "mp4 order os", order[0] == EDecodeBackendKind_Os);
	Test_assert(t, "mp4 order extension", order[1] == EDecodeBackendKind_Extension);

	Test_assert(t, "unknown order empty", DecodeFormat_backendOrder(EDecodeFormat_Unknown, order) == 0);
	Test_assert(t, "count order empty", DecodeFormat_backendOrder(EDecodeFormat_Count, order) == 0);
	Test_assert(t, "null order", DecodeFormat_backendOrder(EDecodeFormat_Wav, NULL) == 0);
}
