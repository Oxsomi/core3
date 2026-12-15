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

//formats/png/png_convert.c
//One row converter per colour type x bit depth x tRNS combination, plus the picker.

#include "png_internal.h"
#include "types/base/buffer_base.h"
#include "types/base/endianness.h"

//Write a 16-bit sample little-endian (the output texture format is native, PNG stores big-endian).
static void png_put16(U8 *dst, U16 v) {
	dst[0] = (U8) (v & 0xFF);
	dst[1] = (U8) (v >> 8);
}

//Bit depth 1 gray -> R8, samples scaled so the maximum maps to 255 (0 -> 0, max -> 255).
static Bool png_convGray1(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	for(U32 px = 0; px < passWidth; ++px)
		out[xStart + px * xStep] = (U8) (((row[px >> 3] >> (7 - (px & 7))) & 1) * 255);

	return true;
}

static Bool png_convGray1Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 trns = ctx->trnsVal[0];

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 v = (U32) ((row[px >> 3] >> (7 - (px & 7))) & 1);
		U8 *o = out + (U64) (xStart + px * xStep) * 2;

		o[0] = (U8) (v * 255);
		o[1] = (U8) (v == trns ? 0 : 255);
	}

	return true;
}

static Bool png_convGray2(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	for(U32 px = 0; px < passWidth; ++px)
		out[xStart + px * xStep] = (U8) (((row[px >> 2] >> (6 - 2 * (px & 3))) & 3) * 85);

	return true;
}

static Bool png_convGray2Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 trns = ctx->trnsVal[0];

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 v = (U32) ((row[px >> 2] >> (6 - 2 * (px & 3))) & 3);
		U8 *o = out + (U64) (xStart + px * xStep) * 2;

		o[0] = (U8) (v * 85);
		o[1] = (U8) (v == trns ? 0 : 255);
	}

	return true;
}

static Bool png_convGray4(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	for(U32 px = 0; px < passWidth; ++px)
		out[xStart + px * xStep] = (U8) (((row[px >> 1] >> (4 - 4 * (px & 1))) & 15) * 17);

	return true;
}

static Bool png_convGray4Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 trns = ctx->trnsVal[0];

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 v = (U32) ((row[px >> 1] >> (4 - 4 * (px & 1))) & 15);
		U8 *o = out + (U64) (xStart + px * xStep) * 2;

		o[0] = (U8) (v * 17);
		o[1] = (U8) (v == trns ? 0 : 255);
	}

	return true;
}

//Bit depth 8 gray -> R8: the samples pass straight through, a plain copy when not interlaced.
static Bool png_convGray8(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	if(xStep == 1) {
		Buffer_memcpy(Buffer_createRef(out + xStart, passWidth), Buffer_createRefConst(row, passWidth));
	}

	else {
		for(U32 px = 0; px < passWidth; ++px)
			out[xStart + px * xStep] = row[px];
	}

	return true;
}

//Bit depth 8 gray with tRNS -> RG8: gray passes through, alpha is 0 on a tRNS match else 255.
static Bool png_convGray8Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 trns = ctx->trnsVal[0];

	for(U32 px = 0; px < passWidth; ++px) {

		const U8 v = row[px];
		U8 *o = out + (U64) (xStart + px * xStep) * 2;

		o[0] = v;
		o[1] = (U8) (v == trns ? 0 : 255);
	}

	return true;
}

//Bit depth 16 gray -> R16: big-endian samples become native little-endian 16-bit.
static Bool png_convGray16(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	const Buffer rowBuf = Buffer_createRefConst(row, (U64) passWidth * 2);

	for(U32 px = 0; px < passWidth; ++px) {
		const U16 v = U16_swapEndianness(Buffer_readU16(rowBuf, 2 * px, NULL, NULL));
		U8 *o = out + (U64) (xStart + px * xStep) * 2;
		png_put16(o, v);
	}

	return true;
}

//Bit depth 16 gray with tRNS -> RG16: sample becomes native 16-bit, alpha is 0 on a tRNS match.
static Bool png_convGray16Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 trns = ctx->trnsVal[0];

	const Buffer rowBuf = Buffer_createRefConst(row, (U64) passWidth * 2);

	for(U32 px = 0; px < passWidth; ++px) {

		const U16 v = U16_swapEndianness(Buffer_readU16(rowBuf, 2 * px, NULL, NULL));
		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		png_put16(o, v);
		png_put16(o + 2, (U16) (v == trns ? 0 : 0xFFFF));
	}

	return true;
}

//Bit depth 8 truecolor -> RGBA8: fixed-stride expand, opaque alpha unless tRNS matches all three.
static Bool png_convRgb8(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	for(U32 px = 0; px < passWidth; ++px) {

		const U8 *s = row + (U64) 3 * px;
		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		o[0] = s[0];
		o[1] = s[1];
		o[2] = s[2];
		o[3] = 255;
	}

	return true;
}

//Bit depth 8 truecolor with tRNS -> RGBA8: transparent only when all three samples match tRNS.
static Bool png_convRgb8Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 tr = ctx->trnsVal[0], tg = ctx->trnsVal[1], tb = ctx->trnsVal[2];

	for(U32 px = 0; px < passWidth; ++px) {

		const U8 *s = row + (U64) 3 * px;
		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		o[0] = s[0];
		o[1] = s[1];
		o[2] = s[2];
		o[3] = (U8) ((s[0] == tr && s[1] == tg && s[2] == tb) ? 0 : 255);
	}

	return true;
}

//Bit depth 16 truecolor -> RGBA16: samples become native 16-bit, opaque alpha unless tRNS matches.
static Bool png_convRgb16(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	const Buffer rowBuf = Buffer_createRefConst(row, (U64) passWidth * 6);

	for(U32 px = 0; px < passWidth; ++px) {

		const U16 r = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 6 * px, NULL, NULL));
		const U16 g = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 6 * px + 2, NULL, NULL));
		const U16 b = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 6 * px + 4, NULL, NULL));
		U8 *o = out + (U64) (xStart + px * xStep) * 8;

		png_put16(o, r);
		png_put16(o + 2, g);
		png_put16(o + 4, b);
		png_put16(o + 6, 0xFFFF);
	}

	return true;
}

//Bit depth 16 truecolor with tRNS -> RGBA16: transparent only when all three samples match tRNS.
static Bool png_convRgb16Trns(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	const U32 tr = ctx->trnsVal[0], tg = ctx->trnsVal[1], tb = ctx->trnsVal[2];

	const Buffer rowBuf = Buffer_createRefConst(row, (U64) passWidth * 6);

	for(U32 px = 0; px < passWidth; ++px) {

		const U16 r = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 6 * px, NULL, NULL));
		const U16 g = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 6 * px + 2, NULL, NULL));
		const U16 b = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 6 * px + 4, NULL, NULL));
		U8 *o = out + (U64) (xStart + px * xStep) * 8;

		png_put16(o, r);
		png_put16(o + 2, g);
		png_put16(o + 4, b);
		png_put16(o + 6, (U16) ((r == tr && g == tg && b == tb) ? 0 : 0xFFFF));
	}

	return true;
}

//Gray+alpha bit depth 8 -> RG8: samples pass straight through, a plain copy when not interlaced.
static Bool png_convGa8(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	if(xStep == 1) {
		const U64 n = (U64) passWidth * 2;
		Buffer_memcpy(Buffer_createRef(out + (U64) xStart * 2, n), Buffer_createRefConst(row, n));
	}

	else {

		for(U32 px = 0; px < passWidth; ++px) {

			const U8 *s = row + 2 * px;
			U8 *o = out + (U64) (xStart + px * xStep) * 2;

			o[0] = s[0];
			o[1] = s[1];
		}
	}

	return true;
}

//Gray+alpha bit depth 16 -> RG16: big-endian samples become native little-endian.
static Bool png_convGa16(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	const Buffer rowBuf = Buffer_createRefConst(row, (U64) passWidth * 4);

	for(U32 px = 0; px < passWidth; ++px) {

		const U16 g = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 4 * px, NULL, NULL));
		const U16 a = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 4 * px + 2, NULL, NULL));
		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		png_put16(o, g);
		png_put16(o + 2, a);
	}

	return true;
}

//RGBA bit depth 8 -> RGBA8: samples pass straight through, a plain copy when not interlaced.
static Bool png_convRgba8(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	if(xStep == 1) {
		const U64 n = (U64) passWidth * 4;
		Buffer_memcpy(Buffer_createRef(out + (U64) xStart * 4, n), Buffer_createRefConst(row, n));
	}

	else {

		for(U32 px = 0; px < passWidth; ++px) {

			const U8 *s = row + (U64) 4 * px;
			U8 *o = out + (U64) (xStart + px * xStep) * 4;

			o[0] = s[0];
			o[1] = s[1];
			o[2] = s[2];
			o[3] = s[3];
		}
	}

	return true;
}

//RGBA bit depth 16 -> RGBA16: big-endian samples become native little-endian.
static Bool png_convRgba16(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	(void) ctx;
	const Buffer rowBuf = Buffer_createRefConst(row, (U64) passWidth * 8);

	for(U32 px = 0; px < passWidth; ++px) {

		const U16 r = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 8 * px, NULL, NULL));
		const U16 g = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 8 * px + 2, NULL, NULL));
		const U16 b = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 8 * px + 4, NULL, NULL));
		const U16 a = U16_swapEndianness(Buffer_readU16(rowBuf, (U64) 8 * px + 6, NULL, NULL));
		U8 *o = out + (U64) (xStart + px * xStep) * 8;

		png_put16(o, r);
		png_put16(o + 2, g);
		png_put16(o + 4, b);
		png_put16(o + 6, a);
	}

	return true;
}

//Indexed bit depth 1 -> RGBA8: one bit per pixel is a palette index.
static Bool png_convPal1(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 i = (row[px >> 3] >> (7 - (px & 7))) & 1;

		if(i >= ctx->plteCount)
			return false;

		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		o[0] = ctx->plte[3 * i];
		o[1] = ctx->plte[3 * i + 1];
		o[2] = ctx->plte[3 * i + 2];
		o[3] = ctx->alphaTab[i];
	}

	return true;
}

static Bool png_convPal2(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 i = (row[px >> 2] >> (6 - 2 * (px & 3))) & 3;

		if(i >= ctx->plteCount)
			return false;

		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		o[0] = ctx->plte[3 * i];
		o[1] = ctx->plte[3 * i + 1];
		o[2] = ctx->plte[3 * i + 2];
		o[3] = ctx->alphaTab[i];
	}

	return true;
}

static Bool png_convPal4(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 i = (row[px >> 1] >> (4 - 4 * (px & 1))) & 15;

		if(i >= ctx->plteCount)
			return false;

		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		o[0] = ctx->plte[3 * i];
		o[1] = ctx->plte[3 * i + 1];
		o[2] = ctx->plte[3 * i + 2];
		o[3] = ctx->alphaTab[i];
	}

	return true;
}

//Indexed bit depth 8 -> RGBA8: each row byte is one palette index.
static Bool png_convPal8(const PngRowCtx *ctx, const U8 *row, U8 *out, U32 passWidth, U32 xStart, U32 xStep) {

	for(U32 px = 0; px < passWidth; ++px) {

		const U32 i = row[px];

		if(i >= ctx->plteCount)
			return false;

		U8 *o = out + (U64) (xStart + px * xStep) * 4;

		o[0] = ctx->plte[3 * i];
		o[1] = ctx->plte[3 * i + 1];
		o[2] = ctx->plte[3 * i + 2];
		o[3] = ctx->alphaTab[i];
	}

	return true;
}

//Fill the row context (palette pointer and count, indexed alpha table, tRNS compare values) and
// return the one row converter for this image, so no colour type branch runs inside a pixel loop.
Png_rowConv Png_pickRowConv(const PngParsed *p, PngRowCtx *ctx) {

	const U32 depth = p->bitDepth;

	for(U32 i = 0; i < 256; ++i)
		ctx->alphaTab[i] = (U8) ((p->haveTrns && i < p->trnsLen) ? p->trns[i] : 255);

	ctx->plte = (p->colorType == 3) ? p->plte : NULL;
	ctx->plteCount = p->plteCount;

	if(p->haveTrns && (p->colorType == 0 || p->colorType == 2)) {

		const Buffer trnsBuf = Buffer_createRefConst(p->trns, p->trnsLen);
		const U32 samples = (p->colorType == 2) ? 3 : 1;

		for(U32 c = 0; c < samples; ++c)
			ctx->trnsVal[c] = (depth == 16)
				? U16_swapEndianness(Buffer_readU16(trnsBuf, 2 * c, NULL, NULL))
				: p->trns[1 + 2 * c];
	}

	else ctx->trnsVal[0] = ctx->trnsVal[1] = ctx->trnsVal[2] = 0xFFFFFFFFu;

	switch(p->colorType) {

		case 0:    //gray
			if(depth == 16) return p->haveTrns ? png_convGray16Trns : png_convGray16;
			if(depth == 8) return p->haveTrns ? png_convGray8Trns : png_convGray8;
			if(depth == 4) return p->haveTrns ? png_convGray4Trns : png_convGray4;
			if(depth == 2) return p->haveTrns ? png_convGray2Trns : png_convGray2;
			return p->haveTrns ? png_convGray1Trns : png_convGray1;

		case 2:    //truecolor
			if(depth == 16) return p->haveTrns ? png_convRgb16Trns : png_convRgb16;
			return p->haveTrns ? png_convRgb8Trns : png_convRgb8;

		case 3:    //indexed
			if(depth == 8) return png_convPal8;
			if(depth == 4) return png_convPal4;
			if(depth == 2) return png_convPal2;
			return png_convPal1;

		case 4:    //gray+alpha
			return (depth == 16) ? png_convGa16 : png_convGa8;

		default:    //type 6 (rgba); png_parseIhdr rejects every other colour type
			return (depth == 16) ? png_convRgba16 : png_convRgba8;
	}
}
