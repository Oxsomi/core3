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

//BigInt_divMod, BigInt_div and BigInt_mod against fixed tables and a 300 pair property loop.

//The plain C headers, framework and table .inc go inside oxc::c for C linkage; the wrapper include
// above comes first at global scope because macOS pulls stdlib.h through the C headers.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/big_int.h"
	#include "test_types_container_big_int_div_tables.inc"
}}

using namespace oxc::c;

//An allocator that always fails, driving the allocation failure path of BigInt_divMod and BigInt_mod;
//the free is a no op because no allocation ever succeeds.
extern "C" Bool bigIntDivFailAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, Error_outOfMemory(0, "bigIntDivFailAlloc() simulated OOM"));

clean:
	return s_uccess;
}

extern "C" void bigIntDivFailFree(void *allocator, Buffer buf) {
	(void) allocator;
	(void) buf;
}

//xorshift64 exactly as the Python generator uses it, so the stream is deterministic and a
// failure names the pair index.
static U64 Test_bigIntDivXs(U64 state) {

	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return state;
}

//Fills count words from the stream and forces the top bit, so the value has exactly bits bits.
static void Test_bigIntDivGenBits(U64 *words, U64 count, U64 bits, U64 *state) {

	U64 topBits = bits - 64 * (count - 1);
	U64 mask = (topBits == 64) ? ~(U64) 0 : (((U64) 1 << topBits) - 1);

	for (U64 i = 0; i < count; ++i) {
		*state = Test_bigIntDivXs(*state);
		words[i] = *state;
	}

	words[count - 1] = (words[count - 1] & mask) | ((U64) 1 << (topBits - 1));
}

//Logs the first failing pair of the property loop once, so a failure names its pair while the
// loop itself holds no assert. The flag makes the log happen at most once per run.
static void Test_bigIntDivLogFail(Test *t, Bool *logged, U64 index, const C8 *what) {

	if (*logged)
		return;

	*logged = true;

	CharString msg = CharString_createNull();

	if (CharString_format(
		t->alloc, &msg, NULL, "BigInt_divMod property pair %llu failed: %s", (unsigned long long) index, what
	))
		Test_print(t, msg.ptr);

	CharString_free(&msg, t->alloc);
}

//Runs the fixed tables and checks every quotient and remainder against the table values.
static void Test_bigIntDivFixed(Test *t) {

	U64 aBuf[8] = { 0 };
	U64 remBuf[8] = { 0 };

	for (U64 i = 0; i < bigIntDivCaseCount; ++i) {

		const BigIntDivCase *row = &bigIntDivCases[i];
		BigInt aBig = {}, bBig = {}, rBig = {}, qTableBig = {}, rTableBig = {};

		//divMod writes the quotient into a in place, so a starts as a writable copy of the
		// table dividend.
		for (U64 w = 0; w < row->aWords; ++w)
			aBuf[w] = row->a[w];

		if (
			!BigInt_createRef(aBuf, row->aWords, &aBig, &t->err) ||
			!BigInt_createRefConst(row->b, row->bWords, &bBig, &t->err) ||
			!BigInt_createRef(remBuf, row->bWords, &rBig, &t->err) ||
			!BigInt_createRefConst(row->q, row->qWords, &qTableBig, &t->err) ||
			!BigInt_createRefConst(row->r, row->rWords, &rTableBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod fixed createRef", false);
			return;
		}

		Test_assert(t, "BigInt_divMod divMod", BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err));
		Test_assert(t, "BigInt_divMod quotient", !BigInt_neq(aBig, qTableBig));
		Test_assert(t, "BigInt_divMod remainder", !BigInt_neq(rBig, rTableBig));
	}
}

//300 stream pairs, every fourth one structured as a = b * Q + R with R at b - 1, b - 2 or just
// under b; checks divMod succeeds, r < b, a == q * b + r and the div and mod wrappers agree.
static void Test_bigIntDivProperty(Test *t) {

	U64 aBuf[64] = { 0 };
	U64 aOrigBuf[64] = { 0 };
	U64 bBuf[64] = { 0 };
	U64 remBuf[64] = { 0 };
	U64 divBuf[64] = { 0 };
	U64 modBuf[64] = { 0 };
	U64 bQBuf[16] = { 0 };
	U64 qBuf[4] = { 0 };
	U64 rBuf[8] = { 0 };
	U64 state = 0x243F6A8885A308D3;

	//Per property failure counts and the once only log flag: the loop counts instead of
	// asserting, and the four property asserts at the end of the function run once after it.
	U64 failDivMod = 0, failRemainder = 0, failIdentity = 0, failWrappers = 0;
	Bool loggedFail = false;

	for (U64 i = 0; i < 300; ++i) {

		U64 bitsA, bitsB, aWords, bWords;
		BigInt aBig = {}, bBig = {}, rBig = {};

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

			//Structured overwrite: b of 2..7 words with a forced top digit, Q of all ones
			// words, and R at b - 1, b - 2 or a random value stepped under b.
			const U64 topDigits[3] = { 0x80000000, 0x80000001, 0xFFFFFFFF };
			U64 sBWords = 2 + (state % 6);
			U64 topDigit = 0, sQWords = 0, sSel = 0;
			U64 borrow = 0;
			Bool atLeast = false;
			BigInt bQBig = {}, sQBig = {}, sRBig = {};

			state = Test_bigIntDivXs(state);
			topDigit = topDigits[state % 3];
			state = Test_bigIntDivXs(state);

			for (U64 w = 0; w < sBWords; ++w) {
				bBuf[w] = state;
				state = Test_bigIntDivXs(state);
			}

			bBuf[sBWords - 1] = (topDigit << 32) | (bBuf[sBWords - 1] & 0xFFFFFFFF);
			state = Test_bigIntDivXs(state);
			sQWords = 1 + (state % 3);
			state = Test_bigIntDivXs(state);
			sSel = state % 3;

			for (U64 w = 0; w < sQWords; ++w)
				qBuf[w] = 0xFFFFFFFF;

			if (sSel == 2) {

				state = Test_bigIntDivXs(state);

				for (U64 w = 0; w < sBWords; ++w) {
					rBuf[w] = state;
					state = Test_bigIntDivXs(state);
				}

				state = Test_bigIntDivXs(state);

				//Step R under b when the random value landed at or above it; R is below
				// 2 * b, so one subtraction is enough. Equal means R is b and steps to 0.
				atLeast = true;

				for (U64 w = sBWords; w-- > 0;) {
					if (rBuf[w] != bBuf[w]) {
						atLeast = rBuf[w] > bBuf[w];
						break;
					}
				}

				if (atLeast) {

					for (U64 w = 0; w < sBWords; ++w) {
						const U64 lessTop = rBuf[w] < bBuf[w];
						const U64 diff = rBuf[w] - bBuf[w] - borrow;
						borrow = lessTop || (borrow && rBuf[w] == bBuf[w]);
						rBuf[w] = diff;
					}
				}
			} else {

				//R = b - 1 or b - 2 with a borrow walk; b is at least 2^63 times
				// 2^(64 * (sBWords - 1)), so the walk never leaves the top word.
				const U64 sub = (sSel == 0) ? 1 : 2;
				borrow = sub;

				for (U64 w = 0; w < sBWords; ++w) {
					const U64 diff = bBuf[w] - borrow;
					const U64 nextBorrow = (bBuf[w] < borrow) ? 1 : 0;
					rBuf[w] = diff;
					borrow = nextBorrow;

					if (!borrow) {
						for (U64 w2 = w + 1; w2 < sBWords; ++w2)
							rBuf[w2] = bBuf[w2];
						break;
					}
				}
			}

			//a = b * Q + R through the container ops; the words above b are zeroed first so
			// the multiply never reads a stale word.
			for (U64 w = sBWords; w < sBWords + sQWords; ++w)
				bQBuf[w] = 0;

			for (U64 w = 0; w < sBWords; ++w)
				bQBuf[w] = bBuf[w];

			if (
				!BigInt_createRef(bQBuf, sBWords + sQWords, &bQBig, &t->err) ||
				!BigInt_createRefConst(qBuf, sQWords, &sQBig, &t->err) ||
				!BigInt_createRefConst(rBuf, sBWords, &sRBig, &t->err)
			) {
				Test_assert(t, "BigInt_divMod property structured createRef", false);
				return;
			}

			if (!BigInt_mul(&bQBig, sQBig, t->alloc, &t->err)) {
				Test_assert(t, "BigInt_divMod property structured mul", false);
				return;
			}

			if (!BigInt_add(&bQBig, sRBig)) {
				Test_assert(t, "BigInt_divMod property structured add", false);
				return;
			}

			aWords = bQBig.length;
			bWords = sBWords;

			for (U64 w = 0; w < aWords; ++w)
				aBuf[w] = bQBuf[w];
		}

		for (U64 w = 0; w < aWords; ++w)
			aOrigBuf[w] = aBuf[w];

		if (
			!BigInt_createRef(aBuf, aWords, &aBig, &t->err) ||
			!BigInt_createRefConst(bBuf, bWords, &bBig, &t->err) ||
			!BigInt_createRef(remBuf, bWords, &rBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property createRef", false);
			return;
		}

		//divMod must succeed; the remainder and identity checks below need its results, so a
		// failed pair is counted and skipped.
		if (BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err)) {

			if (!BigInt_lt(rBig, bBig)) {

				++failRemainder;
				Test_bigIntDivLogFail(t, &loggedFail, i, "remainder not below divisor");
			}
		} else {

			++failDivMod;
			Test_bigIntDivLogFail(t, &loggedFail, i, "divMod failed");
			continue;
		}

		//The wrappers must agree with divMod: reload the original dividend for each.
		for (U64 w = 0; w < aWords; ++w) {
			divBuf[w] = aOrigBuf[w];
			modBuf[w] = aOrigBuf[w];
		}

		BigInt divBig = {}, modBig = {};

		if (
			!BigInt_createRef(divBuf, aWords, &divBig, &t->err) ||
			!BigInt_createRef(modBuf, aWords, &modBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property wrapper createRef", false);
			return;
		}

		const Bool divOk = BigInt_div(&divBig, bBig, t->alloc, &t->err);
		const Bool modOk = BigInt_mod(&modBig, bBig, t->alloc, &t->err);

		if (!divOk || !modOk || BigInt_neq(divBig, aBig) || BigInt_neq(modBig, rBig)) {

			++failWrappers;
			Test_bigIntDivLogFail(t, &loggedFail, i, "div or mod wrapper disagrees");
		}

		//Rebuild a == q * b + r from the pieces divMod produced; this runs last and
		// overwrites aBuf.
		BigInt aOrigBig = {}, qBig = {};

		if (
			!BigInt_createRefConst(aOrigBuf, aWords, &aOrigBig, &t->err) ||
			!BigInt_createRef(aBuf, aWords, &qBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property identity createRef", false);
			return;
		}

		if (
			!BigInt_mul(&qBig, bBig, t->alloc, &t->err) ||
			!BigInt_add(&qBig, rBig) ||
			BigInt_neq(qBig, aOrigBig)
		) {
			++failIdentity;
			Test_bigIntDivLogFail(t, &loggedFail, i, "identity a == q * b + r failed");
		}
	}

	//One assert per property: each count holds the pairs that broke that property, and the first
	// failing pair was already logged inside the loop.
	Test_assert(t, "BigInt_divMod property divMod succeeded", failDivMod == 0);
	Test_assert(t, "BigInt_divMod property remainder below divisor", failRemainder == 0);
	Test_assert(t, "BigInt_divMod property identity", failIdentity == 0);
	Test_assert(t, "BigInt_divMod property wrappers agree", failWrappers == 0);
}

//The 16320 bit extreme: a is 2^16320 - 1 over 255 words of ones, b is 2^1024 - 1 over 16;
//the identity a == q * b + r with r < b pins the quotient down without hardcoding it.
static void Test_bigIntDivExtreme(Test *t) {

	U64 aBuf[255] = { 0 };
	U64 aOrigBuf[255] = { 0 };
	U64 bBuf[16] = { 0 };
	U64 remBuf[16] = { 0 };
	BigInt aBig = {}, aOrigBig = {}, bBig = {}, rBig = {};

	for (U64 w = 0; w < 255; ++w) {
		aBuf[w] = ~(U64) 0;
		aOrigBuf[w] = ~(U64) 0;
	}

	for (U64 w = 0; w < 16; ++w)
		bBuf[w] = ~(U64) 0;

	if (
		!BigInt_createRef(aBuf, 255, &aBig, &t->err) ||
		!BigInt_createRefConst(aOrigBuf, 255, &aOrigBig, &t->err) ||
		!BigInt_createRefConst(bBuf, 16, &bBig, &t->err) ||
		!BigInt_createRef(remBuf, 16, &rBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod extreme createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod extreme divMod", BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod extreme remainder below divisor", BigInt_lt(rBig, bBig));

	//The quotient sits in aBuf with zero words above it, so the a word view holds q exactly
	// and q * b stays below a, which fits the same 255 words.
	Test_assert(t, "BigInt_divMod extreme identity mul", BigInt_mul(&aBig, bBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod extreme identity add", BigInt_add(&aBig, rBig));
	Test_assert(t, "BigInt_divMod extreme identity", !BigInt_neq(aBig, aOrigBig));
}

//Refusal rows: every check of BigInt_divMod, BigInt_div and BigInt_mod fires with the expected
// error, leaves a and rem untouched, and each refusal also runs with e_rr = NULL.
static void Test_bigIntDivErrors(Test *t) {

	//a must stay above b on every refusal row below: the a < b early return legitimately
	// writes the quotient zero and the remainder, which would clobber the untouched checks.
	U64 aBuf[2] = { 0x0123456789ABCDEF, 0xFEDCBA9876543210 };
	U64 aCheckBuf[2] = { 0x0123456789ABCDEF, 0xFEDCBA9876543210 };
	U64 bBuf[2] = { 0x0FEDCBA9876543210, 0x1234567890ABCDEF };
	U64 zeroBuf[2] = { 0 };
	U64 remBuf[2] = { 0xAAAAAAAAAAAAAAAA, 0x5555555555555555 };
	U64 remCheckBuf[2] = { 0xAAAAAAAAAAAAAAAA, 0x5555555555555555 };
	U64 smallRemBuf[1] = { 0x1111111111111111 };
	U64 smallCheckBuf[1] = { 0x1111111111111111 };
	BigInt aBig = {}, bBig = {}, zeroBBig = {}, rBig = {};
	BigInt constABig = {}, constRBig = {}, aliasRBig = {}, smallRBig = {};
	BigInt aliasBBig = {};
	BigInt aExpectedBig = {}, rExpectedBig = {}, smallExpectedBig = {};
	Error err = Error_none();

	if (
		!BigInt_createRef(aBuf, 2, &aBig, &t->err) ||
		!BigInt_createRefConst(bBuf, 2, &bBig, &t->err) ||
		!BigInt_createRefConst(zeroBuf, 2, &zeroBBig, &t->err) ||
		!BigInt_createRef(remBuf, 2, &rBig, &t->err) ||
		!BigInt_createRefConst(aBuf, 2, &constABig, &t->err) ||
		!BigInt_createRefConst(remBuf, 2, &constRBig, &t->err) ||
		!BigInt_createRef(aBuf, 2, &aliasRBig, &t->err) ||
		!BigInt_createRef(aBuf, 2, &aliasBBig, &t->err) ||
		!BigInt_createRef(smallRemBuf, 1, &smallRBig, &t->err) ||
		!BigInt_createRefConst(aCheckBuf, 2, &aExpectedBig, &t->err) ||
		!BigInt_createRefConst(remCheckBuf, 2, &rExpectedBig, &t->err) ||
		!BigInt_createRefConst(smallCheckBuf, 1, &smallExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod errors createRef", false);
		return;
	}

	//A real zero divisor spanning two words is refused before anything is allocated, so it
	// cannot leak: the zero check has to look at every word, and a zero word is padding.
	err = Error_none();
	Test_assert(t, "BigInt_divMod b zero fails", !BigInt_divMod(&aBig, zeroBBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod b zero generic", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_divMod b zero paramId", err.paramId == 2);
	Test_assert(t, "BigInt_divMod b zero errorSubId", err.errorSubId == 0);
	Test_assert(t, "BigInt_divMod b zero a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod b zero rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//A null dividend is refused.
	err = Error_none();
	Test_assert(t, "BigInt_divMod null a fails", !BigInt_divMod(0, bBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod null a generic", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "BigInt_divMod null a paramId", err.paramId == 1);
	Test_assert(t, "BigInt_divMod null a errorSubId", err.errorSubId == 0);
	Test_assert(t, "BigInt_divMod null a a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod null a rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//A read only dividend is refused.
	err = Error_none();
	Test_assert(t, "BigInt_divMod const a fails", !BigInt_divMod(&constABig, bBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod const a generic", err.genericError == EGenericError_ConstData);
	Test_assert(t, "BigInt_divMod const a paramId", err.paramId == 1);
	Test_assert(t, "BigInt_divMod const a errorSubId", err.errorSubId == 0);
	Test_assert(t, "BigInt_divMod const a a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod const a rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//A read only remainder is refused.
	err = Error_none();
	Test_assert(t, "BigInt_divMod const rem fails", !BigInt_divMod(&aBig, bBig, &constRBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod const rem generic", err.genericError == EGenericError_ConstData);
	Test_assert(t, "BigInt_divMod const rem paramId", err.paramId == 3);
	Test_assert(t, "BigInt_divMod const rem errorSubId", err.errorSubId == 0);
	Test_assert(t, "BigInt_divMod const rem a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod const rem rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//A remainder sharing the dividend's storage is refused.
	err = Error_none();
	Test_assert(t, "BigInt_divMod rem alias fails", !BigInt_divMod(&aBig, bBig, &aliasRBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod rem alias generic", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_divMod rem alias paramId", err.paramId == 3);
	Test_assert(t, "BigInt_divMod rem alias errorSubId", err.errorSubId == 0);
	Test_assert(t, "BigInt_divMod rem alias a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod rem alias rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//A remainder too small for the divisor is refused. This is the limit + 1 row: rem holds
	// b.length - 1 words, one short of the b.length the divisor needs.
	err = Error_none();
	Test_assert(t, "BigInt_divMod rem small fails", !BigInt_divMod(&aBig, bBig, &smallRBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod rem small generic", err.genericError == EGenericError_OutOfBounds);
	Test_assert(t, "BigInt_divMod rem small paramId", err.paramId == 3);
	Test_assert(t, "BigInt_divMod rem small errorSubId", err.errorSubId == 0);

	Test_assert(t, "BigInt_divMod rem small a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod rem small rem untouched", !BigInt_neq(smallRBig, smallExpectedBig));

	//The BigInt_mod wrapper refuses a zero divisor with its own error code.
	err = Error_none();
	Test_assert(t, "BigInt_mod b zero fails", !BigInt_mod(&aBig, zeroBBig, t->alloc, &err));
	Test_assert(t, "BigInt_mod b zero generic", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_mod b zero paramId", err.paramId == 2);
	Test_assert(t, "BigInt_mod b zero errorSubId", err.errorSubId == 2);
	Test_assert(t, "BigInt_mod b zero a untouched", !BigInt_neq(aBig, aExpectedBig));

	//A failing allocator drives the allocation path: the scratch buffers cannot be created, so the
	// call reports out of memory before any arithmetic and a and rem stay untouched.
	const Allocator failAlloc = { .ptr = NULL, .alloc = bigIntDivFailAlloc, .free = bigIntDivFailFree };

	err = Error_none();
	Test_assert(t, "BigInt_divMod alloc fail", !BigInt_divMod(&aBig, bBig, &rBig, &failAlloc, &err));
	Test_assert(t, "BigInt_divMod alloc fail generic", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "BigInt_divMod alloc fail a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod alloc fail rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//The BigInt_mod wrapper allocates its remainder buffer through the same allocator, so a failing
	// allocator is refused there too, before any arithmetic, leaving a untouched.
	err = Error_none();
	Test_assert(t, "BigInt_mod alloc fail", !BigInt_mod(&aBig, bBig, &failAlloc, &err));
	Test_assert(t, "BigInt_mod alloc fail generic", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "BigInt_mod alloc fail a untouched", !BigInt_neq(aBig, aExpectedBig));

	//A divisor sharing the dividend's storage is refused before the Knuth path zeroes a, which
	// would leave a zeroed divisor and crash on a division by zero. This also covers the wrappers.
	err = Error_none();
	Test_assert(t, "BigInt_divMod b alias fails", !BigInt_divMod(&aBig, aliasBBig, &rBig, t->alloc, &err));
	Test_assert(t, "BigInt_divMod b alias generic", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_divMod b alias paramId", err.paramId == 2);
	Test_assert(t, "BigInt_divMod b alias errorSubId", err.errorSubId == 1);
	Test_assert(t, "BigInt_divMod b alias a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod b alias rem untouched", !BigInt_neq(rBig, rExpectedBig));

	err = Error_none();
	Test_assert(t, "BigInt_div b alias fails", !BigInt_div(&aBig, aliasBBig, t->alloc, &err));
	Test_assert(t, "BigInt_div b alias generic", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_div b alias paramId", err.paramId == 2);
	Test_assert(t, "BigInt_div b alias errorSubId", err.errorSubId == 1);
	Test_assert(t, "BigInt_div b alias a untouched", !BigInt_neq(aBig, aExpectedBig));

	err = Error_none();
	Test_assert(t, "BigInt_mod b alias fails", !BigInt_mod(&aBig, aliasBBig, t->alloc, &err));
	Test_assert(t, "BigInt_mod b alias generic", err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "BigInt_mod b alias paramId", err.paramId == 2);
	Test_assert(t, "BigInt_mod b alias errorSubId", err.errorSubId == 1);
	Test_assert(t, "BigInt_mod b alias a untouched", !BigInt_neq(aBig, aExpectedBig));

	//Every refusal also runs with e_rr = NULL: the retError macro is NULL safe, so the call
	// still reports failure through its return value and leaves the outputs untouched.
	Test_assert(t, "BigInt_divMod b zero e_rr null", !BigInt_divMod(&aBig, zeroBBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod null a e_rr null", !BigInt_divMod(0, bBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod const a e_rr null", !BigInt_divMod(&constABig, bBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod const rem e_rr null", !BigInt_divMod(&aBig, bBig, &constRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod rem alias e_rr null", !BigInt_divMod(&aBig, bBig, &aliasRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod rem small e_rr null", !BigInt_divMod(&aBig, bBig, &smallRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod b alias e_rr null", !BigInt_divMod(&aBig, aliasBBig, &rBig, t->alloc, NULL));
	Test_assert(t, "BigInt_mod b zero e_rr null", !BigInt_mod(&aBig, zeroBBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod alloc fail e_rr null", !BigInt_divMod(&aBig, bBig, &rBig, &failAlloc, NULL));
	Test_assert(t, "BigInt_mod alloc fail e_rr null", !BigInt_mod(&aBig, bBig, &failAlloc, NULL));
	Test_assert(t, "BigInt_divMod e_rr null a untouched", !BigInt_neq(aBig, aExpectedBig));
	Test_assert(t, "BigInt_divMod e_rr null rem untouched", !BigInt_neq(rBig, rExpectedBig));

	//The remainder may share the divisor's storage, which is safe: 2^128 - 1 over 2^127 + 2^63 + 1
	// gives quotient 1 and remainder 0x7FFFFFFFFFFFFFFF7FFFFFFFFFFFFFFE; this row runs last.
	U64 rabABuf[2] = { 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF };
	U64 rabBBuf[2] = { 0x8000000000000001, 0x8000000000000000 };
	U64 rabQBuf[1] = { 1 };
	U64 rabRExpectedBuf[2] = { 0x7FFFFFFFFFFFFFFE, 0x7FFFFFFFFFFFFFFF };
	BigInt rabABig = {}, rabBBig = {}, rabRBig = {}, rabQBig = {}, rabRExpectedBig = {};

	if (
		!BigInt_createRef(rabABuf, 2, &rabABig, &t->err) ||
		!BigInt_createRefConst(rabBBuf, 2, &rabBBig, &t->err) ||
		!BigInt_createRef(rabBBuf, 2, &rabRBig, &t->err) ||
		!BigInt_createRefConst(rabQBuf, 1, &rabQBig, &t->err) ||
		!BigInt_createRefConst(rabRExpectedBuf, 2, &rabRExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod rem alias b createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod rem alias b", BigInt_divMod(&rabABig, rabBBig, &rabRBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod rem alias b remainder", !BigInt_neq(rabRBig, rabRExpectedBig));
	Test_assert(t, "BigInt_divMod rem alias b a is quotient", !BigInt_neq(rabABig, rabQBig));
}

//The BigInt_div and BigInt_mod wrappers over 2^128 - 1: dividing by three gives an all fives
// quotient with no remainder, modulo seven leaves three, and a zero high word is padding.
static void Test_bigIntDivWrappers(Test *t) {

	U64 aBuf[2] = { 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF };
	U64 threeBuf[1] = { 3 };
	U64 sevenBuf[1] = { 7 };
	U64 quotientBuf[2] = { 0x5555555555555555, 0x5555555555555555 };
	U64 threeRemBuf[2] = { 3, 0 };
	BigInt aBig = {}, threeBig = {}, sevenBig = {}, quotientBig = {}, threeRemBig = {};

	if (
		!BigInt_createRef(aBuf, 2, &aBig, &t->err) ||
		!BigInt_createRefConst(threeBuf, 1, &threeBig, &t->err) ||
		!BigInt_createRefConst(sevenBuf, 1, &sevenBig, &t->err) ||
		!BigInt_createRefConst(quotientBuf, 2, &quotientBig, &t->err) ||
		!BigInt_createRefConst(threeRemBuf, 2, &threeRemBig, &t->err)
	) {
		Test_assert(t, "BigInt_div createRef", false);
		return;
	}

	//BigInt_div needs no remainder buffer and leaves the quotient in a.
	Test_assert(t, "BigInt_div", BigInt_div(&aBig, threeBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_div quotient", !BigInt_neq(aBig, quotientBig));

	//Reload a, since 2^128 - 1 mod 7 is 3.
	aBuf[0] = 0xFFFFFFFFFFFFFFFF;
	aBuf[1] = 0xFFFFFFFFFFFFFFFF;

	Test_assert(t, "BigInt_mod", BigInt_mod(&aBig, sevenBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_mod remainder", !BigInt_neq(aBig, threeRemBig));

	//A padded divisor is not a zero divisor: b = {5, 0} holds 5 with a zero high word, so BigInt_mod
	// divides by 5; the remainder of 2^128 + 3 * 2^64 + 7 mod 5 is 1 and a keeps its word count.
	U64 padABuf[3] = { 7, 3, 1 };
	U64 padBBuf[2] = { 5, 0 };
	U64 padRemBuf[3] = { 1, 0, 0 };
	BigInt padABig = {}, padBBig = {}, padRemBig = {};

	if (
		!BigInt_createRef(padABuf, 3, &padABig, &t->err) ||
		!BigInt_createRefConst(padBBuf, 2, &padBBig, &t->err) ||
		!BigInt_createRefConst(padRemBuf, 3, &padRemBig, &t->err)
	) {
		Test_assert(t, "BigInt_mod padded divisor createRef", false);
		return;
	}

	Test_assert(t, "BigInt_mod padded divisor", BigInt_mod(&padABig, padBBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_mod padded divisor remainder", !BigInt_neq(padABig, padRemBig));

	//A success row with e_rr = NULL: 100 / 7 = 14 remainder 2 on the short division path.
	U64 nullABuf[1] = { 100 };
	U64 nullRBuf[1] = { 0 };
	U64 nullQBuf[1] = { 14 };
	U64 nullRExpectedBuf[1] = { 2 };
	BigInt nullABig = {}, nullRBig = {}, nullQBig = {}, nullRExpectedBig = {};

	if (
		!BigInt_createRef(nullABuf, 1, &nullABig, &t->err) ||
		!BigInt_createRef(nullRBuf, 1, &nullRBig, &t->err) ||
		!BigInt_createRefConst(nullQBuf, 1, &nullQBig, &t->err) ||
		!BigInt_createRefConst(nullRExpectedBuf, 1, &nullRExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod e_rr null createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod e_rr null", BigInt_divMod(&nullABig, sevenBig, &nullRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod e_rr null quotient", !BigInt_neq(nullABig, nullQBig));
	Test_assert(t, "BigInt_divMod e_rr null remainder", !BigInt_neq(nullRBig, nullRExpectedBig));

	//The Knuth path with e_rr = NULL on success: (2^96 + 13) / (2^95 + 5) is two with remainder
	// three; the dividend is larger than the divisor, so the real Knuth loop runs.
	U64 knABuf[2] = { 13, 0x100000000 };
	U64 knBBuf[2] = { 5, 0x80000000 };
	U64 knRBuf[2] = { 0, 0 };
	U64 knQBuf[1] = { 2 };
	U64 knRExpectedBuf[2] = { 3, 0 };
	BigInt knABig = {}, knRBig = {}, knBBig = {}, knQBig = {}, knRExpectedBig = {};

	if (
		!BigInt_createRef(knABuf, 2, &knABig, &t->err) ||
		!BigInt_createRef(knRBuf, 2, &knRBig, &t->err) ||
		!BigInt_createRefConst(knBBuf, 2, &knBBig, &t->err) ||
		!BigInt_createRefConst(knQBuf, 1, &knQBig, &t->err) ||
		!BigInt_createRefConst(knRExpectedBuf, 2, &knRExpectedBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod e_rr null Knuth createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod e_rr null Knuth", BigInt_divMod(&knABig, knBBig, &knRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod e_rr null Knuth quotient", !BigInt_neq(knABig, knQBig));
	Test_assert(t, "BigInt_divMod e_rr null Knuth remainder", !BigInt_neq(knRBig, knRExpectedBig));
}

extern "C" void Test_bigIntDivMod(Test *t) {

	Test_setModule(t, "BigInt_divMod");

	Test_bigIntDivFixed(t);
	Test_bigIntDivProperty(t);
	Test_bigIntDivExtreme(t);
	Test_bigIntDivErrors(t);
	Test_bigIntDivWrappers(t);
}
