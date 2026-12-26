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

static const U64 INFLATE_TEST_CAP = (1024 * 1024);

static Bool fxInflate(const InflateFixture *fx, U8 *out, U64 cap, U64 *written, Error *e_rr) {
	if(fx->raw)
		return Inflate_inflate(fx->stream, fx->streamLen, out, cap, written, e_rr);
	return Inflate_zlib(fx->stream, fx->streamLen, out, cap, written, e_rr);
}

static Bool expectMatches(const InflateFixture *fx, const U8 *out, U64 written) {

	if(written != fx->expectLen)
		return false;

	if(fx->expectKind == InflateExpect_Repeat) {

		for(U64 k = 0; k < written; ++k)
			if(out[k] != fx->repeatByte)
				return false;

		return true;
	}

	return Buffer_eq(Buffer_createRefConst(out, written), Buffer_createRefConst(fx->expect, written));
}

void Test_inflateBitExact(Test *t) {

	Test_setModule(t, "Inflate/BitExact");

	oxc::Buffer outBuf(*t->alloc);

	if(!Test_assert(t, "alloc out", outBuf.createUninitializedBytes(INFLATE_TEST_CAP, &t->err)))
		return;

	U8 *out = outBuf.handle().ptrNonConst;

	for(U32 i = 0; i < inflateFixtureCount; ++i) {

		const InflateFixture *fx = &inflateFixtures[i];
		U64 written = 0;
		Error local = Error_none();

		const U64 cap = fx->dstCap != 0 ? fx->dstCap : fx->expectLen + 64;

		Test_assert(t, fx->name, fxInflate(fx, out, cap, &written, &local) && expectMatches(fx, out, written));
	}
}

void Test_inflateWriterRows(Test *t) {

	Test_setModule(t, "Inflate/WriterRows");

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
		pattern[i] = (U8) Random_nextInt(&seed, 256);

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_storedBlock(&w, true, pattern, 1000);

		U64 written = 0;
		Error local = Error_none();

		const Bool built = Test_assert(t, "stored_roundtrip build", !w.overflow);

		if(built)
			Test_assert(t, "stored_roundtrip",
				Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
				written == 1000 &&
				Buffer_eq(Buffer_createRefConst(out, 1000), Buffer_createRefConst(pattern, 1000))
			);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_storedBlock(&w, false, pattern, 500);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'a');
		InflateWriter_fixedLit(&w, 'b');
		InflateWriter_fixedLit(&w, 'c');
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 2, 0, 0);
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = Error_none();
		Bool ok = Test_assert(t, "multi_block build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) && written == 761;

			ok = ok && Buffer_eq(Buffer_createRefConst(out, 500), Buffer_createRefConst(pattern, 500));

			static const U8 head[3] = {'a', 'b', 'c'};

			for(U64 i = 0; ok && i < 258; ++i)
				ok = out[503 + i] == head[i % 3];

			ok = ok && out[500] == 'a' && out[501] == 'b' && out[502] == 'c';
		}

		Test_assert(t, "multi_block", ok);
	}

	for(U32 prefix = 0; prefix <= 1; ++prefix) {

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

		if(prefix) {
			InflateWriter_fixedBegin(&w, false);
			InflateWriter_fixedLit(&w, 'q');
			InflateWriter_fixedLit(&w, 256);
		}

		InflateWriter_dynamicBegin(&w, false, 257, 1, clLens, 19);

		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 54, 7);
		InflateWriter_dynamicCl(&w, clLens, 2);
		InflateWriter_dynamicCl(&w, clLens, 2);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 40, 7);
		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 0);

		InflateWriter_dynamicSym(&w, litLens, 257, 65);
		InflateWriter_dynamicSym(&w, litLens, 257, 66);
		InflateWriter_dynamicSym(&w, litLens, 257, 256);

		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'x');
		InflateWriter_fixedLit(&w, 'y');
		InflateWriter_fixedLit(&w, 'z');
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 2, 0, 0);
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = Error_none();

		Bool ok = !w.overflow && Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
			written == 263 + prefix && (!prefix || out[0] == 'q') && out[prefix] == 'A' && out[prefix + 1] == 'B';

		for(U64 i = 0; ok && i < 261; ++i)
			ok = out[2 + prefix + i] == "xyz"[i % 3];

		Test_assert(t, prefix ? "fixed_dynamic_fixed" : "dynamic_then_fixed", ok);
	}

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
		Error local = Error_none();
		Bool ok = Test_assert(t, "len258_dist3 build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) && written == 261;
			for(U64 i = 0; ok && i < 261; ++i)
				ok = out[i] == "xyz"[i % 3];
		}

		Test_assert(t, "len258_dist3", ok);
	}

	{
		static const C8 *const names[6] = { "dist16", "dist9", "dist4", "dist5", "dist6", "dist7" };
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

			if(length == 258)
				InflateWriter_fixedLit(&w, 285);

			else {
				InflateWriter_fixedLit(&w, 269);
				InflateWriter_putBits(&w, 1, 2);
			}

			InflateWriter_fixedDist(&w, distSyms[r], distExtras[r], distExtraBits[r]);
			InflateWriter_fixedEnd(&w);

			U64 written = 0;
			Error local = Error_none();
			Bool ok = !w.overflow;

			if(ok)
				ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
					written == dist + length;

			for(U64 i = dist; ok && i < dist + length; ++i)
				ok = out[i] == pattern[i % dist];

			Test_assert(t, names[r], ok);
		}
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'A');
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 0, 0, 0);
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = Error_none();
		Bool ok = Test_assert(t, "dist1 build", !w.overflow);

		if(ok) {
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) && written == 259;
			for(U64 i = 0; ok && i < 259; ++i)
				ok = out[i] == 'A';
		}

		Test_assert(t, "dist1", ok);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_storedBlock(&w, false, pattern, 32768);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 285);
		InflateWriter_fixedDist(&w, 29, 8191, 13);
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		Error local = Error_none();
		Bool ok = Test_assert(t, "dist32768 build", !w.overflow);

		if(ok)
			ok = Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
				written == 33026;

		for(U64 i = 0; ok && i < 33026; ++i)
			ok = out[i] == pattern[i % 32768];

		Test_assert(t, "dist32768", ok);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedEnd(&w);

		U64 written = 12345;
		Error local = Error_none();

		Test_assert(t, "empty_fixed",
			!w.overflow &&
			Inflate_inflate(stream, w.len, out, INFLATE_TEST_CAP, &written, &local) &&
			written == 0
		);
	}
}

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
	Error local = Error_none();

	const Bool ok = Inflate_inflate(stream, streamLen, dst, cap, &written, &local);

	Bool good = ok == wantOk;

	if(good && !wantOk)
		good = local.genericError == EGenericError_InvalidParameter && local.paramId == 0 &&
			local.errorSubId == wantSubId;

	if(good)
		good = written == wantWritten;

	for(U64 i = cap; good && i < cap + 64; ++i)
		good = dst[i] == 0xA5;

	Test_assert(t, name, good);
}

void Test_inflateCapacityEdges(Test *t) {

	Test_setModule(t, "Inflate/CapacityEdges");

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
		data[i] = (U8) Random_nextInt(&seed, 256);

	InflateWriter w = {0};

	InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
	InflateWriter_storedBlock(&w, true, data, 1000);

	capacityRow(t, "exact_fit", stream, w.len, 1000, true, 0, 1000);
	capacityRow(t, "limit_minus_1", stream, w.len, 999, false, 6, 0);

	InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
	InflateWriter_fixedBegin(&w, true);

	for(U32 i = 0; i < 200; ++i)
		InflateWriter_fixedLit(&w, 'A');

	InflateWriter_fixedEnd(&w);

	capacityRow(t, "literal_overflow", stream, w.len, 100, false, 23, 100);

	InflateWriter_init(&w, stream, INFLATE_TEST_CAP);
	InflateWriter_fixedBegin(&w, true);
	InflateWriter_fixedLit(&w, 'A');
	InflateWriter_fixedLit(&w, 285);
	InflateWriter_fixedDist(&w, 0, 0, 0);
	InflateWriter_fixedEnd(&w);

	capacityRow(t, "match_overflow", stream, w.len, 1, false, 30, 1);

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
				Error local = Error_none();

				const Bool ok = fxInflate(fx, out, cap, &written, &local);

				fails += ok || written > cap || local.genericError != EGenericError_InvalidParameter ||
					local.paramId != 0 || (local.errorSubId != 23 && local.errorSubId != 30);
			}

			Test_assert(t, fx->name, fails == 0);
		}
	}
}
