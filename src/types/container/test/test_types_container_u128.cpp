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
//
//The U128 suite: compare, string conversion, bit scan, mul, and divMod (table, property
//loop, division by zero, NULL outputs). A C++ TU per oxc3_tasks/tests/CPP_MIGRATION.md:
//the first include is the C++ wrapper at global scope, and the C test framework and the
//C headers under test then come in through oxc::c.

#include "types/container/string.hpp"   //the C++ wrapper first, at global scope (macOS libc++ rule)

//Pre-include at global scope the system headers the C headers below reach for: they must not be
//pulled in for the first time inside a namespace, or the C++ <stdlib.h> wrapper declares the C
//names inside it and its "using ::abs;" style pulls then fail (the vec4i.hpp pattern).
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <assert.h>

#ifdef __APPLE__
	#include <TargetConditionals.h>            //platform_types.h reaches for this on apple
#endif

//platform_types.h decides _SIMD, so it comes into oxc::c first, its types belong there like
//every other C header's (its macros are global regardless).
namespace oxc { namespace c {
	#include "types/base/platform_types.h"
}}

//The SSE intrinsics the vec4.h chain reaches for, at the global scope they require: included
//here first, u128.h's chain below hits their guards instead of pulling the C++ stdlib wrappers
//in inside oxc::c for the first time.
#if _SIMD == SIMD_SSE
	#include <emmintrin.h>
	#include <smmintrin.h>
	#include <immintrin.h>
#elif _SIMD == SIMD_NEON
	#include <arm_neon.h>
#endif

#if _COMPILER == COMPILER_MSVC || _COMPILER == COMPILER_CLANG_CL
	#include <intrin0.h>        //u128_base.h's _umul128/__umulh and mathi.h's scans; see lock.hpp
#endif

//The C test framework carries an extern "C" guard, so it comes in inside oxc::c (string.hpp
//already pulled its C-header deps into oxc::c), and the C headers under test join it there.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/u128.h"
}}

static const oxc::c::U64 mulParams[][2] = {
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF },
	{ 0x2ABA5DA1FDF6DB0F, 0xE1147CF49D662B78 },
	{ 0x04D7A36BB020207F, 0xAC03EB4D2257AED9 },
	{ 0xC9DB73597154808E, 0xCE841590CDB048A4 }
};

static const oxc::c::C8 *stringified[] = {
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

static oxc::c::U64 U128_xorshift64(oxc::c::U64 *state) {

	oxc::c::U64 x = *state;

	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;

	*state = x;

	return x;
}

//Every row of the mul table tests something the other rows do not: a zero and a one operand, a
//low-word carry into the high word, the hi * hi term landing past bit 128 and dropping out, a
//cross term whose high half drops out, a full-width square, U128_MAX * U128_MAX and a power of
//two. Expected values are python3 exact integers (gen_owner_r1.py in the owner-review unit).
static const oxc::c::U64 u128MulRows[][6] = {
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

//Every row of the div table tests something the other rows do not: a < b, a == b, b == 1,
//b == 2^64, a 128-bit divisor with no leading zeros (s = 0) and one with 63 (s = 63), the
//quotient estimate stepping down (q0--) and stepping back up (q0++), the 64-bit divisor path
//with a.hi >= b.lo and with a.hi < b.lo, U128_MAX / 3 and U128_MAX / U128_MAX, the step-1 and
//step-2 equal-half corrections (Z == w1 with L > h and Z == r1 with L > W0), the step-2
//estimate overshoot (Z > r1), and the borrow in each step (dh -= 1 with dl = x + 2^32 - L).
//Expected values are python3 exact integers (gen_owner_r1.py and fix1_gen.py in the
//owner-review units).
static const oxc::c::U64 u128DivRows[][8] = {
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

static void Test_u128Cmp(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_cmp");

	const c::U128 compares[] = {
		c::U128_createU64x2(0x0000000000000000, 0x0000000000000000),
		c::U128_createU64x2(0x0000000000000001, 0x0000000000000000),
		c::U128_createU64x2(0x000000007FFFFFFF, 0x0000000000000000),
		c::U128_createU64x2(0x0000000080000000, 0x0000000000000000),
		c::U128_createU64x2(0x0000000080000001, 0x0000000000000000),
		c::U128_createU64x2(0x00000000FFFFFFFF, 0x0000000000000000),
		c::U128_createU64x2(0x00000001FFFFFFFF, 0x0000000000000000),
		c::U128_createU64x2(0x00000001FFFFFFFF, 0x0000000000000001),
		c::U128_createU64x2(0x00000001FFFFFFFF, 0x00000000FFFFFFFF),
		c::U128_createU64x2(0x00000001FFFFFFFF, 0x00000001FFFFFFFF),
		c::U128_createU64x2(0x00000001FFFFFFFF, 0xFFFFFFFFFFFFFFFF)
	};

	for (c::U64 i = 1; i < sizeof(compares) / sizeof(compares[0]); ++i) {
		Test_assert(t, "U128_cmp Lt", c::U128_cmp(compares[i - 1], compares[i]) == c::ECompareResult_Lt);
		Test_assert(t, "U128_cmp Gt", c::U128_cmp(compares[i], compares[i - 1]) == c::ECompareResult_Gt);
	}
}

static void Test_u128String(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128 string");

	c::CharString tmp = c::CharString_createNull();

	//createFromString

	for (c::U64 i = 0; i < sizeof(stringified) / sizeof(stringified[0]); ++i) {
		const c::U128 got      = c::U128_createFromString(c::CharString_createRefCStrConst(stringified[i]), t->alloc, &t->err);
		const c::U128 expected = c::U128_create((const c::U8*) &mulParams[i][0]);
		Test_assert(t, "createFromString",       !c::U128_neq(got, expected));
	}

	//toString

	for (c::U64 i = 0; i < sizeof(stringified) / sizeof(stringified[0]) && i < c::EIntEncoding_Count; ++i) {

		const c::CharString str        = c::CharString_createRefCStrConst(stringified[i]);
		const c::U128 val              = c::U128_create((const c::U8*) &mulParams[i][0]);
		const c::BigIntStringify spec  = { .leadingZeros = false, .alloc = t->alloc, .result = &tmp };

		Test_assert(t, "U128_toString",    c::U128_toString(&spec, (c::EIntEncoding) i, val, &t->err));
		Test_assert(t, "U128_toString eq", c::CharString_equalsStringSensitive(&str, &tmp));
		c::CharString_free(&tmp, t->alloc);
	}
}

static void Test_u128BitScan(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_bitScan");

	const c::U128 allOnes = c::U128_createU64x2(c::U64_MAX, c::U64_MAX);

	for (c::U8 n = 1; n <= 127; ++n) {
		const c::U128 shifted  = c::U128_rsh(allOnes, n);
		const c::U16 got      = c::U128_bitScan(shifted);
		const c::U16 expected = (c::U16) (127 - n);
		Test_assert(t, "U128_bitScan", got == expected);
	}

	//allOnes moved up by n has bit n as its lowest.

	for (c::U8 n = 0; n <= 127; ++n)
		Test_assert(t, "U128_bitScanReverse", c::U128_bitScanReverse(c::U128_lsh(allOnes, n)) == n);

	const c::U128 zero = c::U128_createU64x2(0, 0);
	Test_assert(t, "U128_bitScan zero", c::U128_bitScan(zero) == c::U8_MAX);
	Test_assert(t, "U128_bitScanReverse zero", c::U128_bitScanReverse(zero) == c::U8_MAX);
}

extern "C" void Test_u128Mul128(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_mul");

	for (c::U64 i = 0; i < sizeof(u128MulRows) / sizeof(u128MulRows[0]); ++i) {

		const c::U128 a        = c::U128_createU64x2(u128MulRows[i][0], u128MulRows[i][1]);
		const c::U128 b        = c::U128_createU64x2(u128MulRows[i][2], u128MulRows[i][3]);
		const c::U128 expected = c::U128_createU64x2(u128MulRows[i][4], u128MulRows[i][5]);

		Test_assert(t, "U128_mul", c::U128_eq(c::U128_mul(a, b), expected));
	}
}

extern "C" void Test_u128DivMod(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "U128_divMod");

	for (c::U64 i = 0; i < sizeof(u128DivRows) / sizeof(u128DivRows[0]); ++i) {

		const c::U128 a         = c::U128_createU64x2(u128DivRows[i][1], u128DivRows[i][0]);
		const c::U128 b         = c::U128_createU64x2(u128DivRows[i][3], u128DivRows[i][2]);
		const c::U128 expectedQ = c::U128_createU64x2(u128DivRows[i][5], u128DivRows[i][4]);
		const c::U128 expectedR = c::U128_createU64x2(u128DivRows[i][7], u128DivRows[i][6]);

		c::U128 q = c::U128_zero();
		c::U128 r = c::U128_zero();

		Test_assert(t, "U128_divMod ok", c::U128_divMod(a, b, &q, &r));
		Test_assert(t, "U128_divMod quot", c::U128_eq(q, expectedQ));
		Test_assert(t, "U128_divMod rem", c::U128_eq(r, expectedR));

		//The identity a == q * b + r with r < b, checked here as a second check beside the table.
		Test_assert(t, "U128_divMod identity", c::U128_eq(c::U128_add(c::U128_mul(q, b), r), a));
		Test_assert(t, "U128_divMod r < b", c::U128_lt(r, b));

		//The fallback has the same contract, so it must agree with the table on every platform.
		c::U128 fq = c::U128_zero();
		c::U128 fr = c::U128_zero();

		Test_assert(t, "U128_divModFallback ok", c::U128_divModFallback(a, b, &fq, &fr));
		Test_assert(t, "U128_divModFallback quot", c::U128_eq(fq, expectedQ));
		Test_assert(t, "U128_divModFallback rem", c::U128_eq(fr, expectedR));

		Test_assert(t, "U128_div", c::U128_eq(c::U128_div(a, b), expectedQ));
		Test_assert(t, "U128_mod", c::U128_eq(c::U128_mod(a, b), expectedR));
	}

	//A short property loop over xorshift pairs in four shapes: a small divisor under a random
	//dividend, so the quotient needs its high half; a random odd 64-bit divisor; a random
	//full-width divisor; and a divisor with every possible number of leading zeros. b is never
	//zero, so both calls must succeed, satisfy the identity and agree with each other.
	//The loop counts each property's failures and the asserts come after it, one per property,
	//so the suite stays this size however long the loop runs; the first failing pair is printed.
	c::U64 state = U128_XORSHIFT_SEED;

	c::U64 failDivModOk = 0, failIdentity = 0, failRLt = 0, failFallbackOk = 0, failFallbackEq = 0;
	c::Bool firstFailSet = false;
	c::U64 firstFailAhi = 0, firstFailAlo = 0, firstFailBhi = 0, firstFailBlo = 0;

	for (c::U64 i = 0; i < 256; ++i) {

		const c::U64 ahi = U128_xorshift64(&state);
		const c::U64 alo = U128_xorshift64(&state);
		c::U64 bhi = U128_xorshift64(&state);
		c::U64 blo = U128_xorshift64(&state);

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
				bhi = ((c::U64) 1 << (63 - ((i >> 2) & 63))) | 1;
				break;
		}

		const c::U128 a = c::U128_createU64x2(alo, ahi);
		const c::U128 b = c::U128_createU64x2(blo, bhi);

		c::U128 q = c::U128_zero();
		c::U128 r = c::U128_zero();

		if (!c::U128_divMod(a, b, &q, &r))
			failDivModOk += 1;

		if (!c::U128_eq(c::U128_add(c::U128_mul(q, b), r), a))
			failIdentity += 1;

		if (!c::U128_lt(r, b))
			failRLt += 1;

		c::U128 fq = c::U128_zero();
		c::U128 fr = c::U128_zero();

		if (!c::U128_divModFallback(a, b, &fq, &fr))
			failFallbackOk += 1;

		if (!c::U128_eq(fq, q) || !c::U128_eq(fr, r))
			failFallbackEq += 1;

		//The counts only grow on a failing pair, so the first pair that moves any count
		//is the first failing pair.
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

		c::CharString msg = c::CharString_createNull();

		if (c::CharString_format(
			t->alloc, &msg, NULL, "U128 prop first fail: a = 0x%016llx_%016llx, b = 0x%016llx_%016llx",
			(unsigned long long) firstFailAhi, (unsigned long long) firstFailAlo,
			(unsigned long long) firstFailBhi, (unsigned long long) firstFailBlo
		))
			Test_print(t, msg.ptr);

		c::CharString_free(&msg, t->alloc);
	}

	//Division by zero: divMod returns false and leaves the outputs untouched, div and mod return zero.
	const c::U128 sentinelQ = c::U128_createU64x2(0xDEADBEEFCAFEBABE, 0x1234567890ABCDEF);
	const c::U128 sentinelR = c::U128_createU64x2(0x0123456789ABCDEF, 0xFEDCBA9876543210);
	const c::U128 dividends[] = { c::U128_zero(), c::U128_one(), c::U128_createU64x2(c::U64_MAX, c::U64_MAX) };

	for (c::U64 i = 0; i < sizeof(dividends) / sizeof(dividends[0]); ++i) {

		const c::U128 a = dividends[i];

		c::U128 q = sentinelQ;
		c::U128 r = sentinelR;

		Test_assert(t, "U128_divMod zero false", !c::U128_divMod(a, c::U128_zero(), &q, &r));
		Test_assert(t, "U128_divModFallback zero false", !c::U128_divModFallback(a, c::U128_zero(), &q, &r));
		Test_assert(t, "U128_divMod zero untouched", c::U128_eq(q, sentinelQ) && c::U128_eq(r, sentinelR));
		Test_assert(t, "U128_div zero", c::U128_eq(c::U128_div(a, c::U128_zero()), c::U128_zero()));
		Test_assert(t, "U128_mod zero", c::U128_eq(c::U128_mod(a, c::U128_zero()), c::U128_zero()));
	}

	//A NULL output means "do not write that output"; the call still succeeds.
	const c::U128 na = c::U128_createU64x2(1234, 0);
	const c::U128 nb = c::U128_createU64x2(12, 0);

	c::U128 q = c::U128_zero();

	Test_assert(t, "U128_divMod NULL rem", c::U128_divMod(na, nb, &q, NULL));
	Test_assert(t, "U128_divMod NULL rem quot value", c::U128_eq(q, c::U128_createU64x2(102, 0)));
	Test_assert(t, "U128_divMod NULL both", c::U128_divMod(na, nb, NULL, NULL));

	//The real NULL-quot case: quot is not written, rem is. 1234 % 12 = 10.
	c::U128 r = c::U128_zero();

	Test_assert(t, "U128_divMod NULL quot", c::U128_divMod(na, nb, NULL, &r));
	Test_assert(t, "U128_divMod NULL quot value", c::U128_eq(r, c::U128_createU64x2(10, 0)));

	//The same NULL-quot case with a 128-bit dividend: a = 2^64. 2^64 % 3 = 1.
	const c::U128 la = c::U128_createU64x2(0, 1);
	const c::U128 lb = c::U128_createU64x2(3, 0);

	c::U128 lr = c::U128_zero();

	Test_assert(t, "U128_divMod long NULL quot", c::U128_divMod(la, lb, NULL, &lr));
	Test_assert(t, "U128_divMod long NULL quot value", c::U128_eq(lr, c::U128_createU64x2(1, 0)));
}

extern "C" void Test_u128(oxc::c::Test *t) {
	Test_u128Cmp(t);
	Test_u128String(t);
	Test_u128BitScan(t);
}
