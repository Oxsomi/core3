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
//Internal DEFLATE decoder state (bit buffer, Huffman tables), for inflate.c and its tests only.

#pragma once
#include "types/base/types.h"
#include "types/container/buffer.h"

//Code bits the primary Huffman table is indexed by; longer codes take one more lookup in a
// second-level subtable.
enum { INFLATE_FAST_BITS = 9 };

//The largest canonical code length DEFLATE allows (RFC 1951 3.2.3).
enum { INFLATE_MAX_BITS = 15 };

//Largest second-level subtable area: zlib's bound for 286 symbols, root 9, max length 15 ("enough
// 286 9 15"), which also covers the 30 distance symbols.
enum { INFLATE_SECOND_MAX = 852 };

//The next stream bits LSB-first in a U64, refilled up to eight bytes at a time; bitRead counts the
// consumed bits so stored blocks can re-align to a byte boundary.
typedef struct InflateBit {
	const U8 *src;
	U64 srcLen;
	U64 bytePos;        //Index of the first byte not yet loaded into buffer
	U64 bitPos;         //Valid bits in buffer (0..64)
	U64 bitRead;        //Bits consumed from the stream so far (alignment)
	U64 buffer;         //The next bits, LSB-first (buffer bit 0 is the next stream bit)
} InflateBit;

//One Huffman code set: the code-length counts, the primary table and the subtable area for codes
// longer than INFLATE_FAST_BITS (slot layouts at INFLATE_LONG_MARKER in inflate.c).
typedef struct InflateHuffman {
	U16 counts[INFLATE_MAX_BITS + 1];   //counts[len] = number of codes of length len
	U16 primary[1 << INFLATE_FAST_BITS];
	U16 second[INFLATE_SECOND_MAX];     //Subtable area for codes longer than INFLATE_FAST_BITS
} InflateHuffman;

//Literal/length symbols run 0..287; the reserved 286/287 never appear in a valid stream but the
// table must still cover them because the fixed table assigns them lengths.
enum { INFLATE_LITSYM_COUNT = 288 };

//Distance symbols run 0..29 (RFC 1951 3.2.5).
enum { INFLATE_DISTSYM_COUNT = 30 };

//Inflate_inflate that also reports the consumed bits, so the zlib reader finds the Adler-32
// trailer right after the final block.
Bool Inflate_inflateConsumed(
	const U8 *src,
	U64 srcLen,
	U8 *dst,
	U64 dstCap,
	U64 *writtenOut,
	U64 *consumedBitsOut,
	Error *e_rr
);
