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

//formats/decode/test/test_decode_audio.cpp

#include "test_decode_stream.hpp"

namespace oxc { namespace c {
	#include "formats/decode/decode_audio.h"
	#include "formats/wav/wav_file.h"
	#include "types/base/constants.h"
} }

using namespace oxc::c;

namespace {

	bool wavStream(
		Test *t,
		const oxc::MemoryStreamType &type,
		const void *samples,
		U64 sampleBytes,
		Bool isStereo,
		U32 freq,
		U16 stride,
		Bool isPcm,
		oxc::RefPtr<MemoryStream> &out
	) {

		out.release();
		oxc::RefPtr<MemoryStream> in;

		if(!bytesStream(t, type, samples, sampleBytes, in))
			return false;

		MemoryStreamRef *rawW = nullptr;

		const Bool created = Test_assert(t, "output stream", MemoryStream_create(
			0, EMemoryStreamFlags_WriteResize, &type.type, &rawW, &t->err
		));

		const oxc::RefPtr<MemoryStream> w = oxc::RefPtr<MemoryStream>::adopt(rawW);

		const Bool written = created && Test_assert(t, "wav write",
			WAV_write(w.handle(), in.handle(), 0, 0, sampleBytes, isStereo, freq, stride, isPcm,
				nullptr, t->alloc, &t->err
			)
		);

		if(!written)
			return false;

		out = w;
		return true;
	}

	bool decodeCheck(
		Test *t,
		const char *name,
		const void *samples,
		U64 sampleBytes,
		Bool isStereo,
		U32 freq,
		U16 stride,
		Bool isPcm,
		U16 channels,
		U64 totalFrames,
		const F32 *expected
	) {

		const oxc::MemoryStreamType type(t->alloc);

		oxc::RefPtr<MemoryStream> stream;
		DecodeAudio *decoder = nullptr;

		if(!wavStream(t, type, samples, sampleBytes, isStereo, freq, stride, isPcm, stream))
			return false;

		const Bool opened = DecodeAudio_open(EDecodeFormat_Wav, stream.handle(), 0, 0, t->alloc, &decoder, &t->err);

		stream.release();

		if(!Test_assert(t, name, opened && decoder)) {
			DecodeAudio_close(&decoder);
			return false;
		}

		Test_assert(t, "info rate", decoder->info.sampleRate == freq);
		Test_assert(t, "info channels", decoder->info.channels == channels);
		Test_assert(t, "info frames", decoder->info.totalFrames == totalFrames);
		Test_assert(t, "info seekable", decoder->info.seekable);
		Test_assert(t, "info duration", decoder->info.duration == totalFrames * SECOND / freq);
		Test_assert(t, "format", decoder->format == EDecodeFormat_Wav);

		oxc::Buffer outBuf(*t->alloc);
		const U64 sampleCount = totalFrames * channels;

		if(!Test_assert(t, "out alloc",
			outBuf.createUninitializedBytes(sampleCount * sizeof(F32), &t->err)
		)) {
			DecodeAudio_close(&decoder);
			return false;
		}

		F32 *f = (F32*) outBuf.handle().ptrNonConst;
		U64 framesRead = 0;

		const Bool readOk = Test_assert(t, "read all",
			DecodeAudio_readFrames(decoder, totalFrames, f, &framesRead, &t->err) && framesRead == totalFrames
		);

		if(readOk && expected)
			Test_assert(t, name, Buffer_eq(outBuf.handle(), Buffer_createRefConst(expected, sampleCount * sizeof(F32))));

		framesRead = 1;
		Test_assert(t, "end reads 0",
			DecodeAudio_readFrames(decoder, totalFrames, f, &framesRead, &t->err) && framesRead == 0
		);

		DecodeAudio_close(&decoder);

		Test_assert(t, "close nulls", !decoder);

		return opened && readOk;
	}

	I16 largeGen(U64 i) {
		return (I16) ((I32) (i * 257) % 50000 - 25000);
	}

	I16 largeGenRight(U64 i) {
		return (I16) ((I32) (i * 7919) % 50000 - 25000);
	}

	F32 largeExp(I16 v) {
		return (F32) ((F64) v / 32767.0);
	}

	U64 largeCheckMono(const F32 *out, U64 frames) {

		U64 mismatches = 0;

		for(U64 i = 0; i < frames; ++i)
			if(out[i] != largeExp(largeGen(i)))
				++mismatches;

		return mismatches;
	}

	U64 largeCheckStereo(const F32 *out, U64 frames) {

		U64 mismatches = 0;

		for(U64 i = 0; i < frames; ++i) {

			if(out[2 * i] != largeExp(largeGen(i)))
				++mismatches;

			if(out[2 * i + 1] != largeExp(largeGenRight(i)))
				++mismatches;
		}

		return mismatches;
	}

}

extern "C" void Test_DecodeFindBackend(Test *t) {

	Test_setModule(t, "DecodeAudio backend selection");

	const DecodeAudioBackend *wav = DecodeAudio_findBackend(EDecodeFormat_Wav);

	Test_assert(t, "wav backend found", wav);
	Test_assert(t, "wav backend own", wav && wav->kind == EDecodeBackendKind_Own);
	Test_assert(t, "wav backend version", wav && wav->interfaceVersion == DECODE_AUDIO_INTERFACE_VERSION);
	Test_assert(t, "wav backend name", wav && wav->name && wav->name[0]);
	Test_assert(t, "wav backend seeks", wav && wav->seekFrame);

	Test_assert(t, "no mp3 backend", !DecodeAudio_findBackend(EDecodeFormat_Mp3));
	Test_assert(t, "no flac backend", !DecodeAudio_findBackend(EDecodeFormat_Flac));
	Test_assert(t, "no png backend", !DecodeAudio_findBackend(EDecodeFormat_Png));
	Test_assert(t, "no jpeg backend", !DecodeAudio_findBackend(EDecodeFormat_Jpeg));
	Test_assert(t, "no unknown backend", !DecodeAudio_findBackend(EDecodeFormat_Unknown));
	Test_assert(t, "no count backend", !DecodeAudio_findBackend(EDecodeFormat_Count));

	const DecodeAudioBackend *const *backends = nullptr;
	U64 count = 0;

	DecodeAudio_builtinBackends(&backends, &count);

	Test_assert(t, "one builtin", count == 1);
	Test_assert(t, "builtin is the wav backend", count == 1 && backends[0] == wav);

	DecodeAudio_builtinBackends(nullptr, nullptr);    //Both outputs are optional
}

extern "C" void Test_DecodeWavFormats(Test *t) {

	Test_setModule(t, "DecodeAudio WAV formats");

	const I16 s16[] = { 0, 0, 32767, -32768, 16384, -16384, -1, 1 };

	const F32 e16[] = {
		0, 0, 1, -1,
		(F32) (16384.0 / 32767.0), (F32) (-16384.0 / 32767.0), (F32) (-1.0 / 32767.0), (F32) (1.0 / 32767.0)
	};

	decodeCheck(t, "pcm16 stereo", s16, sizeof(s16), true, 44100, 16, true, 2, 4, e16);

	const U8 u8[] = { 0x00, 0x80, 0xFF };
	const F32 e8[] = { -1, 0, 1 };
	decodeCheck(t, "pcm8 mono", u8, sizeof(u8), false, 8000, 8, true, 1, 3, e8);

	const U8 s24[] = { 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x7F, 0x00, 0x00, 0x80 };
	const F32 e24[] = { 0, 1, -1 };
	decodeCheck(t, "pcm24 mono", s24, sizeof(s24), false, 48000, 24, true, 1, 3, e24);

	const I32 s32[] = { 0, 0x7FFFFFFF, (I32) 0x80000000 };
	const F32 e32[] = { 0, 1, -1 };
	decodeCheck(t, "pcm32 mono", s32, sizeof(s32), false, 44100, 32, true, 1, 3, e32);

	const F32 f32[] = { 0.25f, -0.5f, 1.0f, -1.0f, 0.0f };
	decodeCheck(t, "f32 mono", f32, sizeof(f32), false, 22050, 32, false, 1, 5, f32);

	const F64 f64[] = { 0.5, -0.5, 0.0, 1.0 };
	const F32 e64[] = { 0.5f, -0.5f, 0.0f, 1.0f };
	decodeCheck(t, "f64 stereo", f64, sizeof(f64), true, 96000, 64, false, 2, 2, e64);
}

extern "C" void Test_DecodeWavReadSeek(Test *t) {

	const oxc::MemoryStreamType type(t->alloc);

	Test_setModule(t, "DecodeAudio WAV read and seek");

	const U64 frames = 100;
	I16 samples[100];

	for(U64 i = 0; i < frames; ++i)
		samples[i] = (I16) ((I32) i * 300 - 15000);

	oxc::RefPtr<MemoryStream> stream;
	DecodeAudio *decoder = nullptr;

	if(!wavStream(t, type, samples, sizeof(samples), false, 44100, 16, true, stream))
		return;

	const Bool openOk = Test_assert(t, "open",
		DecodeAudio_open(EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &t->err)
	);

	if(!openOk) {
		stream.release();
		return;
	}

	stream.release();

	Error err = Error_none();
	F32 value = 0;

	Test_assert(
		t, "missing count", !DecodeAudio_readFrames(decoder, 1, &value, nullptr, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 3 && !err.errorSubId
	);

	Test_assert(t, "probed as wav", decoder->format == EDecodeFormat_Wav);
	Test_assert(t, "total frames", decoder->info.totalFrames == frames);

	F32 w[frames] = {}, a[frames + 10] = {}, c[13] = {};
	U64 read = 0;
	Test_assert(t, "read all", DecodeAudio_readFrames(decoder, frames, w, &read, &t->err) && read == frames);

	U64 done = 0;
	Bool chunked = Test_assert(t, "seek 0", DecodeAudio_seekFrame(decoder, 0, &t->err));

	while(chunked && done < frames) {

		const U64 want = frames - done < 13 ? frames - done : 13;
		read = 0;

		chunked = DecodeAudio_readFrames(decoder, want, c, &read, &t->err) && read == want;

		if(chunked) {
			Buffer_memcpy(Buffer_createRef(a + done, read * sizeof(F32)), Buffer_createRefConst(c, read * sizeof(F32)));
			done += read;
		}
	}

	Test_assert(
		t, "chunked identical", chunked && Buffer_eq(Buffer_createRefConst(w, sizeof(w)), Buffer_createRefConst(a, sizeof(w)))
	);

	Test_assert(t, "seek 50", DecodeAudio_seekFrame(decoder, 50, &t->err));

	read = 0;
	Test_assert(t, "read 10 at 50", DecodeAudio_readFrames(decoder, 10, c, &read, &t->err) && read == 10);

	Test_assert(
		t, "seek slice matches", read == 10 &&
		Buffer_eq(Buffer_createRefConst(c, 10 * sizeof(F32)), Buffer_createRefConst(w + 50, 10 * sizeof(F32)))
	);

	Test_assert(t, "seek past end", DecodeAudio_seekFrame(decoder, frames + 5, &t->err));

	read = 1;
	Test_assert(t, "past end reads 0",
		DecodeAudio_readFrames(decoder, 8, c, &read, &t->err) && read == 0
	);

	Test_assert(t, "seek back", DecodeAudio_seekFrame(decoder, 0, &t->err));

	read = 0;
	Test_assert(t, "reread whole",
		DecodeAudio_readFrames(decoder, frames + 10, a, &read, &t->err) && read == frames
	);

	DecodeAudio_close(&decoder);

}

extern "C" void Test_DecodeWavOffsetAndErrors(Test *t) {

	const oxc::MemoryStreamType type(t->alloc);

	Test_setModule(t, "DecodeAudio WAV offset and errors");

	oxc::RefPtr<MemoryStream> wav;
	const I16 samples[4] = { 0, 1000, -1000, 32767 };

	if(!wavStream(t, type, samples, sizeof(samples), false, 11025, 16, true, wav))
		return;

	OxStream *ws = RefPtr_data(wav.handle(), OxStream);
	const U64 wavSize = ws->size;

	if(!Test_assert(t, "wav fits the copy buffer", wavSize <= 64))
		return;

	DecodeAudio *decoder = nullptr;
	DecodeAudio sentinel{};
	DecodeAudio *openOut = &sentinel;    //Non-owning; a refused open leaves it untouched

	Error err = Error_none();

	Test_assert(t, "count format refused",
		!DecodeAudio_open(EDecodeFormat_Count, wav.handle(), 0, 0, t->alloc, &openOut, &err) &&
		err.genericError == EGenericError_InvalidEnum && err.paramId == 0 && err.errorSubId == 0 &&
		openOut == &sentinel
	);

	err = Error_none();
	openOut = &sentinel;
	Test_assert(t, "null stream refused",
		!DecodeAudio_open(EDecodeFormat_Wav, nullptr, 0, 0, t->alloc, &openOut, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 1 && err.errorSubId == 0 &&
		openOut == &sentinel
	);

	err = Error_none();
	Test_assert(t, "null out refused",
		!DecodeAudio_open(EDecodeFormat_Wav, wav.handle(), 0, 0, t->alloc, nullptr, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 5 && err.errorSubId == 0
	);

	err = Error_none();
	openOut = &sentinel;
	Test_assert(t, "null alloc refused",
		!DecodeAudio_open(EDecodeFormat_Wav, wav.handle(), 0, 0, nullptr, &openOut, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 4 && err.errorSubId == 0 &&
		openOut == &sentinel
	);

	err = Error_none();
	StreamRef untyped{};
	DecodeAudio untypedSentinel{};
	DecodeAudio *untypedOut = &untypedSentinel;

	Test_assert(t, "untypedStreamRefused",
		!DecodeAudio_open(EDecodeFormat_Wav, &untyped, 0, 0, t->alloc, &untypedOut, &err) &&
		err.genericError == EGenericError_InvalidState && err.paramId == 0 && err.errorSubId == 1 &&
		untypedOut == &untypedSentinel
	);

	err = Error_none();
	Test_assert(
		t, "null decoder read", !DecodeAudio_readFrames(nullptr, 1, nullptr, nullptr, &err) &&
		err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
	);

	err = Error_none();
	Test_assert(
		t, "null decoder seek", !DecodeAudio_seekFrame(nullptr, 0, &err) &&
		err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
	);

	Test_assert(t, "null decoder read null err", !DecodeAudio_readFrames(nullptr, 1, nullptr, nullptr, NULL));
	Test_assert(t, "null decoder seek null err", !DecodeAudio_seekFrame(nullptr, 0, NULL));

	DecodeAudio_close(nullptr);
	DecodeAudio_close(&decoder);    //Already NULL

	MemoryStreamRef *rawBoxed = nullptr;

	if(Test_assert(t, "boxed stream", MemoryStream_create(
		wavSize + 8, EMemoryStreamFlags_IsWritable, &type.type, &rawBoxed, &t->err
	))) {

		const oxc::RefPtr<MemoryStream> boxed = oxc::RefPtr<MemoryStream>::adopt(rawBoxed);

		U8 buf[64];
		OxStream *bs = RefPtr_data(rawBoxed, OxStream);

		Test_assert(t, "prefix", Stream_write(bs, 0, 8, Buffer_createRefConst("JUNKJUNK", 8), t->alloc, &t->err));
		Test_assert(t, "read wav", Stream_read(ws, 0, wavSize, Buffer_createRef(buf, wavSize), t->alloc, &t->err));
		Test_assert(t, "write wav", Stream_write(bs, 8, wavSize, Buffer_createRef(buf, wavSize), t->alloc, &t->err));

		if(Test_assert(t, "open at offset",
			DecodeAudio_open(EDecodeFormat_Unknown, boxed.handle(), 8, 0, t->alloc, &decoder, &t->err)
		)) {
			Test_assert(t, "offset format", decoder->format == EDecodeFormat_Wav);
			Test_assert(t, "offset frames", decoder->info.totalFrames == 4);
			DecodeAudio_close(&decoder);
		}

		Test_assert(t, "open with length",
			DecodeAudio_open(EDecodeFormat_Wav, boxed.handle(), 8, wavSize, t->alloc, &decoder, &t->err)
		);

		DecodeAudio_close(&decoder);

		err = Error_none();
		Test_assert(t, "truncated refused",
			!DecodeAudio_open(EDecodeFormat_Wav, boxed.handle(), 8, wavSize / 2, t->alloc, &decoder, &err) &&
			err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && !err.errorSubId
		);

		Test_assert(t, "truncated out null", !decoder);
	}

	wav.release();

	oxc::RefPtr<MemoryStream> junk;

	if(bytesStream(t, type, "hello world!", 12, junk)) {

		err = Error_none();
		Test_assert(t, "junk refused",
			!DecodeAudio_open(EDecodeFormat_Unknown, junk.handle(), 0, 0, t->alloc, &decoder, &err) &&
			err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && !err.errorSubId
		);

		Test_assert(t, "junk out null", !decoder);
	}

	const U8 mp3Sync[4] = { 0xFF, 0xFB, 0x90, 0x00 };

	if(bytesStream(t, type, mp3Sync, sizeof(mp3Sync), junk)) {

		err = Error_none();
		Test_assert(t, "mp3 no backend",
			!DecodeAudio_open(EDecodeFormat_Unknown, junk.handle(), 0, 0, t->alloc, &decoder, &err) &&
			err.genericError == EGenericError_InvalidState && err.paramId == 0 && err.errorSubId == 0
		);

		Test_assert(t, "mp3 out null", !decoder);
	}

	if(bytesStream(t, type, "fLaC\x00\x00\x00\"", 8, junk)) {

		err = Error_none();
		DecodeAudio flacSentinel{};
		DecodeAudio *flacOut = &flacSentinel;

		Test_assert(t, "flac no backend",
			!DecodeAudio_open(EDecodeFormat_Flac, junk.handle(), 0, 0, t->alloc, &flacOut, &err) &&
			err.genericError == EGenericError_InvalidState && err.paramId == 0 && err.errorSubId == 0 &&
			flacOut == &flacSentinel
		);
	}

	oxc::RefPtr<MemoryStream> nullErr;

	if(wavStream(t, type, samples, sizeof(samples), false, 11025, 16, true, nullErr)) {

		DecodeAudio *d = nullptr;

		if(Test_assert(t, "open null err",
			DecodeAudio_open(EDecodeFormat_Wav, nullErr.handle(), 0, 0, t->alloc, &d, NULL) && d
		)) {

			F32 out[4] = {};
			U64 read = 0;

			Test_assert(t, "read null err", DecodeAudio_readFrames(d, 4, out, &read, NULL) && read == 4);
			Test_assert(t, "seek null err", DecodeAudio_seekFrame(d, 0, NULL));
			Test_assert(t, "reread null err", DecodeAudio_readFrames(d, 4, out, &read, NULL) && read == 4);
			Test_assert(t, "values null err", out[1] == (F32) (1000.0 / 32767.0));

			DecodeAudio_close(&d);
		}
	}

	if(bytesStream(t, type, "hello world!", 12, junk))
		Test_assert(t, "junk refused null err",
			!DecodeAudio_open(EDecodeFormat_Unknown, junk.handle(), 0, 0, t->alloc, &decoder, NULL) && !decoder
		);
}

extern "C" void Test_DecodeWavLargeRead(Test *t) {

	const oxc::MemoryStreamType type(t->alloc);

	Test_setModule(t, "DecodeAudio WAV large reads");

	const U64 frames = 4096 * 2 + 37;
	I16 mono[4096 * 2 + 37];

	for(U64 i = 0; i < frames; ++i)
		mono[i] = largeGen(i);

	oxc::RefPtr<MemoryStream> stream;

	if(!wavStream(t, type, mono, sizeof(mono), false, 44100, 16, true, stream))
		return;

	DecodeAudio *decoder = nullptr;

	if(!Test_assert(t, "large open",
		DecodeAudio_open(EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &t->err) && decoder
	)) {
		stream.release();
		return;
	}

	stream.release();

	Test_assert(t, "large frames", decoder->info.totalFrames == frames);

	oxc::Buffer whole(*t->alloc);

	if(!Test_assert(t, "alloc whole", whole.createUninitializedBytes(frames * sizeof(F32), &t->err))) {
		DecodeAudio_close(&decoder);
		return;
	}

	F32 s[13] = {};
	F32 *w = (F32*) whole.handle().ptrNonConst;
	U64 read = 0;

	Test_assert(t, "small read", DecodeAudio_readFrames(decoder, 13, s, &read, &t->err) && read == 13);

	Test_assert(t, "seek back to 0", DecodeAudio_seekFrame(decoder, 0, &t->err));

	Test_assert(t, "large read",
		DecodeAudio_readFrames(decoder, frames, w, &read, &t->err) && read == frames
	);

	Test_assert(t, "mono samples exact", read == frames && largeCheckMono(w, frames) == 0);

	Test_assert(t, "exact 4096",
		DecodeAudio_seekFrame(decoder, 0, &t->err) &&
		DecodeAudio_readFrames(decoder, 4096, w, &read, &t->err) && read == 4096 &&
		largeCheckMono(w, 4096) == 0
	);

	Test_assert(t, "exact 4097",
		DecodeAudio_seekFrame(decoder, 0, &t->err) &&
		DecodeAudio_readFrames(decoder, 4097, w, &read, &t->err) && read == 4097 &&
		largeCheckMono(w, 4097) == 0
	);

	DecodeAudio_close(&decoder);

	I16 stereo[2 * (4096 * 2 + 37)];

	for(U64 i = 0; i < frames; ++i) {
		stereo[2 * i] = largeGen(i);
		stereo[2 * i + 1] = largeGenRight(i);
	}

	RecordingAllocator rec;
	TestDecode_recordingInit(&rec, t->alloc);

	oxc::RefPtr<MemoryStream> stereoStream;

	if(!wavStream(t, type, stereo, sizeof(stereo), true, 44100, 16, true, stereoStream))
		return;

	DecodeAudio *stereoDecoder = nullptr;

	if(!Test_assert(t, "stereo open",
		DecodeAudio_open(EDecodeFormat_Wav, stereoStream.handle(), 0, 0, &rec.alloc, &stereoDecoder, &t->err) &&
		stereoDecoder
	)) {
		stereoStream.release();
		return;
	}

	stereoStream.release();

	oxc::Buffer stereoOut(*t->alloc);

	if(!Test_assert(t, "alloc stereo out",
		stereoOut.createUninitializedBytes(frames * 2 * sizeof(F32), &t->err)
	)) {
		DecodeAudio_close(&stereoDecoder);
		return;
	}

	F32 *so = (F32*) stereoOut.handle().ptrNonConst;
	U64 sread = 0;

	Test_assert(t, "stereo small read",
		DecodeAudio_readFrames(stereoDecoder, 13, so, &sread, &t->err) && sread == 13
	);

	Test_assert(t, "stereo seek back to 0", DecodeAudio_seekFrame(stereoDecoder, 0, &t->err));

	Test_assert(t, "stereo large read",
		DecodeAudio_readFrames(stereoDecoder, frames, so, &sread, &t->err) && sread == frames
	);

	Test_assert(t, "stereo samples exact", sread == frames && largeCheckStereo(so, frames) == 0);

	Bool scratchSized = false;

	for(U64 i = 0; i < rec.sizeCount; ++i)
		scratchSized = scratchSized || rec.sizes[i] == 4096 * 4;    //chunkFrames * blockSize, 16-bit stereo

	Test_assert(t, "scratch sized by block", scratchSized);

	DecodeAudio_close(&stereoDecoder);
}

extern "C" void Test_DecodeWavAllocFailures(Test *t) {

	const oxc::MemoryStreamType type(t->alloc);

	Test_setModule(t, "DecodeAudio allocation failures");

	const I16 samples[4] = { 0, 1000, -1000, 32767 };

	oxc::RefPtr<MemoryStream> stream;

	if(!wavStream(t, type, samples, sizeof(samples), false, 11025, 16, true, stream))
		return;

	RecordingAllocator rec;
	TestDecode_recordingInit(&rec, t->alloc);
	rec.failAt = 1;

	DecodeAudio *decoder = nullptr;
	Error err = Error_none();

	Test_assert(t, "storage failure refused",
		!DecodeAudio_open(EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &err) &&
		err.genericError == EGenericError_OutOfMemory && !err.paramId && !err.errorSubId
	);

	Test_assert(t, "storage failure no decoder", !decoder);
	Test_assert(t, "storage failure one reference", AtomicI64_load(&stream.handle()->refCount) == 1);

	rec.failAt = 4;
	err = Error_none();

	Test_assert(t, "backend failure refused",
		!DecodeAudio_open(EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &err) &&
		err.genericError == EGenericError_OutOfMemory && !err.paramId && !err.errorSubId
	);

	Test_assert(t, "backend failure no decoder", !decoder);
	Test_assert(t, "backend failure one reference", AtomicI64_load(&stream.handle()->refCount) == 1);

	rec.failAt = 0;
	err = Error_none();

	if(!Test_assert(t, "open after failures",
		DecodeAudio_open(EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &err) && decoder
	)) {
		stream.release();
		return;
	}

	stream.release();

	rec.failAt = rec.calls + 1;    //The next allocation through the wrapper is the read's scratch
	err = Error_none();
	F32 out[4] = {};
	U64 read = 7;

	Test_assert(t, "scratch failure read",
		!DecodeAudio_readFrames(decoder, 4, out, &read, &err) &&
		err.genericError == EGenericError_OutOfMemory && !err.paramId && !err.errorSubId
	);

	Test_assert(t, "scratch failure zero frames", read == 0);

	rec.failAt = 0;
	err = Error_none();

	Test_assert(t, "read after scratch failure",
		DecodeAudio_readFrames(decoder, 4, out, &read, &err) && read == 4
	);

	Test_assert(t, "read after scratch failure values", out[1] == (F32) (1000.0 / 32767.0));

	DecodeAudio_close(&decoder);
}
