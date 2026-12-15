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

//formats/wav/test/test_wav_read_reasons.cpp
//Each WAV_read refusal reports its own errorSubId

#include "types/container/memory_stream.hpp"
#include <cstddef>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/wav/wav_file.h"
	#include "formats/wav/wav_headers.h"
}}

using namespace oxc::c;

static_assert(sizeof(RIFFHeader) == 12 && sizeof(RIFFFmtHeader) == 24 && sizeof(RIFFFmtExtended) == 12, "no padding");

typedef struct WavSamples {
	U8 values[8];
} WavSamples;

typedef struct WavPlain {
	RIFFHeader riff;
	RIFFFmtHeader fmt;
	RIFFDataHeader data;
	WavSamples bytes;
} WavPlain;

typedef struct WavExtensible {
	RIFFHeader riff;
	RIFFFmtHeader fmt;
	RIFFFmtExtended ext;
	U8 guidTail[12];
	RIFFDataHeader data;
	WavSamples bytes;
} WavExtensible;

static_assert(sizeof(WavSamples) == 8 && sizeof(WavPlain) == 52 && sizeof(WavExtensible) == 76, "layout sizes");

static const WavPlain plainFile = {
	.riff = {
		.section = { RIFFHeader_magic, (U32) (sizeof(WavPlain) - sizeof(RIFFSection)) },
		.magicNumberFile = RIFFWAVHeader_magic
	},
	.fmt = {
		.section = { RIFFFmtHeader_magic, (U32) (sizeof(RIFFFmtHeader) - sizeof(RIFFSection)) },
		.format = ERIFFAudioFormat_PCM, .channels = 2, .frequency = 48000, .bytesPerSecond = 192000,
		.bytesPerBlock = 4, .stride = 16
	},
	.data = { RIFFDataHeader_magic, 8 },
	.bytes = { { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17 } }
};

static const WavExtensible extensibleFile = {
	.riff = {
		.section = { plainFile.riff.section.magicNumber, (U32) (sizeof(WavExtensible) - sizeof(RIFFSection)) },
		.magicNumberFile = plainFile.riff.magicNumberFile
	},
	.fmt = {
		.section = { plainFile.fmt.section.magicNumber,
			(U32) (offsetof(WavExtensible, data) - offsetof(WavExtensible, fmt) - sizeof(RIFFSection))
		},
		.format = 0xFFFE, .channels = plainFile.fmt.channels, .frequency = plainFile.fmt.frequency,
		.bytesPerSecond = plainFile.fmt.bytesPerSecond, .bytesPerBlock = plainFile.fmt.bytesPerBlock,
		.stride = plainFile.fmt.stride
	},
	.ext = { .cbSize = 22, .bitsPerSample = 16, .guid0 = 1 },
	.guidTail = { 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 },
	.data = plainFile.data,
	.bytes = plainFile.bytes
};

template<class File>
struct WavCase {
	const C8 *name;
	EGenericError generic;
	U32 subId;
	void (*change)(File &);
};

template<class File, std::size_t N>
static void checkCases(
	Test *t,
	const C8 *name,
	const File &original,
	const WavCase<File> (&rows)[N]
) {

	const oxc::MemoryStreamType types(t->alloc);
	oxc::Buffer bytes(*t->alloc);
	oxc::MemoryStream stream;
	WAVFile valid{};

	if(!Test_assert(t, name,
		bytes.createUninitializedBytes(sizeof(File), &t->err) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(&original, sizeof(File))) &&
		oxc::MemoryStream::fromBufferRegion(bytes, types, stream, 0, 0, &t->err) &&
		WAV_read(stream.handle(), 0, 0, t->alloc, &valid, &t->err)
	))
		return;

	for(const auto &row : rows) {

		File file = original;
		row.change(file);

		WAVFile result{};
		Error err = Error_none();
		const Bool copied = Buffer_memcpy(bytes.handle(), Buffer_createRefConst(&file, sizeof(File)));
		const Bool read = copied && WAV_read(stream.handle(), 0, 0, t->alloc, &result, &err);

		Test_assert(t, row.name, copied && !read && err.genericError == row.generic &&
			!err.paramId && err.errorSubId == row.subId
		);
	}
}

extern "C" void Test_WAVReadReasons(Test *t) {

	Test_setModule(t, "WAV read refusals");

	static const WavCase<WavPlain> plain[] = {
		{ "RIFF magic", EGenericError_InvalidParameter, 0, [](WavPlain &f) { f.riff.section.magicNumber = 0; } },
		{ "WAVE magic", EGenericError_InvalidParameter, 1, [](WavPlain &f) { f.riff.magicNumberFile = 0; } },
		{ "second fmt", EGenericError_InvalidParameter, 2, [](WavPlain &f) { f.data.magicNumber = RIFFFmtHeader_magic; } },
		{ "frequency zero", EGenericError_InvalidParameter, 3, [](WavPlain &f) { f.fmt.frequency = 0; } },
		{ "second data", EGenericError_InvalidParameter, 6, [](WavPlain &f) {
			f.fmt.section.magicNumber = RIFFDataHeader_magic;
		}},
		{ "no data", EGenericError_InvalidParameter, 7, [](WavPlain &f) { f.data.magicNumber = RIFFListHeader_magic; } },
		{ "partial block", EGenericError_InvalidParameter, 8, [](WavPlain &f) { f.data.size = 7; } },
		{ "short fmt", EGenericError_InvalidState, 0, [](WavPlain &f) { f.fmt.section.size = 15; } },
		{ "channels zero", EGenericError_InvalidState, 1, [](WavPlain &f) { f.fmt.channels = 0; } },
		{ "byte rate", EGenericError_InvalidState, 2, [](WavPlain &f) { ++f.fmt.bytesPerSecond; } },
		{ "block size", EGenericError_InvalidState, 3, [](WavPlain &f) {
			f.fmt.bytesPerSecond = 48000 * 3;
			f.fmt.bytesPerBlock = 3;
		}},
		{ "stride 33", EGenericError_InvalidState, 4, [](WavPlain &f) {
			f.fmt.channels = 1;
			f.fmt.stride = 33;
		}},
		{ "unsupported format", EGenericError_InvalidState, 8, [](WavPlain &f) { f.fmt.format = 2; } },
		{ "PCM 64 bit", EGenericError_InvalidState, 9, [](WavPlain &f) {
			f.fmt.bytesPerSecond = 768000;
			f.fmt.bytesPerBlock = 16;
			f.fmt.stride = 64;
		}},
		{ "float 16 bit", EGenericError_InvalidState, 10, [](WavPlain &f) { f.fmt.format = ERIFFAudioFormat_IEEE754; } }
	};

	static const WavCase<WavExtensible> extended[] = {
		{ "GUID suffix", EGenericError_InvalidParameter, 4, [](WavExtensible &f) { f.guidTail[0] = 1; } },
		{ "subformat", EGenericError_InvalidParameter, 5, [](WavExtensible &f) { f.ext.guid0 = 2; } },
		{ "short extensible", EGenericError_InvalidState, 5, [](WavExtensible &f) { f.fmt.section.size = 39; } },
		{ "cbSize", EGenericError_InvalidState, 6, [](WavExtensible &f) { f.ext.cbSize = 21; } },
		{ "valid bits", EGenericError_InvalidState, 7, [](WavExtensible &f) { f.ext.bitsPerSample = 0; } }
	};

	checkCases(t, "plain file", plainFile, plain);
	checkCases(t, "extensible file", extensibleFile, extended);
}
