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

//formats/png/png.h

#pragma once

#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;
typedef struct Allocator Allocator;
typedef struct Buffer Buffer;

//Scalar PNG decoder (RFC 2083 / ISO/IEC 15948): depths 1-16, gray/truecolor/indexed/gray-alpha/rgba,
// all filters, Adam7, tRNS. Output is row-packed pixels in the ETextureFormatId named below.

typedef struct PngInfo {

	U32 width, height;
	U8 bitDepth;            //1, 2, 4, 8, 16
	U8 colorType;           //0 gray, 2 truecolor, 3 indexed, 4 gray+alpha, 6 rgba
	U8 interlace;           //0 none, 1 Adam7
	U8 textureFormatId;     //ETextureFormatId of the decoded output

	F32 gamma;              //gAMA value (1.0 == 100000), 0.0 when absent
	I32 xPixPerM, yPixPerM; //pHYs, 0 when absent or unitless

} PngInfo;

//Signature + IHDR, plus gAMA/pHYs/tRNS when seen before the first IDAT: for loaders that need
// dimensions and format before committing to a decode.
Bool Png_readInfo(const U8 *data, U64 length, PngInfo *infoOut, Error *e_rr);

//Full decode. pixelsOut receives width*height pixels in infoOut->textureFormatId. It must be empty
// or null on entry (a live buffer would be silently leaked); on success it owns the allocation, on
// failure it is untouched. infoOut may be NULL.
Bool Png_decode(
	const U8 *data,
	U64 length,
	const Allocator *alloc,
	PngInfo *infoOut,
	Buffer *pixelsOut,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
