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

//formats/jpeg/jpeg_internal.h

#pragma once

#include "types/base/types.h"

//Baseline JPEG markers (T.81 Table B.1). Standalone markers carry no length; the rest open a
// variable-length segment whose 2-byte length counts itself.
static const U8 JPEG_M_SOI  = 0xD8;
static const U8 JPEG_M_EOI  = 0xD9;
static const U8 JPEG_M_DQT  = 0xDB;
static const U8 JPEG_M_SOF0 = 0xC0;    //Baseline sequential, 8-bit
static const U8 JPEG_M_SOF1 = 0xC1;    //Extended sequential (not supported)
static const U8 JPEG_M_SOF2 = 0xC2;    //Progressive (separate step)
static const U8 JPEG_M_SOF3 = 0xC3;    //Lossless (not supported)
static const U8 JPEG_M_DHT  = 0xC4;
static const U8 JPEG_M_RST0 = 0xD0;
static const U8 JPEG_M_RST7 = 0xD7;
static const U8 JPEG_M_SOS  = 0xDA;
static const U8 JPEG_M_DRI  = 0xDD;
static const U8 JPEG_M_APP0 = 0xE0;

#define JPEG_MAX_COMPONENTS  3
#define JPEG_MAX_QUANT       4
#define JPEG_MAX_HUFF        8    //2 classes (DC, AC) x 4 table ids
#define JPEG_MAX_HUFFVAL     256  //A table maps at most 256 symbols
#define JPEG_MAX_RESTART     0xFFFF    //DRI interval is a 16-bit MCU count
#define JPEG_FAST_BITS       9    //Codes up to this length resolve through the per-table fast[] lookup
#define JPEG_SECOND_MAX      512  //Sub-table pool bound: 256 symbols + 254 alignment slack, guarded at build

//One Huffman table as stored from DHT: bit lengths, canonical symbols and the built lookup tables
// fast[] (primary, JPEG_FAST_BITS bits per entry) and second[] (sub-table pool) that decode reads.
typedef struct JpegHuff {

	U8 bits[17];        //bits[len] = number of codes of that length, len 1..16
	U8 vals[JPEG_MAX_HUFFVAL];
	U16 valCount;
	U16 mincode[17];    //Smallest code value of each length, canonical (T.81 F.1), build-only
	U16 firstval[17];   //Index into vals of the first symbol of each length, build-only
	U16 fast[1 << JPEG_FAST_BITS];    //Primary lookup, built at DHT parse time, 0x8000 = unused prefix
	U16 second[JPEG_SECOND_MAX];      //Second-level sub-tables, one per long-code prefix
	Bool used;

} JpegHuff;

typedef struct JpegComponent {
	U8 id;
	U8 hSamp, vSamp;    //Sampling factors, 1..4
	U8 quantSel;        //DQT table index
} JpegComponent;

//Everything the frame header, tables and scan header establish; single scan (baseline).
typedef struct JpegFrame {

	U32 width, height;
	U8 precision;
	U8 componentCount;
	JpegComponent comps[JPEG_MAX_COMPONENTS];

	U8 quant[JPEG_MAX_QUANT][64];    //Dequantization multipliers in natural (row-major) order
	Bool quantSet[JPEG_MAX_QUANT];

	JpegHuff huff[JPEG_MAX_HUFF];    //Index: (class << 2) | table id, class 0 = DC, 1 = AC
	Bool huffSet[JPEG_MAX_HUFF];

	U16 restartInterval;    //MCUs per restart interval, 0 when absent

	I32 xPixPerM, yPixPerM;    //JFIF density converted to pixels per metre, 0 when absent or unitless

	//Scan header mapping: scan index -> frame component index plus its table selectors; baseline
	// interleaves all frame components and the scan order may differ from the frame order.
	U8 scanMap[JPEG_MAX_COMPONENTS];
	U8 scanDc[JPEG_MAX_COMPONENTS];
	U8 scanAc[JPEG_MAX_COMPONENTS];

} JpegFrame;

//Zigzag order as T.81 Table 3.5: zigzag[i] is the natural (row-major) position of the i-th
// coefficient stored in a DQT block or entropy-coded in a scan.
extern const U8 jpeg_zigzag[64];

//One 8x8 coefficient block in natural (row-major) order, still quantized (the IDCTs dequantize).
typedef I16 JpegBlock[64];

//IDCTs (jpeg_idct.c): dequantize with the natural-order table and write range-limited samples at
// the given row stride; Islow is the full 8x8, the reduced kernels feed scaled decode.
void Jpeg_idctIslow(const JpegBlock block, const U8 *quant, U8 *out, U32 outStride);
void Jpeg_idct4x4(const JpegBlock block, const U8 *quant, U8 *out, U32 outStride);
void Jpeg_idct2x2(const JpegBlock block, const U8 *quant, U8 *out, U32 outStride);
void Jpeg_idct1x1(const JpegBlock block, const U8 *quant, U8 *out);

//Entropy decoding (jpeg_entropy.c): a bit reader over the entropy-coded segment that honors
// FF00 stuffing, records a real FF xx marker and stops, and discards leftover padding bits.
typedef struct JpegBits {

	const U8 *data;
	U64 pos, end;
	U64 bitbuf;
	U32 bitcount;    //Valid bits held in bitbuf; a fill stops above 40, so at most 48 are held
	U8 marker;       //Byte after an FF hit during fill (0xD0..0xD7, 0xD9, ...), 0 when none
	Bool truncated;    //Ran out of bytes

} JpegBits;

void Jpeg_bitsInit(JpegBits *bits, const U8 *data, U64 length);

//Decode one Huffman symbol through the built lookup tables (one or two reads); false when the
// stream ends or a marker is hit before the code completes.
Bool Jpeg_huffDecode(JpegBits *bits, const JpegHuff *table, U8 *symOut);

//Read n raw bits (n <= 16) after a size code.
Bool Jpeg_getBits(JpegBits *bits, U32 n, I32 *valueOut);

//Decode one baseline block for a component: DC difference (updating *pred) plus the AC run/size
// stream, into natural order; coefficients stay quantized, the IDCT applies the table.
Bool Jpeg_decodeBlock(JpegBits *bits, const JpegHuff *dcTable, const JpegHuff *acTable,
	JpegBlock block, I32 *pred
);

//At a restart boundary: drop buffered padding bits and consume the RSTn marker; the markers cycle
// 0..7 (T.81 B.2.4.2), rstIndex is the group counter, anything else is refused.
Bool Jpeg_consumeRestart(JpegBits *bits, U32 rstIndex);

//After the final MCU: drop buffered bits and expect the EOI marker.
Bool Jpeg_expectEoi(JpegBits *bits);
