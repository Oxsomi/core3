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

//types/container/test/test_types_container_u128.cpp

//The U128 suite: compare, string conversion, bit scan, mul and divMod.

#include "types/math/vec4f.hpp"
#include "types/container/string.hpp"

//The C test framework carries an extern "C" guard, so it comes in inside oxc::c (string.hpp
// already pulled its C-header deps into oxc::c), and the C headers under test join it there.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/u128.h"
}}

using namespace oxc::c;

static const U64 mulParams[][2] = {
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF },
	{ 0x2ABA5DA1FDF6DB0F, 0xE1147CF49D662B78 },
	{ 0x04D7A36BB020207F, 0xAC03EB4D2257AED9 },
	{ 0xC9DB73597154808E, 0xCE841590CDB048A4 }
};

static const C8 *stringified[] = {
	"0xFEDCBA98765432100123456789ABCDEF",
	(
		"0b1111111111111111111111111111111111111111111111111111111111111111"
		"1111111111111111111111111111111111111111111111111111111111111111"
	),
	"0o3410507636447263053360252722732077575555417",
	"0n2i0_jD8bUksGJNeskm821$",
	"274506787720133886812119851071477940366"
};

//Marsaglia xorshift64; the property loop in Test_u128DivMod draws its pairs from this stream.
#define U128_XORSHIFT_SEED 0x9E3779B97F4A7C15

static U64 U128_xorshift64(U64 *state) {

	U64 x = *state;

	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;

	*state = x;

	return x;
}

//Every row of the mul table tests a distinct shape: zero and one operands, carries into the high
// word, terms dropping past bit 128, full-width squares and U128_MAX * U128_MAX.
static const U64 u128MulRows[][6] = {
	//a_lo, a_hi, b_lo, b_hi, exp_lo, exp_hi
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210, 0x0000000000000000, 0x0000000000000000,
		0x0000000000000000, 0x0000000000000000 },
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210, 0x0000000000000001, 0x0000000000000000,
		0x0123456789ABCDEF, 0xFEDCBA9876543210 },
	{ 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000002, 0x0000000000000000,
		0xFFFFFFFFFFFFFFFE, 0x0000000000000001 },
	{ 0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x0000000000000001,
		0x0000000000000000, 0x0000000000000000 },
	{ 0x8000000000000000, 0x0000000000000001, 0x0000000000000001, 0x0000000000000004,
		0x8000000000000000, 0x0000000000000001 },
	{ 0x0000000100000000, 0x0000000100000000, 0x0000000100000000, 0x0000000100000000,
		0x0000000000000000, 0x0000000000000001 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF,
		0x0000000000000001, 0x0000000000000000 },
	{ 0x8000000000000000, 0x0000000000000000, 0x0000000000000000, 0x0000000000000001,
		0x0000000000000000, 0x8000000000000000 }
};

//Every row of the div table tests a distinct shape: divisor widths and values, quotient estimate
// corrections and borrows, and the U128_MAX edges.
static const U64 u128DivRows[][8] = {
	//a_hi, a_lo, b_hi, b_lo, q_hi, q_lo, r_hi, r_lo
	{ 0x0000000000000000, 0x0000000000000005, 0x0000000000000000, 0x0000000000000007,
		0x0000000000000000, 0x0000000000000000, 0x0000000000000000, 0x0000000000000005 },
	{ 0x0000000000000001, 0x0000000000000003, 0x0000000000000001, 0x0000000000000003,
		0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x0000000000000000 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000001,
		0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000000 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000001, 0x0000000000000000,
		0x0000000000000000, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0xFFFFFFFFFFFFFFFF },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x8000000000000000, 0x0000000000000000,
		0x0000000000000000, 0x0000000000000001, 0x7FFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF },
	{ 0x8000000000000000, 0x0000000000000001, 0x0000000000000001, 0x0000000000000000,
		0x0000000000000000, 0x8000000000000000, 0x0000000000000000, 0x0000000000000001 },
	{ 0x0000000000000001, 0x0000000000000000, 0x0000000000000001, 0x0000000000000001,
		0x0000000000000000, 0x0000000000000000, 0x0000000000000001, 0x0000000000000000 },
	{ 0x781B9A43D04CE50B, 0x0620F0877E5FE381, 0x0000000000000003, 0x83FAAC572F564653,
		0x0000000000000000, 0x222A2FDBDCE97AE3, 0x0000000000000000, 0xDB5AF2B311D0F9E8 },
	{ 0x0000000000000005, 0x0000000000000007, 0x0000000000000000, 0x0000000000000003,
		0x0000000000000001, 0xAAAAAAAAAAAAAAAD, 0x0000000000000000, 0x0000000000000000 },
	{ 0x0000000000000003, 0x0000000000000064, 0x0000000000000000, 0x0000000000000005,
		0x0000000000000000, 0x99999999999999AD, 0x0000000000000000, 0x0000000000000003 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000003,
		0x5555555555555555, 0x5555555555555555, 0x0000000000000000, 0x0000000000000000 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF,
		0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x0000000000000000 },
	//Step-1 correction: the first estimate is too large, then Z == w1 with L > h steps it down.
	{ 0x7FFFFFFFFFFFFFFD, 0x0000000012345678, 0x0000000000000000, 0x80000000FFFFFFFF,
		0x0000000000000000, 0xFFFFFFFDFFFFFFFF, 0x0000000000000000, 0x7FFFFFFF12345677 },
	//Step-2 correction: Z == r1 with L > W0; a.hi = 1 keeps the 64-bit fast path off this row.
	{ 0x0000000000000001, 0x0000000000000000, 0x0000000000000000, 0x8000000000000001,
		0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x7FFFFFFFFFFFFFFF },
	//Step-2 estimate overshoot: the first q0 candidate has Z > r1 and steps down.
	{ 0x307A6236128C8CC8, 0x6164EA2DDBB9A1BE, 0x0000000000000000, 0x6C47B0E78B94D347,
		0x0000000000000000, 0x729D1FD6A5963D53, 0x0000000000000000, 0x67D3771E958736B9 },
	//Step-1 borrow: h < L, so dh -= 1 and dl = h + 2^32 - L.
	{ 0x34B9BBED6DB57CD9, 0xA7205CEBE7F9B992, 0x0000000000000000, 0x474D8FBCF9CC0E10,
		0x0000000000000000, 0xBD4D17432BED3DE7, 0x0000000000000000, 0x447FFB6B2CAF3922 },
	//Step-2 borrow: W0 < L, so dh -= 1 and dl = W0 + 2^32 - L.
	{ 0x18419825FA13C998, 0xEFC49B53CF0B4386, 0x0000000000000000, 0xA220FC354A6DCE46,
		0x0000000000000000, 0x264CE4D34AD79093, 0x0000000000000000, 0x4BB13351D52C7154 }
};

static void Test_u128Cmp(Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_cmp");

	const U128 compares[] = {
		U128_createU64x2(0x0000000000000000, 0x0000000000000000),
		U128_createU64x2(0x0000000000000001, 0x0000000000000000),
		U128_createU64x2(0x000000007FFFFFFF, 0x0000000000000000),
		U128_createU64x2(0x0000000080000000, 0x0000000000000000),
		U128_createU64x2(0x0000000080000001, 0x0000000000000000),
		U128_createU64x2(0x00000000FFFFFFFF, 0x0000000000000000),
		U128_createU64x2(0x00000001FFFFFFFF, 0x0000000000000000),
		U128_createU64x2(0x00000001FFFFFFFF, 0x0000000000000001),
		U128_createU64x2(0x00000001FFFFFFFF, 0x00000000FFFFFFFF),
		U128_createU64x2(0x00000001FFFFFFFF, 0x00000001FFFFFFFF),
		U128_createU64x2(0x00000001FFFFFFFF, 0xFFFFFFFFFFFFFFFF)
	};

	for (U64 i = 1; i < sizeof(compares) / sizeof(compares[0]); ++i) {
		Test_assert(t, "U128_cmp Lt", U128_cmp(compares[i - 1], compares[i]) == ECompareResult_Lt);
		Test_assert(t, "U128_cmp Gt", U128_cmp(compares[i], compares[i - 1]) == ECompareResult_Gt);
	}
}

static void Test_u128String(Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128 string");

	CharString tmp = CharString_createNull();

	//createFromString

	for (U64 i = 0; i < sizeof(stringified) / sizeof(stringified[0]); ++i) {
		const U128 got      = U128_createFromString(CharString_createRefCStrConst(stringified[i]), t->alloc, &t->err);
		const U128 expected = U128_create((const U8*) &mulParams[i][0]);
		Test_assert(t, "createFromString",       !U128_neq(got, expected));
	}

	//toString

	for (U64 i = 0; i < sizeof(stringified) / sizeof(stringified[0]) && i < EIntEncoding_Count; ++i) {

		const CharString str        = CharString_createRefCStrConst(stringified[i]);
		const U128 val              = U128_create((const U8*) &mulParams[i][0]);
		const BigIntStringify spec  = { .leadingZeros = false, .alloc = t->alloc, .result = &tmp };

		Test_assert(t, "U128_toString",    U128_toString(&spec, (EIntEncoding) i, val, &t->err));
		Test_assert(t, "U128_toString eq", CharString_equalsStringSensitive(&str, &tmp));
		CharString_free(&tmp, t->alloc);
	}
}

static void Test_u128BitScan(Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_bitScan");

	const U128 allOnes = U128_createU64x2(U64_MAX, U64_MAX);

	U64 bitScanMismatch = 0;

	for (U8 n = 1; n <= 127; ++n) {

		const U128 shifted = U128_rsh(allOnes, n);

		if (U128_bitScan(shifted) != (U16) (127 - n))
			bitScanMismatch += 1;
	}

	Test_assert(t, "U128_bitScan", bitScanMismatch == 0);

	//allOnes moved up by n has bit n as its lowest.

	U64 bitScanReverseMismatch = 0;

	for (U8 n = 0; n <= 127; ++n)
		if (U128_bitScanReverse(U128_lsh(allOnes, n)) != n)
			bitScanReverseMismatch += 1;

	Test_assert(t, "U128_bitScanReverse", bitScanReverseMismatch == 0);

	const U128 zero = U128_createU64x2(0, 0);
	Test_assert(t, "U128_bitScan zero", U128_bitScan(zero) == U8_MAX);
	Test_assert(t, "U128_bitScanReverse zero", U128_bitScanReverse(zero) == U8_MAX);
}

extern "C" void Test_u128Mul128(Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_mul");

	for (U64 i = 0; i < sizeof(u128MulRows) / sizeof(u128MulRows[0]); ++i) {

		const U128 a        = U128_createU64x2(u128MulRows[i][0], u128MulRows[i][1]);
		const U128 b        = U128_createU64x2(u128MulRows[i][2], u128MulRows[i][3]);
		const U128 expected = U128_createU64x2(u128MulRows[i][4], u128MulRows[i][5]);

		Test_assert(t, "U128_mul", U128_eq(U128_mul(a, b), expected));
	}
}

extern "C" void Test_u128DivMod(Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_divMod");

	for (U64 i = 0; i < sizeof(u128DivRows) / sizeof(u128DivRows[0]); ++i) {

		const U128 a         = U128_createU64x2(u128DivRows[i][1], u128DivRows[i][0]);
		const U128 b         = U128_createU64x2(u128DivRows[i][3], u128DivRows[i][2]);
		const U128 expectedQ = U128_createU64x2(u128DivRows[i][5], u128DivRows[i][4]);
		const U128 expectedR = U128_createU64x2(u128DivRows[i][7], u128DivRows[i][6]);

		U128 q = U128_zero();
		U128 r = U128_zero();

		Test_assert(t, "U128_divMod ok", U128_divMod(a, b, &q, &r));
		Test_assert(t, "U128_divMod quot", U128_eq(q, expectedQ));
		Test_assert(t, "U128_divMod rem", U128_eq(r, expectedR));

		//The identity a == q * b + r with r < b, checked here as a second check beside the table.
		Test_assert(t, "U128_divMod identity", U128_eq(U128_add(U128_mul(q, b), r), a));
		Test_assert(t, "U128_divMod r < b", U128_lt(r, b));

		//The fallback has the same contract, so it must agree with the table on every platform.
		U128 fq = U128_zero();
		U128 fr = U128_zero();

		Test_assert(t, "U128_divModFallback ok", U128_divModFallback(a, b, &fq, &fr));
		Test_assert(t, "U128_divModFallback quot", U128_eq(fq, expectedQ));
		Test_assert(t, "U128_divModFallback rem", U128_eq(fr, expectedR));

		Test_assert(t, "U128_div", U128_eq(U128_div(a, b), expectedQ));
		Test_assert(t, "U128_mod", U128_eq(U128_mod(a, b), expectedR));
	}

	//Property loop over 256 xorshift pairs in four divisor shapes; b is never zero: divMod and the
	// fallback must succeed, satisfy a == q * b + r with r < b, and agree with each other.
	U64 state = U128_XORSHIFT_SEED;

	U64 failDivModOk = 0, failIdentity = 0, failRLt = 0, failFallbackOk = 0, failFallbackEq = 0;
	Bool firstFailSet = false;
	U64 firstFailAhi = 0, firstFailAlo = 0, firstFailBhi = 0, firstFailBlo = 0;

	for (U64 i = 0; i < 256; ++i) {

		const U64 ahi = U128_xorshift64(&state);
		const U64 alo = U128_xorshift64(&state);
		U64 bhi = U128_xorshift64(&state);
		U64 blo = U128_xorshift64(&state);

		switch (i & 3) {
			case 0:
				bhi = 0;
				blo = 1 + (blo & 0xFFF);
				break;
			case 1:
				bhi = 0;
				blo |= 1;
				break;
			case 2:
				if (bhi == 0)
					bhi = 1;
				break;
			case 3:
				bhi = ((U64) 1 << (63 - ((i >> 2) & 63))) | 1;
				break;
		}

		const U128 a = U128_createU64x2(alo, ahi);
		const U128 b = U128_createU64x2(blo, bhi);

		U128 q = U128_zero();
		U128 r = U128_zero();

		if (!U128_divMod(a, b, &q, &r))
			failDivModOk += 1;

		if (!U128_eq(U128_add(U128_mul(q, b), r), a))
			failIdentity += 1;

		if (!U128_lt(r, b))
			failRLt += 1;

		U128 fq = U128_zero();
		U128 fr = U128_zero();

		if (!U128_divModFallback(a, b, &fq, &fr))
			failFallbackOk += 1;

		if (!U128_eq(fq, q) || !U128_eq(fr, r))
			failFallbackEq += 1;

		//The counts only grow on a failing pair, so the first pair that moves any count
		// is the first failing pair.
		if (!firstFailSet && failDivModOk + failIdentity + failRLt + failFallbackOk + failFallbackEq > 0) {
			firstFailSet = true;
			firstFailAhi = ahi;
			firstFailAlo = alo;
			firstFailBhi = bhi;
			firstFailBlo = blo;
		}
	}

	Test_assert(t, "U128 prop divMod ok", failDivModOk == 0);
	Test_assert(t, "U128 prop identity", failIdentity == 0);
	Test_assert(t, "U128 prop r < b", failRLt == 0);
	Test_assert(t, "U128 prop fallback ok", failFallbackOk == 0);
	Test_assert(t, "U128 prop fallback eq", failFallbackEq == 0);

	if (firstFailSet) {

		CharString msg = CharString_createNull();

		if (CharString_format(
			t->alloc, &msg, NULL, "U128 prop first fail: a = 0x%016llx_%016llx, b = 0x%016llx_%016llx",
			(unsigned long long) firstFailAhi, (unsigned long long) firstFailAlo,
			(unsigned long long) firstFailBhi, (unsigned long long) firstFailBlo
		))
			Test_print(t, msg.ptr);

		CharString_free(&msg, t->alloc);
	}

	//Division by zero: divMod returns false and leaves the outputs untouched, div and mod return zero.
	const U128 sentinelQ = U128_createU64x2(0xDEADBEEFCAFEBABE, 0x1234567890ABCDEF);
	const U128 sentinelR = U128_createU64x2(0x0123456789ABCDEF, 0xFEDCBA9876543210);
	const U128 dividends[] = { U128_zero(), U128_one(), U128_createU64x2(U64_MAX, U64_MAX) };

	for (U64 i = 0; i < sizeof(dividends) / sizeof(dividends[0]); ++i) {

		const U128 a = dividends[i];

		U128 q = sentinelQ;
		U128 r = sentinelR;

		Test_assert(t, "U128_divMod zero false", !U128_divMod(a, U128_zero(), &q, &r));
		Test_assert(t, "U128_divModFallback zero false", !U128_divModFallback(a, U128_zero(), &q, &r));
		Test_assert(t, "U128_divMod zero untouched", U128_eq(q, sentinelQ) && U128_eq(r, sentinelR));
		Test_assert(t, "U128_div zero", U128_eq(U128_div(a, U128_zero()), U128_zero()));
		Test_assert(t, "U128_mod zero", U128_eq(U128_mod(a, U128_zero()), U128_zero()));
	}

	//A NULL output means "do not write that output"; the call still succeeds.
	const U128 na = U128_createU64x2(1234, 0);
	const U128 nb = U128_createU64x2(12, 0);

	U128 q = U128_zero();

	Test_assert(t, "U128_divMod NULL rem", U128_divMod(na, nb, &q, NULL));
	Test_assert(t, "U128_divMod NULL rem quot value", U128_eq(q, U128_createU64x2(102, 0)));
	Test_assert(t, "U128_divMod NULL both", U128_divMod(na, nb, NULL, NULL));

	//The real NULL-quot case: quot is not written, rem is. 1234 % 12 = 10.
	U128 r = U128_zero();

	Test_assert(t, "U128_divMod NULL quot", U128_divMod(na, nb, NULL, &r));
	Test_assert(t, "U128_divMod NULL quot value", U128_eq(r, U128_createU64x2(10, 0)));

	//The same NULL-quot case with a 128-bit dividend: a = 2^64. 2^64 % 3 = 1.
	const U128 la = U128_createU64x2(0, 1);
	const U128 lb = U128_createU64x2(3, 0);

	U128 lr = U128_zero();

	Test_assert(t, "U128_divMod long NULL quot", U128_divMod(la, lb, NULL, &lr));
	Test_assert(t, "U128_divMod long NULL quot value", U128_eq(lr, U128_createU64x2(1, 0)));
}

extern "C" void Test_u128(Test *t) {
	Test_u128Cmp(t);
	Test_u128String(t);
	Test_u128BitScan(t);
}
