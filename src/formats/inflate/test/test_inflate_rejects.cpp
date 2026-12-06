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

//formats/inflate/test/test_inflate_rejects.cpp
//Corrupt and hand-built reject streams must fail with the exact error subId and no overrun.

#include "test_inflate_shared.h"
#include "formats/inflate/inflate.h"
#include "types/base/error.h"
#include "types/base/buffer_base.h"
#include "types/base/allocator.h"

//Stream scratch for the hand-built rows below; the largest stream here is a few dozen bytes.
#define INFLATE_REJECT_CAP (64 * 1024)

//One runtime reject row: decode a hand-built stream into an exactly-sized buffer with a guard
// region behind it, and assert the exact subId plus an untouched guard.
static void rejectRow(Test *t, const C8 *name, const U8 *stream, U64 streamLen, Bool raw,
	U64 cap, U32 wantSubId) {

	Buffer buf = Buffer_createNull();

	if(!Test_assert(t, name, t->alloc->alloc(t->alloc->ptr, cap + 64, &buf, &t->err)))
		return;

	U8 *dst = buf.ptrNonConst;

	for(U64 k = cap; k < cap + 64; ++k)
		dst[k] = 0xA5;

	U64 written = 0;
	Error local = {};

	const Bool ok = raw
		? Inflate_inflate(stream, streamLen, dst, cap, &written, &local)
		: Inflate_zlib(stream, streamLen, dst, cap, &written, &local);

	Bool good = !ok
		&& local.genericError == EGenericError_InvalidParameter
		&& local.errorSubId == wantSubId
		&& written <= cap;

	for(U64 k = cap; good && k < cap + 64; ++k)
		good = dst[k] == 0xA5;

	Test_assert(t, name, good);

	t->alloc->free(t->alloc->ptr, buf);
}

void Test_inflateRejects(Test *t) {

	//The generated bad fixtures: reserved block types, broken stored headers, invalid code
	// length tables, repeat overruns, truncations, bad zlib headers and Adler-32 trailers.
	for(U32 i = 0; i < inflateBadFixtureCount; ++i) {

		const InflateBadFixture *fx = &inflateBadFixtures[i];

		rejectRow(t, fx->name, fx->stream, fx->streamLen, fx->raw,
			fx->dstCap != 0 ? fx->dstCap : 4096, fx->errSubId
		);
	}
	//Hand-built rejects: the shapes a fixture file would carry only as opaque bytes, built here
	// so each row's intent is visible in the test.
	Buffer streamBuf = Buffer_createNull();
	Buffer outBuf = Buffer_createNull();

	if(!Test_assert(t, "alloc runtime buffers",
		t->alloc->alloc(t->alloc->ptr, INFLATE_REJECT_CAP, &streamBuf, &t->err)
		&& t->alloc->alloc(t->alloc->ptr, INFLATE_REJECT_CAP, &outBuf, &t->err)
	)) {

		t->alloc->free(t->alloc->ptr, streamBuf);
		t->alloc->free(t->alloc->ptr, outBuf);

		return;
	}

	U8 *stream = streamBuf.ptrNonConst;

	//Reserved length symbols: the fixed table gives 286 and 287 codes, the decoder must not.
	static const U32 reservedLits[2] = { 286, 287 };

	for(U32 r = 0; r < 2; ++r) {

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, reservedLits[r]);
		InflateWriter_fixedEnd(&w);

		const C8 *name = r == 0 ? "lit286" : "lit287";

		rejectRow(t, name, stream, w.len, true, 4096, 24);
	}

	//Reserved distance symbols: after a length symbol, distance codes 30 and 31 decode, but the
	// body must refuse them.
	static const U32 reservedDists[2] = { 30, 31 };

	for(U32 r = 0; r < 2; ++r) {

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'A');
		InflateWriter_fixedLit(&w, 257);    //length 3, so the next symbol is a distance
		InflateWriter_fixedDist(&w, reservedDists[r], 0, 0);
		InflateWriter_fixedEnd(&w);

		const C8 *name = r == 0 ? "dist30" : "dist31";

		rejectRow(t, name, stream, w.len, true, 4096, 27);
	}

	//Distance before output start: a length symbol with nothing written yet, then distance 1.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 257);    //length 3, so the next symbol is a distance
		InflateWriter_fixedDist(&w, 0, 0, 0);    //distance 1, but zero bytes are written
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "dist_before_output", stream, w.len, true, 4096, 29);
	}

	//Stored block longer than the input: LEN claims 100 bytes, only 10 are there.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_putBits(&w, 1, 1);            //BFINAL
		InflateWriter_putBits(&w, 0, 2);            //BTYPE stored
		InflateWriter_align(&w);
		InflateWriter_putBits(&w, 100, 16);         //LEN
		InflateWriter_putBits(&w, 100 ^ 0xFFFF, 16);    //NLEN

		for(U32 i = 0; i < 10; ++i)
			InflateWriter_putBits(&w, (U32) (i + 1), 8);

		rejectRow(t, "stored_exceeds_input", stream, w.len, true, 4096, 5);
	}

	//Short zlib stream: four bytes cannot hold a header and a checksum.
	{
		static const U8 shortStream[4] = { 0x78, 0x9C, 0x00, 0x00 };

		rejectRow(t, "short_zlib", shortStream, 4, false, 4096, 1);
	}

	//A valid zlib stream: header, one stored block holding "A", and the big-endian Adler-32
	// trailer directly behind the final block. The trailer must sit exactly where the block ends.
	{
		static const U8 payload[1] = { 'A' };
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_putBits(&w, 0x78, 8);    //zlib header
		InflateWriter_putBits(&w, 0x9C, 8);
		InflateWriter_storedBlock(&w, true, payload, 1);
		InflateWriter_putBits(&w, 0x00, 8);    //Adler-32 of "A", big-endian
		InflateWriter_putBits(&w, 0x42, 8);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);

		U64 written = 0;
		U8 *out = outBuf.ptrNonConst;

		const Bool ok = Inflate_zlib(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL)
			&& written == 1 && out[0] == 'A';

		Test_assert(t, "zlib_trailer_ok", ok);
	}

	//A junk byte between the final block and the trailer: the decoder reads the trailer from
	// right behind the block, so the shifted bytes fail the checksum.
	{
		static const U8 payload[1] = { 'A' };
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_putBits(&w, 0x78, 8);    //zlib header
		InflateWriter_putBits(&w, 0x9C, 8);
		InflateWriter_storedBlock(&w, true, payload, 1);
		InflateWriter_putBits(&w, 0x00, 8);    //junk where the trailer should start
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);

		rejectRow(t, "zlib_trailer_junk", stream, w.len, false, 4096, 6);
	}

	//Truncated fixed block: the second symbol's code is cut mid-way (bits 12-15 of a 7-bit
	// code, stream ends at 16 bits).
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 200);    //9-bit code, bits 3-11
		InflateWriter_fixedLit(&w, 260);    //7-bit code, bits 12-18
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "trunc_code", stream, 2, true, 4096, 22);
	}

	//Truncated length extra bits: six 9-bit literals fill bits 3-56, the symbol 269 code
	// completes at bit 63, and its two extra bits (64-65) never arrive (stream ends at 64 bits).
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		for(U32 i = 0; i < 6; ++i)
			InflateWriter_fixedLit(&w, 200);    //9-bit codes, bits 3-56
		InflateWriter_fixedLit(&w, 269);    //7-bit code, bits 57-63
		InflateWriter_putBits(&w, 1, 2);    //extra bits, bits 64-65
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "trunc_len_extra", stream, 8, true, 4096, 25);
	}

	//Truncated distance extra bits: after a length symbol, distance code 29 completes at bit 23
	// and its 13 extra bits never arrive (stream ends at 24 bits).
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 65);        //8-bit code, bits 3-10
		InflateWriter_fixedLit(&w, 257);       //length 3, 8-bit code, bits 11-18
		InflateWriter_fixedDist(&w, 29, 0x1FFF, 13);    //5-bit code, bits 19-23; extra 24-36
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "trunc_dist_extra", stream, 3, true, 4096, 28);
	}

	//A literal-only dynamic block: the distance table is all zeros, which is legal as long as no
	// match ever references it. Exercises the dynamic writer end to end.
	{
		U8 litLens[257] = {0};
		litLens[65] = 2;
		litLens[66] = 2;
		litLens[256] = 1;

		U8 clLens[19] = {0};
		clLens[2] = 1;
		clLens[1] = 2;
		clLens[18] = 3;
		clLens[0] = 3;

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_dynamicBegin(&w, true, 257, 1, clLens, 19);

		//lens expansion: 65 zeros, syms 65 and 66 at length 2, then 189 zeros (too long for one
		// 18-run, so 138 + 51), EOB at length 1, and the distance length 0.
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 54, 7);     //18-run of 65 zeros
		InflateWriter_dynamicCl(&w, clLens, 2);    //sym 65 -> length 2
		InflateWriter_dynamicCl(&w, clLens, 2);    //sym 66 -> length 2
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);    //18-run of 138 zeros
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 40, 7);     //18-run of 51 zeros (138 + 51 = 189)
		InflateWriter_dynamicCl(&w, clLens, 1);    //sym 256 -> length 1
		InflateWriter_dynamicCl(&w, clLens, 0);    //dist sym 0 -> length 0

		//body: "A", then end of block
		InflateWriter_dynamicSym(&w, litLens, 257, 65);
		InflateWriter_dynamicSym(&w, litLens, 257, 256);
		InflateWriter_align(&w);

		U64 written = 0;
		U8 *out = outBuf.ptrNonConst;

		const Bool ok = Inflate_inflate(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL)
			&& written == 1 && out[0] == 'A';

		Test_assert(t, "dynamic_lit_only", ok);
	}

	//A length symbol whose distance table is empty: the match must be refused as an invalid
	// distance code rather than decoded.
	{
		U8 litLens[258] = {0};
		litLens[65] = 2;
		litLens[256] = 1;
		litLens[257] = 2;

		U8 clLens[19] = {0};
		clLens[2] = 1;
		clLens[1] = 2;
		clLens[0] = 3;
		clLens[18] = 3;

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_dynamicBegin(&w, true, 258, 1, clLens, 19);

		//lens expansion: 65 zeros, sym 65 at length 2, then 190 zeros (138 + 52), EOB at length
		// 1, sym 257 at length 2, and the distance length 0.
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 54, 7);     //18-run of 65 zeros
		InflateWriter_dynamicCl(&w, clLens, 2);    //sym 65 -> length 2
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);    //18-run of 138 zeros
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 41, 7);     //18-run of 52 zeros (138 + 52 = 190)
		InflateWriter_dynamicCl(&w, clLens, 1);    //sym 256 -> length 1
		InflateWriter_dynamicCl(&w, clLens, 2);    //sym 257 -> length 2
		InflateWriter_dynamicCl(&w, clLens, 0);    //dist sym 0 -> length 0

		//body: length 3 (symbol 257, no extra bits), then the empty distance table is asked
		InflateWriter_dynamicSym(&w, litLens, 258, 257);
		InflateWriter_align(&w);

		rejectRow(t, "empty_dist_tree", stream, w.len, true, 4096, 26);
	}

	//A literal table missing the end-of-block symbol: the code set is complete on its own, but
	// without symbol 256 no block can ever end, so the dynamic header is refused outright.
	{
		//No body: the block is refused at the header, so only the code length table matters.
		U8 clLens[19] = {0};
		clLens[1] = 1;
		clLens[18] = 2;
		clLens[0] = 2;

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_dynamicBegin(&w, true, 257, 1, clLens, 19);

		//lens expansion: syms 0 and 1 at length 1, then 255 zeros (138 + 117), then dist 0.
		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);    //18-run of 138 zeros
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 106, 7);    //18-run of 117 zeros (138 + 117 = 255)
		InflateWriter_dynamicCl(&w, clLens, 0);    //dist sym 0 -> length 0

		rejectRow(t, "missing_eob", stream, w.len, true, 4096, 19);
	}

	//A skewed but complete code set: symbols of length 10, 11 and two of length 15 share one
	// primary prefix, so the decoder must use the second-level table; output compared byte for byte.
	{
		U8 litLens[257] = {0};

		for(U32 i = 0; i < 13; ++i)
			litLens[i] = (U8) (i + 2);    //syms 0..12 -> lengths 2..14
		litLens[13] = 15;
		litLens[14] = 15;
		litLens[256] = 1;

		U8 clLens[19] = {0};

		for(U32 s = 1; s < 16; ++s)
			clLens[s] = 4;    //16 cl symbols at length 4: complete
		clLens[18] = 4;

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_dynamicBegin(&w, true, 257, 12, clLens, 19);

		//lens expansion: raw lengths 2..14 for syms 0..12, two 15s, then 241 zeros (138 + 103),
		// EOB at length 1, and twelve distance zeros as one 18-run.
		for(U32 s = 2; s < 15; ++s)
			InflateWriter_dynamicCl(&w, clLens, s);    //raw 2..14
		InflateWriter_dynamicCl(&w, clLens, 15);    //sym 13 -> length 15
		InflateWriter_dynamicCl(&w, clLens, 15);    //sym 14 -> length 15
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);    //18-run of 138 zeros
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 92, 7);     //18-run of 103 zeros (138 + 103 = 241)
		InflateWriter_dynamicCl(&w, clLens, 1);    //sym 256 -> length 1
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 1, 7);     //18-run of 12 zeros (dist syms 0..11)

		//body: syms 13 and 14 (length-15 codes through the second-level table), then 5, then EOB
		InflateWriter_dynamicSym(&w, litLens, 257, 13);
		InflateWriter_dynamicSym(&w, litLens, 257, 14);
		InflateWriter_dynamicSym(&w, litLens, 257, 5);
		InflateWriter_dynamicSym(&w, litLens, 257, 256);
		InflateWriter_align(&w);

		U64 written = 0;
		U8 *out = outBuf.ptrNonConst;

		const Bool ok = Inflate_inflate(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL)
			&& written == 3 && out[0] == 13 && out[1] == 14 && out[2] == 5;

		Test_assert(t, "dynamic_skewed_code", ok);
	}

	//Null arguments: neither entry point may touch memory it cannot report through, and each
	// refusal must carry the null-pointer error code, the offending parameter and a message.
	{
		static const C8 *names[6] = {
			"inflate_null_src", "inflate_null_dst", "inflate_null_written",
			"zlib_null_src", "zlib_null_dst", "zlib_null_written"
		};
		static const U32 params[6] = { 0, 2, 4, 0, 2, 4 };

		U8 scratch[16] = {0};

		for(U32 r = 0; r < 6; ++r) {

			const Bool raw = r < 3;
			const U32 which = r % 3;
			U64 written = 0;
			Error e = {};

			const U8 *src = which == 0 ? NULL : scratch;
			U8 *dst = which == 1 ? NULL : scratch;
			U64 *writtenOut = which == 2 ? NULL : &written;

			const Bool ok = raw
				? !Inflate_inflate(src, 16, dst, 16, writtenOut, &e)
				: !Inflate_zlib(src, 16, dst, 16, writtenOut, &e);

			const Bool good = ok
				&& e.genericError == EGenericError_NullPointer
				&& e.paramId == params[r];

			Test_assert(t, names[r], good);
		}
	}

	//A null Error is accepted, on success and on failure alike: the return value carries the
	// outcome and the byte count still arrives through writtenOut.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'A');
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		U8 *out = outBuf.ptrNonConst;

		const Bool okSuccess = Inflate_inflate(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL)
			&& written == 1 && out[0] == 'A';

		const Bool okFailure = !Inflate_inflate(stream, w.len, out, 0, &written, NULL);

		Test_assert(t, "null error accepted", okSuccess && okFailure);
	}

	t->alloc->free(t->alloc->ptr, streamBuf);
	t->alloc->free(t->alloc->ptr, outBuf);
}
