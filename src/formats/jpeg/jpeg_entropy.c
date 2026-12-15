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

//formats/jpeg/jpeg_entropy.c
//Baseline Huffman entropy decoding: a U64 bit buffer refilled several bytes at a time with FF00
// stuffing and marker handling folded into the refill, a two-level per-table lookup (9-bit primary
// level, a second level for the longer codes), sign-extended magnitude bits, the run/size AC stream
// and the marker bookkeeping around restart intervals and end of scan.

#include "jpeg_internal.h"

void Jpeg_bitsInit(JpegBits *bits, const U8 *data, U64 length) {

	bits->data = data;
	bits->pos = 0;
	bits->end = length;
	bits->bitbuf = 0;
	bits->bitcount = 0;
	bits->marker = 0;
	bits->truncated = false;
}

//Top up the bit buffer past 40 bits (at most 48 are ever held, so the U64 never nears overflow).
//FF is never data: FF00 decodes to a literal FF byte, FFxx with xx != 0 is a marker: recorded,
// not consumed as data, and filling stops there.
static void jpeg_bitsFill(JpegBits *bits) {

	while(bits->bitcount <= 40 && !bits->marker && !bits->truncated) {

		if(bits->pos >= bits->end) {
			bits->truncated = true;
			break;
		}

		U8 x = bits->data[bits->pos++];

		if(x != 0xFF) {
			bits->bitbuf = bits->bitbuf << 8 | x;
			bits->bitcount += 8;
			continue;
		}

		while(bits->pos < bits->end && bits->data[bits->pos] == 0xFF)
			++bits->pos;

		if(bits->pos >= bits->end) {
			bits->truncated = true;
			break;
		}

		const U8 next = bits->data[bits->pos++];

		if(next == 0x00) {
			bits->bitbuf = bits->bitbuf << 8 | 0xFF;
			bits->bitcount += 8;
			continue;
		}

		bits->marker = next;
	}
}

Bool Jpeg_getBits(JpegBits *bits, U32 n, I32 *valueOut) {

	if(!n) {
		*valueOut = 0;
		return true;
	}

	while(bits->bitcount < n) {
		jpeg_bitsFill(bits);
		if((bits->marker || bits->truncated) && bits->bitcount < n)
			return false;
	}

	bits->bitcount -= n;
	*valueOut = (I32) ((bits->bitbuf >> bits->bitcount) & ((1ull << n) - 1));
	bits->bitbuf &= (1ull << bits->bitcount) - 1;

	return true;
}

//Decode one Huffman symbol through the built lookup tables: one read of the 9-bit primary level,
// plus one read of the second level for codes longer than JPEG_FAST_BITS. The peek is zero-extended
// when fewer than 16 bits are buffered (only possible at a marker or the scan tail), so index bits
// a code does not pin down read as zeros and the replicated entries still land on the code;
//the length check refuses any code that does not fit the bits that really are there.
Bool Jpeg_huffDecode(JpegBits *bits, const JpegHuff *table, U8 *symOut) {

	jpeg_bitsFill(bits);

	//The next 16 bits, MSB-first: the first buffered bit is the top of the peek, and when fewer
	// bits are buffered the rest read as zeros.
	const U32 peek = bits->bitcount >= 16
		? (U32) (bits->bitbuf >> (bits->bitcount - 16))
		: (U32) (bits->bitbuf << (16 - bits->bitcount));

	const U16 entry = table->fast[peek >> 7];

	if(entry & 0x8000) {

		const U32 width = (entry >> 10) & 7;

		if(!width)
			return false;    //Unused prefix: no code starts here

		//The sub-table index takes the next `width` bits, zero-extended the same way.
		const U32 subIdx = (peek & 0x7F) >> (7 - width);
		const U16 sub = table->second[(entry & 0x3FF) + subIdx];

		if(sub & 0x8000)
			return false;    //No code covers these bits

		const U32 len = 9 + ((sub >> 9) & 7);

		if(len > bits->bitcount)
			return false;    //The code runs past the bits that remain

		bits->bitcount -= len;
		bits->bitbuf &= (1ull << bits->bitcount) - 1;
		*symOut = (U8) (sub & 0xFF);
		return true;
	}

	const U32 len = entry >> 9;

	if(len > bits->bitcount)
		return false;    //The code runs past the bits that remain

	bits->bitcount -= len;
	bits->bitbuf &= (1ull << bits->bitcount) - 1;
	*symOut = (U8) (entry & 0xFF);
	return true;
}

//T.81 F.12: magnitude bits v of size s decode to v when the top bit is set, else to the negative
// complement v - 2^s + 1.
static inline I32 jpeg_extend(I32 v, U32 s) {

	if(!s)
		return v;    //Size 0 means the zero difference; no magnitude bits, no shift

	if(v < (I32) (1u << (s - 1)))
		v -= (I32) ((1u << s) - 1);

	return v;
}

Bool Jpeg_decodeBlock(
	JpegBits *bits,
	const JpegHuff *dcTable,
	const JpegHuff *acTable,
	JpegBlock block,
	I32 *pred
) {

	for(U32 i = 0; i < 64; ++i)
		block[i] = 0;

	U8 sym;

	if(!Jpeg_huffDecode(bits, dcTable, &sym))
		return false;

	if(sym > 11)
		return false;

	I32 diff = 0;

	if(sym && !Jpeg_getBits(bits, sym, &diff))
		return false;

	//The DC predictor accumulates across the whole scan; a hostile stream can drive it past the
	// signed range, so the add wraps as defined unsigned arithmetic (same bit pattern, no UB).
	*pred = (I32) ((U32) *pred + (U32) jpeg_extend(diff, sym));
	block[0] = (I16) *pred;    //Raw coefficients; the IDCT applies the quantization table

	U32 k = 1;

	while(k < 64) {

		if(!Jpeg_huffDecode(bits, acTable, &sym))
			return false;

		const U32 run = sym >> 4, size = sym & 15;

		if(!size) {

			if(!run)
				break;

			if(run != 15 || k > 48)
				return false;

			k += 16;    //ZRL: sixteen zeros
		}

		else {

			k += run;

			if(k >= 64 || size > 10)
				return false;

			I32 value;

			if(!Jpeg_getBits(bits, size, &value))
				return false;

			block[jpeg_zigzag[k]] = (I16) jpeg_extend(value, size);
			++k;
		}
	}

	return true;
}

static Bool jpeg_nextMarkerByte(JpegBits *bits, U8 *markerOut) {

	if(bits->marker) {
		*markerOut = bits->marker;
		bits->marker = 0;
		return true;
	}

	if(bits->pos >= bits->end || bits->data[bits->pos] != 0xFF)
		return false;

	while(bits->pos < bits->end && bits->data[bits->pos] == 0xFF)
		++bits->pos;    //Fill bytes, the marker FF is part of them

	if(bits->pos >= bits->end)
		return false;

	*markerOut = bits->data[bits->pos++];    //The byte after the fill is the marker code

	return true;
}

Bool Jpeg_consumeRestart(JpegBits *bits, U32 rstIndex) {

	if(bits->bitcount >= 8)
		return false;

	bits->bitbuf = 0;
	bits->bitcount = 0;

	U8 marker = 0;

	if(!jpeg_nextMarkerByte(bits, &marker))
		return false;

	//T.81 B.2.4.2: the restart markers cycle 0..7 in group order; a stream that skips, repeats or
	// reorders them is corrupt even though every byte is a plausible marker.
	return marker == (U8) (JPEG_M_RST0 + (rstIndex & 7));
}

Bool Jpeg_expectEoi(JpegBits *bits) {

	if(bits->bitcount >= 8)
		return false;

	bits->bitbuf = 0;
	bits->bitcount = 0;

	U8 marker = 0;

	if(!jpeg_nextMarkerByte(bits, &marker))
		return false;

	//Encoders emit a trailing RSTn when the last restart group is full; it is not scan data and
	// libjpeg skips it, so we do too.
	while(marker >= JPEG_M_RST0 && marker <= JPEG_M_RST7) {
		if(!jpeg_nextMarkerByte(bits, &marker))
			return false;
	}

	return marker == JPEG_M_EOI;
}
