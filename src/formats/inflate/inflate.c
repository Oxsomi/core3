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

//formats/inflate/inflate.c
//
//The DEFLATE (RFC 1951) and zlib (RFC 1950) reader. Decoding runs off a U64 bit buffer that
// refills eight bytes at a time and a table-driven Huffman decode: the primary table is indexed by
// the next INFLATE_FAST_BITS bits with bit-reversed codes, and codes longer than that resolve
// through a second-level subtable (the zlib inflate_table / libdeflate shape: the primary slot
// then holds the subtable's index width and offset, and the subtable itself is one more lookup).
//Match copies bound-check the whole copy once, then move eight bytes at a time when the distance
// allows it. The checksum is Buffer_adler32, which picks its own SIMD shape.

#include "inflate_internal.h"
#include "formats/inflate/inflate.h"
#include "types/base/error.h"
#include "types/base/endianness.h"

//Slot layouts. Primary, short code: symbol | (len << INFLATE_FAST_BITS), len 1..9, bit 15 clear.
// Primary, long code: 0x8000 | (width << 10) | offset, width 1..6 index bits into second[].
// second[]: symbol | (extra << 9), extra = len - 9. 0x8000 alone (width 0) is an unused slot or
// gap, which the decode refuses.
static const U16 INFLATE_LONG_MARKER = 0x8000;

//The fixed tables of RFC 1951 3.2.7: length codes 257..285 get a base length and extra bits,
// distance codes 0..29 likewise, and the code length alphabet uses the permutation below.
static const U16 s_lenBase[29] = {
	3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
};

static const U8 s_lenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

static const U16 s_distBase[30] = {
	1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193,
	12289, 16385, 24577,
};

static const U8 s_distExtra[30] = {
	0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
};

static const U8 s_clOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

//Reverses the low sixteen bits of x (x below 2^16), so a canonical MSB-first code can become
// the LSB-first index the primary table is keyed by.
static inline U32 ib_reverse16(U32 x) {

	x = ((x >> 1) & 0x5555) | ((x & 0x5555) << 1);
	x = ((x >> 2) & 0x3333) | ((x & 0x3333) << 2);
	x = ((x >> 4) & 0x0F0F) | ((x & 0x0F0F) << 4);

	return U16_swapEndianness((U16) x);
}

//Loads source bytes into the buffer while fewer than 32 bits are held. Each round takes at most
// eight bytes and never more than the input holds, so the end of the input is checked once per
// refill and never per bit; near the end the load simply shrinks to what is left. The bytes land
// little-endian (buffer bit 0 becomes the next stream bit), which is core3's native order, so the
// copy is a plain Buffer_memcpy into the U64.
static void ib_refill(InflateBit *bs) {

	while(bs->bitPos < 32 && bs->bytePos < bs->srcLen) {

		const U64 avail = bs->srcLen - bs->bytePos;
		const U64 room = (64 - bs->bitPos) / 8;
		const U64 take = avail < room ? avail : room;

		if(take == 0)
			break;    //Fewer than eight bits of room left; a peek will report the truncation.

		U64 chunk = 0;

		if(!Buffer_memcpy(Buffer_createRef(&chunk, sizeof(chunk)), Buffer_createRefConst(bs->src + bs->bytePos, take)))
			break;    //Cannot happen for a plain local; the loop would spin otherwise.

		bs->buffer |= chunk << bs->bitPos;
		bs->bitPos += take * 8;
		bs->bytePos += take;
	}
}

//Looks at the next n bits (1..32) without consuming them; false when the stream ends first.
static inline Bool ib_peek(InflateBit *bs, U64 n, U64 *out) {

	ib_refill(bs);

	if(bs->bitPos < n)
		return false;

	*out = bs->buffer & ((((U64) 1) << n) - 1);

	return true;
}

//Consumes the next n bits; false when the stream ends first. Peeks usually ran first, so the
// fast path is the plain shift.
static inline Bool ib_consume(InflateBit *bs, U64 n) {

	if(bs->bitPos < n) {
		ib_refill(bs);
		if(bs->bitPos < n)
			return false;
	}

	bs->buffer >>= n;
	bs->bitPos -= n;
	bs->bitRead += n;

	return true;
}

//Drops the bits left over to the next byte boundary; a stored block starts on one.
static inline Bool ib_align(InflateBit *bs) {
	return ib_consume(bs, (8 - (bs->bitRead & 7)) & 7);
}

//Jumps to an absolute bit offset, dropping whatever the buffer held (stored blocks skip their
// payload this way). The caller bounds absBit by srcLen * 8 before calling, so the next refill
// cannot read past the input either.
static inline void ib_seekToBit(InflateBit *bs, U64 absBit) {

	bs->bytePos = absBit >> 3;
	bs->bitPos = 0;
	bs->buffer = 0;
	bs->bitRead = absBit;
}

//Reads the next n bits (0..32) and consumes them; false when the stream ends first. n of 0
// reads nothing and succeeds, which the zero-width extra-bit tables rely on.
static inline Bool ib_read(InflateBit *bs, U64 n, U64 *out) {
	if(!ib_peek(bs, n, out))
		return false;
	return ib_consume(bs, n);
}

//Builds one canonical code set from the per-symbol code lengths (RFC 1951 3.2.2): rejects
// lengths over INFLATE_MAX_BITS, over-subscribed codes and incomplete codes, keeping the single
// allowed short code of length one that an unused distance tree may carry. Symbols of at most
// INFLATE_FAST_BITS bits fill their bit-reversed primary slot and every stride of 2^len beyond
// it (the other 9-bit values that share the code's prefix). Longer codes tile second-level
// subtables in the zlib inflate_table shape: codes that share a 9-bit prefix diverge only from
// bit 9 on, so one subtable serves the whole prefix; the index width comes from a Kraft
// lookahead over the codes still to come, and every long code replicates over the subtable
// entries its bits do not pin down, so zero-extended reads past the stream end stay safe.
//allowEmpty admits an all-zero length set (the distance table of a literals-only block);
//the literal table and the code length table always refuse it.
static Bool huff_build(InflateHuffman *h, const U8 *lengths, U32 count, Bool allowEmpty) {

	for(U32 len = 0; len <= INFLATE_MAX_BITS; ++len)
		h->counts[len] = 0;

	U32 maxLen = 0;

	for(U32 i = 0; i < count; ++i) {

		if(lengths[i] > INFLATE_MAX_BITS)
			return false;

		++h->counts[lengths[i]];

		if(lengths[i] > maxLen)
			maxLen = lengths[i];
	}

	for(U32 i = 0; i < (1 << INFLATE_FAST_BITS); ++i)
		h->primary[i] = INFLATE_LONG_MARKER;

	//Gaps and unused slots must read as "no code here", so the subtable area starts empty too.
	for(U32 i = 0; i < INFLATE_SECOND_MAX; ++i)
		h->second[i] = INFLATE_LONG_MARKER;

	if(maxLen == 0)
		return allowEmpty;    //Only the distance table may be empty; decoding then refuses every symbol.

	//The Kraft sum: doubling per length and subtracting the codes must never go negative
	// (over-subscribed) and may end above zero only for the single short code the RFC allows.
	I64 left = 1;

	for(U32 len = 1; len <= INFLATE_MAX_BITS; ++len) {

		left <<= 1;
		left -= h->counts[len];

		if(left < 0)
			return false;
	}

	if(left > 0 && maxLen != 1)
		return false;

	//Canonical assignment: symbols in order within each length get consecutive codes, and the
	// running code shifts left one per length. entered[] counts the codes of each length already
	// placed, which the subtable lookahead needs (zlib decrements count[] the same way).
	U32 code = 0, used = 0;
	U32 lastRev = 0, lastBase = 0, lastWidth = 0;
	U16 entered[INFLATE_MAX_BITS + 1] = {0};

	for(U32 len = 1; len <= INFLATE_MAX_BITS; ++len) {

		for(U32 i = 0; i < count; ++i) {

			if(lengths[i] != len)
				continue;

			if(len <= INFLATE_FAST_BITS) {

				const U32 rev = ib_reverse16(code) >> (16 - len);

				//The entry packs the symbol below the length: symbols stay below 2^9 and lengths
				// below 2^4, so the pair never reaches the marker bit above it.
				for(U32 j = rev; j < (1 << INFLATE_FAST_BITS); j += (U32) 1 << len)
					h->primary[j] = (U16) (i | (len << 9));
			}

			else {

				//The bit-reversed 9-bit prefix is the primary slot this code shares with the
				// long codes around it; a new prefix starts a new subtable, and the first long
				// code always does, even when its prefix is zero.
				const U32 rev = ib_reverse16(code >> (len - INFLATE_FAST_BITS)) >> (16 - INFLATE_FAST_BITS);

				if(lastWidth == 0 || rev != lastRev) {

					//Size the subtable with a Kraft lookahead over the codes still to come:
					//double the width while the prefix subtree still has room (zlib
					// inflate_table's left/curr loop). The width saturates at
					// INFLATE_MAX_BITS - INFLATE_FAST_BITS, the deepest code the RFC allows.
					U32 width = len - INFLATE_FAST_BITS;
					I64 room = ((I64) 1) << width;

					for(U32 len2 = len; len2 < INFLATE_MAX_BITS; ++len2) {

						const U32 remaining = h->counts[len2] - (len2 == len ? entered[len] : 0);

						room -= remaining;

						if(room <= 0)
							break;

						++width;
						room <<= 1;
					}

					const U32 size = ((U32) 1) << width;

					//RFC-legal sets stay far below the bound (zlib's exhaustive search says
					// 852); the guard keeps a malformed table inside the fixed array either way.
					if(used + size > INFLATE_SECOND_MAX)
						return false;

					h->primary[rev] = (U16) (INFLATE_LONG_MARKER | (width << 10) | used);

					lastRev = rev;
					lastBase = used;
					lastWidth = width;
					used += size;
				}

				//The code's low `extra` bits index inside the subtable; replicate the entry over
				// every index those bits do not pin down, so a zero-extended read past the end of
				// the stream still lands on this code (zlib's fill loop).
				const U32 extra = len - INFLATE_FAST_BITS;
				const U32 tailRev = ib_reverse16(code & ((((U32) 1) << extra) - 1)) >> (16 - extra);

				for(U32 k = 0; k < (((U32) 1) << (lastWidth - extra)); ++k)
					h->second[lastBase + tailRev + (k << extra)] = (U16) (i | (extra << 9));
			}

			++entered[len];
			++code;
		}

		code <<= 1;
	}

	return true;
}

//The fixed tables of RFC 1951 3.2.6, built once per stream: literal/length codes 0..143 at
// 8 bits, 144..255 at 9, 256..279 at 7 and 280..287 at 8; distance codes all 5 bits, padded to
// 32 so the set is complete (30 and 31 are refused at decode time).
static void huff_buildFixed(InflateHuffman *lit, InflateHuffman *dist) {

	U8 litLens[INFLATE_LITSYM_COUNT];
	U8 distLens[32];

	for(U32 i = 0; i < INFLATE_LITSYM_COUNT; ++i) {

		if(i < 144)
			litLens[i] = 8;
		else if(i < 256)
			litLens[i] = 9;
		else if(i < 280)
			litLens[i] = 7;
		else litLens[i] = 8;
	}

	for(U32 i = 0; i < 32; ++i)
		distLens[i] = 5;

	huff_build(lit, litLens, INFLATE_LITSYM_COUNT, false);
	huff_build(dist, distLens, 32, false);
}

//Decodes one symbol: the next INFLATE_FAST_BITS bits index the primary table, which resolves
// every code up to that length in one lookup and points longer codes at a second-level subtable
// (the zlib inflate_table shape): the slot's width field says how many further bits index the
// subtable, one more lookup resolves the symbol, and the entry's own length field is checked
// against the bits left, so a hit running past them is a truncated stream.
static inline Bool huff_decodeSymbol(const InflateHuffman *h, InflateBit *bs, U32 *symOut) {

	ib_refill(bs);

	//Near the end of the stream fewer than INFLATE_FAST_BITS bits may remain. The index is then
	// the zero-extended remainder; codes are prefix free, so a slot belongs to one length only and
	// a hit whose length runs past the bits left is a truncated stream.
	const U64 avail = bs->bitPos < INFLATE_FAST_BITS ? bs->bitPos : INFLATE_FAST_BITS;

	if(avail == 0)
		return false;

	const U64 v = bs->buffer & ((((U64) 1) << avail) - 1);

	const U32 entry = h->primary[v];

	if(!(entry & INFLATE_LONG_MARKER)) {

		const U32 len = (U32) (entry >> 9);

		if(len > avail)
			return false;

		ib_consume(bs, len);
		*symOut = entry & 0x1FF;
		return true;
	}

	//A long code: the slot holds the subtable's index width and offset. The index takes the
	// next `width` bits, LSB-first, zero-extended past the end of the stream; that is safe
	// because gaps refuse and the entry's declared length is checked against the bits left.
	const U32 width = (entry >> 10) & 7;

	if(width == 0)
		return false;    //Unused slot or an empty tree: no code starts here.

	const U64 idx = (bs->buffer >> INFLATE_FAST_BITS) & ((((U64) 1) << width) - 1);

	const U32 sub = h->second[(entry & 0x3FF) + idx];

	if(sub & INFLATE_LONG_MARKER)
		return false;    //Gap in the subtable: no code matches these bits.

	const U32 total = INFLATE_FAST_BITS + ((sub >> 9) & 7);

	if(bs->bitPos < total)
		return false;    //The stream ends inside the code.

	ib_consume(bs, total);
	*symOut = sub & 0x1FF;
	return true;
}

//Inflate_inflate with the consumed bit count reported; Inflate_zlib locates the trailer from
// it (see inflate_internal.h). The public Inflate_inflate is this with NULL consumedBitsOut.
Bool Inflate_inflateConsumed(
	const U8 *src,
	U64 srcLen,
	U8 *dst,
	U64 dstCap,
	U64 *writtenOut,
	U64 *consumedBitsOut,
	Error *e_rr
) {

	Bool s_uccess = true;

	//Declared before the first retError: every retError jumps to `clean`, which reads it.
	U64 written = 0;

	if(!src)
		retError(clean, Error_nullPointer(0, "Inflate_inflate()::src is required"));

	if(!dst)
		retError(clean, Error_nullPointer(2, "Inflate_inflate()::dst is required"));

	if(!writtenOut)
		retError(clean, Error_nullPointer(4, "Inflate_inflate()::writtenOut is required"));

	*writtenOut = 0;

	InflateBit bs = {0};

	bs.src = src;
	bs.srcLen = srcLen;

	//The dynamic path builds its tables in place in lit/dist while cl holds the code length
	// tree; the fixed pair lives in its own storage, built on the first fixed block, so a dynamic
	// block can never overwrite the tables a later fixed block decodes with.
	InflateHuffman lit, dist, cl;
	InflateHuffman fixedLit, fixedDist;

	Bool fixedBuilt = false;

	const InflateHuffman *litT = NULL;
	const InflateHuffman *distT = NULL;

	//Block loop.
	for(;;) {

		U64 v = 0;

		if(!ib_read(&bs, 3, &v))
			retError(clean, Error_invalidParameter(0, 2, "Inflate_inflate()::truncated block header"));

		const U32 bfinal = (U32) (v & 1);
		const U32 btype = (U32) ((v >> 1) & 3);

		if(btype == 0) {    //stored

			if(!ib_align(&bs))
				retError(clean, Error_invalidParameter(0, 3, "Inflate_inflate()::truncated stored header"));

			if(!ib_read(&bs, 32, &v))
				retError(clean, Error_invalidParameter(0, 3, "Inflate_inflate()::truncated stored header"));

			const U32 len = (U32) (v & 0xFFFF);
			const U32 nlen = (U32) (v >> 16);

			if(nlen != (len ^ 0xFFFF))
				retError(clean, Error_invalidParameter(0, 4, "Inflate_inflate()::stored length check failed"));

			//The payload starts on a byte boundary; its bounds are checked as a whole before the
			// copy, and the reader jumps past it afterwards.
			const U64 bytePos = bs.bitRead >> 3;

			if(bytePos > srcLen || len > srcLen - bytePos)
				retError(clean, Error_invalidParameter(0, 5, "Inflate_inflate()::stored block exceeds input"));

			if(len > dstCap - written)
				retError(clean, Error_invalidParameter(0, 6, "Inflate_inflate()::output buffer too small"));

			gotoIfError3(clean, Buffer_memcpy(Buffer_createRef(dst + written, len), Buffer_createRefConst(src + bytePos, len)));

			written += len;

			ib_seekToBit(&bs, (bytePos + len) << 3);

			if(bfinal)
				break;

			continue;
		}

		//btype 1 decodes with the fixed pair, built on the first fixed block; only 3 is reserved.
		if(btype == 1) {

			if(!fixedBuilt)
				huff_buildFixed(&fixedLit, &fixedDist);

			fixedBuilt = true;
			litT = &fixedLit;
			distT = &fixedDist;
		}

		else if(btype == 2) {    //dynamic

			if(!ib_read(&bs, 14, &v))
				retError(clean, Error_invalidParameter(0, 7, "Inflate_inflate()::truncated dynamic header"));

			const U32 hlit = (U32) (v & 31) + 257;
			const U32 hdist = (U32) ((v >> 5) & 31) + 1;
			const U32 hclen = (U32) ((v >> 10) & 15) + 4;

			if(hlit > 286 || hdist > 30)
				retError(clean, Error_invalidParameter(0, 8, "Inflate_inflate()::dynamic table too large"));

			U8 clLens[19] = {0};

			for(U32 i = 0; i < hclen; ++i) {

				U64 clV = 0;

				if(!ib_read(&bs, 3, &clV))
					retError(clean, Error_invalidParameter(0, 9, "Inflate_inflate()::truncated code length table"));

				clLens[s_clOrder[i]] = (U8) clV;
			}

			if(!huff_build(&cl, clLens, 19, false))
				retError(clean, Error_invalidParameter(0, 10, "Inflate_inflate()::invalid code length table"));

			//Expand the run-length coded code lengths into the literal and distance tables.
			U8 lens[INFLATE_LITSYM_COUNT + INFLATE_DISTSYM_COUNT];
			U32 i = 0;

			while(i < hlit + hdist) {

				U32 sym = 0;

				if(!huff_decodeSymbol(&cl, &bs, &sym))
					retError(clean, Error_invalidParameter(0, 11, "Inflate_inflate()::invalid code length symbol"));

				if(sym < 16) {
					lens[i++] = (U8) sym;
				}

				else if(sym == 16) {    //repeat the previous length 3..6 times

					if(i == 0)
						retError(clean, Error_invalidParameter(0, 12, "Inflate_inflate()::length repeat without previous"));

					U64 extra = 0;

					if(!ib_read(&bs, 2, &extra))
						retError(clean, Error_invalidParameter(0, 13, "Inflate_inflate()::truncated length repeat"));

					const U32 run = 3 + (U32) extra;

					if(i + run > hlit + hdist)
						retError(clean, Error_invalidParameter(0, 14, "Inflate_inflate()::length repeat overflow"));

					for(U32 k = 0; k < run; ++k)
						lens[i + k] = lens[i - 1];

					i += run;
				}

				else if(sym == 17) {    //repeat zero 3..10 times

					U64 extra = 0;

					if(!ib_read(&bs, 3, &extra))
						retError(clean, Error_invalidParameter(0, 15, "Inflate_inflate()::truncated zero repeat"));

					const U32 run = 3 + (U32) extra;

					if(i + run > hlit + hdist)
						retError(clean, Error_invalidParameter(0, 16, "Inflate_inflate()::zero repeat overflow"));

					for(U32 k = 0; k < run; ++k)
						lens[i + k] = 0;

					i += run;
				}

				else {                  //sym == 18: repeat zero 11..138 times

					U64 extra = 0;

					if(!ib_read(&bs, 7, &extra))
						retError(clean, Error_invalidParameter(0, 17, "Inflate_inflate()::truncated long zero repeat"));

					const U32 run = 11 + (U32) extra;

					if(i + run > hlit + hdist)
						retError(clean, Error_invalidParameter(0, 18, "Inflate_inflate()::long zero repeat overflow"));

					for(U32 k = 0; k < run; ++k)
						lens[i + k] = 0;

					i += run;
				}
			}

			//The literal table must carry symbol 256 (end of block); a dynamic header can
			// assign it length zero, which would leave the block loop without an end symbol.
			//The distance table may be empty (a literals-only block); allowEmpty admits that
			// and decoding any distance symbol then refuses (subId 26).
			if (
				lens[256] == 0 ||
				!huff_build(&lit, lens, hlit, false) ||
				!huff_build(&dist, lens + hlit, hdist, true)
			)
				retError(clean, Error_invalidParameter(0, 19, "Inflate_inflate()::invalid dynamic tables"));

			litT = &lit;
			distT = &dist;
		}

		else if(btype == 3)
			retError(clean, Error_invalidParameter(0, 21, "Inflate_inflate()::reserved block type"));

		//Block body.
		for(;;) {

			U32 sym = 0;

			if(!huff_decodeSymbol(litT, &bs, &sym))
				retError(clean, Error_invalidParameter(0, 22, "Inflate_inflate()::invalid literal/length code"));

			if(sym < 256) {
				if(written >= dstCap)
					retError(clean, Error_invalidParameter(0, 23, "Inflate_inflate()::output buffer too small"));
				dst[written++] = (U8) sym;
			}

			else if(sym == 256)
				break;    //end of block
			else {

				//286 and 287 are reserved; a dynamic header cannot reach them (hlit stops at
				// 286), but the fixed table gives them codes, so a fixed block can produce them.
				if(sym >= 286)
					retError(clean, Error_invalidParameter(0, 24, "Inflate_inflate()::invalid length code"));

				const U32 lenSym = sym - 257;

				U64 extra = 0;

				if(!ib_read(&bs, s_lenExtra[lenSym], &extra))
					retError(clean, Error_invalidParameter(0, 25, "Inflate_inflate()::truncated length extra bits"));

				const U64 length = (U64) s_lenBase[lenSym] + extra;

				U32 dsym = 0;

				if(!huff_decodeSymbol(distT, &bs, &dsym))
					retError(clean, Error_invalidParameter(0, 26, "Inflate_inflate()::invalid distance code"));

				if(dsym >= INFLATE_DISTSYM_COUNT)
					retError(clean, Error_invalidParameter(0, 27, "Inflate_inflate()::invalid distance code"));

				if(!ib_read(&bs, s_distExtra[dsym], &extra))
					retError(clean, Error_invalidParameter(0, 28, "Inflate_inflate()::truncated distance extra bits"));

				const U64 d = (U64) s_distBase[dsym] + extra;

				if(d > written)
					retError(clean, Error_invalidParameter(0, 29, "Inflate_inflate()::distance before output start"));

				//The whole copy is bound-checked here, once; the chunk loop below cannot write
				// past dstCap or read past the source it just validated.
				if(length > dstCap - written)
					retError(clean, Error_invalidParameter(0, 30, "Inflate_inflate()::output buffer too small"));

				//With distance >= 8 an eight-byte chunk's source never reaches into bytes this
				// match has not written yet (the chunk ends at written + done, and the source ends
				// at written - d + done + 8 <= written + done), so each chunk is a plain load-then-
				// store; distance < 8 falls back to the byte loop, the only overlap-safe form for
				// those.
				if(d >= 8) {

					U64 done = 0;

					while(done + 8 <= length) {

						gotoIfError3(clean, Buffer_memcpy(
							Buffer_createRef(dst + written + done, 8),
							Buffer_createRefConst(dst + written - d + done, 8)
						));

						done += 8;
					}

					for(; done < length; ++done)
						dst[written + done] = dst[written - d + done];
				}

				else {
					for(U64 k = 0; k < length; ++k)
						dst[written + k] = dst[written - d + k];
				}

				written += length;
			}
		}

		if(bfinal)
			break;
	}

	if(consumedBitsOut)
		*consumedBitsOut = bs.bitRead;

	*writtenOut = written;

	return true;

clean:

	if(writtenOut)
		*writtenOut = written;

	return s_uccess;
}

Bool Inflate_inflate(const U8 *src, U64 srcLen, U8 *dst, U64 dstCap, U64 *writtenOut, Error *e_rr) {
	return Inflate_inflateConsumed(src, srcLen, dst, dstCap, writtenOut, NULL, e_rr);
}

Bool Inflate_zlib(const U8 *src, U64 srcLen, U8 *dst, U64 dstCap, U64 *writtenOut, Error *e_rr) {
	return Inflate_zlibConsumed(src, srcLen, dst, dstCap, writtenOut, NULL, e_rr);
}

Bool Inflate_zlibConsumed(const U8 *src, U64 srcLen, U8 *dst, U64 dstCap, U64 *writtenOut, U64 *consumedOut, Error *e_rr) {

	Bool s_uccess = true;

	//Declared before the first retError: every retError jumps to `clean`, which reads it.
	U64 written = 0;

	if(!src)
		retError(clean, Error_nullPointer(0, "Inflate_zlib()::src is required"));

	if(!dst)
		retError(clean, Error_nullPointer(2, "Inflate_zlib()::dst is required"));

	if(!writtenOut)
		retError(clean, Error_nullPointer(4, "Inflate_zlib()::writtenOut is required"));

	*writtenOut = 0;

	if(consumedOut)
		*consumedOut = 0;

	if(srcLen < 6)
		retError(clean, Error_invalidParameter(0, 1, "Inflate_zlib()::stream shorter than header plus checksum"));

	const U32 cmf = src[0], flg = src[1];

	if(((cmf << 8) | flg) % 31 != 0)
		retError(clean, Error_invalidParameter(0, 2, "Inflate_zlib()::header checksum mismatch"));

	if((cmf & 0x0F) != 8)
		retError(clean, Error_invalidParameter(0, 3, "Inflate_zlib()::not a deflate method"));

	if((cmf >> 4) > 7)
		retError(clean, Error_invalidParameter(0, 4, "Inflate_zlib()::window too large"));

	if(flg & 0x20)
		retError(clean, Error_invalidParameter(0, 5, "Inflate_zlib()::preset dictionary not supported"));

	//The deflate stream ends where its final block ends; zlib aligns to a byte boundary there
	// and reads the trailer. The consumed bit count locates the trailer at exactly that position:
	//junk between the block end and the trailer is rejected (those bytes would not read as the
	// checksum), junk after the trailer is tolerated as unused data, matching zlib.
	U64 consumedBits = 0;

	if(!Inflate_inflateConsumed(src + 2, srcLen - 2 - 4, dst, dstCap, &written, &consumedBits, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	const U64 trailerPos = 2 + ((consumedBits + 7) >> 3);

	if(trailerPos + 4 > srcLen)
		retError(clean, Error_invalidParameter(0, 6, "Inflate_zlib()::truncated checksum"));

	//The trailer is big-endian; Buffer_adler32 returns the same packed (a1 << 16) | a0 form.
	const U32 want = Buffer_adler32(Buffer_createRefConst(dst, written));
	const Buffer trailer = Buffer_createRefConst(src + trailerPos, 4);
	const U32 got = U32_swapEndianness(Buffer_readU32(trailer, 0, NULL, NULL));

	if(want != got)
		retError(clean, Error_invalidParameter(0, 6, "Inflate_zlib()::Adler-32 mismatch"));

	*writtenOut = written;

	//The stream ends at trailerPos + 4; anything after that in src is unused data. A caller that
	// carried the stream in a larger buffer compares this against its length to spot the leftovers.
	if(consumedOut)
		*consumedOut = trailerPos + 4;

	return true;

clean:

	if(writtenOut)
		*writtenOut = written;

	return s_uccess;
}
