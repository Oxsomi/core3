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

//types/container/test/test_types_container_big_int_div.cpp

//BigInt_divMod, BigInt_div and BigInt_mod against the tables in
//test_types_container_big_int_div_tables.inc. The table values come from Python integers with
//floor division and modulo, checked with a one line expression such as
//python3 -I -c "a = 2**96 + 13; b = 2**95 + 5; print(a // b, a % b)". The generating script
//is not shipped. The property loop below rebuilds a == q * b + r in C++ for 300 stream pairs.

//The C++ test TU convention: the plain C headers, the test framework and the table .inc go inside
//oxc::c, so their declarations carry C linkage and share the same types with the C-compiled
//framework, and the entry point below is extern "C" taking an oxc::c::Test. The test bodies then
//use the C API through c:: prefixes, as test_types_container_hpp.cpp does. A C++ wrapper comes first
//so the C headers' own system includes (assert.h, stdint.h, ...) are seen at global scope: on macOS,
//assert.h pulls in libc++'s stdlib.h, which must not be seen for the first time inside a namespace.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/big_int.h"
	#include "test_types_container_big_int_div_tables.inc"
}}

//Checks that a refused call carries the expected message, which the harness stores as a C string.
static oxc::c::Bool Test_bigIntDivMsg(const oxc::c::Error *err, const oxc::c::C8 *expected) {

	const oxc::c::CharString message = oxc::c::CharString_createRefCStrConst(err->errorStr);
	return oxc::c::CharString_equalsCStringSensitive(&message, expected);
}

//An allocator that always fails, as the suite's other files use, to drive the allocation path
//instead of assuming it cannot fail. The free is a no op because no allocation ever succeeds, so
//there is nothing to release and the scratch buffers stay null and safe for Buffer_free.
//Both callbacks keep C language linkage because big_int_div.c calls them through the Allocator
//function pointers, and -fsanitize-function reads a C++ linkage function as a call through an
//incorrect function type (the cmpU32Desc precedent in test_types_container_hpp.cpp).
extern "C" oxc::c::Bool bigIntDivFailAlloc(void *allocator, oxc::c::U64 length, oxc::c::Buffer *output, oxc::c::Error *e_rr) {

	oxc::c::Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, oxc::c::Error_outOfMemory(0, "bigIntDivFailAlloc() simulated OOM"));

clean:
	return s_uccess;
}

extern "C" void bigIntDivFailFree(void *allocator, oxc::c::Buffer buf) {
	(void) allocator;
	(void) buf;
}

//xorshift64 exactly as the Python generator uses it, so the stream is deterministic and a
//failure names the pair index.
static oxc::c::U64 Test_bigIntDivXs(oxc::c::U64 state) {

	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return state;
}

//Fills count words from the stream and forces the top bit, so the value has exactly bits bits.
static void Test_bigIntDivGenBits(oxc::c::U64 *words, oxc::c::U64 count, oxc::c::U64 bits, oxc::c::U64 *state) {

	oxc::c::U64 topBits = bits - 64 * (count - 1);
	oxc::c::U64 mask = (topBits == 64) ? ~(oxc::c::U64) 0 : (((oxc::c::U64) 1 << topBits) - 1);

	for (oxc::c::U64 i = 0; i < count; ++i) {
		*state = Test_bigIntDivXs(*state);
		words[i] = *state;
	}

	words[count - 1] = (words[count - 1] & mask) | ((oxc::c::U64) 1 << (topBits - 1));
}

//Runs the fixed tables and checks every quotient and remainder against the table values. The
//largest dividend is six words and the largest divisor four words; the 16320 bit extreme is
//built in Test_bigIntDivExtreme.
static void Test_bigIntDivFixed(oxc::c::Test *t) {

	using namespace oxc;

	c::U64 aBuf[8] = { 0 };
	c::U64 remBuf[8] = { 0 };

	for (c::U64 i = 0; i < bigIntDivCaseCount; ++i) {

		const c::BigIntDivCase *row = &c::bigIntDivCases[i];
		c::BigInt aBig = {}, bBig = {}, rBig = {}, qTableBig = {}, rTableBig = {};

		//divMod writes the quotient into a in place, so a starts as a writable copy of the
		//table dividend.
		for (c::U64 w = 0; w < row->aWords; ++w) {
			aBuf[w] = row->a[w];
		}

		if (
			!c::BigInt_createRef(aBuf, row->aWords, &aBig, &t->err) ||
			!c::BigInt_createRefConst(row->b, row->bWords, &bBig, &t->err) ||
			!c::BigInt_createRef(remBuf, row->bWords, &rBig, &t->err) ||
			!c::BigInt_createRefConst(row->q, row->qWords, &qTableBig, &t->err) ||
			!c::BigInt_createRefConst(row->r, row->rWords, &rTableBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod fixed createRef", false);
			return;
		}

		Test_assert(t, "BigInt_divMod divMod", c::BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err));
		Test_assert(t, "BigInt_divMod quotient", !c::BigInt_neq(aBig, qTableBig));
		Test_assert(t, "BigInt_divMod remainder", !c::BigInt_neq(rBig, rTableBig));
	}
}

//The property loop checks 300 pairs from a fixed xorshift64
//stream with bit sizes 64 to 4096, and every fourth pair is overwritten with a structured
//shape: a divisor of 2..7 words whose top 32 bits are forced, and a dividend built as
//b * Q + R with R at b - 1, b - 2 or just under b. Every pair checks that divMod succeeds,
//the remainder is below the divisor, the identity a == q * b + r rebuilt with BigInt_mul and
//BigInt_add matches the original dividend, and the BigInt_div and BigInt_mod wrappers agree
//with divMod.
static void Test_bigIntDivProperty(oxc::c::Test *t) {

	using namespace oxc;

	c::U64 aBuf[64] = { 0 };
	c::U64 aOrigBuf[64] = { 0 };
	c::U64 bBuf[64] = { 0 };
	c::U64 remBuf[64] = { 0 };
	c::U64 divBuf[64] = { 0 };
	c::U64 modBuf[64] = { 0 };
	c::U64 bQBuf[16] = { 0 };
	c::U64 qBuf[4] = { 0 };
	c::U64 rBuf[8] = { 0 };
	c::U64 state = 0x243F6A8885A308D3;

	for (c::U64 i = 0; i < 300; ++i) {

		c::U64 bitsA, bitsB, aWords, bWords;
		c::BigInt aBig = {}, bBig = {}, rBig = {};

		state = Test_bigIntDivXs(state);
		bitsA = 64 + (state % 4033);
		state = Test_bigIntDivXs(state);
		bitsB = 64 + (state % 4033);
		aWords = (bitsA + 63) / 64;
		bWords = (bitsB + 63) / 64;
		Test_bigIntDivGenBits(aBuf, aWords, bitsA, &state);
		Test_bigIntDivGenBits(bBuf, bWords, bitsB, &state);
		state = Test_bigIntDivXs(state);

		if ((state & 3) == 0) {

			//Structured overwrite: b of 2..7 words with the top 32 bits forced to
			//0x80000000, 0x80000001 or 0xFFFFFFFF, Q of 1..3 all ones words, and R at
			//b - 1, b - 2 or a random value stepped under b. a = b * Q + R is rebuilt
			//with the container ops, so the pair lands on the real code paths.
			const c::U64 topDigits[3] = { 0x80000000, 0x80000001, 0xFFFFFFFF };
			c::U64 sBWords = 2 + (state % 6);
			c::U64 topDigit = 0, sQWords = 0, sSel = 0;
			c::U64 borrow = 0;
			c::Bool atLeast = false;
			c::BigInt bQBig = {}, sQBig = {}, sRBig = {};

			state = Test_bigIntDivXs(state);
			topDigit = topDigits[state % 3];
			state = Test_bigIntDivXs(state);

			for (c::U64 w = 0; w < sBWords; ++w) {
				bBuf[w] = state;
				state = Test_bigIntDivXs(state);
			}

			bBuf[sBWords - 1] = (topDigit << 32) | (bBuf[sBWords - 1] & 0xFFFFFFFF);
			state = Test_bigIntDivXs(state);
			sQWords = 1 + (state % 3);
			state = Test_bigIntDivXs(state);
			sSel = state % 3;

			for (c::U64 w = 0; w < sQWords; ++w) {
				qBuf[w] = 0xFFFFFFFF;
			}

			if (sSel == 2) {

				state = Test_bigIntDivXs(state);

				for (c::U64 w = 0; w < sBWords; ++w) {
					rBuf[w] = state;
					state = Test_bigIntDivXs(state);
				}

				state = Test_bigIntDivXs(state);

				//Step R under b when the random value landed at or above it; R is below
				//2 * b, so one subtraction is enough. Equal means R is b and steps to 0.
				atLeast = true;

				for (c::U64 w = sBWords; w-- > 0;) {
					if (rBuf[w] != bBuf[w]) {
						atLeast = rBuf[w] > bBuf[w];
						break;
					}
				}

				if (atLeast) {

					for (c::U64 w = 0; w < sBWords; ++w) {
						const c::U64 lessTop = rBuf[w] < bBuf[w];
						const c::U64 diff = rBuf[w] - bBuf[w] - borrow;
						borrow = lessTop || (borrow && rBuf[w] == bBuf[w]);
						rBuf[w] = diff;
					}
				}
			} else {

				//R = b - 1 or b - 2 with a borrow walk; b is at least 2^63 times
				//2^(64 * (sBWords - 1)), so the walk never leaves the top word.
				const c::U64 sub = (sSel == 0) ? 1 : 2;
				borrow = sub;

				for (c::U64 w = 0; w < sBWords; ++w) {
					const c::U64 diff = bBuf[w] - borrow;
					const c::U64 nextBorrow = (bBuf[w] < borrow) ? 1 : 0;
					rBuf[w] = diff;
					borrow = nextBorrow;

					if (!borrow) {
						for (c::U64 w2 = w + 1; w2 < sBWords; ++w2) {
							rBuf[w2] = bBuf[w2];
						}
						break;
					}
				}
			}

			//a = b * Q + R through the container ops; the product needs sBWords + sQWords
			//words, which the 16 word buffer covers. The words above b are zeroed first so
			//the multiply never reads a stale word.
			for (c::U64 w = sBWords; w < sBWords + sQWords; ++w) {
				bQBuf[w] = 0;
			}

			for (c::U64 w = 0; w < sBWords; ++w) {
				bQBuf[w] = bBuf[w];
			}

			if (
				!c::BigInt_createRef(bQBuf, sBWords + sQWords, &bQBig, &t->err) ||
				!c::BigInt_createRefConst(qBuf, sQWords, &sQBig, &t->err) ||
				!c::BigInt_createRefConst(rBuf, sBWords, &sRBig, &t->err)
			) {
				Test_assert(t, "BigInt_divMod property structured createRef", false);
				return;
			}

			if (!c::BigInt_mul(&bQBig, sQBig, t->alloc, &t->err)) {
				Test_assert(t, "BigInt_divMod property structured mul", false);
				return;
			}

			if (!BigInt_add(&bQBig, sRBig)) {
				Test_assert(t, "BigInt_divMod property structured add", false);
				return;
			}

			aWords = bQBig.length;
			bWords = sBWords;

			for (c::U64 w = 0; w < aWords; ++w) {
				aBuf[w] = bQBuf[w];
			}
		}

		for (c::U64 w = 0; w < aWords; ++w) {
			aOrigBuf[w] = aBuf[w];
		}

		if (
			!c::BigInt_createRef(aBuf, aWords, &aBig, &t->err) ||
			!c::BigInt_createRefConst(bBuf, bWords, &bBig, &t->err) ||
			!c::BigInt_createRef(remBuf, bWords, &rBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property createRef", false);
			return;
		}

		Test_assert(t, "BigInt_divMod property", c::BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err));
		Test_assert(t, "BigInt_divMod property remainder below divisor", c::BigInt_lt(rBig, bBig));

		//The wrappers must agree with divMod: reload the original dividend for each.
		for (c::U64 w = 0; w < aWords; ++w) {
			divBuf[w] = aOrigBuf[w];
			modBuf[w] = aOrigBuf[w];
		}

		c::BigInt divBig = {}, modBig = {};

		if (
			!c::BigInt_createRef(divBuf, aWords, &divBig, &t->err) ||
			!c::BigInt_createRef(modBuf, aWords, &modBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property wrapper createRef", false);
			return;
		}

		Test_assert(t, "BigInt_divMod property div", c::BigInt_div(&divBig, bBig, t->alloc, &t->err));
		Test_assert(t, "BigInt_divMod property div agrees", !c::BigInt_neq(divBig, aBig));
		Test_assert(t, "BigInt_divMod property mod", c::BigInt_mod(&modBig, bBig, t->alloc, &t->err));
		Test_assert(t, "BigInt_divMod property mod agrees", !c::BigInt_neq(modBig, rBig));

		//Rebuild a == q * b + r from the pieces divMod produced. The product q * b is below
		//a, so it fits the a word view; a keeps its word count with zero words above the
		//quotient, so the view holds q exactly. This runs last, it overwrites aBuf.
		c::BigInt aOrigBig = {}, qBig = {};

		if (
			!c::BigInt_createRefConst(aOrigBuf, aWords, &aOrigBig, &t->err) ||
			!c::BigInt_createRef(aBuf, aWords, &qBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property identity createRef", false);
			return;
		}

		Test_assert(t, "BigInt_divMod property identity mul", c::BigInt_mul(&qBig, bBig, t->alloc, &t->err));
		Test_assert(t, "BigInt_divMod property identity add", BigInt_add(&qBig, rBig));
		Test_assert(t, "BigInt_divMod property identity", !c::BigInt_neq(qBig, aOrigBig));
	}
}

//The 16320 bit extreme built in C: a is 2^16320 - 1 over 255 words of all ones and b is
//2^1024 - 1 over 16 words of all ones. The quotient is not hardcoded; the identity
//a == q * b + r together with r < b pins q down uniquely, which is the same oracle the
//table rows use.
static void Test_bigIntDivExtreme(oxc::c::Test *t) {

	using namespace oxc;

	c::U64 aBuf[255] = { 0 };
	c::U64 aOrigBuf[255] = { 0 };
	c::U64 bBuf[16] = { 0 };
	c::U64 remBuf[16] = { 0 };
	c::BigInt aBig = {}, aOrigBig = {}, bBig = {}, rBig = {};

	for (c::U64 w = 0; w < 255; ++w) {
		aBuf[w] = ~(c::U64) 0;
		aOrigBuf[w] = ~(c::U64) 0;
	}

	for (c::U64 w = 0; w < 16; ++w) {
		bBuf[w] = ~(c::U64) 0;
	}

	if (
		!c::BigInt_createRef(aBuf, 255, &aBig, &t->err) ||
		!c::BigInt_createRefConst(aOrigBuf, 255, &aOrigBig, &t->err) ||
		!c::BigInt_createRefConst(bBuf, 16, &bBig, &t->err) ||
		!c::BigInt_createRef(remBuf, 16, &rBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod extreme createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod extreme divMod", c::BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod extreme remainder below divisor", c::BigInt_lt(rBig, bBig));

	//The quotient sits in aBuf with zero words above it, so the a word view holds q exactly
	//and q * b stays below a, which fits the same 255 words.
	Test_assert(t, "BigInt_divMod extreme identity mul", c::BigInt_mul(&aBig, bBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod extreme identity add", BigInt_add(&aBig, rBig));
	Test_assert(t, "BigInt_divMod extreme identity", !c::BigInt_neq(aBig, aOrigBig));
}

//The refusal rows: every check in BigInt_divMod, BigInt_div and BigInt_mod must fire with the
//expected error, and a, rem must be untouched after each. Each refusal is also driven with
//e_rr = NULL, which the retError macro tolerates. The rem aliasing b row at the end documents
//that sharing the divisor's storage is safe, because the divisor is copied out before the
//remainder is written.
static void Test_bigIntDivErrors(oxc::c::Test *t) {

	using namespace oxc;

	//a must stay above b on every refusal row below: the a < b early return legitimately
	//writes the quotient zero and the remainder, which would clobber the untouched checks.
	c::U64 aBuf[2] = { 0x0123456789ABCDEF, 0xFEDCBA9876543210 };
	c::U64 aCheckBuf[2] = { 0x0123456789ABCDEF, 0xFEDCBA9876543210 };
	c::U64 bBuf[2] = { 0x0FEDCBA9876543210, 0x1234567890ABCDEF };
	c::U64 zeroBuf[1] = { 0 };
	c::U64 remBuf[2] = { 0xAAAAAAAAAAAAAAAA, 0x5555555555555555 };
	c::U64 remCheckBuf[2] = { 0xAAAAAAAAAAAAAAAA, 0x5555555555555555 };
	c::U64 smallRemBuf[1] = { 0x1111111111111111 };
	c::U64 smallCheckBuf[1] = { 0x1111111111111111 };
	c::BigInt aBig = {}, bBig = {}, zeroBBig = {}, rBig = {};
	c::BigInt constABig = {}, constRBig = {}, aliasRBig = {}, smallRBig = {};
	c::BigInt aliasBBig = {};
	c::BigInt aExpectedBig = {}, rExpectedBig = {}, smallExpectedBig = {};
	c::Error err = c::Error_none();

	if (
		!c::BigInt_createRef(aBuf, 2, &aBig, &t->err) ||
		!c::BigInt_createRefConst(bBuf, 2, &bBig, &t->err) ||
		!c::BigInt_createRefConst(zeroBuf, 1, &zeroBBig, &t->err) ||
		!c::BigInt_createRef(remBuf, 2, &rBig, &t->err) ||
		!c::BigInt_createRefConst(aBuf, 2, &constABig, &t->err) ||
		!c::BigInt_createRefConst(remBuf, 2, &constRBig, &t->err) ||
		!c::BigInt_createRef(aBuf, 2, &aliasRBig, &t->err) ||
		!c::BigInt_createRef(aBuf, 2, &aliasBBig, &t->err) ||
		!c::BigInt_createRef(smallRemBuf, 1, &smallRBig, &t->err) ||
		!c::BigInt_createRefConst(aCheckBuf, 2, &aExpectedBig, &t->err) ||
		!c::BigInt_createRefConst(remCheckBuf, 2, &rExpectedBig, &t->err) ||
		!c::BigInt_createRefConst(smallCheckBuf, 1, &smallExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod errors createRef", false);
		return;
	}

	//A zero divisor is refused before anything is allocated, so it cannot leak.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod b zero fails", !c::BigInt_divMod(&aBig, zeroBBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod b zero generic", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_divMod b zero message", Test_bigIntDivMsg(&err, "BigInt_divMod()::b is zero"));
	Test_assert(t, "BigInt_divMod b zero a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod b zero rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//A null dividend is refused.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod null a fails", !c::BigInt_divMod(0, bBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod null a generic", err.genericError == c::EGenericError_NullPointer);
	Test_assert(t, "BigInt_divMod null a message", Test_bigIntDivMsg(&err, "BigInt_divMod()::a is required"));
	Test_assert(t, "BigInt_divMod null a a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod null a rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//A read only dividend is refused.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod const a fails", !c::BigInt_divMod(&constABig, bBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod const a generic", err.genericError == c::EGenericError_ConstData);
	Test_assert(t, "BigInt_divMod const a message", Test_bigIntDivMsg(&err, "BigInt_divMod()::a is read only"));
	Test_assert(t, "BigInt_divMod const a a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod const a rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//A read only remainder is refused.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod const rem fails", !c::BigInt_divMod(&aBig, bBig, &constRBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod const rem generic", err.genericError == c::EGenericError_ConstData);
	Test_assert(t, "BigInt_divMod const rem message", Test_bigIntDivMsg(&err, "BigInt_divMod()::rem is read only"));
	Test_assert(t, "BigInt_divMod const rem a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod const rem rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//A remainder sharing the dividend's storage is refused.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod rem alias fails", !c::BigInt_divMod(&aBig, bBig, &aliasRBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod rem alias generic", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_divMod rem alias message", Test_bigIntDivMsg(&err, "BigInt_divMod()::rem may not alias a"));
	Test_assert(t, "BigInt_divMod rem alias a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod rem alias rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//A remainder too small for the divisor is refused. This is the limit + 1 row: rem holds
	//b.length - 1 words, one short of the b.length the divisor needs.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod rem small fails", !c::BigInt_divMod(&aBig, bBig, &smallRBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod rem small generic", err.genericError == c::EGenericError_OutOfBounds);
	Test_assert(
		t, "BigInt_divMod rem small message",
		Test_bigIntDivMsg(&err, "BigInt_divMod()::rem needs at least b.length words")
	);

	Test_assert(t, "BigInt_divMod rem small a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod rem small rem untouched", !c::BigInt_neq(smallRBig, smallExpectedBig));

	//The BigInt_mod wrapper carries its own zero divisor message.
	err = c::Error_none();
	Test_assert(t, "BigInt_mod b zero fails", !c::BigInt_mod(&aBig, zeroBBig, t->alloc, &err));
	Test_assert(t, "BigInt_mod b zero generic", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_mod b zero message", Test_bigIntDivMsg(&err, "BigInt_mod()::b is zero"));
	Test_assert(t, "BigInt_mod b zero a untouched", !c::BigInt_neq(aBig, aExpectedBig));

	//A failing allocator drives the allocation path: the scratch buffers cannot be created, so the
	//Knuth call reports out of memory before any arithmetic runs, and a and rem are untouched. The
	//two word divisor forces the Knuth path, where the scratch allocation actually happens.
	const c::Allocator failAlloc = { .ptr = NULL, .alloc = bigIntDivFailAlloc, .free = bigIntDivFailFree };

	err = c::Error_none();
	Test_assert(t, "BigInt_divMod alloc fail", !c::BigInt_divMod(&aBig, bBig, &rBig, &failAlloc, &err));
	Test_assert(t, "BigInt_divMod alloc fail generic", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "BigInt_divMod alloc fail a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod alloc fail rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//The BigInt_mod wrapper allocates its remainder buffer through the same allocator, so a failing
	//allocator is refused there too, before any arithmetic, leaving a untouched.
	err = c::Error_none();
	Test_assert(t, "BigInt_mod alloc fail", !c::BigInt_mod(&aBig, bBig, &failAlloc, &err));
	Test_assert(t, "BigInt_mod alloc fail generic", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "BigInt_mod alloc fail a untouched", !c::BigInt_neq(aBig, aExpectedBig));

	//A divisor sharing the dividend's storage is refused before the Knuth path zeroes a, which
	//would leave a zeroed divisor and crash on a division by zero. This also covers the wrappers.
	err = c::Error_none();
	Test_assert(t, "BigInt_divMod b alias fails", !c::BigInt_divMod(&aBig, aliasBBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod b alias generic", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_divMod b alias message", Test_bigIntDivMsg(&err, "BigInt_divMod()::b may not alias a"));
	Test_assert(t, "BigInt_divMod b alias a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod b alias rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	err = c::Error_none();
	Test_assert(t, "BigInt_div b alias fails", !c::BigInt_div(&aBig, aliasBBig, t->alloc, &err));
	Test_assert(t, "BigInt_div b alias generic", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_div b alias message", Test_bigIntDivMsg(&err, "BigInt_divMod()::b may not alias a"));
	Test_assert(t, "BigInt_div b alias a untouched", !c::BigInt_neq(aBig, aExpectedBig));

	err = c::Error_none();
	Test_assert(t, "BigInt_mod b alias fails", !c::BigInt_mod(&aBig, aliasBBig, t->alloc, &err));
	Test_assert(t, "BigInt_mod b alias generic", err.genericError == c::EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_mod b alias message", Test_bigIntDivMsg(&err, "BigInt_divMod()::b may not alias a"));
	Test_assert(t, "BigInt_mod b alias a untouched", !c::BigInt_neq(aBig, aExpectedBig));

	//Every refusal also runs with e_rr = NULL: the retError macro is NULL safe, so the call
	//still reports failure through its return value and leaves the outputs untouched.
	Test_assert(t, "BigInt_divMod b zero e_rr null", !c::BigInt_divMod(&aBig, zeroBBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod null a e_rr null", !c::BigInt_divMod(0, bBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod const a e_rr null", !c::BigInt_divMod(&constABig, bBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod const rem e_rr null", !c::BigInt_divMod(&aBig, bBig, &constRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod rem alias e_rr null", !c::BigInt_divMod(&aBig, bBig, &aliasRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod rem small e_rr null", !c::BigInt_divMod(&aBig, bBig, &smallRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod b alias e_rr null", !c::BigInt_divMod(&aBig, aliasBBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_mod b zero e_rr null", !c::BigInt_mod(&aBig, zeroBBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod alloc fail e_rr null", !c::BigInt_divMod(&aBig, bBig, &rBig, &failAlloc, NULL));
	Test_assert(t, "BigInt_mod alloc fail e_rr null", !c::BigInt_mod(&aBig, bBig, &failAlloc, NULL));
	Test_assert(t, "BigInt_divMod e_rr null a untouched", !c::BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod e_rr null rem untouched", !c::BigInt_neq(rBig, rExpectedBig));

	//The remainder may share the divisor's storage: the Knuth path copies the divisor into its
	//scratch buffer before the remainder is written, and the a < b early return copies a into
	//the remainder before zeroing a. This row runs last, it overwrites the divisor's buffer.
	//2^128 - 1 divided by 2^127 + 2^63 + 1 gives quotient one and remainder
	//0x7FFFFFFFFFFFFFFF7FFFFFFFFFFFFFFE; the divisor's top bit is set, so no normalization
	//shift applies and the row stays off the mutants.
	c::U64 rabABuf[2] = { 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF };
	c::U64 rabBBuf[2] = { 0x8000000000000001, 0x8000000000000000 };
	c::U64 rabQBuf[1] = { 1 };
	c::U64 rabRExpectedBuf[2] = { 0x7FFFFFFFFFFFFFFE, 0x7FFFFFFFFFFFFFFF };
	c::BigInt rabABig = {}, rabBBig = {}, rabRBig = {}, rabQBig = {}, rabRExpectedBig = {};

	if (
		!c::BigInt_createRef(rabABuf, 2, &rabABig, &t->err) ||
		!c::BigInt_createRefConst(rabBBuf, 2, &rabBBig, &t->err) ||
		!c::BigInt_createRef(rabBBuf, 2, &rabRBig, &t->err) ||
		!c::BigInt_createRefConst(rabQBuf, 1, &rabQBig, &t->err) ||
		!c::BigInt_createRefConst(rabRExpectedBuf, 2, &rabRExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod rem alias b createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod rem alias b", c::BigInt_divMod(&rabABig, rabBBig, &rabRBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod rem alias b remainder", !c::BigInt_neq(rabRBig, rabRExpectedBig));
	Test_assert(t, "BigInt_divMod rem alias b a is quotient", !c::BigInt_neq(rabABig, rabQBig));
}

//The BigInt_div and BigInt_mod wrappers over 2^128 - 1: dividing by three gives an all fives
//quotient with no remainder, and reducing modulo seven leaves three.
static void Test_bigIntDivWrappers(oxc::c::Test *t) {

	using namespace oxc;

	c::U64 aBuf[2] = { 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF };
	c::U64 threeBuf[1] = { 3 };
	c::U64 sevenBuf[1] = { 7 };
	c::U64 quotientBuf[2] = { 0x5555555555555555, 0x5555555555555555 };
	c::U64 threeRemBuf[2] = { 3, 0 };
	c::BigInt aBig = {}, threeBig = {}, sevenBig = {}, quotientBig = {}, threeRemBig = {};

	if (
		!c::BigInt_createRef(aBuf, 2, &aBig, &t->err) ||
		!c::BigInt_createRefConst(threeBuf, 1, &threeBig, &t->err) ||
		!c::BigInt_createRefConst(sevenBuf, 1, &sevenBig, &t->err) ||
		!c::BigInt_createRefConst(quotientBuf, 2, &quotientBig, &t->err) ||
		!c::BigInt_createRefConst(threeRemBuf, 2, &threeRemBig, &t->err)
	) {
		Test_assert(t, "BigInt_div createRef", false);
		return;
	}

	//BigInt_div needs no remainder buffer and leaves the quotient in a.
	Test_assert(t, "BigInt_div", c::BigInt_div(&aBig, threeBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_div quotient", !c::BigInt_neq(aBig, quotientBig));

	//Reload a, since 2^128 - 1 mod 7 is 3.
	aBuf[0] = 0xFFFFFFFFFFFFFFFF;
	aBuf[1] = 0xFFFFFFFFFFFFFFFF;

	Test_assert(t, "BigInt_mod", c::BigInt_mod(&aBig, sevenBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_mod remainder", !c::BigInt_neq(aBig, threeRemBig));

	//A success row with e_rr = NULL: on success the function does not write e_rr, so NULL is safe.
	//100 / 7 = 14 remainder 2. The single word divisor below 2^32 keeps this on the
	//short division path.
	c::U64 nullABuf[1] = { 100 };
	c::U64 nullRBuf[1] = { 0 };
	c::U64 nullQBuf[1] = { 14 };
	c::U64 nullRExpectedBuf[1] = { 2 };
	c::BigInt nullABig = {}, nullRBig = {}, nullQBig = {}, nullRExpectedBig = {};

	if (
		!c::BigInt_createRef(nullABuf, 1, &nullABig, &t->err) ||
		!c::BigInt_createRef(nullRBuf, 1, &nullRBig, &t->err) ||
		!c::BigInt_createRefConst(nullQBuf, 1, &nullQBig, &t->err) ||
		!c::BigInt_createRefConst(nullRExpectedBuf, 1, &nullRExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod e_rr null createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod e_rr null", c::BigInt_divMod(&nullABig, sevenBig, &nullRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod e_rr null quotient", !c::BigInt_neq(nullABig, nullQBig));
	Test_assert(t, "BigInt_divMod e_rr null remainder", !c::BigInt_neq(nullRBig, nullRExpectedBig));

	//The Knuth path also takes e_rr = NULL on success. Here the dividend is larger than the
	//divisor, so the row runs the real Knuth loop and not the a < b early return:
	//(2^96 + 13) / (2^95 + 5) is two with remainder three. The divisor's top word has its top
	//bit set, so no normalization shift applies and the row stays off the mutants.
	c::U64 knABuf[2] = { 13, 0x100000000 };
	c::U64 knBBuf[2] = { 5, 0x80000000 };
	c::U64 knRBuf[2] = { 0, 0 };
	c::U64 knQBuf[1] = { 2 };
	c::U64 knRExpectedBuf[2] = { 3, 0 };
	c::BigInt knABig = {}, knRBig = {}, knBBig = {}, knQBig = {}, knRExpectedBig = {};

	if (
		!c::BigInt_createRef(knABuf, 2, &knABig, &t->err) ||
		!c::BigInt_createRef(knRBuf, 2, &knRBig, &t->err) ||
		!c::BigInt_createRefConst(knBBuf, 2, &knBBig, &t->err) ||
		!c::BigInt_createRefConst(knQBuf, 1, &knQBig, &t->err) ||
		!c::BigInt_createRefConst(knRExpectedBuf, 2, &knRExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod e_rr null Knuth createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod e_rr null Knuth", c::BigInt_divMod(&knABig, knBBig, &knRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod e_rr null Knuth quotient", !c::BigInt_neq(knABig, knQBig));
	Test_assert(t, "BigInt_divMod e_rr null Knuth remainder", !c::BigInt_neq(knRBig, knRExpectedBig));
}

extern "C" void Test_bigIntDivMod(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "BigInt_divMod");

	Test_bigIntDivFixed(t);
	Test_bigIntDivProperty(t);
	Test_bigIntDivExtreme(t);
	Test_bigIntDivErrors(t);
	Test_bigIntDivWrappers(t);
}
