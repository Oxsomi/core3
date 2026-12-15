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

//formats/flac/test/test_flac.cpp
//The streaminfo and frame header parsers, the boundary search, the CRC check values and the refusal rows.

#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/endianness.h"
	#include "formats/flac/flac.h"
	#include "../flac_internal.h"
}}

using namespace oxc::c;

//One runner drives all three parsers; the kind selects which one the row exercises.
typedef enum EFlac_testRejectKind {
	EFlac_testRejectKind_StreamInfo,
	EFlac_testRejectKind_Header,
	EFlac_testRejectKind_Boundary
} EFlac_testRejectKind;

typedef struct Flac_testRejectRow {
	const C8 *name;
	const U8 *input;
	U64 length;
	EGenericError genericError;
	U32 paramId, errorSubId;
	const FlacFrameInfo *info; //Only boundary rows set this; the parsers never touch it.
} Flac_testRejectRow;

static void Flac_testFillSentinel(void *obj, U64 size) {
	Buffer_setAllToU8(Buffer_createRef(obj, size), 1, NULL);
}

static Bool Flac_testIsSentinel(const void *obj, U64 size) {

	const U8 *bytes = (const U8 *) obj;

	return bytes[0] == 1 && Buffer_eq(
		Buffer_createRefConst(bytes, size - 1), Buffer_createRefConst(bytes + 1, size - 1)
	);
}

static Bool Flac_testRejected(Test *t, EFlac_testRejectKind kind, const Flac_testRejectRow *row) {

	oxc::Buffer storage(*t->alloc);

	if(!storage.createUninitializedBytes(row->length, &t->err))
		return false;

	const Buffer payload = storage.handle();

	if(!Buffer_memcpy(payload, Buffer_createRefConst(row->input, row->length)))
		return false;

	Error err = Error_none();
	Bool rejected = false;
	Bool untouched = false;

	if(kind == EFlac_testRejectKind_StreamInfo) {
		FlacStreamInfo si{};
		Flac_testFillSentinel(&si, sizeof(si));
		rejected = !Flac_parseStreamInfo(&payload, &si, &err);
		untouched = Flac_testIsSentinel(&si, sizeof(si));
	}

	else if(kind == EFlac_testRejectKind_Header) {
		FlacFrameInfo info{};
		Flac_testFillSentinel(&info, sizeof(info));
		rejected = !Flac_parseFrameHeader(&payload, &info, &err);
		untouched = Flac_testIsSentinel(&info, sizeof(info));
	}

	else {
		U64 len;
		Flac_testFillSentinel(&len, sizeof(len));
		rejected = !Flac_findFrameLength(&payload, row->info, &len, &err);
		untouched = Flac_testIsSentinel(&len, sizeof(len));
	}

	return rejected && untouched && err.genericError == row->genericError && err.paramId == row->paramId &&
		err.errorSubId == row->errorSubId;
}

static void Flac_testRejectRowRun(Test *t, EFlac_testRejectKind kind, const Flac_testRejectRow *row) {
	Test_assert(t, row->name, Flac_testRejected(t, kind, row));
}

typedef struct Flac_testValidRow {
	const C8 *name;
	const U8 *input;
	U64 length;
	U32 blocksize, sampleRate, channels, bitsPerSample;
	Bool variableBlocksize;
	U64 number;
	U32 headerBytes;
} Flac_testValidRow;

static void Flac_testHeaderValidRow(Test *t, const Flac_testValidRow *row) {

	FlacFrameInfo info{};
	const Buffer payload = Buffer_createRefConst(row->input, row->length);
	Error err = Error_none();
	Bool parsed = Flac_parseFrameHeader(&payload, &info, &err);

	Test_assert(t, row->name,
		parsed && info.blocksize == row->blocksize && info.sampleRate == row->sampleRate &&
			info.channels == row->channels && info.bitsPerSample == row->bitsPerSample &&
			info.variableBlocksize == row->variableBlocksize && info.number == row->number &&
			info.headerBytes == row->headerBytes
	);
}

static Bool Flac_testWalkHeader(U8 b2, U8 b3, FlacFrameInfo *info) {

	U8 hdr[6] = { 0xFF, 0xF8, b2, b3, 0x00, 0x00 };
	hdr[5] = Flac_crc8(hdr, 5);
	const Buffer buf = Buffer_createRefConst(hdr, 6);

	return Flac_parseFrameHeader(&buf, info, NULL);
}

//Base STREAMINFO: 44100 Hz stereo 16-bit, 4096 block bounds, frame sizes 3828/4618, 44100 total samples.
static const U8 fxStreamInfoBase[] = {
	0x10, 0x00, 0x10, 0x00, 0x00, 0x0E, 0xF4, 0x00, 0x12, 0x0A, 0x0A, 0xC4,
	0x42, 0xF0, 0x00, 0x00, 0xAC, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const U8 fxStreamInfoPlusOne[Flac_streamInfoBytes + 1] = {};

static void Flac_testBaseStreamInfo(U8 *dst) {

	Buffer_memcpy(Buffer_createRef(dst, sizeof(fxStreamInfoBase)),
		Buffer_createRefConst(fxStreamInfoBase, sizeof(fxStreamInfoBase))
	);
}

typedef struct Flac_testStreamInfoRow {
	const C8 *name;
	U16 minBlockSize, maxBlockSize;
	U32 channels, bitsPerSample;
} Flac_testStreamInfoRow;

static void Flac_testStreamInfoValidRow(Test *t, const Flac_testStreamInfoRow *row) {

	U8 payload[Flac_streamInfoBytes];

	Flac_testBaseStreamInfo(payload);
	const Buffer words = Buffer_createRef(payload, sizeof(payload));
	Buffer_writeU16(words, 0, U16_swapEndianness(row->minBlockSize), NULL);
	Buffer_writeU16(words, 2, U16_swapEndianness(row->maxBlockSize), NULL);
	payload[12] = (U8) ((4 << 4) | ((row->channels - 1) << 1) | ((row->bitsPerSample - 1) >> 4));
	payload[13] = (U8) (((row->bitsPerSample - 1) & 0x0F) << 4);

	FlacStreamInfo si{};
	const Buffer buf = Buffer_createRefConst(payload, sizeof(payload));
	Error err = Error_none();
	Bool parsed = Flac_parseStreamInfo(&buf, &si, &err);

	Test_assert(t, row->name,
		parsed && si.minBlockSize == row->minBlockSize && si.maxBlockSize == row->maxBlockSize &&
			si.minFrameSize == 3828U && si.maxFrameSize == 4618U && si.sampleRate == 44100U &&
			si.channels == row->channels && si.bitsPerSample == row->bitsPerSample &&
			si.totalSamples == 44100U
	);
}

//A base STREAMINFO with one byte patched, refused with the given sub id.
static void Flac_testPatchedStreamInfoRow(Test *t, const C8 *name, U64 index, U8 value, U32 subId) {

	U8 payload[Flac_streamInfoBytes];

	Flac_testBaseStreamInfo(payload);
	payload[index] = value;

	const Flac_testRejectRow row = { name, payload, sizeof(payload), EGenericError_InvalidParameter, 0, subId };

	Flac_testRejectRowRun(t, EFlac_testRejectKind_StreamInfo, &row);
}

//Two frames back to back: header, two payload bytes and CRC-16, then the second frame's header; the boundary is at 10.
static const U8 fxTwoFrames[] = {
	0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC2, 0x00, 0x00, 0xB6, 0x0E,
	0xFF, 0xF8, 0xC9, 0x18, 0x01, 0xC5
};

//Second frame's sync is F7: the header refuses and the tail CRC-16 does not match.
static const U8 fxTwoSyncBroken[] = {
	0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC2, 0xB6, 0xFE,
	0xFF, 0xF7, 0x71, 0x18, 0x00, 0xFF, 0xFE, 0x3C
};

//A 6-byte header whose last two bytes equal the CRC-16 of its first four, directly followed by a valid header: no boundary.
static const U8 fxCrcTrap[] = {
	0xFF, 0xF8, 0x34, 0xAE, 0x3B, 0xAF,
	0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC2
};

static const U8 fxNoBoundary[] = {
	0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC2, 0x30, 0x31, 0x32, 0x33
};

static const U8 fxNoHeader[8] = {};

//A valid inner header at offset 8 has no matching preceding CRC. The outer frame ends at 18.
static const U8 fxFalseSync[] = {
	0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC2, 0x00, 0x00, 0xFF, 0xF8, 0xC9, 0x18, 0x01, 0xC5, 0x00, 0x00, 0xCF, 0x0C
};

//The scan starts after the 8-byte header, so the planted sync at 9 is never a candidate.
static const U8 fxHdr8Tail[] = {
	0xFF, 0xF8, 0x79, 0x18, 0x00, 0x45, 0xF5, 0xD9,
	0x00, 0xFF, 0xF8, 0xC9, 0x18, 0x01, 0xC5, 0xB0, 0xEC
};

//Header fixtures shared by the valid and refusal tables.
static const U8 fxHdr441[] = { 0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC2 };
static const U8 fxHdrBlk192[] = { 0xFF, 0xF8, 0x1C, 0x24, 0xC4, 0xAC, 0xC0, 0x8A };

//The boundary rows pass these; only headerBytes is read.
static const FlacFrameInfo fxInfoHdrSix = { 4096, 44100, 2, 16, false, 0, 6 };
static const FlacFrameInfo fxInfoHdrEight = { 4096, 44100, 2, 16, false, 0, 8 };
static const FlacFrameInfo fxInfoHdrOne = { 4096, 44100, 2, 16, false, 0, 1 };
static const FlacFrameInfo fxInfoHdrSeventeen = { 4096, 44100, 2, 16, false, 0, 17 };

extern "C" void Test_FlacStreamInfo(Test *t) {

	Test_setModule(t, "flacStreamInfo");

	static const Flac_testStreamInfoRow validRows[] = {
		{ "base streaminfo parses", 4096, 4096, 2, 16 },
		{ "channel 1 edge", 4096, 4096, 1, 16 },
		{ "depth 4 edge", 4096, 4096, 2, 4 },
		{ "depth 32 edge", 4096, 4096, 2, 32 },
		{ "block floor to ceiling", 16, 65535, 2, 16 }
	};

	for(U64 i = 0; i < sizeof(validRows) / sizeof(validRows[0]); ++i)
		Flac_testStreamInfoValidRow(t, &validRows[i]);

	Flac_testPatchedStreamInfoRow(t, "min frame above max refused", 4, 0x12, 3);
	Flac_testPatchedStreamInfoRow(t, "depth 3 refused", 13, 0x20, 4);
	Flac_testPatchedStreamInfoRow(t, "min block below floor refused", 0, 0x00, 1);
	Flac_testPatchedStreamInfoRow(t, "min block above max refused", 1, 0x01, 1);

	{
		//Rate 0 needs the whole 20-bit field cleared, so the three rate bytes are patched together.
		U8 payload[sizeof(fxStreamInfoBase)];

		Flac_testBaseStreamInfo(payload);
		payload[10] = 0x00;
		payload[11] = 0x00;
		payload[12] &= 0x0F;

		const Flac_testRejectRow row = {
			"rate 0 refused", payload, sizeof(payload), EGenericError_InvalidParameter, 0, 2
		};

		Flac_testRejectRowRun(t, EFlac_testRejectKind_StreamInfo, &row);
	}

	static const Flac_testRejectRow lengthRows[] = {
		{ "length 33 refused", fxStreamInfoBase, 33, EGenericError_InvalidParameter, 0, 0 },
		{ "length 35 refused", fxStreamInfoPlusOne, 35, EGenericError_InvalidParameter, 0, 0 }
	};

	for(U64 i = 0; i < sizeof(lengthRows) / sizeof(lengthRows[0]); ++i)
		Flac_testRejectRowRun(t, EFlac_testRejectKind_StreamInfo, &lengthRows[i]);

	{
		FlacStreamInfo si{};
		const Buffer buf = Buffer_createRefConst(fxStreamInfoBase, sizeof(fxStreamInfoBase));
		Error err = Error_none();
		Bool refused = !Flac_parseStreamInfo(NULL, &si, &err);

		Test_assert(t, "null bytes refused",
			refused && err.genericError == EGenericError_NullPointer && err.paramId == 0 && !err.errorSubId
		);

		err = Error_none();
		const Buffer noStorage = Buffer_createVirtualRefConst(Flac_streamInfoBytes);
		refused = !Flac_parseStreamInfo(&noStorage, &si, &err);
		Test_assert(t, "virtual bytes refused",
			refused && err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
		);

		err = Error_none();
		refused = !Flac_parseStreamInfo(&buf, NULL, &err);
		Test_assert(t, "null out refused",
			refused && err.genericError == EGenericError_NullPointer && err.paramId == 1 && !err.errorSubId
		);
	}
}

extern "C" void Test_FlacFrameHeaderValid(Test *t) {

	Test_setModule(t, "flacFrameHeaderValid");

	static const U8 fxHdrVar8k[] = { 0xFF, 0xF9, 0x24, 0x02, 0x07, 0x4B };
	static const U8 fxHdrUncomm16[] = { 0xFF, 0xF8, 0x7D, 0x3A, 0x00, 0xFF, 0xFE, 0x04, 0xD2, 0x97 };
	static const U8 fxHdrRate10[] = { 0xFF, 0xF8, 0x8E, 0x0E, 0x00, 0x11, 0x3A, 0xD1 };
	static const U8 fxHdrNumBig[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xF4, 0x80, 0x80, 0x85, 0x2F };
	static const U8 fxHdrBs6[] = { 0xFF, 0xF8, 0x69, 0x18, 0x00, 0xFF, 0x4C };
	static const U8 fxHdrNum7F[] = { 0xFF, 0xF8, 0xC9, 0x18, 0x7F, 0xB8 };
	static const U8 fxHdrNum2Pow36Minus1[] = { 0xFF, 0xF9, 0xC9, 0x18, 0xFE, 0xBF, 0xBF, 0xBF, 0xBF, 0xBF, 0xBF, 0x4C };
	static const U8 fxHdrRate0[] = { 0xFF, 0xF8, 0xC0, 0x18, 0x00, 0xF8 };
	static const U8 fxHdrRate192[] = { 0xFF, 0xF8, 0xC3, 0x18, 0x00, 0x45 };
	static const U8 fxHdrRate96[] = { 0xFF, 0xF8, 0xCB, 0x18, 0x00, 0x14 };
	static const U8 fxHdrDepth0[] = { 0xFF, 0xF8, 0xC9, 0x10, 0x00, 0x6A };
	static const U8 fxHdrDepth24[] = { 0xFF, 0xF8, 0xC9, 0x1C, 0x00, 0x96 };

	//Coded-number minimums: the minimum value of each number width, padded to that width.
	static const U8 fxNumMin2[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xC2, 0x80, 0x0E };
	static const U8 fxNumMin3[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xE0, 0xA0, 0x80, 0x98 };
	static const U8 fxNumMin4[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xF0, 0x90, 0x80, 0x80, 0xCE };
	static const U8 fxNumMin5[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xF8, 0x88, 0x80, 0x80, 0x80, 0x23 };
	static const U8 fxNumMin6[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xFC, 0x84, 0x80, 0x80, 0x80, 0x80, 0x52 };
	static const U8 fxNumMin7[] = { 0xFF, 0xF9, 0xC9, 0x18, 0xFE, 0x82, 0x80, 0x80, 0x80, 0x80, 0x80, 0x17 };

	static const Flac_testValidRow rows[] = {
		{ "441 stereo header", fxHdr441, sizeof(fxHdr441), 4096, 44100, 2, 16, false, 0, 6 },
		{ "variable 8k header", fxHdrVar8k, sizeof(fxHdrVar8k), 576, 8000, 1, 8, true, 7, 6 },
		{ "192 uncommon rate header", fxHdrBlk192, sizeof(fxHdrBlk192), 192, 192000, 3, 12, false, 300, 8 },
		{ "uncommon 16-bit header", fxHdrUncomm16, sizeof(fxHdrUncomm16), 65535, 1234, 4, 20, false, 0, 10 },
		{ "rate times ten header", fxHdrRate10, sizeof(fxHdrRate10), 256, 44100, 1, 32, false, 0, 8 },
		{ "four-octet coded number", fxHdrNumBig, sizeof(fxHdrNumBig), 4096, 44100, 2, 16, false, 1048581, 9 },
		{ "uncommon 8-bit block header", fxHdrBs6, sizeof(fxHdrBs6), 256, 44100, 2, 16, false, 0, 7 },
		{ "one-octet coded number", fxHdrNum7F, sizeof(fxHdrNum7F), 4096, 44100, 2, 16, false, 127, 6 },
		{ "seven-octet number 2^36-1", fxHdrNum2Pow36Minus1, sizeof(fxHdrNum2Pow36Minus1), 4096, 44100, 2, 16, true,
			68719476735ULL, 12
		},
		{ "rate defer code", fxHdrRate0, sizeof(fxHdrRate0), 4096, 0, 2, 16, false, 0, 6 },
		{ "rate 192k code", fxHdrRate192, sizeof(fxHdrRate192), 4096, 192000, 2, 16, false, 0, 6 },
		{ "rate 96k code", fxHdrRate96, sizeof(fxHdrRate96), 4096, 96000, 2, 16, false, 0, 6 },
		{ "depth defer code", fxHdrDepth0, sizeof(fxHdrDepth0), 4096, 44100, 2, 0, false, 0, 6 },
		{ "depth 24-bit code", fxHdrDepth24, sizeof(fxHdrDepth24), 4096, 44100, 2, 24, false, 0, 6 },
		{ "two-octet minimum", fxNumMin2, sizeof(fxNumMin2), 4096, 44100, 2, 16, false, 0x80, 7 },
		{ "three-octet minimum", fxNumMin3, sizeof(fxNumMin3), 4096, 44100, 2, 16, false, 0x800, 8 },
		{ "four-octet minimum", fxNumMin4, sizeof(fxNumMin4), 4096, 44100, 2, 16, false, 0x10000, 9 },
		{ "five-octet minimum", fxNumMin5, sizeof(fxNumMin5), 4096, 44100, 2, 16, false, 0x200000, 10 },
		{ "six-octet minimum", fxNumMin6, sizeof(fxNumMin6), 4096, 44100, 2, 16, false, 0x4000000, 11 },
		{ "seven-octet minimum", fxNumMin7, sizeof(fxNumMin7), 4096, 44100, 2, 16, true, 0x80000000, 12 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		Flac_testHeaderValidRow(t, &rows[i]);

	{
		FlacFrameInfo info{};

		Test_assert(t, "block 1152", Flac_testWalkHeader(0x39, 0x18, &info) && info.blocksize == 1152);
		Test_assert(t, "block 4608", Flac_testWalkHeader(0x59, 0x18, &info) && info.blocksize == 4608);
		Test_assert(t, "channel 5", Flac_testWalkHeader(0xC9, 0x48, &info) && info.channels == 5);
		Test_assert(t, "channel 8", Flac_testWalkHeader(0xC9, 0x78, &info) && info.channels == 8);
		Test_assert(t, "channel side combo", Flac_testWalkHeader(0xC9, 0xA8, &info) && info.channels == 2);
	}
}

extern "C" void Test_FlacFrameHeaderRejects(Test *t) {

	Test_setModule(t, "flacFrameHeaderRejects");

	static const U8 fxHdrBadSync[] = { 0xFF, 0xF7, 0xC9, 0x18, 0x00, 0xC2 };
	static const U8 fxHdrReservedBit[] = { 0xFF, 0xF8, 0xC9, 0x19, 0x00, 0xC2 };
	static const U8 fxHdrDepth3[] = { 0xFF, 0xF8, 0xC9, 0x06, 0x00, 0x00 };
	static const U8 fxHdrRate15[] = { 0xFF, 0xF8, 0xCF, 0x18, 0x00, 0xBF };
	static const U8 fxHdrChan11[] = { 0xFF, 0xF8, 0xC9, 0xB8, 0x00, 0xDA };
	static const U8 fxHdrBs0[] = { 0xFF, 0xF8, 0x09, 0x18, 0x00, 0x4F };
	static const U8 fxHdrBadCont[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xC2, 0x00, 0x00 };
	static const U8 fxHdrNumFF[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xFF, 0x80, 0x00 };
	static const U8 fxHdrNumTrunc[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xFE, 0x82 };
	static const U8 fxHdrBs6Trunc[] = { 0xFF, 0xF8, 0x69, 0x18, 0xC2, 0x80 };
	static const U8 fxHdrBs7Trunc[] = { 0xFF, 0xF8, 0x79, 0x18, 0x00, 0x00 };
	static const U8 fxHdrBs65536[] = { 0xFF, 0xF8, 0x79, 0x18, 0x00, 0xFF, 0xFF, 0x22 };
	static const U8 fxHdrRate12Trunc[] = { 0xFF, 0xF8, 0xCC, 0x18, 0xC2, 0x80 };
	static const U8 fxHdrRate13Trunc[] = { 0xFF, 0xF8, 0xCD, 0x18, 0x00, 0x34 };
	static const U8 fxHdrBadCrc8[] = { 0xFF, 0xF8, 0xC9, 0x18, 0x00, 0xC3 };
	static const U8 fxHdrRate12Zero[] = { 0xFF, 0xF8, 0xCC, 0x18, 0x00, 0x00, 0x0E };

	static const U8 fxHdr7OctFixed[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xFE, 0x82, 0x80, 0x80, 0x80, 0x80, 0x80, 0x7F };

	//Overlong rows: one below each coded-number minimum, padded to the same width; the parser must refuse each.
	static const U8 fxNumOver2[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xC1, 0xBF, 0x8C };
	static const U8 fxNumOver3[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xE0, 0x9F, 0xBF, 0x1F };
	static const U8 fxNumOver4[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xF0, 0x8F, 0xBF, 0xBF, 0xAC };
	static const U8 fxNumOver5[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xF8, 0x87, 0xBF, 0xBF, 0xBF, 0xD0 };
	static const U8 fxNumOver6[] = { 0xFF, 0xF8, 0xC9, 0x18, 0xFC, 0x83, 0xBF, 0xBF, 0xBF, 0xBF, 0x21 };
	static const U8 fxNumOver7[] = { 0xFF, 0xF9, 0xC9, 0x18, 0xFE, 0x81, 0xBF, 0xBF, 0xBF, 0xBF, 0xBF, 0x50 };

	static const Flac_testRejectRow rows[] = {
		{ "short header", fxHdr441, 5, EGenericError_InvalidParameter, 0, 0 },
		{ "bad sync", fxHdrBadSync, sizeof(fxHdrBadSync), EGenericError_InvalidParameter, 0, 1 },
		{ "reserved bit", fxHdrReservedBit, sizeof(fxHdrReservedBit), EGenericError_InvalidParameter, 0, 2 },
		{ "depth code 011", fxHdrDepth3, sizeof(fxHdrDepth3), EGenericError_InvalidParameter, 0, 3 },
		{ "rate code 1111", fxHdrRate15, sizeof(fxHdrRate15), EGenericError_InvalidParameter, 0, 4 },
		{ "channel bits 1011", fxHdrChan11, sizeof(fxHdrChan11), EGenericError_InvalidParameter, 0, 5 },
		{ "block size code 0000", fxHdrBs0, sizeof(fxHdrBs0), EGenericError_InvalidParameter, 0, 6 },
		{ "coded number 0xFF", fxHdrNumFF, sizeof(fxHdrNumFF), EGenericError_InvalidParameter, 0, 7 },
		{ "truncated coded number", fxHdrNumTrunc, sizeof(fxHdrNumTrunc), EGenericError_InvalidParameter, 0, 8 },
		{ "bad continuation", fxHdrBadCont, sizeof(fxHdrBadCont), EGenericError_InvalidParameter, 0, 9 },
		{ "truncated 8-bit block", fxHdrBs6Trunc, sizeof(fxHdrBs6Trunc), EGenericError_InvalidParameter, 0, 11 },
		{ "truncated 16-bit block", fxHdrBs7Trunc, sizeof(fxHdrBs7Trunc), EGenericError_InvalidParameter, 0, 12 },
		{ "block size 65536", fxHdrBs65536, sizeof(fxHdrBs65536), EGenericError_InvalidParameter, 0, 13 },
		{ "truncated 8-bit rate", fxHdrRate12Trunc, sizeof(fxHdrRate12Trunc), EGenericError_InvalidParameter, 0, 14 },
		{ "truncated 16-bit rate", fxHdrRate13Trunc, sizeof(fxHdrRate13Trunc), EGenericError_InvalidParameter, 0, 15 },
		{ "kHz rate code with value 0", fxHdrRate12Zero, sizeof(fxHdrRate12Zero), EGenericError_InvalidParameter, 0, 19 },
		{ "truncated header CRC", fxHdrBlk192, 7, EGenericError_InvalidParameter, 0, 16 },
		{ "header CRC-8 mismatch", fxHdrBadCrc8, sizeof(fxHdrBadCrc8), EGenericError_InvalidParameter, 0, 17 },
		{ "seven octets in fixed blocksize", fxHdr7OctFixed, sizeof(fxHdr7OctFixed), EGenericError_InvalidParameter, 0, 18 },
		{ "two-octet overlong", fxNumOver2, sizeof(fxNumOver2), EGenericError_InvalidParameter, 0, 10 },
		{ "three-octet overlong", fxNumOver3, sizeof(fxNumOver3), EGenericError_InvalidParameter, 0, 10 },
		{ "four-octet overlong", fxNumOver4, sizeof(fxNumOver4), EGenericError_InvalidParameter, 0, 10 },
		{ "five-octet overlong", fxNumOver5, sizeof(fxNumOver5), EGenericError_InvalidParameter, 0, 10 },
		{ "six-octet overlong", fxNumOver6, sizeof(fxNumOver6), EGenericError_InvalidParameter, 0, 10 },
		{ "seven-octet overlong", fxNumOver7, sizeof(fxNumOver7), EGenericError_InvalidParameter, 0, 10 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		Flac_testRejectRowRun(t, EFlac_testRejectKind_Header, &rows[i]);

	{
		FlacFrameInfo info{};
		const Buffer buf = Buffer_createRefConst(fxHdr441, sizeof(fxHdr441));
		Error err = Error_none();
		Bool refused = !Flac_parseFrameHeader(NULL, &info, &err);

		Test_assert(t, "null bytes refused",
			refused && err.genericError == EGenericError_NullPointer && err.paramId == 0 && !err.errorSubId
		);

		err = Error_none();
		const Buffer noStorage = Buffer_createVirtualRefConst(sizeof(fxHdr441));
		refused = !Flac_parseFrameHeader(&noStorage, &info, &err);
		Test_assert(t, "virtual bytes refused",
			refused && err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
		);

		err = Error_none();
		refused = !Flac_parseFrameHeader(&buf, NULL, &err);
		Test_assert(t, "null out refused",
			refused && err.genericError == EGenericError_NullPointer && err.paramId == 1 && !err.errorSubId
		);
	}
}

extern "C" void Test_FlacCrc(Test *t) {

	Test_setModule(t, "flacCrc");

	//The standard CRC check input, nine bytes.
	static const U8 check[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };

	Test_assert(t, "CRC-8 check value", Flac_crc8(check, sizeof(check)) == 0xF4);

	FlacCrc16State state;
	Flac_crc16StateInit(&state);
	Flac_crc16StateUpdate(&state, check, sizeof(check));
	Test_assert(t, "CRC-16 check value", state.crc == 0xFEE8);

	Flac_crc16StateInit(&state);
	Flac_crc16StateUpdate(&state, check, 4);
	Flac_crc16StateUpdate(&state, check + 4, 5);
	Test_assert(t, "CRC-16 incremental halves", state.crc == 0xFEE8);
}

extern "C" void Test_FlacBoundary(Test *t) {

	Test_setModule(t, "flacBoundary");

	const Buffer twoBuf = Buffer_createRefConst(fxTwoFrames, sizeof(fxTwoFrames));
	const Buffer hdr8Buf = Buffer_createRefConst(fxHdr8Tail, sizeof(fxHdr8Tail));

	FlacFrameInfo infoHdr8{};
	const Bool parsed8 = Flac_parseFrameHeader(&hdr8Buf, &infoHdr8, NULL);

	Test_assert(t, "parse 8-byte header fixture", parsed8 && infoHdr8.headerBytes == 8);

	U64 len = 0;
	Error err = Error_none();
	Bool found = Flac_findFrameLength(&twoBuf, &fxInfoHdrSix, &len, &err);

	Test_assert(t, "second frame boundary", found && len == 10);
	err = Error_none();
	found = Flac_findFrameLength(&hdr8Buf, &infoHdr8, &len, &err);
	Test_assert(t, "8-byte header skips the planted sync", found && len == 17);

	const Buffer inner = Buffer_createRefConst(fxFalseSync, sizeof(fxFalseSync));
	found = Flac_findFrameLength(&inner, &fxInfoHdrSix, &len, NULL);
	Test_assert(t, "inner header without frame CRC skipped", found && len == sizeof(fxFalseSync));

	static const Flac_testRejectRow rejectRows[] = {
		{ "missing first header", fxNoHeader, sizeof(fxNoHeader), EGenericError_InvalidParameter, 0, 2, &fxInfoHdrSix },
		{ "wrong header length", fxTwoFrames, sizeof(fxTwoFrames), EGenericError_InvalidParameter, 1, 1, &fxInfoHdrEight },
		{ "short frame refused", fxTwoFrames, 7, EGenericError_InvalidParameter, 0, 1, &fxInfoHdrSix },
		{ "no boundary refused", fxNoBoundary, sizeof(fxNoBoundary), EGenericError_InvalidParameter, 0, 0, &fxInfoHdrSix },
		{ "headerBytes below a header refused", fxTwoFrames, 16, EGenericError_InvalidParameter, 1, 0, &fxInfoHdrOne },
		{ "headerBytes above 16 refused", fxTwoFrames, 16, EGenericError_InvalidParameter, 1, 0, &fxInfoHdrSeventeen },
		{ "CRC-16 inside header", fxCrcTrap, sizeof(fxCrcTrap), EGenericError_InvalidParameter, 0, 0, &fxInfoHdrSix },
		{ "broken second sync", fxTwoSyncBroken, sizeof(fxTwoSyncBroken), EGenericError_InvalidParameter, 0, 0, &fxInfoHdrSix }
	};

	for(U64 i = 0; i < sizeof(rejectRows) / sizeof(rejectRows[0]); ++i)
		Flac_testRejectRowRun(t, EFlac_testRejectKind_Boundary, &rejectRows[i]);

	err = Error_none();
	Bool refused = !Flac_findFrameLength(NULL, &fxInfoHdrSix, &len, &err);
	Test_assert(t, "null data refused",
		refused && err.genericError == EGenericError_NullPointer && err.paramId == 0 && !err.errorSubId
	);

	err = Error_none();
	const Buffer noStorage = Buffer_createVirtualRefConst(sizeof(fxTwoFrames));
	refused = !Flac_findFrameLength(&noStorage, &fxInfoHdrSix, &len, &err);
	Test_assert(t, "virtual data refused",
		refused && err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
	);

	err = Error_none();
	refused = !Flac_findFrameLength(&twoBuf, NULL, &len, &err);
	Test_assert(t, "null info refused",
		refused && err.genericError == EGenericError_NullPointer && err.paramId == 1 && !err.errorSubId
	);

	err = Error_none();
	refused = !Flac_findFrameLength(&twoBuf, &fxInfoHdrSix, NULL, &err);
	Test_assert(t, "null lengthOut refused",
		refused && err.genericError == EGenericError_NullPointer && err.paramId == 2 && !err.errorSubId
	);
}
