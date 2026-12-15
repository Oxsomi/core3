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

//formats/inflate/test/test_inflate_shared.h

#pragma once
#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

void Test_inflateBitExact(Test *t);
void Test_inflateWriterRows(Test *t);
void Test_inflateCapacityEdges(Test *t);
void Test_inflateRejects(Test *t);
void Test_inflateAdler32(Test *t);

//One good row: a complete stream and the exact bytes it must decode to; expectKind picks
// between the embedded expect array and a run of one repeated byte.
typedef enum InflateExpectKind {
	InflateExpect_Bytes,
	InflateExpect_Repeat,
} InflateExpectKind;

typedef struct InflateFixture {
	const C8 *name;
	const U8 *stream;
	U64 streamLen;
	Bool raw;           //true: raw DEFLATE via Inflate_inflate, false: zlib via Inflate_zlib
	const U8 *expect;
	U64 expectLen;
	U64 dstCap;         //output capacity to hand in; 0 means expectLen + 64
	InflateExpectKind expectKind;
	U8 repeatByte;
} InflateFixture;

//One bad row: a stream that must be refused with exactly errSubId. Rows decode into a dstCap
// buffer with a guard region behind it and assert nothing past the limit was written.
typedef struct InflateBadFixture {
	const C8 *name;
	const U8 *stream;
	U64 streamLen;
	Bool raw;           //which entry point the row exercises
	U32 errSubId;
	U64 dstCap;         //0 means plenty (4096)
} InflateBadFixture;

extern const InflateFixture inflateFixtures[];
extern const U32 inflateFixtureCount;
extern const InflateBadFixture inflateBadFixtures[];
extern const U32 inflateBadFixtureCount;

//The in-test bit writer (test_inflate_writer.cpp): emits stored, fixed and dynamic-Huffman
// blocks; plain and extra bits go LSB-first, Huffman codes MSB-first.
typedef struct InflateWriter {
	U8 *out;
	U64 outCap;
	U64 len;        //bytes committed to out
	U32 bitBuf;     //bits pending, oldest already at the bottom
	U32 bitCount;   //pending bit count, always below 8 once a byte is possible
	Bool overflow;  //set when out ran out; callers check after the last call
} InflateWriter;

void InflateWriter_init(InflateWriter *w, U8 *out, U64 outCap);
void InflateWriter_putBits(InflateWriter *w, U32 value, U32 count);    //LSB-first, count 0..16
void InflateWriter_putCode(InflateWriter *w, U32 code, U32 count);     //MSB-first, count 0..16
void InflateWriter_align(InflateWriter *w);

//One complete stored block: BFINAL, BTYPE 00, byte alignment, LEN, NLEN and the payload.
void InflateWriter_storedBlock(InflateWriter *w, Bool final, const U8 *data, U64 dataLen);

//A fixed-Huffman block ending with the EOB code and alignment; lit is a literal/length symbol
// 0..287, distSym a distance symbol 0..31 with its extra bits (LSB-first).
void InflateWriter_fixedBegin(InflateWriter *w, Bool final);
void InflateWriter_fixedLit(InflateWriter *w, U32 lit);
void InflateWriter_fixedDist(InflateWriter *w, U32 distSym, U32 extra, U32 extraBits);
void InflateWriter_fixedEnd(InflateWriter *w);

//A dynamic-Huffman block (RFC 1951 3.2.3): dynamicBegin emits the header, dynamicCl the
// run-length coded code lengths and dynamicSym the block symbols (canonical code, MSB-first).
void InflateWriter_dynamicBegin(InflateWriter *w, Bool final, U32 hlit, U32 hdist, const U8 *clLens, U32 hclen);
void InflateWriter_dynamicSym(InflateWriter *w, const U8 *lengths, U32 count, U32 sym);
void InflateWriter_dynamicCl(InflateWriter *w, const U8 *clLens, U32 clSym);

void InflateWriter_literalBlock(InflateWriter *w, Bool final, Bool withB);
