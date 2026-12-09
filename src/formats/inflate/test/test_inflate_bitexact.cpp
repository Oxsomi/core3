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

//formats/inflate/test/test_inflate_bitexact.cpp
//Generated fixtures must inflate byte-for-byte; writer round-trips and capacity edges too.

#include "test_inflate_shared.h"
#include "formats/inflate/inflate.h"
#include "types/base/error.h"
#include "types/base/buffer_base.h"
#include "types/base/allocator.h"

//Big enough for every fixture and writer row below; the backing allocation stays inside our own
// memory so a hypothetical over-write trips the guard assert instead of the heap.
#define INFLATE_TEST_CAP (1024 * 1024)

//Deterministic filler for the writer rows: an LCG, so the suite needs no fixture bytes and every
// run builds the same streams.
static U32 s_lcgState = 12345;

static U8 lcgByte() {

	s_lcgState = s_lcgState * 1664525 + 1013904223;

	return (U8) (s_lcgState >> 16);
}

static Bool bytesEqual(const U8 *a, const U8 *b, U64 n) {

	for(U64 k = 0; k < n; ++k) {

		if(a[k] != b[k])
			return false;
	}

	return true;
}

//Feeds a good fixture through the entry point its raw flag names.
static Bool fxInflate(const InflateFixture *fx, U8 *out, U64 cap, U64 *written, Error *e_rr) {

	if(fx->raw)
		return Inflate_inflate(fx->stream, fx->streamLen, out, cap, written, e_rr);

	return Inflate_zlib(fx->stream, fx->streamLen, out, cap, written, e_rr);
}

//Checks the decoded bytes against the row's expected shape.
static Bool expectMatches(const InflateFixture *fx, const U8 *out, U64 written) {

	if(written != fx->expectLen)
		return false;

	if(fx->expectKind == InflateExpect_Repeat) {

		for(U64 k = 0; k < written; ++k) {

			if(out[k] != fx->repeatByte)
				return false;
		}

		return true;
	}

	return bytesEqual(out, fx->expect, written);
}

void Test_inflateBitExact(Test *t) {

	Buffer outBuf = Buffer_createNull();

	if(!Test_assert(t, "alloc out", t->alloc->alloc(t->alloc->ptr, INFLATE_TEST_CAP, &outBuf, &t->err)))
		return;

	U8 *out = outBuf.ptrNonConst;

	for(U32 i = 0; i < inflateFixtureCount; ++i) {

		const InflateFixture *fx = &inflateFixtures[i];
		U64 written = 0;
		Error local = {};

		const U64 cap = fx->dstCap != 0 ? fx->dstCap : fx->expectLen + 64;

		if(!Test_assert(t, fx->name, fxInflate(fx, out, cap, &written, &local)))
			continue;

		if(!Test_assert(t, fx->name, written == fx->expectLen))
			continue;

		Test_assert(t, fx->name, expectMatches(fx, out, written));
	}

	t->alloc->free(t->alloc->ptr, outBuf);
}

//Hand-built stored, fixed and multi-block streams round-trip byte for byte, including a
// length-258 match at every copy distance and an empty fixed block.
void Test_inflateWriterRows(Test *t) {

	Buffer streamBuf = Buffer_createNull();
	Buffer outBuf = Buffer_createNull();
	Buffer patBuf = Buffer_createNull();

	if(!Test_assert(t, "alloc buffers",
		t->alloc->alloc(t->alloc->ptr, INFLATE_TEST_CAP, &streamBuf, &t->err)
		&& t->alloc->alloc(t->alloc->ptr, INFLATE_TEST_CAP, &outBuf, &t->err)
		&& t->alloc->alloc(t->alloc->ptr, INFLATE_TEST_CAP, &patBuf, &t->err)
	)) {

		t->alloc->free(t->alloc->ptr, streamBuf);
		t->alloc->free(t->alloc->ptr, outBuf);

		return;
	}

	U8 *stream = streamBuf.ptrNonConst;
	U8 *out = outBuf.ptrNonConst;
	U8 *pattern = patBuf.ptrNonConst;

	for(U64 i = 0; i < 33100; ++i)
		pattern[i] = lcgByte();

	//Stored round trip: 1000 pseudo-random bytes through a stored block.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_storedBlock(&w, true, pattern, 1000);

		U64 written = 0;
		Error local = {};

		const Bool built = Test_assert(t, "stored_roundtrip build", !w.overflow);

		if(built)
			Test_assert(t, "stored_roundtrip",
				Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local)
				&& written == 1000 && bytesEqual(out, pattern, 1000)
			);
	}

	//Multi-block stream: a non-final stored block followed by a final fixed block with a match.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_storedBlock(&w, false, pattern, 500);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'a');
		InflateWriter_fixedLit(&w, 'b');
		InflateWriter_fixedLit(&w, 'c');
		InflateWriter_fixedLit(&w, 285);    //length 258
		InflateWriter_fixedDist(&w, 2, 0, 0);    //distance 3
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = {};
		Bool ok = Test_assert(t, "multi_block build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) && written == 761;

			for(U64 i = 0; ok && i < 500; ++i)
				ok = out[i] == pattern[i];

			//out[500..502] are the literals, then the match cycles them for 258 bytes.
			static const U8 head[3] = {'a', 'b', 'c'};

			for(U64 i = 0; ok && i < 258; ++i)
				ok = out[503 + i] == head[i % 3];

			ok = ok && out[500] == 'a' && out[501] == 'b' && out[502] == 'c';
		}

		Test_assert(t, "multi_block", ok);
	}

	//A non-final dynamic block followed by a final fixed block: the dynamic tables must not
	// leak into the fixed block that follows, the order zlib emits after a full flush.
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

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_dynamicBegin(&w, false, 257, 1, clLens, 19);

		//lens expansion: 65 zeros, syms 65 and 66 at length 2, 189 zeros (138 + 51),
		// EOB at length 1, and the distance length 0.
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

		//Dynamic block body: "A", "B", end of block; no alignment, the fixed header follows.
		InflateWriter_dynamicSym(&w, litLens, 257, 65);
		InflateWriter_dynamicSym(&w, litLens, 257, 66);
		InflateWriter_dynamicSym(&w, litLens, 257, 256);

		//Final fixed block: three literals, then a length-258 match at distance 3.
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'x');
		InflateWriter_fixedLit(&w, 'y');
		InflateWriter_fixedLit(&w, 'z');
		InflateWriter_fixedLit(&w, 285);    //length 258
		InflateWriter_fixedDist(&w, 2, 0, 0);    //distance 3
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = {};
		Bool ok = Test_assert(t, "dynamic_then_fixed build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local)
				&& written == 263;

			//'A', 'B' from the dynamic block, then "xyz"; the match replays it, so
			// out[2 + k] == "xyz"[k % 3] over the remaining 261 bytes.
			static const U8 head[3] = {'x', 'y', 'z'};

			ok = ok && out[0] == 'A' && out[1] == 'B';

			for(U64 i = 2; ok && i < 263; ++i)
				ok = out[i] == head[(i - 2) % 3];
		}

		Test_assert(t, "dynamic_then_fixed", ok);
	}

	//Fixed, dynamic, fixed in one stream: the fixed pair the first block built must survive the
	// dynamic block's tables and decode the last block byte for byte.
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

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_fixedBegin(&w, false);
		InflateWriter_fixedLit(&w, 'q');

		//EOB only, no alignment: a Huffman block's successor header follows at once, and
		// alignment only belongs before stored blocks or at the very end of the stream.
		InflateWriter_fixedLit(&w, 256);

		InflateWriter_dynamicBegin(&w, false, 257, 1, clLens, 19);

		//lens expansion: 65 zeros, syms 65 and 66 at length 2, 189 zeros (138 + 51),
		// EOB at length 1, and the distance length 0.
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

		//Dynamic block body: "A", "B", end of block; the fixed header follows at once.
		InflateWriter_dynamicSym(&w, litLens, 257, 65);
		InflateWriter_dynamicSym(&w, litLens, 257, 66);
		InflateWriter_dynamicSym(&w, litLens, 257, 256);

		//Final fixed block: three literals, then a length-258 match at distance 3.
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'x');
		InflateWriter_fixedLit(&w, 'y');
		InflateWriter_fixedLit(&w, 'z');
		InflateWriter_fixedLit(&w, 285);    //length 258
		InflateWriter_fixedDist(&w, 2, 0, 0);    //distance 3
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = {};
		Bool ok = Test_assert(t, "fixed_dynamic_fixed build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local)
				&& written == 264;

			//'q' from the first fixed block, "AB" from the dynamic one, then "xyz";
			//out[3 + k] == "xyz"[k % 3] over the remaining 261 bytes.
			static const U8 head[3] = {'x', 'y', 'z'};

			ok = ok && out[0] == 'q' && out[1] == 'A' && out[2] == 'B';

			for(U64 i = 3; ok && i < 264; ++i)
				ok = out[i] == head[(i - 3) % 3];
		}

		Test_assert(t, "fixed_dynamic_fixed", ok);
	}

	//Length 258 at distance 3: the byte-loop copy path (dist < 8) over a maximal match.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'x');
		InflateWriter_fixedLit(&w, 'y');
		InflateWriter_fixedLit(&w, 'z');
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 2, 0, 0);
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = {};
		Bool ok = Test_assert(t, "len258_dist3 build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) && written == 261;

			for(U64 i = 0; ok && i < 261; ++i)
				ok = out[i] == "xyz"[i % 3];
		}

		Test_assert(t, "len258_dist3", ok);
	}

	//Length 258 at distances 16 and 4..7, length 20 at distance 9: the 8-byte chunk copy with
	// a chunk ending mid-match, and the byte-loop copy just below the threshold.
	{
		static const U64 dists[6] = { 16, 9, 4, 5, 6, 7 };
		static const U32 distSyms[6] = { 7, 6, 3, 4, 4, 5 };
		static const U32 distExtras[6] = { 3, 0, 0, 0, 1, 0 };
		static const U32 distExtraBits[6] = { 2, 2, 0, 1, 1, 1 };
		static const U64 lengths[6] = { 258, 20, 258, 258, 258, 258 };

		for(U32 r = 0; r < 6; ++r) {

			const U64 dist = dists[r];
			const U64 length = lengths[r];

			InflateWriter w = {0};

			InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
			InflateWriter_fixedBegin(&w, true);

			for(U64 i = 0; i < dist; ++i)
				InflateWriter_fixedLit(&w, pattern[i]);

			//Length 258 is symbol 285 with no extra bits; length 20 is symbol 269 (base 19)
			// with two extra bits carrying the value 1.
			if(length == 258)
				InflateWriter_fixedLit(&w, 285);
			else {
				InflateWriter_fixedLit(&w, 269);
				InflateWriter_putBits(&w, 1, 2);
			}

			InflateWriter_fixedDist(&w, distSyms[r], distExtras[r], distExtraBits[r]);
			InflateWriter_fixedEnd(&w);

			U64 written = 0;
			Error local = {};
			Bool ok = Test_assert(t, "dist_chunks build", !w.overflow);

			if(ok)
				ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local)
					&& written == dist + length;

			//The match replays the prefix: out[dist + k] == out[k], i.e. pattern[k mod dist].
			for(U64 i = dist; ok && i < dist + length; ++i)
				ok = out[i] == pattern[i % dist];

			Test_assert(t, "dist_chunks", ok);
		}
	}

	//Length 258 at distance 1: a fully self-overlapping run through the byte loop.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'A');
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 0, 0, 0);
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = {};
		Bool ok = Test_assert(t, "dist1 build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) && written == 259;

			for(U64 i = 0; ok && i < 259; ++i)
				ok = out[i] == 'A';
		}

		Test_assert(t, "dist1", ok);
	}

	//Maximum distance: 32768 stored bytes, then a 258-long match at distance 32768.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_storedBlock(&w, false, pattern, 32768);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 29, 8191, 13);    //24577 + 8191 = distance 32768
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = {};
		Bool ok = Test_assert(t, "dist32768 build", !w.overflow);

		if(ok)
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local)
				&& written == 33026;

		for(U64 i = 0; ok && i < 33026; ++i)
			ok = out[i] == pattern[i % 32768];

		Test_assert(t, "dist32768", ok);
	}

	//Empty fixed block: BFINAL, BTYPE 01, end-of-block, alignment - zero bytes out.
	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedEnd(&w);

		U64 written = 12345;
		Error local = {};

		Test_assert(t, "empty_fixed",
			!w.overflow
			&& Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local)
			&& written == 0
		);
	}

	t->alloc->free(t->alloc->ptr, streamBuf);
	t->alloc->free(t->alloc->ptr, outBuf);
	t->alloc->free(t->alloc->ptr, patBuf);
}

//One capacity row: decode into a cap-sized buffer with a guard region behind it; on failure the
// error kind and subId are checked, the guard must stay untouched and written must equal wantWritten.
static void capacityRow(Test *t, const C8 *name, const U8 *stream, U64 streamLen,
	U64 cap, Bool wantOk, U32 wantSubId, U64 wantWritten) {

	Buffer buf = Buffer_createNull();

	if(!Test_assert(t, name, t->alloc->alloc(t->alloc->ptr, cap + 64, &buf, &t->err)))
		return;

	U8 *dst = buf.ptrNonConst;

	for(U64 i = 0; i < cap; ++i)
		dst[i] = 0;

	for(U64 i = cap; i < cap + 64; ++i)
		dst[i] = 0xA5;

	U64 written = 0;
	Error local = {};

	const Bool ok = Inflate_inflate(stream, streamLen, dst, cap, &written, &local);

	Bool good = ok == wantOk;

	if(good && !wantOk)
		good = local.genericError == EGenericError_InvalidParameter && local.errorSubId == wantSubId;

	if(good)
		good = written == wantWritten;

	for(U64 i = cap; good && i < cap + 64; ++i)
		good = dst[i] == 0xA5;

	Test_assert(t, name, good);

	t->alloc->free(t->alloc->ptr, buf);
}

//Capacity edges: an exactly-sized buffer succeeds, one byte short fails with the whole stored
// block refused, and literal/match overflow stops at the cap reporting bytes-before-failure.
void Test_inflateCapacityEdges(Test *t) {

	Buffer streamBuf = Buffer_createNull();
	Buffer outBuf = Buffer_createNull();

	if(!Test_assert(t, "alloc buffers",
		t->alloc->alloc(t->alloc->ptr, INFLATE_TEST_CAP, &streamBuf, &t->err)
		&& t->alloc->alloc(t->alloc->ptr, INFLATE_TEST_CAP, &outBuf, &t->err)
	)) {

		t->alloc->free(t->alloc->ptr, streamBuf);

		return;
	}

	U8 *stream = streamBuf.ptrNonConst;
	U8 *out = outBuf.ptrNonConst;

	U8 data[1000];

	for(U64 i = 0; i < 1000; ++i)
		data[i] = lcgByte();

	InflateWriter w = {0};

	InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
	InflateWriter_storedBlock(&w, true, data, 1000);

	capacityRow(t, "exact_fit", stream, w.len, 1000, true, 0, 1000);
	capacityRow(t, "limit_minus_1", stream, w.len, 999, false, 6, 0);

	//Literal overflow: 200 literals into a 100-byte buffer stops at the cap.
	InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
	InflateWriter_fixedBegin(&w, true);

	for(U32 i = 0; i < 200; ++i)
		InflateWriter_fixedLit(&w, 'A');

	InflateWriter_fixedEnd(&w);

	capacityRow(t, "literal_overflow", stream, w.len, 100, false, 23, 100);

	//Match overflow: the whole copy is bounds-checked once, so none of the match is written.
	InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
	InflateWriter_fixedBegin(&w, true);
	InflateWriter_fixedLit(&w, 'A');
	InflateWriter_fixedLit(&w, 285);
	InflateWriter_fixedDist(&w, 0, 0, 0);
	InflateWriter_fixedEnd(&w);

	capacityRow(t, "match_overflow", stream, w.len, 1, false, 30, 1);

	//Growing too-small caps over a match-heavy and a literal-heavy fixture.
	const InflateFixture *fxMatch = NULL, *fxLiteral = NULL;

	for(U32 i = 0; i < inflateFixtureCount; ++i) {

		if(!fxMatch && inflateFixtures[i].expectKind == InflateExpect_Repeat)
			fxMatch = &inflateFixtures[i];

		if (
			!fxLiteral && !inflateFixtures[i].raw
			&& inflateFixtures[i].expectKind == InflateExpect_Bytes
			&& inflateFixtures[i].expectLen >= 1000
		)
			fxLiteral = &inflateFixtures[i];
	}

	if(Test_assert(t, "found bound fixtures", fxMatch != NULL && fxLiteral != NULL)) {

		for(U32 f = 0; f < 2; ++f) {

			const InflateFixture *fx = f == 0 ? fxMatch : fxLiteral;
			U64 fails = 0;

			for(U64 cap = 1; cap < fx->expectLen && cap < 4096; cap = cap * 3 + 1) {

				U64 written = 0;
				Error local = {};

				const Bool ok = fxInflate(fx, out, cap, &written, &local);

				//Expected: refusal, with written within the cap and below the full length.
				fails += (ok || written > cap) ? 1 : 0;
			}

			Test_assert(t, "too-small rejected", fails == 0);
		}
	}

	t->alloc->free(t->alloc->ptr, streamBuf);
	t->alloc->free(t->alloc->ptr, outBuf);
}
