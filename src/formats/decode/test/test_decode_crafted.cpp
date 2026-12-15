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

//formats/decode/test/test_decode_crafted.cpp

#include "test_decode_stream.hpp"

namespace oxc { namespace c {
	#include "formats/decode/decode_audio.h"
	#include "formats/wav/wav_file.h"
	#include "types/base/constants.h"
} }

using namespace oxc::c;

namespace {

	void putU16(U8 *p, U16 v) {
		Buffer_writeU16(Buffer_createRef(p, sizeof(v)), 0, v, nullptr);
	}

	void putU32(U8 *p, U32 v) {
		Buffer_writeU32(Buffer_createRef(p, sizeof(v)), 0, v, nullptr);
	}

	void fmtBody16(U8 *f, U16 format, U16 channels, U32 rate, U16 strideBits) {

		putU16(f + 0, format);
		putU16(f + 2, channels);
		putU32(f + 4, rate);
		putU32(f + 8, rate * (U32) (channels * (strideBits >> 3)));
		putU16(f + 12, (U16) (channels * (strideBits >> 3)));
		putU16(f + 14, strideBits);
	}

	void fmtBodyExt(U8 *f, U16 channels, U32 rate, U16 strideBits, U16 validBits, U32 subFormat) {

		fmtBody16(f, 0xFFFE, channels, rate, strideBits);
		putU16(f + 16, 22);
		putU16(f + 18, validBits);
		putU16(f + 20, 0);
		putU16(f + 22, 0);
		putU32(f + 24, subFormat);

		static const U8 guidSuffix[12] = { 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };

		Buffer_memcpy(Buffer_createRef(f + 28, sizeof(guidSuffix)), Buffer_createRefConst(guidSuffix, sizeof(guidSuffix)));
	}

	U64 buildWav(
		U8 *out,
		U64 capacity,
		const U8 *extra,
		U64 extraLength,
		const U8 *fmtBody,
		U64 fmtBodyLength,
		U64 dataSize,
		const void *samples,
		U64 sampleBytes
	) {

		const U64 total = 12 + extraLength + 8 + fmtBodyLength + 8 + sampleBytes;

		if(total > capacity)
			return 0;

		Buffer_memcpy(Buffer_createRef(out, 4), Buffer_createRefConst("RIFF", 4));
		putU32(out + 4, (U32) (total - 8));
		Buffer_memcpy(Buffer_createRef(out + 8, 4), Buffer_createRefConst("WAVE", 4));

		U64 pos = 12;

		if(extraLength) {
			Buffer_memcpy(Buffer_createRef(out + pos, extraLength), Buffer_createRefConst(extra, extraLength));
			pos += extraLength;
		}

		Buffer_memcpy(Buffer_createRef(out + pos, 4), Buffer_createRefConst("fmt ", 4));
		putU32(out + pos + 4, (U32) fmtBodyLength);
		Buffer_memcpy(Buffer_createRef(out + pos + 8, fmtBodyLength), Buffer_createRefConst(fmtBody, fmtBodyLength));
		pos += 8 + fmtBodyLength;

		Buffer_memcpy(Buffer_createRef(out + pos, 4), Buffer_createRefConst("data", 4));
		putU32(out + pos + 4, (U32) dataSize);

		if(sampleBytes)
			Buffer_memcpy(Buffer_createRef(out + pos + 8, sampleBytes), Buffer_createRefConst(samples, sampleBytes));

		return total;
	}

	DecodeAudio *openCrafted(
		Test *t,
		const oxc::MemoryStreamType &type,
		const char *name,
		const U8 *file,
		U64 length,
		Bool expectFail
	) {

		oxc::RefPtr<MemoryStream> stream;
		DecodeAudio *decoder = nullptr;
		Error err = Error_none();

		if(!bytesStream(t, type, file, length, stream))
			return nullptr;

		const Bool opened = DecodeAudio_open(
			EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, expectFail ? &err : &t->err
		);

		stream.release();

		if(expectFail) {
			Test_assert(
				t, name, !opened && err.genericError == EGenericError_OutOfBounds && err.paramId == 1 && !err.errorSubId
			);

			Test_assert(t, "refused hands out no decoder", !decoder);
			DecodeAudio_close(&decoder);
			return nullptr;
		}

		if(!Test_assert(t, name, opened && decoder)) {
			DecodeAudio_close(&decoder);
			return nullptr;
		}

		return decoder;
	}

	void adversarialRefused(
		Test *t,
		const char *name,
		const U8 *file,
		U64 length,
		EGenericError kind,
		U32 param
	) {

		const oxc::MemoryStreamType type(t->alloc);

		oxc::RefPtr<MemoryStream> stream;
		DecodeAudio *decoder = nullptr;
		Error err = Error_none();

		if(!bytesStream(t, type, file, length, stream))
			return;

		const Bool opened = DecodeAudio_open(
			EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &err
		);

		Test_assert(t, name, !opened && !decoder && err.genericError == kind && err.paramId == param && !err.errorSubId);
		DecodeAudio_close(&decoder);
		Test_assert(t, "adversarial reference released", AtomicI64_load(&stream.handle()->refCount) == 1);

		stream.release();
	}
}

extern "C" void Test_DecodeWavCrafted(Test *t) {

	const oxc::MemoryStreamType type(t->alloc);

	Test_setModule(t, "DecodeAudio crafted WAV bytes");

	U8 file[256];
	U8 fmt[40];
	DecodeAudio *decoder = nullptr;

	fmtBodyExt(fmt, 1, 44100, 16, 16, 1);

	const U8 pcm16[] = { 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x80 };    //0, 32767, -32768

	U64 length = buildWav(file, sizeof(file), nullptr, 0, fmt, sizeof(fmt), sizeof(pcm16), pcm16, sizeof(pcm16));
	decoder = openCrafted(t, type, "extensible pcm open", file, length, false);

	if(decoder) {

		Test_assert(t, "extensible frames", decoder->info.totalFrames == 3);
		Test_assert(t, "extensible rate", decoder->info.sampleRate == 44100);

		F32 out[3];
		U64 read = 0;

		if(Test_assert(t, "extensible read", DecodeAudio_readFrames(decoder, 3, out, &read, &t->err) && read == 3)) {
			Test_assert(t, "extensible zero", out[0] == 0);
			Test_assert(t, "extensible max", out[1] == 1);
			Test_assert(t, "extensible min", out[2] == -1);
		}

		DecodeAudio_close(&decoder);
	}

	fmtBodyExt(fmt, 2, 48000, 32, 32, 3);

	const F32 f32[] = { 0.5f, -0.25f, 1.0f, -1.0f };

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, sizeof(fmt), sizeof(f32), f32, sizeof(f32));
	decoder = openCrafted(t, type, "extensible float open", file, length, false);

	if(decoder) {

		Test_assert(t, "float frames", decoder->info.totalFrames == 2);
		Test_assert(t, "float channels", decoder->info.channels == 2);

		F32 out[4] = {};
		U64 read = 0;

		if(Test_assert(t, "float read", DecodeAudio_readFrames(decoder, 2, out, &read, &t->err) && read == 2)) {

			Test_assert(t, "float 0", out[0] == 0.5f);
			Test_assert(t, "float 1", out[1] == -0.25f);
			Test_assert(t, "float 2", out[2] == 1.0f);
			Test_assert(t, "float 3", out[3] == -1.0f);
		}

		DecodeAudio_close(&decoder);
	}

	fmtBody16(fmt, 1, 1, 8000, 8);

	const U8 extra[] = { 'n', 'o', 't', 'e', 0x03, 0x00, 0x00, 0x00, 'a', 'b', 'c', 0x00 };
	const U8 u8[] = { 0x00, 0x80, 0xFF, 0x40 };    //-1, 0, 1, -64/127

	length = buildWav(file, sizeof(file), extra, sizeof(extra), fmt, 16, sizeof(u8), u8, sizeof(u8));
	decoder = openCrafted(t, type, "odd chunk open", file, length, false);

	if(decoder) {

		Test_assert(t, "odd chunk frames", decoder->info.totalFrames == 4);

		F32 out[4] = {};
		U64 read = 0;

		if(Test_assert(t, "odd chunk read", DecodeAudio_readFrames(decoder, 4, out, &read, &t->err) && read == 4)) {

			Test_assert(t, "u8 min", out[0] == -1);
			Test_assert(t, "u8 zero", out[1] == 0);
			Test_assert(t, "u8 max", out[2] == 1);
			Test_assert(t, "u8 half", out[3] == (F32) (-64.0 / 127.0));
		}

		DecodeAudio_close(&decoder);
	}

	fmtBody16(fmt, 1, 1, 8000, 16);

	const U8 four[4] = { 0x00, 0x00, 0x00, 0x00 };

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, 1000, four, sizeof(four));
	openCrafted(t, type, "oversized data refused", file, length, true);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));
	putU32(file + 4, U32_MAX);    //RIFF size 4294967295 on a 48 byte file
	openCrafted(t, type, "oversized riff refused", file, length, true);

	fmtBody16(fmt, 1, 2, 44100, 16);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, 0, nullptr, 0);
	decoder = openCrafted(t, type, "empty data open", file, length, false);

	if(decoder) {

		Test_assert(t, "empty frames", decoder->info.totalFrames == 0);

		F32 out[2];
		U64 read = 1;

		Test_assert(t, "empty read 0", DecodeAudio_readFrames(decoder, 1, out, &read, &t->err) && read == 0);

		DecodeAudio_close(&decoder);
	}

	U8 broken[12];
	Buffer_memcpy(Buffer_createRef(broken, 4), Buffer_createRefConst("RIFF", 4));
	putU32(broken + 4, 4);    //The RIFF chunk holds only "WAVE": no fmt, no data
	Buffer_memcpy(Buffer_createRef(broken + 8, 4), Buffer_createRefConst("WAVE", 4));

	oxc::RefPtr<MemoryStream> stream;

	if(bytesStream(t, type, broken, sizeof(broken), stream)) {

		Error err = Error_none();

		Test_assert(t, "headerless wav refused",
			!DecodeAudio_open(EDecodeFormat_Unknown, stream.handle(), 0, 0, t->alloc, &decoder, &err) &&
			err.genericError == EGenericError_InvalidParameter && !err.paramId && !err.errorSubId
		);

		Test_assert(t, "headerless out null", !decoder);
		Test_assert(t, "stream reference released", AtomicI64_load(&stream.handle()->refCount) == 1);
	}
}

extern "C" void Test_DecodeWavAdversarial(Test *t) {

	const oxc::MemoryStreamType type(t->alloc);

	Test_setModule(t, "DecodeAudio adversarial WAV bytes");

	U8 file[256];
	U8 fmt[16];

	fmtBody16(fmt, 1, 1, 8000, 16);

	const U8 four[4] = { 0x00, 0x40, 0x00, 0xC0 };

	const U64 whole = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	U64 made = 0, refused = 0, clean = 0;
	U64 firstBad = whole;    //The first cut not refused cleanly, whole when every cut passed

	for(U64 cut = 0; cut < whole; ++cut) {

		oxc::RefPtr<MemoryStream> cutStream;
		DecodeAudio *cutDecoder = nullptr;
		Error cutErr = Error_none();

		if(!bytesStream(t, type, file, cut, cutStream))
			break;    //The helper's own asserts already reported the infrastructure failure

		++made;

		const Bool opened = DecodeAudio_open(
			EDecodeFormat_Unknown, cutStream.handle(), 0, 0, t->alloc, &cutDecoder, &cutErr
		);

		const Bool refusedCut = !opened && !cutDecoder && cutErr.paramId == 1 && !cutErr.errorSubId &&
			cutErr.genericError == (cut < 12 ? EGenericError_InvalidParameter : EGenericError_OutOfBounds);
		const Bool cleanCut = AtomicI64_load(&cutStream.handle()->refCount) == 1;

		refused += refusedCut ? 1 : 0;
		clean += cleanCut ? 1 : 0;

		if(firstBad == whole && !(refusedCut && cleanCut))
			firstBad = cut;

		DecodeAudio_close(&cutDecoder);
		cutStream.release();
	}

	Test_assert(t, "every cut refused", firstBad == whole && made == whole && refused == whole && clean == whole);

	U64 length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	putU32(file + 16, 0xFFFFFFFF);    //fmt size past the end of the stream
	adversarialRefused(t, "lying fmt size refused", file, length, EGenericError_OutOfBounds, 1);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	putU32(file + 16, 15);            //fmt size shorter than the 16 byte fmt body WAV_read requires
	adversarialRefused(t, "short fmt size refused", file, length, EGenericError_InvalidState, 0);

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(four), four, sizeof(four));

	putU32(file + 40, 0xFFFFFFFF);    //data size past the end of the stream
	adversarialRefused(t, "lying data size refused", file, length, EGenericError_OutOfBounds, 1);

	const U8 five[5] = { 0x00, 0x40, 0x00, 0xC0, 0x00 };

	length = buildWav(file, sizeof(file), nullptr, 0, fmt, 16, sizeof(five), five, sizeof(five));

	adversarialRefused(t, "odd data size refused", file, length, EGenericError_InvalidParameter, 0);
}
