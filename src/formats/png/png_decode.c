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

//formats/png/png_decode.c
//Decode half of the PNG reader: size guards, IDAT inflate and the per-pass pixel loop.

#include "png_internal.h"
#include "formats/png/png.h"
#include "formats/inflate/inflate.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/container/buffer.h"
#include <stddef.h>

//Output bytes per pixel for the chosen texture format of (colorType, bitDepth, tRNS).
static U32 png_outBytes(U8 colorType, U8 bitDepth, Bool withAlpha) {

	if(colorType == 3)
		return 4;    //RGBA8

	U32 ch = 4;

	if(colorType == 0)
		ch = withAlpha ? 2 : 1;
	else if(colorType == 4)
		ch = 2;

	return ch * (bitDepth == 16 ? 2 : 1);
}

//Total filtered payload size: one filter byte plus one scanline per row of every pass.
static U64 png_filteredSize(const PngParsed *p) {

	PngPass passes[7];
	U32 passCount = 0;

	Png_passes(p->width, p->height, p->interlace, passes, &passCount);

	U64 total = 0;

	for(U32 i = 0; i < passCount; ++i) {
		const U64 rowBytes = ((U64) passes[i].width * p->channels * p->bitDepth + 7) / 8;
		total += (U64) passes[i].height * (rowBytes + 1);
	}

	return total;
}

Bool Png_decode(
	const U8 *data,
	U64 length,
	const Allocator *alloc,
	PngInfo *infoOut,
	Buffer *pixelsOut,
	Error *e_rr
) {

	Bool s_uccess = true;

	//All locals that `clean:` touches are declared before the first retError (MSVC C4701).
	PngParsed p = {0};
	Buffer idatBuf = Buffer_createNull();
	Buffer filteredBuf = Buffer_createNull();
	Buffer pixels = Buffer_createNull();

	if(!data)
		retError(clean, Error_nullPointer(0, "Png_decode()::data is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(2, "Png_decode()::alloc is required"));

	if(!pixelsOut)
		retError(clean, Error_nullPointer(4, "Png_decode()::pixelsOut is required"));

	if(Buffer_length(*pixelsOut) != 0)
		retError(clean, Error_invalidParameter(4, 1, "Png_decode()::pixelsOut must be empty or null"));

	if(!png_signature(data, length))
		retError(clean, Error_invalidParameter(0, 2, "Png_decode()::bad signature"));

	gotoIfError3(clean, png_walk(data, length, &p, NULL, false, e_rr));

	const U64 bytesOut = png_outBytes(p.colorType, p.bitDepth, p.haveTrns);

	p.bytesOut = (U32) bytesOut;

	//The output buffer is w * h * bytesOut; refuse up front when that product would overflow or
	// reach past the addressable range, before any allocation happens.
	if((U64) p.width * p.height > (1ull << 47) / bytesOut)
		retError(clean, Error_invalidParameter(0, 3, "Png_decode()::image size out of range"));

	const U64 pixelTotal = (U64) p.width * p.height * bytesOut;

	if(pixelTotal >= (1ull << 47))
		retError(clean, Error_invalidParameter(0, 4, "Png_decode()::image size out of range"));

	//A DEFLATE stream expands at most 1032:1, so the filtered image can never exceed that multiple
	// of the IDAT bytes; refusing beyond it keeps a tiny file from requesting gigabytes up front.
	const U64 filteredSize = png_filteredSize(&p);

	if(filteredSize > (U64) p.idatTotal * 1032ull)
		retError(clean, Error_invalidParameter(0, 5, "Png_decode()::image too large for the IDAT data"));

	//32-bit targets cap the addressable range at (size_t)-1; refuse before allocating anything
	// the allocator could not hand back. Never trips on 64-bit, where size_t is 64 bits.
	if(p.idatTotal > (U64) (size_t) -1 || filteredSize > (U64) (size_t) -1 || pixelTotal > (U64) (size_t) -1)
		retError(clean, Error_invalidParameter(0, 46, "Png_decode()::size beyond the addressable range"));

	if(!alloc->alloc(alloc->ptr, (U64) p.idatTotal, &idatBuf, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	gotoIfError3(clean, png_walk(data, length, &p, idatBuf.ptrNonConst, false, e_rr));

	if(!alloc->alloc(alloc->ptr, filteredSize, &filteredBuf, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	U64 inflated = 0;
	U64 consumed = 0;

	if(!Inflate_zlibConsumed(idatBuf.ptr, p.idatTotal, filteredBuf.ptrNonConst, filteredSize, &inflated, &consumed, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	if(inflated != filteredSize)
		retError(clean, Error_invalidParameter(0, 49, "Png_decode()::IDAT stream size mismatch"));

	//Inflate_zlib already verified the Adler-32; the stream must also have used every IDAT byte,
	// so anything appended after the zlib stream is refused here instead of sliding past it.
	if(consumed != p.idatTotal)
		retError(clean, Error_invalidParameter(0, 48, "Png_decode()::IDAT trailing data"));

	if(!alloc->alloc(alloc->ptr, pixelTotal, &pixels, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	PngPass passes[7];
	U32 passCount = 0;

	Png_passes(p.width, p.height, p.interlace, passes, &passCount);

	const U32 bpp = (p.channels * p.bitDepth + 7) / 8;    //bytes per pixel, min 1 for sub-byte
	const U64 stride = (U64) p.width * bytesOut;
	U64 pos = 0;

	//The row converter is picked once for the whole image, so no colour type branch runs per pixel.
	PngRowCtx rowCtx = {0};
	const Png_rowConv conv = Png_pickRowConv(&p, &rowCtx);

	for(U32 pass = 0; pass < passCount; ++pass) {

		const U64 rowBytes = ((U64) passes[pass].width * p.channels * p.bitDepth + 7) / 8;
		const U8 *prev = NULL;

		for(U32 y = 0; y < passes[pass].height; ++y) {

			const U8 filter = filteredBuf.ptr[pos++];
			U8 *row = filteredBuf.ptrNonConst + pos;

			gotoIfError3(clean, Png_unfilter(row, prev, rowBytes, bpp, filter, e_rr));

			U8 *rowOut = pixels.ptrNonConst + (U64) (passes[pass].yStart + y * passes[pass].yStep) * stride;

			if(!conv(&rowCtx, row, rowOut, passes[pass].width, passes[pass].xStart, passes[pass].xStep))
				retError(clean, Error_invalidParameter(0, 50, "Png_decode()::palette index at or past plteCount"));

			prev = row;
			pos += rowBytes;
		}
	}

	if(infoOut) {

		infoOut->width = p.width;
		infoOut->height = p.height;
		infoOut->bitDepth = p.bitDepth;
		infoOut->colorType = p.colorType;
		infoOut->interlace = p.interlace;
		infoOut->textureFormatId = png_textureFormat(p.colorType, p.bitDepth, p.haveTrns);
		infoOut->gamma = p.gamma;
		infoOut->xPixPerM = p.xPixPerM;
		infoOut->yPixPerM = p.yPixPerM;
	}

	*pixelsOut = pixels;
	pixels = Buffer_createNull();

clean:

	if(alloc) {

		if(idatBuf.ptr)
			alloc->free(alloc->ptr, idatBuf);

		if(filteredBuf.ptr)
			alloc->free(alloc->ptr, filteredBuf);

		if(pixels.ptr)
			alloc->free(alloc->ptr, pixels);
	}

	return s_uccess;
}
