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

//formats/jpeg/jpeg.h
//Scalar baseline JPEG reader (ITU-T T.81 / ISO/IEC 10918-1 baseline system: sequential DCT, 8-bit
// precision, 8x8 blocks): 1 or 3 components (gray and YCbCr), 1x/2x/4x/8x scaled decode, sampling
// factors 1-4, restart intervals, 4:4:4 / 4:2:2 / 4:2:0 and everything else the sampling factors
// express. Progressive and extended sequential streams are refused (progressive is its own step).
//Output is row-packed RGBA8 (RGB24 with alpha 255) or R8 for gray, top row first.

#pragma once

#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;
typedef struct Allocator Allocator;
typedef struct Buffer Buffer;

typedef struct JpegInfo {

	U32 width, height;        //Decoded output size: full size when scale == 1, else ceil(full/scale)
	U32 fullWidth, fullHeight;    //Size as stored in the frame header

	U8 componentCount;        //1 (gray) or 3 (YCbCr)
	U8 scale;                 //Scale denominator the size above reflects: 1, 2, 4 or 8
	U8 textureFormatId;       //ETextureFormatId of the decoded output (RGBA8 or R8)

	I32 xPixPerM, yPixPerM;    //JFIF density converted to pixels per metre, 0 when absent or unitless

} JpegInfo;

//SOI through the frame header (and the JFIF density when present): for loaders that need dimensions
// and format before committing to a decode.
Bool Jpeg_readInfo(const U8 *data, U64 length, JpegInfo *infoOut, Error *e_rr);

//Full decode at 1/scale (scale 1, 2, 4 or 8; the scaled paths run the reduced-size IDCTs, so a
// thumbnail costs about 1/scale^2 of a full decode). pixelsOut must be empty or null on entry (a
// live buffer would be silently leaked); on success it owns the allocation, on failure it is
// untouched. infoOut is only written on success.
Bool Jpeg_decode(const U8 *data, U64 length, const Allocator *alloc, U32 scale, JpegInfo *infoOut,
	Buffer *pixelsOut, Error *e_rr
);

#ifdef __cplusplus
	}
#endif
