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

//The U128 mul and divMod tests: table rows, random pairs, the zero divisor and NULL outputs.

#include "types/test/test.h"
#include "types/container/string.h"
#include "types/container/u128.h"
#include "types/math/rand.h"
#include "../../math/u128_internal.h"

//Every row of the mul table tests a distinct shape: zero and one operands, carries into the high
// word, terms dropping past bit 128, full-width squares and U128_MAX * U128_MAX.
static const U64 u128MulRows[][6] = {
	//a_lo, a_hi, b_lo, b_hi, exp_lo, exp_hi
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210, 0x0000000000000000, 0x0000000000000000,
		0x0000000000000000, 0x0000000000000000
	},
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210, 0x0000000000000001, 0x0000000000000000,
		0x0123456789ABCDEF, 0xFEDCBA9876543210
	},
	{ 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000002, 0x0000000000000000,
		0xFFFFFFFFFFFFFFFE, 0x0000000000000001
	},
	{ 0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x0000000000000001,
		0x0000000000000000, 0x0000000000000000
	},
	{ 0x8000000000000000, 0x0000000000000001, 0x0000000000000001, 0x0000000000000004,
		0x8000000000000000, 0x0000000000000001
	},
	{ 0x0000000100000000, 0x0000000100000000, 0x0000000100000000, 0x0000000100000000,
		0x0000000000000000, 0x0000000000000001
	},
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF,
		0x0000000000000001, 0x0000000000000000
	},
	{ 0x8000000000000000, 0x0000000000000000, 0x0000000000000000, 0x0000000000000001,
		0x0000000000000000, 0x8000000000000000
	}
};

//Every row of the div table tests a distinct shape: divisor widths and values, quotient estimate
// corrections and borrows, and the U128_MAX edges.
static const U64 u128DivRows[][8] = {
	//a_hi, a_lo, b_hi, b_lo, q_hi, q_lo, r_hi, r_lo
	{ 0x0000000000000000, 0x0000000000000005, 0x0000000000000000, 0x0000000000000007,
		0x0000000000000000, 0x0000000000000000, 0x0000000000000000, 0x0000000000000005
	},
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000001,
		0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000000
	},
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000001, 0x0000000000000000,
		0x0000000000000000, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0xFFFFFFFFFFFFFFFF
	},
	{ 0x0000000000000001, 0x0000000000000000, 0x0000000000000001, 0x0000000000000001,
		0x0000000000000000, 0x0000000000000000, 0x0000000000000001, 0x0000000000000000
	},
	{ 0x781B9A43D04CE50B, 0x0620F0877E5FE381, 0x0000000000000003, 0x83FAAC572F564653,
		0x0000000000000000, 0x222A2FDBDCE97AE3, 0x0000000000000000, 0xDB5AF2B311D0F9E8
	},
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000, 0x0000000000000003,
		0x5555555555555555, 0x5555555555555555, 0x0000000000000000, 0x0000000000000000
	},
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF,
		0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x0000000000000000
	},
	//Step-1 correction: the first estimate is too large, then Z == w1 with L > h steps it down.
	{ 0x7FFFFFFFFFFFFFFD, 0x0000000012345678, 0x0000000000000000, 0x80000000FFFFFFFF,
		0x0000000000000000, 0xFFFFFFFDFFFFFFFF, 0x0000000000000000, 0x7FFFFFFF12345677
	},
	//Step-2 correction: Z == r1 with L > W0; a.hi = 1 keeps the 64-bit fast path off this row.
	{ 0x0000000000000001, 0x0000000000000000, 0x0000000000000000, 0x8000000000000001,
		0x0000000000000000, 0x0000000000000001, 0x0000000000000000, 0x7FFFFFFFFFFFFFFF
	},
	//Step-2 estimate overshoot: the first q0 candidate has Z > r1 and steps down.
	{ 0x307A6236128C8CC8, 0x6164EA2DDBB9A1BE, 0x0000000000000000, 0x6C47B0E78B94D347,
		0x0000000000000000, 0x729D1FD6A5963D53, 0x0000000000000000, 0x67D3771E958736B9
	},
	//Step-1 borrow: h < L, so dh -= 1 and dl = h + 2^32 - L.
	{ 0x34B9BBED6DB57CD9, 0xA7205CEBE7F9B992, 0x0000000000000000, 0x474D8FBCF9CC0E10,
		0x0000000000000000, 0xBD4D17432BED3DE7, 0x0000000000000000, 0x447FFB6B2CAF3922
	},
	//Step-2 borrow: W0 < L, so dh -= 1 and dl = W0 + 2^32 - L.
	{ 0x18419825FA13C998, 0xEFC49B53CF0B4386, 0x0000000000000000, 0xA220FC354A6DCE46,
		0x0000000000000000, 0x264CE4D34AD79093, 0x0000000000000000, 0x4BB13351D52C7154
	}
};

//The next random 64-bit word; the property loop draws its pairs from these.
static U64 Test_u128Draw64(U32 *seed) {
	const U64 hi = Random_nextInt(seed, U32_MAX);
	const U64 lo = Random_nextInt(seed, U32_MAX);
	return (hi << 32) | lo;
}

extern "C" void Test_u128Mul128(Test *t) {

	Test_setModule(t, "U128_mul");

	for(U64 i = 0; i < sizeof(u128MulRows) / sizeof(u128MulRows[0]); ++i) {

		const U128 a        = U128_createU64x2(u128MulRows[i][0], u128MulRows[i][1]);
		const U128 b        = U128_createU64x2(u128MulRows[i][2], u128MulRows[i][3]);
		const U128 expected = U128_createU64x2(u128MulRows[i][4], u128MulRows[i][5]);

		Test_assert(t, "U128_mul", U128_eq(U128_mul(a, b), expected));
	}
}

extern "C" void Test_u128DivMod(Test *t) {

	Test_setModule(t, "U128_divMod");

	for(U64 i = 0; i < sizeof(u128DivRows) / sizeof(u128DivRows[0]); ++i) {

		const U128 a         = U128_createU64x2(u128DivRows[i][1], u128DivRows[i][0]);
		const U128 b         = U128_createU64x2(u128DivRows[i][3], u128DivRows[i][2]);
		const U128 expectedQ = U128_createU64x2(u128DivRows[i][5], u128DivRows[i][4]);
		const U128 expectedR = U128_createU64x2(u128DivRows[i][7], u128DivRows[i][6]);

		U128 q = U128_zero();
		U128 r = U128_zero();

		Test_assert(t, "U128_divMod", U128_divMod(a, b, &q, &r) && U128_eq(q, expectedQ) && U128_eq(r, expectedR));

		//The fallback has the same contract, so it must agree with the table on every platform.
		U128 fq = U128_zero();
		U128 fr = U128_zero();

		Test_assert(
			t, "U128_divModFallback", U128_divModFallback(a, b, &fq, &fr) && U128_eq(fq, expectedQ) && U128_eq(fr, expectedR)
		);
	}

	//256 random pairs in four divisor shapes; b is never zero: divMod and the fallback must succeed,
	// satisfy a == q * b + r with r < b, and agree with each other.
	U32 seed = Random_seed(123, 456);
	U64 failDivMod = 0, failIdentity = 0, failRemainder = 0, failFallback = 0, failAgree = 0;
	Bool printed = false;

	for(U64 i = 0; i < 256; ++i) {

		const U64 ahi = Test_u128Draw64(&seed);
		const U64 alo = Test_u128Draw64(&seed);
		U64 bhi = Random_nextInt(&seed, U32_MAX);
		U64 blo = Test_u128Draw64(&seed);

		switch(i & 3) {
			case 0:
				bhi = 0;
				blo = 1 + (blo & 0xFFF);
				break;
			case 1:
				bhi = 0;
				blo |= 1;
				break;
			case 2:
				if(bhi == 0)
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
		U128 fq = U128_zero();
		U128 fr = U128_zero();

		const Bool divided = U128_divMod(a, b, &q, &r);
		const Bool identity = U128_eq(U128_add(U128_mul(q, b), r), a);
		const Bool below = U128_lt(r, b);
		const Bool fallback = U128_divModFallback(a, b, &fq, &fr);
		const Bool agree = U128_eq(fq, q) && U128_eq(fr, r);

		failDivMod += !divided;
		failIdentity += !identity;
		failRemainder += !below;
		failFallback += !fallback;
		failAgree += !agree;

		if(!printed && !(divided && identity && below && fallback && agree)) {

			CharString msg = CharString_createNull();

			if(CharString_format(
				t->alloc, &msg, NULL, "first failing pair: a = 0x%016llX_%016llX, b = 0x%016llX_%016llX",
				(unsigned long long) ahi, (unsigned long long) alo, (unsigned long long) bhi, (unsigned long long) blo
			))
				Test_print(t, msg.ptr);

			CharString_free(&msg, t->alloc);
			printed = true;
		}
	}

	Test_assert(t, "U128 prop divMod", !failDivMod);
	Test_assert(t, "U128 prop q * b + r == a", !failIdentity);
	Test_assert(t, "U128 prop r < b", !failRemainder);
	Test_assert(t, "U128 prop fallback", !failFallback);
	Test_assert(t, "U128 prop fallback agrees", !failAgree);

	//Division by zero: divMod returns false and leaves the outputs untouched, div and mod return zero.
	const U128 sentinelQ = U128_createU64x2(0xDEADBEEFCAFEBABE, 0x1234567890ABCDEF);
	const U128 sentinelR = U128_createU64x2(0x0123456789ABCDEF, 0xFEDCBA9876543210);
	const U128 dividends[] = { U128_zero(), U128_one(), U128_createU64x2(U64_MAX, U64_MAX) };

	for(U64 i = 0; i < sizeof(dividends) / sizeof(dividends[0]); ++i) {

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

	Test_assert(t, "U128_divMod NULL rem", U128_divMod(na, nb, &q, NULL) && U128_eq(q, U128_createU64x2(102, 0)));
	Test_assert(t, "U128_divMod NULL both", U128_divMod(na, nb, NULL, NULL));
}
