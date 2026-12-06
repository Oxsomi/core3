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

//formats/inflate/inflate_internal.h
//
//Internal decoder state for the DEFLATE reader: the word-level bit buffer and the table-driven
// Huffman decode. Not part of the public API; only inflate.c and its tests include this.

#pragma once
#include "types/base/types.h"
#include "types/container/buffer.h"

//The number of leading code bits the primary Huffman table is indexed by. Codes up to this
// length resolve in one lookup; longer codes resolve through a second-level subtable (the
// zlib inflate_table / libdeflate shape: the primary slot then holds the subtable's index
// bits and offset, and the subtable itself is one more lookup).
#define INFLATE_FAST_BITS 9

//The largest canonical code length DEFLATE allows (RFC 1951 3.2.3).
#define INFLATE_MAX_BITS 15

//Largest second-level subtable area a code set can need. zlib's exhaustive search for
// "enough 286 9 15" (root 9, max 15, 286 symbols) bounds the literal/length table at 852
// entries; the distance table (30 symbols) is a subset of that shape, so one bound covers
// both. huff_build refuses to run past it, so the guard is unreachable for valid streams.
#define INFLATE_SECOND_MAX 852

//Bit buffer: keeps the next stream bits LSB-first in a U64 so decoding consumes words, not bits.
//Refill loads up to eight bytes at once (never past srcLen) while fewer than 32 bits are buffered;
//peek/consume report truncation by returning false, which the caller turns into one error per
// refill rather than one per bit. bitRead counts every consumed bit so stored blocks can re-align
// to a byte boundary without touching the source again.
typedef struct InflateBit {

	const U8 *src;
	U64 srcLen;
	U64 bytePos;        //Index of the first byte not yet loaded into buffer
	U64 bitPos;         //Valid bits in buffer (0..64)
	U64 bitRead;        //Bits consumed from the stream so far (alignment)
	U64 buffer;         //The next bits, LSB-first (buffer bit 0 is the next stream bit)

} InflateBit;

//One decoded Huffman code set: the canonical lengths, the primary table and the second-level
// subtable area long codes share. counts[len] feeds the over/under-subscription check and the
// subtable sizing lookahead. Entry encodings (inflate.c):
//  primary slot, short code: symbol | (len << INFLATE_FAST_BITS), len 1..9, bit 15 clear
//  primary slot, long code:  0x8000 | (width << 10) | offset, width 1..6 index bits into second[]
//  second[] entry:           symbol | (extra << 9), extra = len - 9, 1..6
//  invalid slot / gap:       0x8000 (width 0 -> decode refuses)
typedef struct InflateHuffman {
	U16 counts[INFLATE_MAX_BITS + 1];   //counts[len] = number of codes of length len
	U16 primary[1 << INFLATE_FAST_BITS];
	U16 second[INFLATE_SECOND_MAX];     //Subtable area for codes longer than INFLATE_FAST_BITS
} InflateHuffman;

//Literal/length symbols run 0..287; the reserved 286/287 never appear in a valid stream but the
// table must still cover them because a dynamic header can assign them lengths.
#define INFLATE_LITSYM_COUNT 288

//Distance symbols run 0..29 (RFC 1951 3.2.5).
#define INFLATE_DISTSYM_COUNT 30

//Inflate_inflate with the consumed bit count reported: Inflate_zlib locates the Adler-32
// trailer right after the final block (zlib aligns to a byte boundary there and reads the
// checksum; junk between the stream end and the trailer is rejected, junk after it tolerated).
Bool Inflate_inflateConsumed(
	const U8 *src, U64 srcLen, U8 *dst, U64 dstCap, U64 *writtenOut, U64 *consumedBitsOut,
	Error *e_rr
);
