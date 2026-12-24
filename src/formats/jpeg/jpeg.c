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

//formats/jpeg/jpeg.c
//Marker walk (readInfo stops at SOF, decode walks through SOS and hands the entropy decoder its
// scan region), MCU loop with nearest upsampling and the libjpeg ycc_rgb_convert fixed-point math.

#include "jpeg_internal.h"
#include "formats/jpeg/jpeg.h"
#include "types/base/error.h"
#include "types/base/endianness.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/container/buffer.h"
#include "types/container/texture_format.h"

//T.81 Table 3.5, zigzag scan order: zigzag[i] is the row-major position of the i-th stored
// coefficient of a block.
const U8 jpeg_zigzag[64] = {
	0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
	12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
	35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
	58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63
};

static U16 jpeg_be16(const U8 *d) {
	return U16_swapEndianness(Buffer_readU16(Buffer_createRefConst(d, 2), 0, NULL, NULL));
}

//Dots per inch to pixels per metre, rounded (the JFIF spec's own conversion).
static I32 jpeg_dpiToPerM(U16 dpi) {
	return (I32) (((U64) dpi * 10000u + 127u) / 254u);
}

//APP0 payload when it is a JFIF tag: units 1 is dots per inch, 2 dots per cm.
static void jpeg_parseApp0(const U8 *body, U64 len, JpegFrame *frame) {

	if(len < 14 || body[0] != 'J' || body[1] != 'F' || body[2] != 'I' || body[3] != 'F' || body[4] != 0)
		return;

	const U8 units = body[7];
	const U16 xd = jpeg_be16(body + 8), yd = jpeg_be16(body + 10);

	if(units == 1) {
		frame->xPixPerM = jpeg_dpiToPerM(xd);
		frame->yPixPerM = jpeg_dpiToPerM(yd);
	}

	else if(units == 2) {
		frame->xPixPerM = (I32) xd * 100;
		frame->yPixPerM = (I32) yd * 100;
	}
}

//DQT: one or more 64-value tables, 8-bit precision, in zigzag order.
static Bool jpeg_parseDqt(const U8 *body, U64 len, JpegFrame *frame) {

	U64 pos = 0;

	while(pos < len) {

		const U8 pq = body[pos] >> 4, tq = body[pos] & 15;
		++pos;

		//8-bit precision only: baseline files carry 8-bit tables, and accepting 16-bit ones would
		// commit us to matching libjpeg's down-scaling rule bit for bit for no real-world gain.
		//T.81 B.2.2.1 defines table ids 0..3; anything higher is malformed, not an alias.
		if(pq != 0 || tq > 3 || len - pos < 64)
			return false;

		for(U32 i = 0; i < 64; ++i) {
			if(!body[pos + i])
				return false;
			frame->quant[tq][jpeg_zigzag[i]] = body[pos + i];    //Natural order for the IDCTs
		}

		frame->quantSet[tq] = true;
		pos += 64;
	}

	return true;
}

//DHT: one or more tables; 16 count bytes then the symbols, canonical order.
static Bool jpeg_parseDht(const U8 *body, U64 len, JpegFrame *frame) {

	U64 pos = 0;

	while(pos < len) {

		if(len - pos < 17)
			return false;

		const U8 classId = body[pos];
		const U8 tc = classId >> 4, th = classId & 15;

		//T.81 B.2.2.3 defines table ids 0..3; anything higher is malformed, not an alias.
		if(tc > 1 || th > 3)
			return false;

		const U64 tableStart = pos + 1;
		U64 valCount = 0;

		//body[tableStart .. tableStart+15] are the counts for code lengths 1..16
		for(U32 l = 1; l <= 16; ++l)
			valCount += body[tableStart + l - 1];

		if(valCount > JPEG_MAX_HUFFVAL || len - tableStart - 16 < valCount)
			return false;

		JpegHuff *h = &frame->huff[(tc << 2) | th];

		h->bits[0] = 0;
		Buffer_memcpy(Buffer_createRef(h->bits + 1, 16), Buffer_createRefConst(body + tableStart, 16));

		//The canonical code must leave the all-ones prefix free for scan padding.
		U64 kraft = 0;

		for(U32 l = 1; l <= 16; ++l)
			kraft += (U64) h->bits[l] << (16 - l);

		if(kraft >= 65536)
			return false;

		Buffer_memcpy(Buffer_createRef(h->vals, valCount), Buffer_createRefConst(body + tableStart + 16, valCount));

		h->valCount = (U16) valCount;
		h->used = true;
		frame->huffSet[(tc << 2) | th] = true;

		//Canonical tables (T.81 F.1): the k-th code of length L is the (k-1)-th plus one, the first
		// of length L+1 is (first of L + count of L) << 1.
		{
			U16 code = 0, val = 0;

			for(U32 l = 1; l <= 16; ++l) {

				h->mincode[l] = code << 1;
				h->firstval[l] = val;
				code = h->mincode[l] + h->bits[l];
				val += h->bits[l];
			}
		}

		//Two-level lookup, built once per table: short codes (length <= JPEG_FAST_BITS) stamp
		// length and symbol into every 9-bit prefix that starts with them. Longer codes share one
		// second[] sub-table per 9-bit prefix, indexed by the code's remaining bits; pass 1 measures
		// how deep the codes behind each prefix go, pass 2 gives each such prefix a sub-table that
		// wide and stamps every code into all the entries its fixed bits do not pin down, so a read
		// that runs past the scan tail still lands on the code.
		U8 prefixExtra[1 << JPEG_FAST_BITS];    //Deepest extra bits behind each 9-bit prefix

		for(U32 i = 0; i < (1u << JPEG_FAST_BITS); ++i) {
			h->fast[i] = 0x8000;
			prefixExtra[i] = 0;
		}

		for(U32 l = JPEG_FAST_BITS + 1; l <= 16; ++l) {

			const U32 extra = l - JPEG_FAST_BITS;

			for(U32 i = 0; i < h->bits[l]; ++i) {
				const U32 prefix = (h->mincode[l] + i) >> extra;

				if(extra > prefixExtra[prefix])
					prefixExtra[prefix] = (U8) extra;
			}
		}

		for(U32 l = 1; l <= JPEG_FAST_BITS; ++l) {

			for(U32 i = 0; i < h->bits[l]; ++i) {

				const U32 code = h->mincode[l] + i;
				const U16 entry = (U16) ((l << 9) | h->vals[h->firstval[l] + i]);
				const U32 base = code << (JPEG_FAST_BITS - l), span = 1u << (JPEG_FAST_BITS - l);

				for(U32 j = 0; j < span; ++j)
					h->fast[base + j] = entry;
			}
		}

		U32 subUsed = 0;

		for(U32 l = JPEG_FAST_BITS + 1; l <= 16; ++l) {

			const U32 extra = l - JPEG_FAST_BITS;
			const U32 lowMask = (1u << extra) - 1;

			for(U32 i = 0; i < h->bits[l]; ++i) {

				const U32 code = h->mincode[l] + i;
				const U32 prefix = code >> extra;

				if(h->fast[prefix] == 0x8000) {

					const U32 width = prefixExtra[prefix];
					const U32 size = 1u << width;

					if(subUsed + size > JPEG_SECOND_MAX)
						return false;    //Pool overflow, unreachable for a valid table (JPEG_SECOND_MAX covers any valid table)

					h->fast[prefix] = (U16) (0x8000 | (width << 10) | subUsed);

					for(U32 k = 0; k < size; ++k)
						h->second[subUsed + k] = 0x8000;

					subUsed += size;
				}

				const U32 width = (h->fast[prefix] >> 10) & 7;
				const U32 repeat = 1u << (width - extra);
				const U32 base = (h->fast[prefix] & 0x3FF) + ((code & lowMask) << (width - extra));

				for(U32 j = 0; j < repeat; ++j)
					h->second[base + j] = (U16) ((extra << 9) | h->vals[h->firstval[l] + i]);
			}
		}

		pos = tableStart + 16 + valCount;
	}

	return true;
}

//SOF0: baseline frame header.
static Bool jpeg_parseSof(const U8 *body, U64 len, JpegFrame *frame, Error *e_rr) {

	Bool s_uccess = true;

	if(len < 8)
		retError(clean, Error_invalidParameter(0, 1, "jpeg_parseSof()::short frame header"));

	frame->precision = body[0];
	frame->height = jpeg_be16(body + 1);
	frame->width = jpeg_be16(body + 3);
	frame->componentCount = body[5];

	if(!frame->width || !frame->height)
		retError(clean, Error_invalidParameter(0, 2, "jpeg_parseSof()::zero frame dimension"));

	if(frame->precision != 8)
		retError(clean, Error_invalidParameter(0, 3, "jpeg_parseSof()::precision must be 8-bit"));

	if(frame->componentCount != 1 && frame->componentCount != 3)
		retError(clean, Error_invalidParameter(0, 4, "jpeg_parseSof()::only 1 or 3 components are supported"));

	if(len < 6 + 3 * (U64) frame->componentCount)
		retError(clean, Error_invalidParameter(0, 5, "jpeg_parseSof()::short component list"));

	for(U8 c = 0; c < frame->componentCount; ++c) {

		frame->comps[c].id = body[6 + 3 * c];
		frame->comps[c].hSamp = body[7 + 3 * c] >> 4;
		frame->comps[c].vSamp = body[7 + 3 * c] & 15;
		frame->comps[c].quantSel = body[8 + 3 * c];

		//T.81 B.2.2.1: component ids are unique within a frame; a duplicate would make the scan
		// lookup ambiguous.
		for(U8 p = 0; p < c; ++p) {
			if(frame->comps[p].id == frame->comps[c].id)
				retError(clean, Error_invalidParameter(0, 9, "jpeg_parseSof()::duplicate component id"));
		}

		if (
			!frame->comps[c].hSamp || frame->comps[c].hSamp > 4 ||
			!frame->comps[c].vSamp || frame->comps[c].vSamp > 4
		) {
			retError(clean, Error_invalidParameter(0, 6, "jpeg_parseSof()::sampling factor out of range"));
		}

		if(frame->comps[c].quantSel >= JPEG_MAX_QUANT)
			retError(clean, Error_invalidParameter(0, 7, "jpeg_parseSof()::quant table id out of range"));

		//T.81 B.2.2.1: a single-component frame must use 1x1 sampling.
		if(frame->componentCount == 1 && (frame->comps[c].hSamp != 1 || frame->comps[c].vSamp != 1))
			retError(clean, Error_invalidParameter(0, 8, "jpeg_parseSof()::single component must be 1x1 sampled"));
	}

clean:

	return s_uccess;
}

//SOS: baseline requires one scan covering every frame component, full spectral range, no
// successive approximation. The order is free; the MCU loop follows the scanMap.
static Bool jpeg_parseSos(const U8 *body, U64 len, JpegFrame *frame, Error *e_rr) {

	Bool s_uccess = true;

	if(len < 1 || body[0] != frame->componentCount || len < (U64) (1 + 2 * body[0] + 3))
		retError(clean, Error_invalidParameter(0, 1, "jpeg_parseSos()::short or mismatched scan header"));

	for(U8 i = 0; i < body[0]; ++i) {

		U8 found = JPEG_MAX_COMPONENTS;

		for(U8 c = 0; c < frame->componentCount; ++c) {
			if(frame->comps[c].id == body[1 + 2 * i])
				found = c;
		}

		if(found == JPEG_MAX_COMPONENTS)
			retError(clean, Error_invalidParameter(0, 2, "jpeg_parseSos()::scan names an unknown component"));

		//A scan names every frame component exactly once; a repeat would leave the skipped
		// component's sample uninitialised in the pixel loop.
		for(U8 p = 0; p < i; ++p) {
			if(frame->scanMap[p] == found)
				retError(clean, Error_invalidParameter(0, 5, "jpeg_parseSos()::scan repeats a component"));
		}

		frame->scanMap[i] = found;
		frame->scanDc[i] = body[2 + 2 * i] >> 4;
		frame->scanAc[i] = body[2 + 2 * i] & 15;

		if(frame->scanDc[i] >= JPEG_MAX_HUFF / 2 || frame->scanAc[i] >= JPEG_MAX_HUFF / 2)
			retError(clean, Error_invalidParameter(0, 3, "jpeg_parseSos()::table selector out of range"));
	}

	//Baseline: interleaved full-frame scan, spectral selection 0..63, Ah = Al = 0.
	if(body[1 + 2 * body[0]] != 0 || body[2 + 2 * body[0]] != 63 || body[3 + 2 * body[0]] != 0)
		retError(clean, Error_invalidParameter(0, 4, "jpeg_parseSos()::not a baseline scan"));

clean:

	return s_uccess;
}

//Walk the marker stream. infoOnly stops after the frame header; the full walk also collects the
// tables, validates the scan header and reports where the entropy-coded segment starts.
static Bool jpeg_walk(
	const U8 *data,
	U64 length,
	JpegFrame *frame,
	Bool infoOnly,
	U64 *scanStartOut,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(length < 4 || data[0] != 0xFF || data[1] != JPEG_M_SOI)
		retError(clean, Error_invalidParameter(0, 1, "jpeg_walk()::bad JPEG signature"));

	U64 pos = 2;
	Bool sawSof = false;

	while(length - pos >= 2) {

		if(data[pos] != 0xFF) {
			//Fill bytes between markers are 0xFF; anything else is stream corruption.
			retError(clean, Error_invalidParameter(0, 2, "jpeg_walk()::marker expected"));
		}

		while(length - pos >= 2 && data[pos + 1] == 0xFF)
			++pos;    //Fill bytes (T.81 B.1.1.2)

		if(length - pos < 2)
			break;

		const U8 marker = data[pos + 1];
		pos += 2;

		if(marker == 0x01)
			continue;

		if (
			!marker || marker == JPEG_M_SOI || marker == JPEG_M_EOI ||
			(marker >= JPEG_M_RST0 && marker <= JPEG_M_RST7) || (marker >= 0xC5 && marker <= 0xCF)
		)
			retError(clean, Error_invalidParameter(0, 12, "jpeg_walk()::unexpected marker before scan"));

		if(length - pos < 2)
			retError(clean, Error_invalidParameter(0, 3, "jpeg_walk()::segment length out of bounds"));

		const U64 segLen = jpeg_be16(data + pos);

		if(segLen < 2 || segLen > length - pos)
			retError(clean, Error_invalidParameter(0, 4, "jpeg_walk()::segment length out of bounds"));

		const U8 *body = data + pos + 2;
		const U64 bodyLen = segLen - 2;

		if(marker == JPEG_M_APP0)
			jpeg_parseApp0(body, bodyLen, frame);

		else if(marker == JPEG_M_DQT) {
			if(!jpeg_parseDqt(body, bodyLen, frame))
				retError(clean, Error_invalidParameter(0, 5, "jpeg_walk()::malformed DQT"));
		}

		else if(marker == JPEG_M_DHT) {
			if(!jpeg_parseDht(body, bodyLen, frame))
				retError(clean, Error_invalidParameter(0, 6, "jpeg_walk()::malformed DHT"));
		}

		else if(marker == JPEG_M_SOF0) {

			if(sawSof)
				retError(clean, Error_invalidParameter(0, 7, "jpeg_walk()::duplicate frame header"));

			sawSof = true;

			gotoIfError3(clean, jpeg_parseSof(body, bodyLen, frame, e_rr));

			if(infoOnly)
				goto clean;
		}

		else if(marker == JPEG_M_SOF1 || marker == JPEG_M_SOF2 || marker == JPEG_M_SOF3) {
			retError(clean, Error_invalidParameter(0, 8, "jpeg_walk()::progressive and extended streams are not supported"));
		}

		else if(marker == JPEG_M_DRI) {
			if(bodyLen < 2)
				retError(clean, Error_invalidParameter(0, 9, "jpeg_walk()::malformed DRI"));
			frame->restartInterval = jpeg_be16(body);
		}

		else if(marker == JPEG_M_SOS) {

			if(!sawSof)
				retError(clean, Error_invalidParameter(0, 10, "jpeg_walk()::scan before frame header"));

			gotoIfError3(clean, jpeg_parseSos(body, bodyLen, frame, e_rr));

			*scanStartOut = pos + segLen;
			goto clean;
		}
		//APPn (except the JFIF one handled above), COM and the reserved markers are skipped.

		pos += segLen;
	}

	retError(clean, Error_invalidParameter(0, 11, "jpeg_walk()::no start of scan found"));

clean:

	return s_uccess;
}

static void jpeg_fillInfo(const JpegFrame *frame, U32 scale, JpegInfo *infoOut) {

	infoOut->fullWidth = frame->width;
	infoOut->fullHeight = frame->height;
	infoOut->scale = (U8) scale;
	infoOut->width = (frame->width + scale - 1) / scale;
	infoOut->height = (frame->height + scale - 1) / scale;
	infoOut->componentCount = frame->componentCount;
	infoOut->textureFormatId = frame->componentCount == 1 ?
		(U8) ETextureFormatId_R8 :
		(U8) ETextureFormatId_RGBA8;
	infoOut->xPixPerM = frame->xPixPerM;
	infoOut->yPixPerM = frame->yPixPerM;
}

Bool Jpeg_readInfo(const U8 *data, U64 length, JpegInfo *infoOut, Error *e_rr) {

	Bool s_uccess = true;

	if(!data || !infoOut)
		retError(clean, Error_nullPointer(!data ? 0 : 2, "Jpeg_readInfo()::data and infoOut are required"));

	JpegFrame frame = { 0 };
	U64 scanStart = 0;

	gotoIfError3(clean, jpeg_walk(data, length, &frame, true, &scanStart, e_rr));

	jpeg_fillInfo(&frame, 1, infoOut);

clean:

	return s_uccess;
}

//libjpeg ycc_rgb_convert fixed point: SCALEBITS 16, ONE_HALF 32768, the four FIX()
// constants below. Bit-identical to the reference conversion (and to the merged upsampler, which
// uses the same expressions).
static inline void jpeg_yccToRgb(U8 y, U8 cbIn, U8 crIn, U8 *rgbOut) {

	const I32 cb = (I32) cbIn - 128, cr = (I32) crIn - 128;

	I32 r = (I32) y + ((91881 * cr + 32768) >> 16);          //FIX(1.40200)
	I32 g = (I32) y - ((22554 * cb + 46802 * cr + 32768) >> 16);    //FIX(0.34414), FIX(0.71414)
	I32 b = (I32) y + ((116130 * cb + 32768) >> 16);         //FIX(1.77200)

	rgbOut[0] = (U8) (r < 0 ? 0 : (r > 255 ? 255 : r));
	rgbOut[1] = (U8) (g < 0 ? 0 : (g > 255 ? 255 : g));
	rgbOut[2] = (U8) (b < 0 ? 0 : (b > 255 ? 255 : b));
	rgbOut[3] = 255;
}

//Nearest upsampling, table driven. Jpeg_decode fills the per-image tables once (sy[c][y] and
// sx[c][x] map an MCU row and column to component c sample coordinates) and picks one of the row
// writers below, so the pixel loop only indexes: no division per pixel and no format branch per
// pixel. The writers keep the reference's sampling arithmetic, so the output is unchanged.
typedef struct JpegUpsample {
	U32 stride[JPEG_MAX_COMPONENTS];    //Component sample stride (samples per MCU per component)
	const U32 *sy[JPEG_MAX_COMPONENTS];    //MCU row -> component sample row
	const U32 *sx[JPEG_MAX_COMPONENTS];    //MCU column -> component sample column
} JpegUpsample;

typedef void (*Jpeg_rowWrite)(
	const U8 *src0,
	const U8 *src1,
	const U8 *src2,
	const JpegUpsample *up,
	U32 y,
	U8 *dst,
	U32 cols
);

static void jpeg_rowGray(
	const U8 *src0,
	const U8 *src1,
	const U8 *src2,
	const JpegUpsample *up,
	U32 y,
	U8 *dst,
	U32 cols
) {

	(void) src1;    //single-component images share the three-source row signature
	(void) src2;
	const U8 *row = src0 + up->sy[0][y] * up->stride[0];

	for(U32 x = 0; x < cols; ++x)
		dst[x] = row[up->sx[0][x]];
}

static void jpeg_rowRgb(
	const U8 *src0,
	const U8 *src1,
	const U8 *src2,
	const JpegUpsample *up,
	U32 y,
	U8 *dst,
	U32 cols
) {

	const U8 *r0 = src0 + up->sy[0][y] * up->stride[0];
	const U8 *r1 = src1 + up->sy[1][y] * up->stride[1];
	const U8 *r2 = src2 + up->sy[2][y] * up->stride[2];

	for(U32 x = 0; x < cols; ++x)
		jpeg_yccToRgb(r0[up->sx[0][x]], r1[up->sx[1][x]], r2[up->sx[2][x]], dst + 4 * x);
}

//Run the block's IDCT at the component's reduced size into dst (row stride dstStride).
static void jpeg_idctSized(const JpegBlock block, const U8 *quant, U8 *dst, U32 dstStride, U32 ssize) {

	if(ssize == 8)
		Jpeg_idctIslow(block, quant, dst, dstStride);
	else if(ssize == 4)
		Jpeg_idct4x4(block, quant, dst, dstStride);
	else if(ssize == 2)
		Jpeg_idct2x2(block, quant, dst, dstStride);

	else Jpeg_idct1x1(block, quant, dst);
}

Bool Jpeg_decode(
	const U8 *data,
	U64 length,
	const Allocator *alloc,
	U32 scale,
	JpegInfo *infoOut,
	Buffer *pixelsOut,
	Error *e_rr
) {

	Bool s_uccess = true;
	Buffer pixels = Buffer_createNull();

	if(!data)
		retError(clean, Error_nullPointer(0, "Jpeg_decode()::data is required"));

	if(!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(2, "Jpeg_decode()::allocation and release callbacks are required"));

	if(!infoOut || !pixelsOut)
		retError(clean, Error_nullPointer(!infoOut ? 4 : 5, "Jpeg_decode()::both outputs are required"));

	if(pixelsOut->ptr || Buffer_length(*pixelsOut))
		retError(clean, Error_invalidParameter(5, 1, "Jpeg_decode()::pixelsOut must be empty or null"));

	if(scale != 1 && scale != 2 && scale != 4 && scale != 8)
		retError(clean, Error_invalidParameter(3, 2, "Jpeg_decode()::scale must be 1, 2, 4 or 8"));

	JpegFrame frame = { 0 };
	U64 scanStart = 0;

	gotoIfError3(clean, jpeg_walk(data, length, &frame, false, &scanStart, e_rr));

	for(U8 i = 0; i < frame.componentCount; ++i) {

		const JpegComponent *comp = &frame.comps[frame.scanMap[i]];

		if(!frame.quantSet[comp->quantSel])
			retError(clean, Error_invalidState(2, "Jpeg_decode()::quantization table missing for a component"));

		if(!frame.huffSet[frame.scanDc[i]] || !frame.huffSet[4 + frame.scanAc[i]])
			retError(clean, Error_invalidState(3, "Jpeg_decode()::huffman table missing for a component"));
	}

	U32 maxH = 1, maxV = 1;

	for(U8 c = 0; c < frame.componentCount; ++c) {

		if(frame.comps[c].hSamp > maxH)
			maxH = frame.comps[c].hSamp;

		if(frame.comps[c].vSamp > maxV)
			maxV = frame.comps[c].vSamp;
	}

	const U32 dctMin = 8 / scale;    //Baseline DCT size for this scale

	//Per-component IDCT size: like the reference, chroma components get their reduced kernel
	// doubled while the ratio to the output grid stays an exact integer, so a component that can
	// cover the output MCU 1:1 is decoded at native resolution instead of upsampled.
	U32 ssize[JPEG_MAX_COMPONENTS], compW[JPEG_MAX_COMPONENTS], compH[JPEG_MAX_COMPONENTS];

	for(U8 c = 0; c < frame.componentCount; ++c) {

		U32 s = dctMin;

		while (
			s < 8 &&
			(maxH * dctMin) % (frame.comps[c].hSamp * s * 2) == 0 &&
			(maxV * dctMin) % (frame.comps[c].vSamp * s * 2) == 0
		) {
			s *= 2;
		}

		ssize[c] = s;
		compW[c] = frame.comps[c].hSamp * s;    //Component samples per MCU
		compH[c] = frame.comps[c].vSamp * s;
	}

	//Info is filled into a local and copied out together with the pixels only on success, so a
	// decode that fails after the header leaves the caller's infoOut untouched.
	JpegInfo info = { 0 };

	jpeg_fillInfo(&frame, scale, &info);

	const U64 outW = info.width, outH = info.height;
	const U32 bpp = frame.componentCount == 1 ? 1 : 4;
	const U32 mcuW = maxH * dctMin, mcuH = maxV * dctMin;
	const U64 mcusPerRow = (frame.width + 8 * maxH - 1) / (8 * maxH);
	const U64 mcusPerCol = (frame.height + 8 * maxV - 1) / (8 * maxV);
	const U64 mcuTotal = mcusPerRow * mcusPerCol;

	//Each 8x8 block in the scan costs at least one entropy-coded bit, so the declared MCU grid can
	// never be produced from fewer bits than the scan data holds. Refusing here keeps a few hundred
	// bytes of hostile SOF from allocating gigabytes of pixel buffer before the first decode step.
	U64 blocksPerMcu = 0;

	for(U8 i = 0; i < frame.componentCount; ++i) {
		const JpegComponent *comp = &frame.comps[frame.scanMap[i]];
		blocksPerMcu += (U64) comp->hSamp * comp->vSamp;
	}

	if((mcuTotal * blocksPerMcu + 7) / 8 > length - scanStart)
		retError(clean, Error_invalidState(1, "Jpeg_decode()::MCU count exceeds the entropy data"));

	gotoIfError3(clean, Buffer_createUninitializedBytes(outW * outH * bpp, alloc, &pixels, e_rr));

	JpegBits bits;
	Jpeg_bitsInit(&bits, data + scanStart, length - scanStart);

	I32 pred[JPEG_MAX_COMPONENTS] = { 0 };
	U8 sample[JPEG_MAX_COMPONENTS][32 * 32];    //Component MCU buffers (h, v <= 4, ssize <= 8)
	U32 restartLeft = frame.restartInterval;
	U32 rstGroup = 0;    //Restart markers cycle RST0..RST7 in group order (T.81 B.2.4.2)

	//Nearest-upsampling tables, filled once per image (mcuW and mcuH are at most 32).
	U32 syTab[JPEG_MAX_COMPONENTS][32], sxTab[JPEG_MAX_COMPONENTS][32];
	JpegUpsample up;

	for(U8 c = 0; c < frame.componentCount; ++c) {

		up.stride[c] = compW[c];
		up.sy[c] = syTab[c];
		up.sx[c] = sxTab[c];

		for(U32 y = 0; y < mcuH; ++y)
			syTab[c][y] = y * compH[c] / mcuH;

		for(U32 x = 0; x < mcuW; ++x)
			sxTab[c][x] = x * compW[c] / mcuW;
	}

	const Jpeg_rowWrite writeRow = bpp == 1 ? jpeg_rowGray : jpeg_rowRgb;

	for(U64 mcu = 0; mcu < mcuTotal; ++mcu) {

		for(U8 i = 0; i < frame.componentCount; ++i) {

			const U8 c = frame.scanMap[i];
			const JpegComponent *comp = &frame.comps[c];
			const U32 s = ssize[c];
			U8 *dst = sample[c];

			for(U32 by = 0; by < comp->vSamp; ++by) {

				for(U32 bx = 0; bx < comp->hSamp; ++bx) {

					JpegBlock block;

					const Bool decodedBlock = Jpeg_decodeBlock(&bits, &frame.huff[frame.scanDc[i]],
						&frame.huff[4 + frame.scanAc[i]], block, &pred[c]
					);

					if(!decodedBlock)
						retError(clean, Error_invalidState(4, "Jpeg_decode()::corrupt or truncated entropy stream"));

					jpeg_idctSized(block, frame.quant[comp->quantSel], dst + (by * s) * compW[c] + bx * s,
						compW[c], s
					);
				}
			}
		}

		//No restart marker follows the scan's final MCU, so one is only expected when more MCUs
		// follow.
		if(frame.restartInterval && mcu + 1 < mcuTotal) {

			if(!--restartLeft) {

				if(!Jpeg_consumeRestart(&bits, rstGroup++))
					retError(clean, Error_invalidState(5, "Jpeg_decode()::missing or bad restart marker"));

				for(U8 c = 0; c < frame.componentCount; ++c)
					pred[c] = 0;

				restartLeft = frame.restartInterval;
			}
		}

		const U64 mcuX0 = (mcu % mcusPerRow) * mcuW, mcuY0 = (mcu / mcusPerRow) * mcuH;
		const U32 rows = (U32) (mcuY0 >= outH ? 0 : (outH - mcuY0 < mcuH ? outH - mcuY0 : mcuH));
		const U32 cols = (U32) (mcuX0 >= outW ? 0 : (outW - mcuX0 < mcuW ? outW - mcuX0 : mcuW));

		for(U32 y = 0; y < rows; ++y) {
			U8 *row = pixels.ptrNonConst + (mcuY0 + y) * outW * bpp + mcuX0 * bpp;
			writeRow(sample[0], sample[1], sample[2], &up, y, row, cols);
		}
	}

	if(!Jpeg_expectEoi(&bits))
		retError(clean, Error_invalidState(6, "Jpeg_decode()::missing EOI after scan data"));

	*infoOut = info;
	*pixelsOut = pixels;
	pixels = Buffer_createNull();

clean:

	Buffer_free(&pixels, alloc);

	return s_uccess;
}
