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

//formats/png/png_internal.h

#pragma once

#include "types/base/error.h"
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

//One Adam7 pass; the non-interlaced image is a single pass with step 1 over the whole frame.
typedef struct PngPass {
	U32 xStart, yStart, xStep, yStep;
	U32 width, height;    //Pass dimensions (already ceil-ed)
} PngPass;

//Decoded chunk state carried from the walk into the pixel stage.
typedef struct PngParsed {

	U32 width, height;
	U8 bitDepth, colorType, interlace;
	U32 channels;         //Sample channels per pixel of the PNG itself (1/2/3/4)
	U32 bytesOut;         //Output bytes per pixel (1/2/4/8)

	Bool havePlte;
	U8 plte[768];         //Up to 256 RGB triples, zero past plteCount
	U32 plteCount;        //Entries, not bytes

	Bool haveTrns;
	U8 trns[256];         //type 3: alpha per entry; types 0/2: big-endian sample bytes (2 or 6)
	U32 trnsLen;

	F32 gamma;
	I32 xPixPerM, yPixPerM;

	U64 idatTotal;        //Sum of IDAT payload lengths

} PngParsed;

//Everything a row converter needs beyond the row itself, built once per image by Png_pickRowConv.
typedef struct PngRowCtx {
	const U8 *plte;       //Palette triples (NULL for non-indexed images; zero past plteCount)
	U8 alphaTab[256];     //Indexed alpha per palette entry: tRNS where present, else 255
	U32 trnsVal[3];       //Gray/truecolor tRNS compare values, 0xFFFFFFFF when there is no tRNS
	U32 plteCount;        //Palette entries; the converter refuses an index at or past this
} PngRowCtx;

//One unfiltered scanline into the output image: `row` holds passWidth pixels and pixel px lands at
// out + (xStart + px * xStep) * bytesPerPixel of the format. False on a palette index at or past plteCount.
typedef Bool (*Png_rowConv)(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep);

//png.c: the 8-byte PNG file signature check.
Bool png_signature(const U8 *data, U64 length);

//Table-driven CRC-32 continuing crc: start from 0xFFFFFFFF, xor the result with 0xFFFFFFFF.
U32 png_crc(U32 crc, const U8 *data, U64 length);

//png.c: output texture format id for a color type and bit depth.
U8 png_textureFormat(U8 colorType, U8 bitDepth, Bool withAlpha);

//png.c: walk the chunk stream; collects PLTE/tRNS/gAMA/pHYs and the IDAT total, copies the IDAT
// payloads into copyBuf when it is non-NULL, and stops at the first IDAT when infoOnly is set.
Bool png_walk(const U8 *data, U64 length, PngParsed *p, U8 *copyBuf, Bool infoOnly, Error *e_rr);

//png_pixel.c: Adam7 pass geometry (passCount = 1 for interlace 0).
void Png_passes(U32 width, U32 height, U8 interlace, PngPass *passes, U32 *passCount);

//png_pixel.c: unfilter one scanline in place; `prev` is the previous unfiltered scanline (NULL for the
// first), bpp = bytes per pixel (min 1). False with the reason in e_rr on a bad filter type.
Bool Png_unfilter(U8 *row, const U8 *prev, U64 rowLength, U32 bpp, U8 filter, Error *e_rr);

//png_convert.c: fill ctx from the parsed state and return the row converter for this image.
Png_rowConv Png_pickRowConv(const PngParsed *p, PngRowCtx *ctx);

#ifdef __cplusplus
	}
#endif
