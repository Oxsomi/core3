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
//
//Decode layer coverage: backend selection, every WAV PCM and float format, reads and seeks, offsets
//and refused opens, and crafted WAV bytes. A C++ TU: memory_stream.hpp comes first (it pulls the
//shared C dependencies into oxc::c and brings the oxc::RefPtr wrapper in), the remaining C headers
//land in oxc::c below so their declarations carry C linkage, and the entries keep C linkage for the
//C main in test_decode_main.c.
//Streams are oxc::RefPtr owned; the C API borrows through handle(). Decoders are plain pointers:
//DecodeAudio_close frees one and nulls the caller's variable.

#include "types/container/memory_stream.hpp"

//The C test framework carries an extern "C" guard, so include it inside oxc::c (after the wrapper,
//which already pulled its C-header deps into oxc::c). Its declarations then live in oxc::c with C
//linkage, matching the C-compiled framework, and share the same oxc::c::Allocator / Error types.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/decode/decode_audio.h"
	#include "formats/wav/wav_file.h"
	#include "types/base/constants.h"
} }

using namespace oxc;

namespace {

	//The stream type has to outlive every stream made from it
	c::RefPtrType audioStreamTypeStorage;

	const c::RefPtrType *audioStreamType(c::Test *t) {

		audioStreamTypeStorage = c::MemoryStream_makeType(t->alloc);
		return &audioStreamTypeStorage;
	}

	//A writable memory stream holding `bytes`.
	bool bytesStream(c::Test *t, const void *bytes, c::U64 length, oxc::RefPtr<c::MemoryStream> &out) {

		out.release();

		c::MemoryStreamRef *raw = nullptr;

		if(!Test_assert(t, "stream create", c::MemoryStream_create(
			length, c::EMemoryStreamFlags_IsWritable, audioStreamType(t), &raw, &t->err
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

	//A resizable memory stream with a WAV written through WAV_write: `samples` raw sample bytes, `stride` bits.
	bool wavStream(c::Test *t, const void *samples, c::U64 sampleBytes, c::Bool isStereo, c::U32 freq,
		c::U16 stride, c::Bool isPcm, oxc::RefPtr<c::MemoryStream> &out) {

		out.release();

		c::MemoryStreamRef *rawIn = nullptr;

		if(!Test_assert(t, "input stream", c::MemoryStream_create(
			sampleBytes, c::EMemoryStreamFlags_IsWritable, audioStreamType(t), &rawIn, &t->err
		)))
			return false;

		const oxc::RefPtr<c::MemoryStream> in = oxc::RefPtr<c::MemoryStream>::adopt(rawIn);

		if(sampleBytes) {

			c::OxStream *s = RefPtr_data(rawIn, c::OxStream);

			if(!Test_assert(t, "input fill",
				c::Stream_write(s, 0, sampleBytes, c::Buffer_createRefConst(samples, sampleBytes), t->alloc, &t->err)
			))
				return false;
		}

		c::MemoryStreamRef *rawW = nullptr;

		const c::Bool created = Test_assert(t, "output stream", c::MemoryStream_create(
			0, c::EMemoryStreamFlags_WriteResize, audioStreamType(t), &rawW, &t->err
		));

		const oxc::RefPtr<c::MemoryStream> w = oxc::RefPtr<c::MemoryStream>::adopt(rawW);

		const c::Bool written = created && Test_assert(t, "wav write",
			c::WAV_write(w.handle(), in.handle(), 0, 0, sampleBytes, isStereo, freq, stride, isPcm,
				nullptr, t->alloc, &t->err
			)
		);

		if(!written)
			return false;

		out = w;
		return true;
	}

	//Little endian stores for the byte-crafted WAVs below.
	void putU16(c::U8 *p, c::U16 v) {

		p[0] = (c::U8) v;
		p[1] = (c::U8) (v >> 8);
	}

	void putU32(c::U8 *p, c::U32 v) {

		p[0] = (c::U8) v;
		p[1] = (c::U8) (v >> 8);
		p[2] = (c::U8) (v >> 16);
		p[3] = (c::U8) (v >> 24);
	}

	//A standard 16 byte fmt chunk body: format 1 is PCM, 3 IEEE float.
	void fmtBody16(c::U8 *f, c::U16 format, c::U16 channels, c::U32 rate, c::U16 strideBits) {

		putU16(f + 0, format);
		putU16(f + 2, channels);
		putU32(f + 4, rate);
		putU32(f + 8, rate * (c::U32) (channels * (strideBits >> 3)));
		putU16(f + 12, (c::U16) (channels * (strideBits >> 3)));
		putU16(f + 14, strideBits);
	}

	//A 40 byte WAVEFORMATEXTENSIBLE fmt chunk body; subformat 1 is PCM, 3 IEEE float.

	void fmtBodyExt(c::U8 *f, c::U16 channels, c::U32 rate, c::U16 strideBits, c::U16 validBits, c::U32 subFormat) {

		fmtBody16(f, 0xFFFE, channels, rate, strideBits);
		putU16(f + 16, 22);
		putU16(f + 18, validBits);
		putU16(f + 20, 0);
		putU16(f + 22, 0);
		putU32(f + 24, subFormat);

		static const c::U8 guidSuffix[12] = { 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };

		for (c::U64 i = 0; i < 12; ++i)
			f[28 + i] = guidSuffix[i];
	}

	//A whole WAV as bytes: RIFF header, `extra` (a chunk of your choosing, pad byte included) between the
	//header and fmt, a fmt chunk of `fmtBodyLength` body bytes, and a data chunk declaring `dataSize` while
	//only `sampleBytes` of samples are actually written. dataSize beyond that models a truncated file.

	c::U64 buildWav(c::U8 *out, c::U64 capacity, const c::U8 *extra, c::U64 extraLength, const c::U8 *fmtBody,
		c::U64 fmtBodyLength, c::U64 dataSize, const void *samples, c::U64 sampleBytes) {

		const c::U64 total = 12 + extraLength + 8 + fmtBodyLength + 8 + sampleBytes;

		if(total > capacity)
			return 0;

		c::Buffer_memcpy(c::Buffer_createRef(out, 4), c::Buffer_createRefConst("RIFF", 4));
		putU32(out + 4, (c::U32) (total - 8));
		c::Buffer_memcpy(c::Buffer_createRef(out + 8, 4), c::Buffer_createRefConst("WAVE", 4));

		c::U64 pos = 12;

		if(extraLength) {

			c::Buffer_memcpy(c::Buffer_createRef(out + pos, extraLength), c::Buffer_createRefConst(extra, extraLength));
			pos += extraLength;
		}

		c::Buffer_memcpy(c::Buffer_createRef(out + pos, 4), c::Buffer_createRefConst("fmt ", 4));
		putU32(out + pos + 4, (c::U32) fmtBodyLength);
		c::Buffer_memcpy(c::Buffer_createRef(out + pos + 8, fmtBodyLength), c::Buffer_createRefConst(fmtBody, fmtBodyLength));
		pos += 8 + fmtBodyLength;

		c::Buffer_memcpy(c::Buffer_createRef(out + pos, 4), c::Buffer_createRefConst("data", 4));
		putU32(out + pos + 4, (c::U32) dataSize);

		if(sampleBytes)
			c::Buffer_memcpy(c::Buffer_createRef(out + pos + 8, sampleBytes), c::Buffer_createRefConst(samples, sampleBytes));

		return total;
	}

	//Opens `file` through the decode layer with the Unknown format, so the probe has to recognise it.
	//expectFail routes the expected error to a local: the harness only counts an assert when Test.err stays
	//clear. Returns the open decoder on success, NULL when the open was refused or an assert failed.
	c::DecodeAudio *openCrafted(c::Test *t, const char *name, const c::U8 *file, c::U64 length, c::Bool expectFail) {

		oxc::RefPtr<c::MemoryStream> stream;
		c::DecodeAudio *decoder = nullptr;
		c::Error err = c::Error_none();

		if(!bytesStream(t, file, length, stream))
			return nullptr;

		const c::Bool opened = c::DecodeAudio_open(
			c::EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, expectFail ? &err : &t->err
		);

		stream.release();    //The decoder holds its own reference either way

		if(expectFail) {

			Test_assert(t, name, !opened && err.genericError);
			Test_assert(t, "refused hands out no decoder", !decoder);
			return nullptr;
		}

		if(!Test_assert(t, name, opened && decoder)) {
			c::DecodeAudio_close(&decoder);
			return nullptr;
		}

		return decoder;
	}

	//A recording allocator for the rows below. Every allocation the decode layer makes through it is
	//recorded by size, and the call armed in failAt fails with out of memory. Every buffer comes back
	//padded by recordGuardBytes beyond the requested length: an undersized scratch (a chunk read sized
	//with the stride instead of the block size) then overruns into the padding instead of the heap, so
	//the size assert reports a Failed line where glibc would abort.
	const c::U64 recordGuardBytes = 64 * 1024;
	const c::U64 recordMaxSizes = 16;

	typedef struct RecordingAllocator {
		c::Allocator alloc;
		const c::Allocator *inner;
		c::U64 sizes[recordMaxSizes];
		c::U64 sizeCount;
		c::U64 failAt;        //1-based call number to fail, 0 disarmed
		c::U64 calls;
	} RecordingAllocator;

	extern "C" bool recordingAlloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		RecordingAllocator *rec = (RecordingAllocator*) allocator;

		if(rec->sizeCount < recordMaxSizes) {
			rec->sizes[rec->sizeCount] = length;
			++rec->sizeCount;
		}

		++rec->calls;

		if(rec->failAt && rec->calls == rec->failAt) {

			*output = c::Buffer_createNull();

			if(e_rr)
				*e_rr = c::Error_outOfMemory(0, "recordingAlloc() fails this allocation on purpose");

			return false;
		}

		return rec->inner->alloc(rec->inner->ptr, length + recordGuardBytes, output, e_rr);
	}

	extern "C" void recordingFree(void *allocator, c::Buffer buf) {

		RecordingAllocator *rec = (RecordingAllocator*) allocator;
		rec->inner->free(rec->inner->ptr, buf);
	}

	void recordingInit(RecordingAllocator *rec, const c::Allocator *inner) {

		rec->sizeCount = 0;
		rec->failAt = 0;
		rec->calls = 0;
		rec->inner = inner;
		rec->alloc.ptr = rec;
		rec->alloc.alloc = recordingAlloc;
		rec->alloc.free = recordingFree;
	}

	//Opens a WAV made of `samples`, checks the info fields and the full decode against `expected`
	//(totalFrames * channels floats), then reads again to confirm the end reports 0 frames.
	bool decodeCheck(c::Test *t, const char *name, const void *samples, c::U64 sampleBytes, c::Bool isStereo,
		c::U32 freq, c::U16 stride, c::Bool isPcm, c::U16 channels, c::U64 totalFrames, const c::F32 *expected) {

		oxc::RefPtr<c::MemoryStream> stream;
		c::DecodeAudio *decoder = nullptr;
		RecordingAllocator rec;
		recordingInit(&rec, t->alloc);

		if(!wavStream(t, samples, sampleBytes, isStereo, freq, stride, isPcm, stream))
			return false;

		const c::Bool opened = c::DecodeAudio_open(c::EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &t->err);

		stream.release();    //The decoder holds its own reference either way

		if (!Test_assert(t, name, opened && decoder)) {
			c::DecodeAudio_close(&decoder);
			return false;
		}

		Test_assert(t, "info rate", decoder->info.sampleRate == freq);
		Test_assert(t, "info channels", decoder->info.channels == channels);
		Test_assert(t, "info frames", decoder->info.totalFrames == totalFrames);
		Test_assert(t, "info seekable", decoder->info.seekable);
		Test_assert(t, "info duration", decoder->info.duration == totalFrames * c::SECOND / freq);
		Test_assert(t, "format", decoder->format == c::EDecodeFormat_Wav);

		c::Buffer outBuf = c::Buffer_createNull();
		const c::U64 sampleCount = totalFrames * channels;

		if (!Test_assert(t, "out alloc",
			t->alloc->alloc(t->alloc->ptr, sampleCount * sizeof(c::F32), &outBuf, &t->err)
		)) {
			c::DecodeAudio_close(&decoder);
			return false;
		}

		c::F32 *f = (c::F32*) outBuf.ptrNonConst;
		c::U64 framesRead = 0;

		const c::Bool readOk = Test_assert(t, "read all",
			c::DecodeAudio_readFrames(decoder, totalFrames, f, &framesRead, &t->err) && framesRead == totalFrames
		);

		if (readOk && expected) {

			c::U64 mismatches = 0;

			for (c::U64 i = 0; i < sampleCount; ++i)
				if(f[i] != expected[i])
					++mismatches;

			Test_assert(t, "samples exact", mismatches == 0);
		}

		framesRead = 1;
		Test_assert(t, "end reads 0",
			c::DecodeAudio_readFrames(decoder, 4, f, &framesRead, &t->err) && framesRead == 0
		);

		c::DecodeAudio_close(&decoder);
		t->alloc->free(t->alloc->ptr, outBuf);

		Test_assert(t, "close nulls", !decoder);

		return opened && readOk;
	}

	//The large-read generator: frame i channel left is largeGen(i), right largeGenRight(i), both kept
	//well inside I16. The expected F32 is the WAVFile_cvt scale n / 32767, the same expression the
	//hand golden table in Test_DecodeWavFormats pins, so the comparison is bit exact.
	c::I16 largeGen(c::U64 i) {

		return (c::I16) ((c::I32) (i * 257) % 50000 - 25000);
	}

	c::I16 largeGenRight(c::U64 i) {

		return (c::I16) ((c::I32) (i * 7919) % 50000 - 25000);
	}

	c::F32 largeExp(c::I16 v) {

		return (c::F32) ((c::F64) v / 32767.0);
	}

	c::U64 largeCheckMono(const c::F32 *out, c::U64 frames) {

		c::U64 mismatches = 0;

		for (c::U64 i = 0; i < frames; ++i)
			if(out[i] != largeExp(largeGen(i)))
				++mismatches;

		return mismatches;
	}

	c::U64 largeCheckStereo(const c::F32 *out, c::U64 frames) {

		c::U64 mismatches = 0;

		for (c::U64 i = 0; i < frames; ++i) {

			if(out[2 * i] != largeExp(largeGen(i)))
				++mismatches;

			if(out[2 * i + 1] != largeExp(largeGenRight(i)))
				++mismatches;
		}

		return mismatches;
	}

	//One adversarial row: opens `file` through the layer with the Unknown format, expects the refusal,
	//and checks the decoder stays NULL and the caller's reference the only one left. The error lands in
	//a local: the harness counts an assert failed while Test.err stays clear.
	void adversarialRefused(c::Test *t, const char *name, const c::U8 *file, c::U64 length) {

		oxc::RefPtr<c::MemoryStream> stream;
		c::DecodeAudio *decoder = nullptr;
		c::Error err = c::Error_none();

		if(!bytesStream(t, file, length, stream))
			return;

		const c::Bool opened = c::DecodeAudio_open(
			c::EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &err
		);

		Test_assert(t, name, !opened && !decoder && err.genericError);
		Test_assert(t, "adversarial reference released", c::AtomicI64_load(&stream.handle()->refCount) == 1);

		stream.release();
	}
}

extern "C" void Test_DecodeFindBackend(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio backend selection");

	const c::DecodeAudioBackend *wav = c::DecodeAudio_findBackend(c::EDecodeFormat_Wav);

	Test_assert(t, "wav backend found", wav);
	Test_assert(t, "wav backend own", wav && wav->kind == c::EDecodeBackendKind_Own);
	Test_assert(t, "wav backend version", wav && wav->interfaceVersion == DECODE_AUDIO_INTERFACE_VERSION);
	Test_assert(t, "wav backend name", wav && wav->name && wav->name[0]);
	Test_assert(t, "wav backend seeks", wav && wav->seekFrame);

	Test_assert(t, "no mp3 backend", !c::DecodeAudio_findBackend(c::EDecodeFormat_Mp3));
	Test_assert(t, "no flac backend", !c::DecodeAudio_findBackend(c::EDecodeFormat_Flac));
	Test_assert(t, "no png backend", !c::DecodeAudio_findBackend(c::EDecodeFormat_Png));
	Test_assert(t, "no jpeg backend", !c::DecodeAudio_findBackend(c::EDecodeFormat_Jpeg));
	Test_assert(t, "no unknown backend", !c::DecodeAudio_findBackend(c::EDecodeFormat_Unknown));
	Test_assert(t, "no count backend", !c::DecodeAudio_findBackend(c::EDecodeFormat_Count));

	const c::DecodeAudioBackend **backends = nullptr;
	c::U64 count = 0;

	c::DecodeAudio_builtinBackends(&backends, &count);

	Test_assert(t, "one builtin", count == 1);
	Test_assert(t, "builtin is the wav backend", count == 1 && backends[0] == wav);

	c::DecodeAudio_builtinBackends(nullptr, nullptr);    //Both outputs are optional
}

extern "C" void Test_DecodeWavFormats(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio WAV formats");

	//PCM 16 stereo: full scales hit exactly +-1, the halves are the WAVFile_cvt scale n / 32767.

	const c::I16 s16[] = { 0, 0, 32767, -32768, 16384, -16384, -1, 1 };
	const c::F32 e16[] = {
		0, 0, 1, -1,
		(c::F32) (16384.0 / 32767.0), (c::F32) (-16384.0 / 32767.0), (c::F32) (-1.0 / 32767.0), (c::F32) (1.0 / 32767.0)
	};
	decodeCheck(t, "pcm16 stereo", s16, sizeof(s16), true, 44100, 16, true, 2, 4, e16);

	//PCM 8 is unsigned with a 0x80 bias; below -1 clamps.

	const c::U8 u8[] = { 0x00, 0x80, 0xFF };
	const c::F32 e8[] = { -1, 0, 1 };
	decodeCheck(t, "pcm8 mono", u8, sizeof(u8), false, 8000, 8, true, 1, 3, e8);

	//PCM 24, little endian.

	const c::U8 s24[] = { 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x7F, 0x00, 0x00, 0x80 };
	const c::F32 e24[] = { 0, 1, -1 };
	decodeCheck(t, "pcm24 mono", s24, sizeof(s24), false, 48000, 24, true, 1, 3, e24);

	//PCM 32.

	const c::I32 s32[] = { 0, 0x7FFFFFFF, (c::I32) 0x80000000 };
	const c::F32 e32[] = { 0, 1, -1 };
	decodeCheck(t, "pcm32 mono", s32, sizeof(s32), false, 44100, 32, true, 1, 3, e32);

	//IEEE float passes through unchanged.

	const c::F32 f32[] = { 0.25f, -0.5f, 1.0f, -1.0f, 0.0f };
	decodeCheck(t, "f32 mono", f32, sizeof(f32), false, 22050, 32, false, 1, 5, f32);

	const c::F64 f64[] = { 0.5, -0.5, 0.0, 1.0 };
	const c::F32 e64[] = { 0.5f, -0.5f, 0.0f, 1.0f };
	decodeCheck(t, "f64 stereo", f64, sizeof(f64), true, 96000, 64, false, 2, 2, e64);
}

extern "C" void Test_DecodeWavReadSeek(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio WAV read and seek");

	const c::U64 frames = 100;
	c::I16 samples[100];

	for (c::U64 i = 0; i < frames; ++i)
		samples[i] = (c::I16) ((c::I32) i * 300 - 15000);

	oxc::RefPtr<c::MemoryStream> stream;
	c::DecodeAudio *decoder = nullptr;

	if(!wavStream(t, samples, sizeof(samples), false, 44100, 16, true, stream))
		return;

	const c::Bool openOk = Test_assert(t, "open",
		c::DecodeAudio_open(c::EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &t->err)
	);

	if(!openOk) {

		stream.release();
		return;
	}

	stream.release();

	Test_assert(t, "probed as wav", decoder->format == c::EDecodeFormat_Wav);
	Test_assert(t, "total frames", decoder->info.totalFrames == frames);

	c::Buffer whole = c::Buffer_createNull(), again = c::Buffer_createNull(), small = c::Buffer_createNull();

	if (
		!Test_assert(t, "alloc whole", t->alloc->alloc(t->alloc->ptr, frames * sizeof(c::F32), &whole, &t->err)) ||
		!Test_assert(t, "alloc again", t->alloc->alloc(t->alloc->ptr, frames * sizeof(c::F32), &again, &t->err)) ||
		!Test_assert(t, "alloc small", t->alloc->alloc(t->alloc->ptr, 13 * sizeof(c::F32), &small, &t->err))
	) {
		t->alloc->free(t->alloc->ptr, whole);
		t->alloc->free(t->alloc->ptr, again);
		t->alloc->free(t->alloc->ptr, small);
		c::DecodeAudio_close(&decoder);
		return;
	}

	c::F32 *w = (c::F32*) whole.ptrNonConst;
	c::F32 *a = (c::F32*) again.ptrNonConst;
	c::F32 *c = (c::F32*) small.ptrNonConst;

	c::U64 read = 0;
	Test_assert(t, "read all", c::DecodeAudio_readFrames(decoder, frames, w, &read, &t->err) && read == frames);

	//The same data through 13-frame reads must come out bit-identical.

	c::U64 done = 0;
	c::Bool chunked = Test_assert(t, "seek 0", c::DecodeAudio_seekFrame(decoder, 0, &t->err));

	while (chunked && done < frames) {

		const c::U64 want = frames - done < 13 ? frames - done : 13;
		read = 0;

		chunked = c::DecodeAudio_readFrames(decoder, want, c, &read, &t->err) && read == want;

		if(chunked) {
			for (c::U64 i = 0; i < read; ++i)
				a[done + i] = c[i];
			done += read;
		}
	}

	if(chunked) {

		c::U64 mismatches = 0;

		for (c::U64 i = 0; i < frames; ++i)
			if(a[i] != w[i])
				++mismatches;

		Test_assert(t, "chunked identical", mismatches == 0);
	}
	else Test_assert(t, "chunked identical", false);

	//A slice from the middle equals the same slice of the whole read.

	Test_assert(t, "seek 50", c::DecodeAudio_seekFrame(decoder, 50, &t->err));

	read = 0;
	Test_assert(t, "read 10 at 50", c::DecodeAudio_readFrames(decoder, 10, c, &read, &t->err) && read == 10);

	if(read == 10) {

		c::U64 mismatches = 0;

		for (c::U64 i = 0; i < 10; ++i)
			if(c[i] != w[50 + i])
				++mismatches;

		Test_assert(t, "seek slice matches", mismatches == 0);
	}
	else Test_assert(t, "seek slice matches", false);

	//Past the end reads 0 frames, and a seek back re-reads the whole file.

	Test_assert(t, "seek past end", c::DecodeAudio_seekFrame(decoder, frames + 5, &t->err));

	read = 1;
	Test_assert(t, "past end reads 0",
		c::DecodeAudio_readFrames(decoder, 8, c, &read, &t->err) && read == 0
	);

	Test_assert(t, "seek back", c::DecodeAudio_seekFrame(decoder, 0, &t->err));

	read = 0;
	Test_assert(t, "reread whole",
		c::DecodeAudio_readFrames(decoder, frames + 10, a, &read, &t->err) && read == frames
	);

	c::DecodeAudio_close(&decoder);

	t->alloc->free(t->alloc->ptr, whole);
	t->alloc->free(t->alloc->ptr, again);
	t->alloc->free(t->alloc->ptr, small);
}

extern "C" void Test_DecodeWavOffsetAndErrors(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio WAV offset and errors");

	oxc::RefPtr<c::MemoryStream> wav;
	const c::I16 samples[4] = { 0, 1000, -1000, 32767 };

	if(!wavStream(t, samples, sizeof(samples), false, 11025, 16, true, wav))
		return;

	c::OxStream *ws = RefPtr_data(wav.handle(), c::OxStream);
	const c::U64 wavSize = ws->size;

	Test_assert(t, "wav fits the copy buffer", wavSize <= 64);

	c::DecodeAudio *decoder = nullptr;

	//Bad format value and null arguments fail before anything is read.
	//The harness counts an assert failed while Test.err is set, so expected errors land in a local.

	c::Error err = c::Error_none();

	Test_assert(t, "count format refused",
		!c::DecodeAudio_open(c::EDecodeFormat_Count, wav.handle(), 0, 0, t->alloc, &decoder, &err) && err.genericError
	);

	err = c::Error_none();
	Test_assert(t, "null stream refused",
		!c::DecodeAudio_open(c::EDecodeFormat_Wav, nullptr, 0, 0, t->alloc, &decoder, &err) && err.genericError
	);

	err = c::Error_none();
	Test_assert(t, "null out refused",
		!c::DecodeAudio_open(c::EDecodeFormat_Wav, wav.handle(), 0, 0, t->alloc, nullptr, &err) && err.genericError
	);

	err = c::Error_none();
	Test_assert(t, "null alloc refused",
		!c::DecodeAudio_open(c::EDecodeFormat_Wav, wav.handle(), 0, 0, nullptr, &decoder, &err) && err.genericError
	);

	err = c::Error_none();
	Test_assert(t, "null decoder read", !c::DecodeAudio_readFrames(nullptr, 1, nullptr, nullptr, &err) && err.genericError);

	err = c::Error_none();
	Test_assert(t, "null decoder seek", !c::DecodeAudio_seekFrame(nullptr, 0, &err) && err.genericError);

	//The same null-argument rows with e_rr NULL: the checks run before anything is written, so the NULL
	//error pointer is never touched.

	Test_assert(t, "null decoder read null err", !c::DecodeAudio_readFrames(nullptr, 1, nullptr, nullptr, NULL));
	Test_assert(t, "null decoder seek null err", !c::DecodeAudio_seekFrame(nullptr, 0, NULL));

	c::DecodeAudio_close(nullptr);
	c::DecodeAudio_close(&decoder);    //Already NULL

	//A WAV at an offset in a stream, like an archive entry: 8 bytes of junk in front.

	c::MemoryStreamRef *rawBoxed = nullptr;

	if (Test_assert(t, "boxed stream", c::MemoryStream_create(
		wavSize + 8, c::EMemoryStreamFlags_IsWritable, audioStreamType(t), &rawBoxed, &t->err
	))) {

		const oxc::RefPtr<c::MemoryStream> boxed = oxc::RefPtr<c::MemoryStream>::adopt(rawBoxed);

		c::U8 buf[64];
		c::OxStream *bs = RefPtr_data(rawBoxed, c::OxStream);

		Test_assert(t, "prefix", c::Stream_write(bs, 0, 8, c::Buffer_createRefConst("JUNKJUNK", 8), t->alloc, &t->err));
		Test_assert(t, "read wav", c::Stream_read(ws, 0, wavSize, c::Buffer_createRef(buf, wavSize), t->alloc, &t->err));
		Test_assert(t, "write wav", c::Stream_write(bs, 8, wavSize, c::Buffer_createRef(buf, wavSize), t->alloc, &t->err));

		if (Test_assert(t, "open at offset",
			c::DecodeAudio_open(c::EDecodeFormat_Unknown, boxed.handle(), 8, 0, t->alloc, &decoder, &t->err)
		)) {
			Test_assert(t, "offset format", decoder->format == c::EDecodeFormat_Wav);
			Test_assert(t, "offset frames", decoder->info.totalFrames == 4);
			c::DecodeAudio_close(&decoder);
		}

		Test_assert(t, "open with length",
			c::DecodeAudio_open(c::EDecodeFormat_Wav, boxed.handle(), 8, wavSize, t->alloc, &decoder, &t->err)
		);

		c::DecodeAudio_close(&decoder);

		//A region that cuts the WAV short: the probe sees WAV, the header read refuses it.

		err = c::Error_none();
		Test_assert(t, "truncated refused",
			!c::DecodeAudio_open(c::EDecodeFormat_Wav, boxed.handle(), 8, wavSize / 2, t->alloc, &decoder, &err) &&
			err.genericError
		);

		Test_assert(t, "truncated out null", !decoder);
	}

	wav.release();

	//Unrecognized bytes: Unknown from the probe, refused by open.

	oxc::RefPtr<c::MemoryStream> junk;

	if(bytesStream(t, "hello world!", 12, junk)) {

		err = c::Error_none();
		Test_assert(t, "junk refused",
			!c::DecodeAudio_open(c::EDecodeFormat_Unknown, junk.handle(), 0, 0, t->alloc, &decoder, &err) && err.genericError
		);

		Test_assert(t, "junk out null", !decoder);
	}

	//Recognized but with no backend yet: the MP3 and FLAC decoders are later steps.

	const c::U8 mp3Sync[4] = { 0xFF, 0xFB, 0x90, 0x00 };

	if(bytesStream(t, mp3Sync, sizeof(mp3Sync), junk)) {

		err = c::Error_none();
		Test_assert(t, "mp3 no backend",
			!c::DecodeAudio_open(c::EDecodeFormat_Unknown, junk.handle(), 0, 0, t->alloc, &decoder, &err) && err.genericError
		);

		Test_assert(t, "mp3 out null", !decoder);
	}

	if(bytesStream(t, "fLaC\x00\x00\x00\"", 8, junk)) {

		err = c::Error_none();
		Test_assert(t, "flac no backend",
			!c::DecodeAudio_open(c::EDecodeFormat_Flac, junk.handle(), 0, 0, t->alloc, &decoder, &err) && err.genericError
		);
	}

	//The whole success path with e_rr NULL: open, read, seek and read again, then close. None of these
	//calls may write to the error pointer they were handed NULL.

	oxc::RefPtr<c::MemoryStream> nullErr;

	if(wavStream(t, samples, sizeof(samples), false, 11025, 16, true, nullErr)) {

		c::DecodeAudio *d = nullptr;

		if(Test_assert(t, "open null err",
			c::DecodeAudio_open(c::EDecodeFormat_Wav, nullErr.handle(), 0, 0, t->alloc, &d, NULL) && d
		)) {

			c::F32 out[4];
			c::U64 read = 0;

			Test_assert(t, "read null err", c::DecodeAudio_readFrames(d, 4, out, &read, NULL) && read == 4);
			Test_assert(t, "seek null err", c::DecodeAudio_seekFrame(d, 0, NULL));
			Test_assert(t, "reread null err", c::DecodeAudio_readFrames(d, 4, out, &read, NULL) && read == 4);
			Test_assert(t, "values null err", out[1] == (c::F32) (1000.0 / 32767.0));

			c::DecodeAudio_close(&d);
		}
	}

	//One refusal with e_rr NULL: the junk stream is rejected without a pointer to write to. Refill junk
	//first, it still holds the FLAC bytes from above, so the row tests an unrecognized stream as named.

	if(bytesStream(t, "hello world!", 12, junk)) {

		Test_assert(t, "junk refused null err",
			!c::DecodeAudio_open(c::EDecodeFormat_Unknown, junk.handle(), 0, 0, t->alloc, &decoder, NULL) && !decoder
		);
	}
}

extern "C" void Test_DecodeWavCrafted(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio crafted WAV bytes");

	c::U8 file[256];
	c::U8 fmt[40];
	c::DecodeAudio *decoder = nullptr;

	//WAVE_FORMAT_EXTENSIBLE with the PCM subformat: the GUID decides and the decode layer sees plain
	//16 bit PCM.

	fmtBodyExt(fmt, 1, 44100, 16, 16, 1);

	const c::U8 pcm16[] = { 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x80 };    //0, 32767, -32768

	c::U64 length = buildWav(file, sizeof(file), nullptr, 0, fmt, sizeof(fmt), sizeof(pcm16), pcm16, sizeof(pcm16));
	decoder = openCrafted(t, "extensible pcm open", file, length, false);

	if(decoder) {

		Test_assert(t, "extensible frames", decoder->info.totalFrames == 3);
		Test_assert(t, "extensible rate", decoder->info.sampleRate == 44100);

		c::F32 out[3];
		c::U64 read = 0;

		if(Test_assert(t, "extensible read", c::DecodeAudio_readFrames(decoder, 3, out, &read, &t->err) && read == 3)) {

			Test_assert(t, "extensible zero", out[0] == 0);
			Test_assert(t, "extensible max", out[1] == 1);
			Test_assert(t, "extensible min", out[2] == -1);
		}

		c::DecodeAudio_close(&decoder);
	}

	//The same container with the IEEE float subformat: values pass through unchanged.

	fmtBodyExt(fmt, 2, 48000, 32, 32, 3);

	const c::F32 f32[] = { 0.5f, -0.25f, 1.0f, -1.0f };

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, sizeof(fmt), sizeof(f32), f32, sizeof(f32));
	decoder = openCrafted(t, "extensible float open", file, length, false);

	if(decoder) {

		Test_assert(t, "float frames", decoder->info.totalFrames == 2);
		Test_assert(t, "float channels", decoder->info.channels == 2);

		c::F32 out[4];
		c::U64 read = 0;

		if(Test_assert(t, "float read", c::DecodeAudio_readFrames(decoder, 2, out, &read, &t->err) && read == 2)) {

			Test_assert(t, "float 0", out[0] == 0.5f);
			Test_assert(t, "float 1", out[1] == -0.25f);
			Test_assert(t, "float 2", out[2] == 1.0f);
			Test_assert(t, "float 3", out[3] == -1.0f);
		}

		c::DecodeAudio_close(&decoder);
	}

	//An odd-sized chunk before data: the pad byte after its three content bytes must not shift the
	//data start. 8-bit PCM is unsigned with a 0x80 bias, so 0x00 is -1 and 0x80 is 0.

	fmtBody16(fmt, 1, 1, 8000, 8);

	const c::U8 extra[] = { 'n', 'o', 't', 'e', 0x03, 0x00, 0x00, 0x00, 'a', 'b', 'c', 0x00 };
	const c::U8 u8[] = { 0x00, 0x80, 0xFF, 0x40 };    //-1, 0, 1, -64/127

	length = buildWav(file, sizeof(file), extra, sizeof(extra), fmt, 16, sizeof(u8), u8, sizeof(u8));
	decoder = openCrafted(t, "odd chunk open", file, length, false);

	if(decoder) {

		Test_assert(t, "odd chunk frames", decoder->info.totalFrames == 4);

		c::F32 out[4];
		c::U64 read = 0;

		if(Test_assert(t, "odd chunk read", c::DecodeAudio_readFrames(decoder, 4, out, &read, &t->err) && read == 4)) {

			Test_assert(t, "u8 min", out[0] == -1);
			Test_assert(t, "u8 zero", out[1] == 0);
			Test_assert(t, "u8 max", out[2] == 1);
			Test_assert(t, "u8 half", out[3] == (c::F32) (-64.0 / 127.0));
		}

		c::DecodeAudio_close(&decoder);
	}

	//A data chunk claiming more than the file holds, and a RIFF size overshooting the stream: both
	//refused, with no decoder handed out.

	fmtBody16(fmt, 1, 1, 8000, 16);

	const c::U8 four[4] = { 0x00, 0x00, 0x00, 0x00 };

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, 1000, four, sizeof(four));
	openCrafted(t, "oversized data refused", file, length, true);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));
	putU32(file + 4, c::U32_MAX);    //RIFF size 4294967295 on a 48 byte file
	openCrafted(t, "oversized riff refused", file, length, true);

	//A data chunk of zero length: openable, with the first read already at the end.

	fmtBody16(fmt, 1, 2, 44100, 16);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, 0, nullptr, 0);
	decoder = openCrafted(t, "empty data open", file, length, false);

	if(decoder) {

		Test_assert(t, "empty frames", decoder->info.totalFrames == 0);

		c::F32 out[2];
		c::U64 read = 1;

		Test_assert(t, "empty read 0", c::DecodeAudio_readFrames(decoder, 2, out, &read, &t->err) && read == 0);

		c::DecodeAudio_close(&decoder);
	}

	//An open that fails after the layer took its stream reference: a probed WAV whose chunks are missing
	//fails in the backend, and the caller's reference has to be the only one left afterwards.

	c::U8 broken[12];
	c::Buffer_memcpy(c::Buffer_createRef(broken, 4), c::Buffer_createRefConst("RIFF", 4));
	putU32(broken + 4, 4);    //The RIFF chunk holds only "WAVE": no fmt, no data
	c::Buffer_memcpy(c::Buffer_createRef(broken + 8, 4), c::Buffer_createRefConst("WAVE", 4));

	oxc::RefPtr<c::MemoryStream> stream;

	if(bytesStream(t, broken, sizeof(broken), stream)) {

		c::Error err = c::Error_none();

		Test_assert(t, "headerless wav refused",
			!c::DecodeAudio_open(c::EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &err) && err.genericError
		);

		Test_assert(t, "headerless out null", !decoder);
		Test_assert(t, "stream reference released", c::AtomicI64_load(&stream.handle()->refCount) == 1);
	}
}

extern "C" void Test_DecodeWavLargeRead(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio WAV large reads");

	//One generator for every row below: 8229 frames, more than twice the 4096-frame read chunk, so the
	//chunk loop runs three times and the scratch grows through the free + realloc branch.

	const c::U64 frames = 4096 * 2 + 37;
	c::I16 mono[4096 * 2 + 37];

	for (c::U64 i = 0; i < frames; ++i)
		mono[i] = largeGen(i);

	oxc::RefPtr<c::MemoryStream> stream;

	if(!wavStream(t, mono, sizeof(mono), false, 44100, 16, true, stream))
		return;

	c::DecodeAudio *decoder = nullptr;

	if(!Test_assert(t, "large open",
		c::DecodeAudio_open(c::EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &t->err) && decoder
	)) {
		stream.release();
		return;
	}

	stream.release();

	Test_assert(t, "large frames", decoder->info.totalFrames == frames);

	//A small read first, then the whole file: the scratch regrows from the small chunk to the full one.
	//Both buffers come from the test allocator, as does the decoder's scratch.

	c::Buffer small = c::Buffer_createNull(), whole = c::Buffer_createNull();

	if (
		!Test_assert(t, "alloc small", t->alloc->alloc(t->alloc->ptr, 13 * sizeof(c::F32), &small, &t->err)) ||
		!Test_assert(t, "alloc whole", t->alloc->alloc(t->alloc->ptr, frames * sizeof(c::F32), &whole, &t->err))
	) {
		t->alloc->free(t->alloc->ptr, small);
		t->alloc->free(t->alloc->ptr, whole);
		c::DecodeAudio_close(&decoder);
		return;
	}

	c::F32 *s = (c::F32*) small.ptrNonConst;
	c::F32 *w = (c::F32*) whole.ptrNonConst;
	c::U64 read = 0;

	Test_assert(t, "small read", c::DecodeAudio_readFrames(decoder, 13, s, &read, &t->err) && read == 13);

	Test_assert(t, "seek back to 0", c::DecodeAudio_seekFrame(decoder, 0, &t->err));

	Test_assert(t, "large read",
		c::DecodeAudio_readFrames(decoder, frames, w, &read, &t->err) && read == frames
	);

	if(read == frames)
		Test_assert(t, "mono samples exact", largeCheckMono(w, frames) == 0);
	else
		Test_assert(t, "mono samples exact", false);

	//Exact chunk sizes: 4096 fills one chunk, 4097 runs the loop a second time with a single frame. A
	//read that ignores the chunk progress would re-serve the first chunk and fail here.

	Test_assert(t, "exact 4096",
		c::DecodeAudio_seekFrame(decoder, 0, &t->err) &&
		c::DecodeAudio_readFrames(decoder, 4096, w, &read, &t->err) && read == 4096 &&
		largeCheckMono(w, 4096) == 0
	);

	Test_assert(t, "exact 4097",
		c::DecodeAudio_seekFrame(decoder, 0, &t->err) &&
		c::DecodeAudio_readFrames(decoder, 4097, w, &read, &t->err) && read == 4097 &&
		largeCheckMono(w, 4097) == 0
	);

	c::DecodeAudio_close(&decoder);

	t->alloc->free(t->alloc->ptr, small);
	t->alloc->free(t->alloc->ptr, whole);

	//The same over stereo, through the recording allocator: the scratch request must be the whole chunk
	//(chunkFrames * blockSize = 4096 * 4 bytes for 16-bit stereo). An undersized scratch, sized with the
	//stride instead of the block size, is caught by the size assert below, and the padded buffers keep
	//the overrun off the heap so the row reports a Failed line instead of aborting the suite.

	c::I16 stereo[2 * (4096 * 2 + 37)];

	for (c::U64 i = 0; i < frames; ++i) {
		stereo[2 * i] = largeGen(i);
		stereo[2 * i + 1] = largeGenRight(i);
	}

	RecordingAllocator rec;
	recordingInit(&rec, t->alloc);

	oxc::RefPtr<c::MemoryStream> stereoStream;

	if(!wavStream(t, stereo, sizeof(stereo), true, 44100, 16, true, stereoStream))
		return;

	c::DecodeAudio *stereoDecoder = nullptr;

	if(!Test_assert(t, "stereo open",
		c::DecodeAudio_open(c::EDecodeFormat_Wav, stereoStream.handle(), 0, 0, &rec.alloc, &stereoDecoder, &t->err) &&
		stereoDecoder
	)) {
		stereoStream.release();
		return;
	}

	stereoStream.release();

	c::Buffer stereoOut = c::Buffer_createNull();

	if(!Test_assert(t, "alloc stereo out",
		t->alloc->alloc(t->alloc->ptr, frames * 2 * sizeof(c::F32), &stereoOut, &t->err)
	)) {
		c::DecodeAudio_close(&stereoDecoder);
		return;
	}

	c::F32 *so = (c::F32*) stereoOut.ptrNonConst;
	c::U64 sread = 0;

	Test_assert(t, "stereo small read",
		c::DecodeAudio_readFrames(stereoDecoder, 13, so, &sread, &t->err) && sread == 13
	);

	Test_assert(t, "stereo seek back to 0", c::DecodeAudio_seekFrame(stereoDecoder, 0, &t->err));

	Test_assert(t, "stereo large read",
		c::DecodeAudio_readFrames(stereoDecoder, frames, so, &sread, &t->err) && sread == frames
	);

	if(sread == frames)
		Test_assert(t, "stereo samples exact", largeCheckStereo(so, frames) == 0);
	else
		Test_assert(t, "stereo samples exact", false);

	c::Bool scratchSized = false;

	for (c::U64 i = 0; i < rec.sizeCount; ++i)
		scratchSized = scratchSized || rec.sizes[i] == 4096 * 4;    //chunkFrames * blockSize, 16-bit stereo

	Test_assert(t, "scratch sized by block", scratchSized);

	c::DecodeAudio_close(&stereoDecoder);
	t->alloc->free(t->alloc->ptr, stereoOut);
}

extern "C" void Test_DecodeWavAllocFailures(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio allocation failures");

	const c::I16 samples[4] = { 0, 1000, -1000, 32767 };

	oxc::RefPtr<c::MemoryStream> stream;

	if(!wavStream(t, samples, sizeof(samples), false, 11025, 16, true, stream))
		return;

	//Open through the recording allocator with the first call armed: the decoder storage allocation
	//fails before anything is held, so no decoder comes out and the caller keeps the only reference.

	RecordingAllocator rec;
	recordingInit(&rec, t->alloc);
	rec.failAt = 1;

	c::DecodeAudio *decoder = nullptr;
	c::Error err = c::Error_none();

	Test_assert(t, "storage failure refused",
		!c::DecodeAudio_open(c::EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &err) && err.genericError
	);

	Test_assert(t, "storage failure no decoder", !decoder);
	Test_assert(t, "storage failure one reference", c::AtomicI64_load(&stream.handle()->refCount) == 1);

	//Fourth call armed: the storage and the WAV cursor cache went through, the backend state allocation
	//fails. The layer must drop the reference it took and free the storage it already holds.

	rec.failAt = 4;
	err = c::Error_none();

	Test_assert(t, "backend failure refused",
		!c::DecodeAudio_open(c::EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &err) && err.genericError
	);

	Test_assert(t, "backend failure no decoder", !decoder);
	Test_assert(t, "backend failure one reference", c::AtomicI64_load(&stream.handle()->refCount) == 1);

	//Disarmed open, then the scratch allocation of the first read fails: readFrames reports false and
	//zero frames, and the decoder stays usable afterwards.

	rec.failAt = 0;
	err = c::Error_none();

	if(!Test_assert(t, "open after failures",
		c::DecodeAudio_open(c::EDecodeFormat_Wav, stream.handle(), 0, 0, &rec.alloc, &decoder, &err) && decoder
	)) {
		stream.release();
		return;
	}

	stream.release();

	rec.failAt = rec.calls + 1;    //The next allocation through the wrapper is the read's scratch
	err = c::Error_none();
	c::F32 out[4];
	c::U64 read = 7;

	Test_assert(t, "scratch failure read",
		!c::DecodeAudio_readFrames(decoder, 4, out, &read, &err) && err.genericError
	);

	Test_assert(t, "scratch failure zero frames", read == 0);

	//Disarmed again: the same read now succeeds, so the failed scratch left no state behind.

	rec.failAt = 0;
	err = c::Error_none();

	Test_assert(t, "read after scratch failure",
		c::DecodeAudio_readFrames(decoder, 4, out, &read, &err) && read == 4
	);

	Test_assert(t, "read after scratch failure values", out[1] == (c::F32) (1000.0 / 32767.0));

	c::DecodeAudio_close(&decoder);
}

extern "C" void Test_DecodeWavAdversarial(oxc::c::Test *t) {

	Test_setModule(t, "DecodeAudio adversarial WAV bytes");

	c::U8 file[256];
	c::U8 fmt[16];

	fmtBody16(fmt, 1, 1, 8000, 16);

	const c::U8 four[4] = { 0x00, 0x40, 0x00, 0xC0 };

	//A valid WAV cut at every length shorter than the whole file. Every cut is a stream of exactly that
	//many bytes, so a read past the end would leave the allocation; every prefix must be refused with no
	//decoder and the caller's reference the only one left. One loop, one assert after it.

	const c::U64 whole = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	c::U64 made = 0, refused = 0, clean = 0;
	c::U64 firstBad = whole;    //The first cut not refused cleanly, whole when every cut passed

	for (c::U64 cut = 0; cut < whole; ++cut) {

		oxc::RefPtr<c::MemoryStream> cutStream;
		c::DecodeAudio *cutDecoder = nullptr;
		c::Error cutErr = c::Error_none();

		if(!bytesStream(t, file, cut, cutStream))
			break;    //The helper's own asserts already reported the infrastructure failure

		++made;

		const c::Bool opened = c::DecodeAudio_open(
			c::EDecodeFormat_Unknown, cutStream.handle(), 0, 0, t->alloc, &cutDecoder, &cutErr
		);

		const c::Bool refusedCut = !opened && !cutDecoder && cutErr.genericError;
		const c::Bool cleanCut = c::AtomicI64_load(&cutStream.handle()->refCount) == 1;

		refused += refusedCut ? 1 : 0;
		clean += cleanCut ? 1 : 0;

		if(firstBad == whole && !(refusedCut && cleanCut))
			firstBad = cut;

		cutStream.release();
	}

	if (firstBad != whole) {

		c::CharString msg = c::CharString_createNull();

		if (c::CharString_format(t->alloc, &msg, NULL, "first cut not refused cleanly %llu", (unsigned long long) firstBad))
			c::Test_print(t, msg.ptr);

		c::CharString_free(&msg, t->alloc);
	}

	Test_assert(t, "every cut refused", made == whole && refused == whole && clean == whole);

	//Chunk sizes that lie about what the file holds. WAV_read bounds every section, so all four rows are
	//refused before a sample is read, with no decoder and the caller's reference the only one left.

	c::U64 length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	putU32(file + 16, 0xFFFFFFFF);    //fmt size past the end of the stream
	adversarialRefused(t, "lying fmt size refused", file, length);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	putU32(file + 16, 15);            //fmt size shorter than the 16 byte fmt body WAV_read requires
	adversarialRefused(t, "short fmt size refused", file, length);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	putU32(file + 40, 0xFFFFFFFF);    //data size past the end of the stream
	adversarialRefused(t, "lying data size refused", file, length);

	const c::U8 five[5] = { 0x00, 0x40, 0x00, 0xC0, 0x00 };

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(five), five, sizeof(five));

	adversarialRefused(t, "odd data size refused", file, length);    //Not a whole number of 2 byte blocks
}
