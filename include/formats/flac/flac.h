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

//formats/flac/flac.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;

//Free Lossless Audio Codec, framing per RFC 9639: the STREAMINFO payload, the frame header and the boundary search.

static const U32 Flac_minBlockSize = 16;     //Interchannel samples per frame, the floor
static const U32 Flac_maxBlockSize = 65535;  //Interchannel samples per frame
static const U32 Flac_streamInfoBytes = 34;  //STREAMINFO metadata block payload, MD5 included

typedef struct FlacStreamInfo {
	U32 minBlockSize;              //Samples, excluding the last block; >= 16
	U32 maxBlockSize;              //Samples; >= minBlockSize
	U32 minFrameSize;              //Bytes, 0 when unknown
	U32 maxFrameSize;              //Bytes, 0 when unknown
	U32 sampleRate;                //Hz; 1 and up
	U32 channels;                  //1-8
	U32 bitsPerSample;             //4-32
	U64 totalSamples;              //Interchannel samples; 0 when unknown
} FlacStreamInfo;

//Parses the 34-byte STREAMINFO payload, refusing values outside the format's ranges.
Bool Flac_parseStreamInfo(const Buffer *bytes, FlacStreamInfo *out, Error *e_rr);

typedef struct FlacFrameInfo {
	U32 blocksize;                 //Interchannel samples coded by this frame
	U32 sampleRate;                //Hz; 0 when the frame refers to streaminfo (rate code 0000)
	U32 channels;                  //1-8, from the channel bits (side combos report 2)
	U32 bitsPerSample;             //4-32; 0 when the frame refers to streaminfo (depth code 000)
	Bool variableBlocksize;        //Blocking strategy bit: the coded number is a sample number
	U64 number;                    //Frame number, or first-sample number when variableBlocksize
	U32 headerBytes;               //Frame header length including the CRC-8 byte; at least 6
} FlacFrameInfo;

//Validates the frame header at bytes including its CRC-8 and fills info, refusing malformed fields.
Bool Flac_parseFrameHeader(const Buffer *bytes, FlacFrameInfo *info, Error *e_rr);

//Finds where the frame at data's start ends: the next valid header with its CRC-16 before it, or the end of data.
Bool Flac_findFrameLength(const Buffer *data, const FlacFrameInfo *info, U64 *lengthOut, Error *e_rr);

#ifdef __cplusplus
	}
#endif
