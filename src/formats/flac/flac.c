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

//formats/flac/flac.c
//Parses FLAC STREAMINFO and frame headers and finds frame boundaries; no sample decoding

#include "flac_internal.h"
#include "types/base/error.h"
#include "types/base/endianness.h"

Bool Flac_parseStreamInfo(const Buffer *bytes, FlacStreamInfo *out, Error *e_rr) {

	Bool s_uccess = true;

	if(!bytes || (!bytes->ptr && Buffer_length(*bytes)))
		retError(clean, Error_nullPointer(0, "Flac_parseStreamInfo()::bytes must have storage"));

	if(!out)
		retError(clean, Error_nullPointer(1, "Flac_parseStreamInfo()::out is required"));

	const U64 length = Buffer_length(*bytes);

	if(length != Flac_streamInfoBytes)
		retError(clean, Error_invalidParameter(0, 0, "Flac_parseStreamInfo()::bytes must be 34 bytes"));

	FlacStreamInfo si = { 0 };

	si.minBlockSize = U16_swapEndianness(Buffer_readU16(*bytes, 0, NULL, NULL));
	si.maxBlockSize = U16_swapEndianness(Buffer_readU16(*bytes, 2, NULL, NULL));
	si.minFrameSize = U32_swapEndianness(Buffer_readU32(*bytes, 4, NULL, NULL)) >> 8;
	si.maxFrameSize = U32_swapEndianness(Buffer_readU32(*bytes, 7, NULL, NULL)) >> 8;

	const U64 audio = U64_swapEndianness(Buffer_readU64(*bytes, 10, NULL, NULL));

	si.sampleRate = (U32) (audio >> 44);
	si.channels = (U32) ((audio >> 41) & 7) + 1;
	si.bitsPerSample = (U32) ((audio >> 36) & 31) + 1;
	si.totalSamples = audio & 0xFFFFFFFFFULL;

	if(si.minBlockSize < Flac_minBlockSize || si.minBlockSize > si.maxBlockSize)
		retError(clean, Error_invalidParameter(
			0, 1, "Flac_parseStreamInfo()::bytes block sizes must be 16 <= min <= max"
		));

	if(si.sampleRate == 0)
		retError(clean, Error_invalidParameter(0, 2, "Flac_parseStreamInfo()::bytes sample rate must be 1 Hz and up"));

	if(si.minFrameSize != 0 && si.maxFrameSize != 0 && si.minFrameSize > si.maxFrameSize)
		retError(clean, Error_invalidParameter(
			0, 3, "Flac_parseStreamInfo()::bytes min frame size must not exceed max"
		));

	if(si.bitsPerSample < 4 || si.bitsPerSample > 32)
		retError(clean, Error_invalidParameter(0, 4, "Flac_parseStreamInfo()::bytes bit depth must be 4-32 bits"));

	*out = si;

clean:
	return s_uccess;
}

//Coded number start byte forms (RFC 9639 table 18): mask and pattern pick the form,
// extra counts the continuation octets.
typedef struct FlacCodedNumberForm { U8 mask, pattern, payloadMask, extra; } FlacCodedNumberForm;

static const FlacCodedNumberForm Flac_codedNumberForms[] = {
	{ 0x80, 0x00, 0x7F, 0 },
	{ 0xE0, 0xC0, 0x1F, 1 },
	{ 0xF0, 0xE0, 0x0F, 2 },
	{ 0xF8, 0xF0, 0x07, 3 },
	{ 0xFC, 0xF8, 0x03, 4 },
	{ 0xFE, 0xFC, 0x01, 5 },
	{ 0xFF, 0xFE, 0x00, 6 }
};

//UTF-8-style coded number; refuses with *subId 7 (no form), 8 (truncated), 9 (bad continuation) or 10 (overlong).
static Bool Flac_decodeCodedNumber(const U8 *bytes, U64 length, U64 *pos, U64 *out, U32 *subId) {

	const U8 b0 = bytes[*pos];
	const U32 formCount = sizeof(Flac_codedNumberForms) / sizeof(Flac_codedNumberForms[0]);
	U32 form = 0;

	while(form < formCount && (b0 & Flac_codedNumberForms[form].mask) != Flac_codedNumberForms[form].pattern)
		++form;

	if(form == formCount) {
		*subId = 7;
		return false;
	}

	const U32 extra = Flac_codedNumberForms[form].extra;
	U64 value = b0 & Flac_codedNumberForms[form].payloadMask;

	if(length - *pos < 1 + extra) {
		*subId = 8;
		return false;
	}

	for(U32 i = 0; i < extra; ++i) {

		const U8 cont = bytes[*pos + 1 + i];

		if((cont & 0xC0) != 0x80) {
			*subId = 9;
			return false;
		}

		value = (value << 6) | (cont & 0x3F);
	}

	//Smallest value that still needs 1 + extra octets, indexed by extra; anything below it is overlong.
	static const U64 minForOctets[] = { 0x00, 0x80, 0x800, 0x10000, 0x200000, 0x4000000, 0x80000000 };

	if(extra > 0 && value < minForOctets[extra]) {
		*subId = 10;
		return false;
	}

	*pos += 1 + extra;
	*out = value;
	return true;
}

static const U8 Flac_depths[8] = { 0, 8, 12, 0, 16, 20, 24, 32 };
static const U32 Flac_rates[12] = { 0, 88200, 176400, 192000, 8000, 16000, 22050, 24000, 32000, 44100, 48000, 96000 };

Bool Flac_parseFrameHeader(const Buffer *bytes, FlacFrameInfo *info, Error *e_rr) {

	Bool s_uccess = true;

	if(!bytes || (!bytes->ptr && Buffer_length(*bytes)))
		retError(clean, Error_nullPointer(0, "Flac_parseFrameHeader()::bytes must have storage"));

	if(!info)
		retError(clean, Error_nullPointer(1, "Flac_parseFrameHeader()::info is required"));

	const U64 length = Buffer_length(*bytes);

	if(length < 6)
		retError(clean, Error_invalidParameter(
			0, 0, "Flac_parseFrameHeader()::bytes must hold at least 6 bytes, a frame header"
		));

	const U8 *hdr = bytes->ptr;

	if(hdr[0] != 0xFF || (hdr[1] & 0xFE) != 0xF8)
		retError(clean, Error_invalidParameter(
			0, 1, "Flac_parseFrameHeader()::bytes must start with a frame sync (FF F8 or FF F9)"
		));

	const U32 bsCode = hdr[2] >> 4;
	const U32 rateCode = hdr[2] & 0x0F;
	const U32 chanBits = hdr[3] >> 4;
	const U32 depthCode = (hdr[3] >> 1) & 7;

	if(hdr[3] & 1)
		retError(clean, Error_invalidParameter(0, 2, "Flac_parseFrameHeader()::bytes reserved bit must be 0"));

	if(depthCode == 3)
		retError(clean, Error_invalidParameter(
			0, 3, "Flac_parseFrameHeader()::bytes sample size code 011 is reserved"
		));

	if(rateCode == 15)
		retError(clean, Error_invalidParameter(0, 4, "Flac_parseFrameHeader()::bytes rate code 1111 is forbidden"));

	if(chanBits >= 11)
		retError(clean, Error_invalidParameter(0, 5, "Flac_parseFrameHeader()::bytes channel bits must be 0-10"));

	if(bsCode == 0)
		retError(clean, Error_invalidParameter(
			0, 6, "Flac_parseFrameHeader()::bytes block size code 0000 is reserved"
		));

	const U8 numberStart = hdr[4];
	U64 pos = 4;
	U64 number = 0;
	U32 numberSubId = 0;

	if(!Flac_decodeCodedNumber(hdr, length, &pos, &number, &numberSubId))
		retError(clean, Error_invalidParameter(
			0, numberSubId, "Flac_parseFrameHeader()::bytes coded number must be a valid, non-overlong number"
		));

	U32 blocksize = 0;

	if(bsCode == 6) {

		if(length - pos < 1)
			retError(clean, Error_invalidParameter(
				0, 11, "Flac_parseFrameHeader()::bytes must hold the 8-bit block size after the number"
			));

		blocksize = (U32) hdr[pos] + 1;
		pos += 1;
	}

	else if(bsCode == 7) {

		if(length - pos < 2)
			retError(clean, Error_invalidParameter(
				0, 12, "Flac_parseFrameHeader()::bytes must hold the 16-bit block size after the number"
			));

		blocksize = (U32) U16_swapEndianness(Buffer_readU16(*bytes, pos, NULL, NULL)) + 1;
		pos += 2;

		if(blocksize > Flac_maxBlockSize)
			retError(clean, Error_invalidParameter(
				0, 13, "Flac_parseFrameHeader()::bytes block size must be 1-65535 samples"
			));
	}

	else if(bsCode <= 5)
		blocksize = bsCode == 1 ? 192 : 144u << bsCode;

	else blocksize = 1u << bsCode;

	U32 sampleRate = rateCode <= 11 ? Flac_rates[rateCode] : 0;

	switch(rateCode) {
		case 12:
			if(length - pos < 1)
				retError(clean, Error_invalidParameter(
					0, 14, "Flac_parseFrameHeader()::bytes must hold the 8-bit rate after the block size"
				));

			sampleRate = (U32) hdr[pos] * 1000;
			pos += 1;
			break;
		case 13:
		case 14:
			if(length - pos < 2)
				retError(clean, Error_invalidParameter(
					0, 15, "Flac_parseFrameHeader()::bytes must hold the 16-bit rate after the block size"
				));

			sampleRate = U16_swapEndianness(Buffer_readU16(*bytes, pos, NULL, NULL));
			if(rateCode == 14)
				sampleRate *= 10;
			pos += 2;
			break;
		default:
			break;
	}

	if(rateCode >= 12 && rateCode <= 14 && sampleRate == 0)
		retError(clean, Error_invalidParameter(
			0, 19, "Flac_parseFrameHeader()::bytes coded sample rate must not be 0"
		));

	if(length - pos < 1)
		retError(clean, Error_invalidParameter(
			0, 16, "Flac_parseFrameHeader()::bytes must hold the header CRC-8 byte"
		));

	const U8 crc = Flac_crc8(hdr, pos);

	if(crc != hdr[pos])
		retError(clean, Error_invalidParameter(
			0, 17, "Flac_parseFrameHeader()::bytes header CRC-8 must match the header"
		));

	//Only the variable-blocksize strategy may reach a seven-octet number.
	if(!(hdr[1] & 1) && numberStart == 0xFE)
		retError(clean, Error_invalidParameter(
			0, 18, "Flac_parseFrameHeader()::bytes seven-octet number needs the variable blocksize strategy"
		));

	pos += 1;

	*info = (FlacFrameInfo) {
		.blocksize = blocksize,
		.sampleRate = sampleRate,
		.channels = chanBits >= 8 ? 2 : chanBits + 1,
		.bitsPerSample = Flac_depths[depthCode],
		.variableBlocksize = (hdr[1] & 1) != 0,
		.number = number,
		.headerBytes = (U32) pos
	};

clean:
	return s_uccess;
}

Bool Flac_findFrameLength(const Buffer *data, const FlacFrameInfo *info, U64 *lengthOut, Error *e_rr) {

	Bool s_uccess = true;

	if(!data || (!data->ptr && Buffer_length(*data)))
		retError(clean, Error_nullPointer(0, "Flac_findFrameLength()::data must have storage"));

	if(!info)
		retError(clean, Error_nullPointer(1, "Flac_findFrameLength()::info is required"));

	if(!lengthOut)
		retError(clean, Error_nullPointer(2, "Flac_findFrameLength()::lengthOut is required"));

	if(info->headerBytes < 6 || info->headerBytes > 16)
		retError(clean, Error_invalidParameter(
			1, 0, "Flac_findFrameLength()::info->headerBytes must be 6-16, a frame header's size"
		));

	const U64 available = Buffer_length(*data);
	const U8 *bytes = data->ptr;

	if(available < (U64) info->headerBytes + 2)
		retError(clean, Error_invalidParameter(
			0, 1, "Flac_findFrameLength()::data must hold headerBytes + 2 bytes, the header and its CRC-16"
		));

	FlacFrameInfo first = { 0 };

	if(!Flac_parseFrameHeader(data, &first, NULL))
		retError(clean, Error_invalidParameter(0, 2, "Flac_findFrameLength()::data must start with a valid header"));

	if(first.headerBytes != info->headerBytes)
		retError(clean, Error_invalidParameter(1, 1, "Flac_findFrameLength()::info header length mismatch"));

	FlacCrc16State run;
	Flac_crc16StateInit(&run);

	U64 runPos = 0;
	U64 p = (U64) info->headerBytes + 2;

	while(p < available) {

		while(p < available && bytes[p] != 0xFF)
			++p;

		const U64 ff = p;

		if(available - ff < 6)
			break;

		//Fold the bytes ahead of the candidate's CRC-16 into the running state.
		Flac_crc16StateUpdate(&run, bytes + runPos, ff - 2 - runPos);
		runPos = ff - 2;

		const Buffer cand = Buffer_createRefConst(bytes + ff, available - ff);
		FlacFrameInfo probe = { 0 };

		if (
			run.crc == U16_swapEndianness(Buffer_readU16(*data, ff - 2, NULL, NULL)) &&
			Flac_parseFrameHeader(&cand, &probe, NULL)
		) {
			*lengthOut = ff;
			goto clean;
		}

		p = ff + 1;
	}

	Flac_crc16StateUpdate(&run, bytes + runPos, available - 2 - runPos);

	if(run.crc == U16_swapEndianness(Buffer_readU16(*data, available - 2, NULL, NULL))) {
		*lengthOut = available;
		goto clean;
	}

	retError(clean, Error_invalidParameter(
		0, 0, "Flac_findFrameLength()::data has no frame boundary (no next header or end-of-data CRC-16 match)"
	));

clean:
	return s_uccess;
}
