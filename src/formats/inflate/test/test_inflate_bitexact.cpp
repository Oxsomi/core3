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

#include "types/base/c8.hpp"

namespace oxc { namespace c {
	#include "formats/inflate/inflate.h"
}}

//Big enough for every fixture and writer row below; the backing allocation stays inside our own
// memory so a hypothetical over-write trips the guard assert instead of the heap.
static const U64 INFLATE_TEST_CAP = 1024 * 1024;

//Deterministic filler for the writer rows: an LCG, so the suite needs no fixture bytes and every
// run builds the same streams.
static U8 lcgByte(U32 *seed) {
	*seed = *seed * 1664525 + 1013904223;
	return (U8) (*seed >> 16);
}

static Bool bytesEqual(const U8 *a, const U8 *b, U64 n) {
	return Buffer_eq(Buffer_createRefConst(a, n), Buffer_createRefConst(b, n));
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

	oxc::Buffer outBuf(*t->alloc);

	if(!Test_assert(t, "alloc out", outBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err)))
		return;

	U8 *out = outBuf.handle().ptrNonConst;

	for(U32 i = 0; i < inflateFixtureCount; ++i) {

		const InflateFixture *fx = &inflateFixtures[i];
		U64 written = 0;
		Error local = {};

		const U64 cap = fx->dstCap != 0 ? fx->dstCap : fx->expectLen + 64;

		Test_assert(t, fx->name, fxInflate(fx, out, cap, &written, &local) && expectMatches(fx, out, written));
	}
}

//Hand-built stored, fixed and multi-block streams round-trip byte for byte, including a
// length-258 match at every copy distance and an empty fixed block.
void Test_inflateWriterRows(Test *t) {

	oxc::Buffer streamBuf(*t->alloc);
	oxc::Buffer outBuf(*t->alloc);
	oxc::Buffer patBuf(*t->alloc);

	if(!Test_assert(t, "alloc buffers",
		streamBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err) &&
		outBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err) &&
		patBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err)
	))
		return;

	U8 *stream = streamBuf.handle().ptrNonConst;
	U8 *out = outBuf.handle().ptrNonConst;
	U8 *pattern = patBuf.handle().ptrNonConst;

	U32 seed = 12345;

	for(U64 i = 0; i < 33100; ++i)
		pattern[i] = lcgByte(&seed);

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
				Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
				written == 1000 && bytesEqual(out, pattern, 1000)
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

			ok = ok && bytesEqual(out, pattern, 500);

			//out[500..502] are the literals, then the match cycles them for 258 bytes.
			static const U8 head[3] = {'a', 'b', 'c'};

			for(U64 i = 0; ok && i < 258; ++i)
				ok = out[503 + i] == head[i % 3];

			ok = ok && out[500] == 'a' && out[501] == 'b' && out[502] == 'c';
		}

		Test_assert(t, "multi_block", ok);
	}

	//The second fixed block must survive a change of tables.
	static const C8 *const cases[] = { "dynamic_then_fixed", "fixed_dynamic_fixed", "len258_dist3" };

	for(U32 i = 0; i < 3; ++i) {

		InflateWriter w{};
		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);

		if(i == 1) {
			InflateWriter_fixedBegin(&w, false);
			InflateWriter_fixedLit(&w, 'q');
			InflateWriter_fixedLit(&w, 256);
		}

		if(i != 2)
			InflateWriter_literalBlock(&w, false, true);

		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'x');
		InflateWriter_fixedLit(&w, 'y');
		InflateWriter_fixedLit(&w, 'z');
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 2, 0, 0);
		InflateWriter_fixedEnd(&w);

		const U64 prefix = i == 2 ? 0 : i + 2;
		U64 written = 0;
		Error local = Error_none();
		Bool ok = !w.overflow && Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
			written == prefix + 261 && (!prefix || bytesEqual(out, (const U8*) "qAB" + (3 - prefix), prefix));

		for(U64 j = 0; ok && j < 261; ++j)
			ok = out[prefix + j] == "xyz"[j % 3];

		Test_assert(t, cases[i], ok);
	}

	//Length 258 at distances 16 and 4..7, length 20 at distance 9: the 8-byte chunk copy with
	// a chunk ending mid-match, and the byte-loop copy just below the threshold.
	{
		static const C8 *const names[] = { "dist16", "dist9", "dist4", "dist5", "dist6", "dist7" };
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
			Bool ok = !w.overflow;

			if(ok)
				ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
					written == dist + length;

			//The match replays the prefix: out[dist + k] == out[k], i.e. pattern[k mod dist].
			for(U64 i = dist; ok && i < dist + length; ++i)
				ok = out[i] == pattern[i % dist];

			Test_assert(t, names[r], ok);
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
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
				written == 33026;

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
			!w.overflow &&
			Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
			written == 0
		);
	}
}

//One capacity row: decode into a cap-sized buffer with a guard region behind it; on failure the
// error kind and subId are checked, the guard must stay untouched and written must equal wantWritten.
static void capacityRow(
	Test *t,
	const C8 *name,
	const U8 *stream,
	U64 streamLen,
	U64 cap,
	Bool wantOk,
	U32 wantSubId,
	U64 wantWritten
) {

	oxc::Buffer buf(*t->alloc);

	if(!Test_assert(t, name, buf.createUninitializedBytes(cap + 64, &t->err)))
		return;

	U8 *dst = buf.handle().ptrNonConst;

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
}

//Capacity edges: an exactly-sized buffer succeeds, one byte short fails with the whole stored
// block refused, and literal/match overflow stops at the cap reporting bytes-before-failure.
void Test_inflateCapacityEdges(Test *t) {

	oxc::Buffer streamBuf(*t->alloc);
	oxc::Buffer outBuf(*t->alloc);

	if(!Test_assert(t, "alloc buffers",
		streamBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err) &&
		outBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err)
	))
		return;

	U8 *stream = streamBuf.handle().ptrNonConst;
	U8 *out = outBuf.handle().ptrNonConst;

	U8 data[1000];

	U32 seed = 12345;

	for(U64 i = 0; i < 1000; ++i)
		data[i] = lcgByte(&seed);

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
			!fxLiteral && !inflateFixtures[i].raw &&
			inflateFixtures[i].expectKind == InflateExpect_Bytes &&
			inflateFixtures[i].expectLen >= 1000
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

			Test_assert(t, fx->name, fails == 0);
		}
	}
}
