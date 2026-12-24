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

//formats/inflate/test/test_inflate_writer.cpp
//DEFLATE test writer for stored, fixed and dynamic blocks.

#include "test_inflate_shared.h"

void InflateWriter_init(InflateWriter *w, U8 *out, U64 outCap) {

	w->out = out;
	w->outCap = outCap;
	w->len = 0;
	w->bitBuf = 0;
	w->bitCount = 0;
	w->overflow = false;
}

//Appends count low bits of value, least significant first, and commits whole bytes as they fill.
//Count may reach 16; the accumulator never holds more than 7 + 16 bits, so U32 is enough.
void InflateWriter_putBits(InflateWriter *w, U32 value, U32 count) {

	if(w->overflow || count == 0)
		return;

	w->bitBuf |= (value & ((((U32) 1) << count) - 1)) << w->bitCount;
	w->bitCount += count;

	while(w->bitCount >= 8) {

		if(w->len >= w->outCap) {
			w->overflow = true;
			w->bitBuf = 0;
			w->bitCount = 0;
			return;
		}

		w->out[w->len++] = (U8) w->bitBuf;
		w->bitBuf >>= 8;
		w->bitCount -= 8;
	}
}

//Appends a Huffman code, most significant bit first (DEFLATE sends code bits in that order).
void InflateWriter_putCode(InflateWriter *w, U32 code, U32 count) {

	static const U8 reversed[16] = { 0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15 };

	const U32 bits = (reversed[code & 15] << 12) | (reversed[(code >> 4) & 15] << 8) |
		(reversed[(code >> 8) & 15] << 4) | reversed[(code >> 12) & 15];

	InflateWriter_putBits(w, bits >> (16 - count), count);
}

//Pads the current byte with zero bits so the next write starts on a byte boundary.
void InflateWriter_align(InflateWriter *w) {
	if(w->bitCount != 0)
		InflateWriter_putBits(w, 0, 8 - w->bitCount);
}

//One complete stored block: BFINAL, BTYPE 00, alignment, then LEN, NLEN and the payload as
// little-endian 16-bit pairs and raw bytes. dataLen above 65535 wraps LEN; callers keep it small.
void InflateWriter_storedBlock(InflateWriter *w, Bool final, const U8 *data, U64 dataLen) {

	InflateWriter_putBits(w, final ? 1 : 0, 1);
	InflateWriter_putBits(w, 0, 2);
	InflateWriter_align(w);

	const U32 len = (U32) dataLen;

	InflateWriter_putBits(w, len, 16);
	InflateWriter_putBits(w, len ^ 0xFFFF, 16);

	for(U64 i = 0; i < dataLen; ++i)
		InflateWriter_putBits(w, data[i], 8);
}

//BFINAL and BTYPE 01; the caller follows with fixedLit/fixedDist symbols and fixedEnd.
void InflateWriter_fixedBegin(InflateWriter *w, Bool final) {
	InflateWriter_putBits(w, final ? 1 : 0, 1);
	InflateWriter_putBits(w, 1, 2);
}

//One literal/length symbol through the fixed code table (RFC 1951 3.2.6): 0..143 at 8 bits from
// 0x30, 144..255 at 9 bits from 0x190, 256..279 at 7 bits from 0, 280..287 at 8 bits from 0xC0.
void InflateWriter_fixedLit(InflateWriter *w, U32 lit) {

	if(lit <= 143)
		InflateWriter_putCode(w, 0x30 + lit, 8);

	else if(lit <= 255)
		InflateWriter_putCode(w, 0x190 + lit - 144, 9);

	else if(lit <= 279)
		InflateWriter_putCode(w, lit - 256, 7);

	else InflateWriter_putCode(w, 0xC0 + lit - 280, 8);
}

//One distance symbol: all 32 fixed distance codes are 5 bits wide and their value is the symbol
// itself, followed by the code's extra bits least significant first.
void InflateWriter_fixedDist(InflateWriter *w, U32 distSym, U32 extra, U32 extraBits) {
	InflateWriter_putCode(w, distSym, 5);
	InflateWriter_putBits(w, extra, extraBits);
}

//End-of-block plus alignment, closing a fixed block.
void InflateWriter_fixedEnd(InflateWriter *w) {
	InflateWriter_fixedLit(w, 256);
	InflateWriter_align(w);
}

//RFC 1951 3.2.3: the HCLEN code length alphabet lengths go out in this permutation order.
static const U32 s_clOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

//The canonical Huffman code (RFC 1951 3.2.2) for symbol `sym` in the code set `lengths`
// (lengths[i] = symbol i's code length, 0 = unused).
static U32 dw_canonicalCode(const U8 *lengths, U32 count, U32 sym) {

	U32 code = 0;

	for(U32 len = 1; len < lengths[sym]; ++len) {

		U32 n = 0;

		for(U32 i = 0; i < count; ++i)
			if(lengths[i] == len)
				++n;

		code = (code + n) << 1;
	}

	for(U32 i = 0; i < sym; ++i)
		if(lengths[i] == lengths[sym])
			++code;

	return code;
}

//BFINAL, BTYPE 10, HLIT, HDIST, HCLEN and the HCLEN alphabet lengths (three bits each, in
// s_clOrder order); hlit 257..286, hdist 1..30, hclen 4..19.
void InflateWriter_dynamicBegin(InflateWriter *w, Bool final, U32 hlit, U32 hdist, const U8 *clLens, U32 hclen) {

	InflateWriter_putBits(w, final ? 1 : 0, 1);
	InflateWriter_putBits(w, 2, 2);
	InflateWriter_putBits(w, hlit - 257, 5);
	InflateWriter_putBits(w, hdist - 1, 5);
	InflateWriter_putBits(w, hclen - 4, 4);

	for(U32 i = 0; i < hclen; ++i)
		InflateWriter_putBits(w, clLens[s_clOrder[i]], 3);
}

//One symbol of the block's code set: its canonical code, MSB-first. The caller follows with the
// symbol's extra bits via putBits (least significant first, RFC 1951 3.2.5).
void InflateWriter_dynamicSym(InflateWriter *w, const U8 *lengths, U32 count, U32 sym) {
	InflateWriter_putCode(w, dw_canonicalCode(lengths, count, sym), lengths[sym]);
}

//One symbol of the code length alphabet (the run-length coded lens expansion): its canonical
// code in clLens, MSB-first. Symbols 16..18 carry their repeat counts as extra bits afterwards.
void InflateWriter_dynamicCl(InflateWriter *w, const U8 *clLens, U32 clSym) {
	InflateWriter_putCode(w, dw_canonicalCode(clLens, 19, clSym), clLens[clSym]);
}
