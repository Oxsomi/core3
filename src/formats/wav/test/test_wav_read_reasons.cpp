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

typedef enum EWavBase {
	EWavBase_Plain,
	EWavBase_Extensible,
	EWavBase_Pcm64
} EWavBase;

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

typedef struct WavPatch {
	U64 offset;
	U64 size;
	U64 value;
} WavPatch;

typedef struct WavBase {
	const void *data;
	U64 size;
} WavBase;

typedef struct RefusalRow {
	const C8 *name;
	EWavBase base;
	WavPatch patches[2];
	EGenericError generic;
	U32 subId;
} RefusalRow;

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

static const WavPlain pcm64File = {
	.riff = plainFile.riff,
	.fmt = {
		.section = plainFile.fmt.section,
		.format = ERIFFAudioFormat_PCM, .channels = 2, .frequency = 48000,
		.bytesPerSecond = 768000, .bytesPerBlock = 16, .stride = 64
	},
	.data = plainFile.data
};

static const WavBase bases[] = {
	{ &plainFile, sizeof(WavPlain) },
	{ &extensibleFile, sizeof(WavExtensible) },
	{ &pcm64File, sizeof(WavPlain) }
};

static void patchBytes(U8 *dst, U64 offset, U64 size, U64 value) {
	if(!size)
		return;
	Buffer_memcpy(Buffer_createRef(dst + offset, size), Buffer_createRefConst(&value, size));
}

static Bool readPatched(
	Test *t,
	const oxc::MemoryStreamType &types,
	EWavBase base,
	const WavPatch *patches,
	U64 count,
	Error *err
) {

	oxc::Buffer bytes(*t->alloc);
	oxc::MemoryStream stream;
	WAVFile wf{};
	Bool read = bytes.createEmptyBytes(bases[base].size, err) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(bases[base].data, bases[base].size));

	if(read) {
		for(U64 i = 0; i < count; ++i)
			patchBytes(bytes.handle().ptrNonConst, patches[i].offset, patches[i].size, patches[i].value);

		read = oxc::MemoryStream::fromBufferRegion(bytes, types, stream, 0, 0, err) &&
			WAV_read(stream.handle(), 0, 0, t->alloc, &wf, err);
	}

	return read;
}

static void assertReads(Test *t, const oxc::MemoryStreamType &types, EWavBase base, const C8 *name) {
	Error err = Error_none();
	Bool read = readPatched(t, types, base, nullptr, 0, &err);
	Test_assert(t, name, read);
}

static void assertRefusal(Test *t, const oxc::MemoryStreamType &types, const RefusalRow *row) {

	Error err = Error_none();
	Bool read = readPatched(t, types, row->base, row->patches, sizeof(row->patches) / sizeof(row->patches[0]), &err);
	Test_assert(
		t, row->name, !read && err.genericError == row->generic && err.paramId == 0 && err.errorSubId == row->subId
	);
}

extern "C" void Test_WAVReadReasons(Test *t) {

	Test_setModule(t, "WAV read: refusal sub ids");
	const oxc::MemoryStreamType types(t->alloc);

	assertReads(t, types, EWavBase_Plain, "plain base reads");
	assertReads(t, types, EWavBase_Extensible, "extensible base reads");

	static const RefusalRow rows[] = {
		{ "RIFX magic", EWavBase_Plain, { { offsetof(WavPlain, riff.section.magicNumber), 4, C8x4('R', 'I', 'F', 'X') } },
			EGenericError_InvalidParameter, 0
		},
		{ "WAVX file magic", EWavBase_Plain, { { offsetof(WavPlain, riff.magicNumberFile), 4, C8x4('W', 'A', 'V', 'X') } },
			EGenericError_InvalidParameter, 1
		},
		{ "second fmt chunk", EWavBase_Plain, { { offsetof(WavPlain, data.magicNumber), 4, RIFFFmtHeader_magic } },
			EGenericError_InvalidParameter, 2
		},
		{ "frequency zero", EWavBase_Plain, { { offsetof(WavPlain, fmt.frequency), 4, 0 } },
			EGenericError_InvalidParameter, 3
		},
		{ "second data chunk", EWavBase_Plain, { { offsetof(WavPlain, fmt.section.magicNumber), 4, RIFFDataHeader_magic } },
			EGenericError_InvalidParameter, 6
		},
		{ "no data chunk", EWavBase_Plain, { { offsetof(WavPlain, data.magicNumber), 4, RIFFListHeader_magic } },
			EGenericError_InvalidParameter, 7
		},
		{ "data length not a multiple", EWavBase_Plain, { { offsetof(WavPlain, data.size), 4, 7 } },
			EGenericError_InvalidParameter, 8
		},
		{ "fmt chunk too small", EWavBase_Plain, { { offsetof(WavPlain, fmt.section.size), 4, 15 } },
			EGenericError_InvalidState, 0
		},
		{ "channels zero", EWavBase_Plain, { { offsetof(WavPlain, fmt.channels), 2, 0 } },
			EGenericError_InvalidState, 1
		},
		{ "bytesPerSecond wrong", EWavBase_Plain, { { offsetof(WavPlain, fmt.bytesPerSecond), 4, 192001 } },
			EGenericError_InvalidState, 2
		},
		{ "bytesPerBlock wrong", EWavBase_Plain, { { offsetof(WavPlain, fmt.bytesPerSecond), 4, 48000 * 3 },
			{ offsetof(WavPlain, fmt.bytesPerBlock), 2, 3 } }, EGenericError_InvalidState, 3
		},
		//33 >> 3 == 4, so only the bit count is wrong
		{ "stride 33", EWavBase_Plain, { { offsetof(WavPlain, fmt.channels), 2, 1 },
			{ offsetof(WavPlain, fmt.stride), 2, 33 } }, EGenericError_InvalidState, 4
		},
		{ "format not PCM or float", EWavBase_Plain, { { offsetof(WavPlain, fmt.format), 2, 2 } },
			EGenericError_InvalidState, 8
		},
		{ "float 16 bit", EWavBase_Plain, { { offsetof(WavPlain, fmt.format), 2, ERIFFAudioFormat_IEEE754 } },
			EGenericError_InvalidState, 10
		},
		{ "GUID suffix changed", EWavBase_Extensible, { { offsetof(WavExtensible, guidTail), 1, 1 } },
			EGenericError_InvalidParameter, 4
		},
		{ "extensible subformat 2", EWavBase_Extensible, { { offsetof(WavExtensible, ext.guid0), 4, 2 } },
			EGenericError_InvalidParameter, 5
		},
		{ "extensible too small", EWavBase_Extensible, { { offsetof(WavExtensible, fmt.section.size), 4, 39 } },
			EGenericError_InvalidState, 5
		},
		{ "cbSize not 22", EWavBase_Extensible, { { offsetof(WavExtensible, ext.cbSize), 2, 21 } },
			EGenericError_InvalidState, 6
		},
		{ "bitsPerSample zero", EWavBase_Extensible, { { offsetof(WavExtensible, ext.bitsPerSample), 2, 0 } },
			EGenericError_InvalidState, 7
		},
		{ "PCM 64 bit", EWavBase_Pcm64, { }, EGenericError_InvalidState, 9 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		assertRefusal(t, types, &rows[i]);
}
