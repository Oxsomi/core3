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

static const U64 INFLATE_REJECT_CAP = (64 * 1024);

//Run one reject row: decode into a buffer with a guard
// region behind it, and assert the exact subId plus an untouched guard.
static void rejectRow(
	Test *t,
	const C8 *name,
	const U8 *stream,
	U64 streamLen,
	Bool raw,
	U64 cap,
	U32 wantSubId
) {

	oxc::Buffer buf(*t->alloc);

	if(!Test_assert(t, name, buf.createUninitializedBytes(cap + 64, &t->err)))
		return;

	U8 *dst = buf.handle().ptrNonConst;

	for(U64 k = cap; k < cap + 64; ++k)
		dst[k] = 0xA5;

	U64 written = 0;
	Error local = Error_none();

	const Bool ok = raw
		? Inflate_inflate(stream, streamLen, dst, cap, &written, &local)
		: Inflate_zlib(stream, streamLen, dst, cap, &written, &local);

	Bool good = !ok &&
		local.genericError == EGenericError_InvalidParameter && local.paramId == 0 &&
		local.errorSubId == wantSubId &&
		written <= cap;

	for(U64 k = cap; good && k < cap + 64; ++k)
		good = dst[k] == 0xA5;

	Test_assert(t, name, good);
}

void Test_inflateRejects(Test *t) {

	Test_setModule(t, "Inflate/Rejects");

	for(U32 i = 0; i < inflateBadFixtureCount; ++i) {

		const InflateBadFixture *fx = &inflateBadFixtures[i];

		rejectRow(t, fx->name, fx->stream, fx->streamLen, fx->raw,
			fx->dstCap != 0 ? fx->dstCap : 4096, fx->errSubId
		);
	}

	oxc::Buffer streamBuf(*t->alloc);
	oxc::Buffer outBuf(*t->alloc);

	if(!Test_assert(t, "alloc runtime buffers",
		streamBuf.createUninitializedBytes(INFLATE_REJECT_CAP, &t->err) &&
		outBuf.createUninitializedBytes(INFLATE_REJECT_CAP, &t->err)
	))
		return;

	U8 *stream = streamBuf.handle().ptrNonConst;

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

	static const U32 reservedDists[2] = { 30, 31 };

	for(U32 r = 0; r < 2; ++r) {

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'A');
		InflateWriter_fixedLit(&w, 257);
		InflateWriter_fixedDist(&w, reservedDists[r], 0, 0);
		InflateWriter_fixedEnd(&w);

		const C8 *name = r == 0 ? "dist30" : "dist31";

		rejectRow(t, name, stream, w.len, true, 4096, 27);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 257);
		InflateWriter_fixedDist(&w, 0, 0, 0);
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "dist_before_output", stream, w.len, true, 4096, 29);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_putBits(&w, 1, 1);
		InflateWriter_putBits(&w, 0, 2);
		InflateWriter_align(&w);
		InflateWriter_putBits(&w, 100, 16);
		InflateWriter_putBits(&w, 100 ^ 0xFFFF, 16);

		for(U32 i = 0; i < 10; ++i)
			InflateWriter_putBits(&w, (U32) (i + 1), 8);

		rejectRow(t, "stored_exceeds_input", stream, w.len, true, 4096, 5);
	}

	//Dynamic headers and code length runs that are refused. The code length code is the two symbols at
	// one bit each, out of 16, 17, 18 and 0; a row with a length stops the stream there.

	{
		static const struct {
			const C8 *name;
			U32 hlit, clA, clB;
			struct { U32 sym, extra, extraBits; } ops[3];
			U32 opCount;
			U64 streamLen;      //0 for everything written
			U32 subId;
		} rows[] = {
			{ "dyn_too_large", 287, 0, 18, {}, 0, 0, 8 },
			{ "dyn_trunc_cl_table", 257, 0, 18, {}, 0, 3, 9 },
			{ "dyn_trunc_cl_symbol", 257, 0, 18, { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } }, 3, 0, 11 },
			{ "dyn_trunc_repeat", 257, 0, 16, { { 0, 0, 0 }, { 16, 0, 0 } }, 2, 0, 13 },
			{ "dyn_trunc_zero_repeat", 257, 0, 17, { { 17, 0, 0 } }, 1, 0, 15 },
			{ "dyn_zero_repeat_overflow", 257, 17, 18, { { 18, 127, 7 }, { 18, 107, 7 }, { 17, 0, 3 } }, 3, 0, 16 },
			{ "dyn_trunc_long_zero_repeat", 257, 0, 18, { { 18, 0, 0 } }, 1, 0, 17 },
			{ "dyn_long_zero_repeat_overflow", 257, 0, 18, { { 18, 127, 7 }, { 18, 127, 7 } }, 2, 0, 18 }
		};

		for(const auto &row : rows) {

			U8 clLens[19] = {0};
			clLens[row.clA] = 1;
			clLens[row.clB] = 1;

			InflateWriter w = {0};

			InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
			InflateWriter_dynamicBegin(&w, true, row.hlit, 1, clLens, 4);

			for(U32 i = 0; i < row.opCount; ++i) {
				InflateWriter_dynamicCl(&w, clLens, row.ops[i].sym);
				InflateWriter_putBits(&w, row.ops[i].extra, row.ops[i].extraBits);
			}

			InflateWriter_align(&w);
			rejectRow(t, row.name, stream, row.streamLen ? row.streamLen : w.len, true, 4096, row.subId);
		}
	}

	{
		static const U8 shortStream[4] = { 0x78, 0x9C, 0x00, 0x00 };
		rejectRow(t, "short_zlib", shortStream, 4, false, 4096, 1);
	}

	{
		static const U8 payload[1] = { 'A' };
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_putBits(&w, 0x78, 8);
		InflateWriter_putBits(&w, 0x9C, 8);
		InflateWriter_storedBlock(&w, true, payload, 1);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);

		U64 written = 0;
		U8 *out = outBuf.handle().ptrNonConst;

		const Bool ok = Inflate_zlib(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL) &&
			written == 1 && out[0] == 'A';

		Test_assert(t, "zlib_trailer_ok", ok);
	}

	{
		static const U8 payload[1] = { 'A' };
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_putBits(&w, 0x78, 8);
		InflateWriter_putBits(&w, 0x9C, 8);
		InflateWriter_storedBlock(&w, true, payload, 1);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);
		InflateWriter_putBits(&w, 0x00, 8);
		InflateWriter_putBits(&w, 0x42, 8);

		rejectRow(t, "zlib_trailer_junk", stream, w.len, false, 4096, 6);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 200);
		InflateWriter_fixedLit(&w, 260);
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "trunc_code", stream, 2, true, 4096, 22);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		for(U32 i = 0; i < 6; ++i)
			InflateWriter_fixedLit(&w, 200);
		InflateWriter_fixedLit(&w, 269);
		InflateWriter_putBits(&w, 1, 2);
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "trunc_len_extra", stream, 8, true, 4096, 25);
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 65);
		InflateWriter_fixedLit(&w, 257);
		InflateWriter_fixedDist(&w, 29, 0x1FFF, 13);
		InflateWriter_fixedEnd(&w);

		rejectRow(t, "trunc_dist_extra", stream, 3, true, 4096, 28);
	}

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
		InflateWriter_dynamicSym(&w, litLens, 257, 256);
		InflateWriter_align(&w);

		U64 written = 0;
		U8 *out = outBuf.handle().ptrNonConst;

		const Bool ok = Inflate_inflate(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL) &&
			written == 1 && out[0] == 'A';

		Test_assert(t, "dynamic_lit_only", ok);
	}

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

		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 54, 7);
		InflateWriter_dynamicCl(&w, clLens, 2);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 41, 7);
		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 2);
		InflateWriter_dynamicCl(&w, clLens, 0);

		InflateWriter_dynamicSym(&w, litLens, 258, 257);
		InflateWriter_align(&w);

		rejectRow(t, "empty_dist_tree", stream, w.len, true, 4096, 26);
	}

	{
		U8 clLens[19] = {0};
		clLens[1] = 1;
		clLens[18] = 2;
		clLens[0] = 2;

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_dynamicBegin(&w, true, 257, 1, clLens, 19);

		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 106, 7);
		InflateWriter_dynamicCl(&w, clLens, 0);

		rejectRow(t, "missing_eob", stream, w.len, true, 4096, 19);
	}

	{
		U8 litLens[257] = {0};

		for(U32 i = 0; i < 13; ++i)
			litLens[i] = (U8) (i + 2);
		litLens[13] = 15;
		litLens[14] = 15;
		litLens[256] = 1;

		U8 clLens[19] = {0};

		for(U32 s = 1; s < 16; ++s)
			clLens[s] = 4;
		clLens[18] = 4;

		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_dynamicBegin(&w, true, 257, 12, clLens, 19);

		for(U32 s = 2; s < 15; ++s)
			InflateWriter_dynamicCl(&w, clLens, s);
		InflateWriter_dynamicCl(&w, clLens, 15);
		InflateWriter_dynamicCl(&w, clLens, 15);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 127, 7);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 92, 7);
		InflateWriter_dynamicCl(&w, clLens, 1);
		InflateWriter_dynamicCl(&w, clLens, 18);
		InflateWriter_putBits(&w, 1, 7);

		InflateWriter_dynamicSym(&w, litLens, 257, 13);
		InflateWriter_dynamicSym(&w, litLens, 257, 14);
		InflateWriter_dynamicSym(&w, litLens, 257, 5);
		InflateWriter_dynamicSym(&w, litLens, 257, 256);
		InflateWriter_align(&w);

		U64 written = 0;
		U8 *out = outBuf.handle().ptrNonConst;

		const Bool ok = Inflate_inflate(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL) &&
			written == 3 && out[0] == 13 && out[1] == 14 && out[2] == 5;

		Test_assert(t, "dynamic_skewed_code", ok);
	}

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
			Error e = Error_none();

			const U8 *src = which == 0 ? NULL : scratch;
			U8 *dst = which == 1 ? NULL : scratch;
			U64 *writtenOut = which == 2 ? NULL : &written;

			const Bool ok = raw
				? !Inflate_inflate(src, 16, dst, 16, writtenOut, &e)
				: !Inflate_zlib(src, 16, dst, 16, writtenOut, &e);

			const Bool good = ok &&
				e.genericError == EGenericError_NullPointer &&
				e.paramId == params[r] && e.errorSubId == 0;

			Test_assert(t, names[r], good);
		}
	}

	{
		InflateWriter w = {0};

		InflateWriter_init(&w, stream, INFLATE_REJECT_CAP);
		InflateWriter_fixedBegin(&w, true);
		InflateWriter_fixedLit(&w, 'A');
		InflateWriter_fixedEnd(&w);

		U64 written = 0;
		U8 *out = outBuf.handle().ptrNonConst;

		const Bool okSuccess = Inflate_inflate(stream, w.len, out, INFLATE_REJECT_CAP, &written, NULL) &&
			written == 1 && out[0] == 'A';

		const Bool okFailure = !Inflate_inflate(stream, w.len, out, 0, &written, NULL);

		Test_assert(t, "null error accepted", okSuccess && okFailure);
	}
}
