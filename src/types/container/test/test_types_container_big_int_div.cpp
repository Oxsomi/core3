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

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/buffer_base.h"
	#include "types/container/big_int.h"
	#include "test_types_container_big_int_div_tables.inc"
}}

using namespace oxc::c;

extern "C" Bool bigIntDivFailAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr);

//Fixed seed xorshift64, so the stream is deterministic and a failure names the pair index.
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

	for(U64 i = 0; i < count; ++i) {
		*state = Test_bigIntDivXs(*state);
		words[i] = *state;
	}

	words[count - 1] = (words[count - 1] & mask) | ((U64) 1 << (topBits - 1));
}

//Logs the first failing pair of the property loop once, so a failure names its pair while the
// loop itself holds no assert. The flag makes the log happen at most once per run.
static void Test_bigIntDivLogFail(Test *t, Bool *logged, U64 index, const C8 *what) {

	if(*logged)
		return;

	*logged = true;

	oxc::String msg(*t->alloc);

	if(msg.format(nullptr, "BigInt_divMod property pair %llu failed: %s", (unsigned long long) index, what))
		Test_print(t, msg.handle().ptr);
}

//Runs the fixed tables and checks every quotient and remainder against the table values.
static void Test_bigIntDivFixed(Test *t) {

	U64 aBuf[8] = { 0 };
	U64 remBuf[8] = { 0 };

	for(const BigIntDivCase &fixture : bigIntDivCases) {

		const BigIntDivCase *row = &fixture;
		BigInt aBig = {}, bBig = {}, rBig = {}, qTableBig = {}, rTableBig = {};

		Buffer_memcpy(Buffer_createRef(aBuf, sizeof(aBuf)), Buffer_createRefConst(row->a, row->aWords * sizeof(U64)));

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

		Test_assert(
			t, row->name, BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err) &&
			aBig.length == row->aWords && rBig.length == row->bWords &&
			BigInt_eq(aBig, qTableBig) && BigInt_eq(rBig, rTableBig)
		);
	}
}

//300 stream pairs, every fourth one structured as a = b * Q + R with R at b - 1, b - 2 or just
// under b; checks divMod succeeds, r < b, a == q * b + r and the div and mod wrappers agree.
static void Test_bigIntDivProperty(Test *t) {

	U64 aBuf[128] = { 0 };
	U64 aOrigBuf[64] = { 0 };
	U64 bBuf[64] = { 0 };
	U64 remBuf[64] = { 0 };
	U64 divBuf[64] = { 0 };
	U64 modBuf[64] = { 0 };
	U64 bQBuf[16] = { 0 };
	U64 qBuf[4] = { 0 };
	U64 rBuf[8] = { 0 };
	U64 state = 0x243F6A8885A308D3;

	U64 failDivMod = 0, failRemainder = 0, failIdentity = 0, failWrappers = 0;
	Bool loggedFail = false;

	for(U64 i = 0; i < 300; ++i) {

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

		if((i & 3) == 0) {

			const U64 topDigits[3] = { 0x80000000, 0x80000001, 0xFFFFFFFF };
			U64 sBWords = 2 + (state % 6);
			U64 topDigit = 0, sQWords = 0, sSel = 0;
			BigInt bQBig = {}, sQBig = {}, sRBig = {};

			state = Test_bigIntDivXs(state);
			topDigit = topDigits[state % 3];
			state = Test_bigIntDivXs(state);

			for(U64 w = 0; w < sBWords; ++w) {
				bBuf[w] = state;
				state = Test_bigIntDivXs(state);
			}

			bBuf[sBWords - 1] = (topDigit << 32) | (bBuf[sBWords - 1] & 0xFFFFFFFF);
			state = Test_bigIntDivXs(state);
			sQWords = 1 + (state % 3);
			state = Test_bigIntDivXs(state);
			sSel = state % 3;

			for(U64 w = 0; w < sQWords; ++w)
				qBuf[w] = U64_MAX;

			BigInt divisor = {};

			if (
				!BigInt_createRefConst(bBuf, sBWords, &divisor, &t->err) ||
				!BigInt_createRef(bQBuf, sBWords + sQWords, &bQBig, &t->err) ||
				!BigInt_createRefConst(qBuf, sQWords, &sQBig, &t->err) ||
				!BigInt_createRef(rBuf, sBWords, &sRBig, &t->err) ||
				!BigInt_set(&bQBig, divisor, false, t->alloc, &t->err)
			) {
				Test_assert(t, "structured operands", false);
				return;
			}

			if(sSel == 2) {

				for(U64 w = 0; w < sBWords; ++w) {
					state = Test_bigIntDivXs(state);
					rBuf[w] = state;
				}

				if(BigInt_geq(sRBig, divisor) && !BigInt_sub(&sRBig, divisor)) {
					Test_assert(t, "reduce remainder", false);
					return;
				}
			}

			else {

				const U64 delta = 1 + sSel;
				BigInt difference = {};

				if (
					!BigInt_createRefConst(&delta, 1, &difference, &t->err) ||
					!BigInt_set(&sRBig, divisor, false, t->alloc, &t->err) ||
					!BigInt_sub(&sRBig, difference)
				) {
					Test_assert(t, "near divisor", false);
					return;
				}
			}

			if(!BigInt_mul(&bQBig, sQBig, t->alloc, &t->err)) {
				Test_assert(t, "BigInt_divMod property structured mul", false);
				return;
			}

			if(!BigInt_add(&bQBig, sRBig)) {
				Test_assert(t, "BigInt_divMod property structured add", false);
				return;
			}

			aWords = bQBig.length;
			bWords = sBWords;

			Buffer_memcpy(Buffer_createRef(aBuf, sizeof(aBuf)), BigInt_bufferConst(bQBig));
		}

		const U64 inputBytes = aWords * sizeof(U64);
		Buffer_memcpy(Buffer_createRef(aOrigBuf, inputBytes), Buffer_createRefConst(aBuf, inputBytes));

		if (
			!BigInt_createRef(aBuf, aWords, &aBig, &t->err) ||
			!BigInt_createRefConst(bBuf, bWords, &bBig, &t->err) ||
			!BigInt_createRef(remBuf, bWords, &rBig, &t->err)
		) {
			Test_assert(t, "BigInt_divMod property createRef", false);
			return;
		}

		if(BigInt_divMod(&aBig, bBig, &rBig, t->alloc, &t->err)) {

			if(!BigInt_lt(rBig, bBig)) {
				++failRemainder;
				Test_bigIntDivLogFail(t, &loggedFail, i, "remainder not below divisor");
			}
		}

		else {
			++failDivMod;
			Test_bigIntDivLogFail(t, &loggedFail, i, "divMod failed");
			continue;
		}

		Buffer_memcpy(Buffer_createRef(divBuf, inputBytes), Buffer_createRefConst(aOrigBuf, inputBytes));
		Buffer_memcpy(Buffer_createRef(modBuf, inputBytes), Buffer_createRefConst(aOrigBuf, inputBytes));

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

		if(!divOk || !modOk || BigInt_neq(divBig, aBig) || BigInt_neq(modBig, rBig)) {
			++failWrappers;
			Test_bigIntDivLogFail(t, &loggedFail, i, "div or mod wrapper disagrees");
		}

		BigInt aOrigBig = {}, qBig = {};

		if (
			!BigInt_createRefConst(aOrigBuf, aWords, &aOrigBig, &t->err) ||
			!BigInt_createRef(aBuf, aWords + bWords, &qBig, &t->err) ||
			!BigInt_set(&qBig, aBig, false, t->alloc, &t->err)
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

	for(U64 w = 0; w < 255; ++w) {
		aBuf[w] = ~(U64) 0;
		aOrigBuf[w] = ~(U64) 0;
	}

	for(U64 w = 0; w < 16; ++w)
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

	Test_assert(t, "BigInt_divMod extreme identity mul", BigInt_mul(&aBig, bBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_divMod extreme identity add", BigInt_add(&aBig, rBig));
	Test_assert(t, "BigInt_divMod extreme identity", BigInt_eq(aBig, aOrigBig));
}

enum BigIntDivOp {
	DivMod,
	Divide,
	Modulo
};

struct BigIntDivRefusalRow {
	const C8 *name;
	BigIntDivOp op;
	BigInt *a;
	BigInt b;
	BigInt *rem;
	const Allocator *alloc;
	EGenericError kind;
	U32 param;
	U32 sub;
};

static Bool Test_bigIntDivRefused(const BigIntDivRefusalRow &row, Error *e_rr) {

	if(row.op == DivMod)
		return !BigInt_divMod(row.a, row.b, row.rem, row.alloc, e_rr);

	if(row.op == Divide)
		return !BigInt_div(row.a, row.b, row.alloc, e_rr);

	return !BigInt_mod(row.a, row.b, row.alloc, e_rr);
}

static void Test_bigIntDivErrors(Test *t) {

	Allocator fail = *t->alloc, incomplete = *t->alloc;
	fail.alloc = bigIntDivFailAlloc;
	incomplete.free = nullptr;
	const Allocator *alloc = t->alloc;

	const U64 expected[] = { 9, 8, 7, 6, 5, 4, 0, 0 };
	U64 words[8] = {};
	const Buffer original = Buffer_createRefConst(expected, sizeof(expected));
	const Buffer data = Buffer_createRef(words, sizeof(words));
	Buffer_memcpy(data, original);

	BigInt a = {}, b = {}, r = {}, zero = {}, ca = {}, cr = {}, ah = {}, bh = {}, small = {};

	if (
		!BigInt_createRef(words, 2, &a, &t->err) ||
		!BigInt_createRef(words + 2, 2, &b, &t->err) ||
		!BigInt_createRef(words + 4, 2, &r, &t->err) ||
		!BigInt_createRef(words + 6, 2, &zero, &t->err) ||
		!BigInt_createRefConst(words, 2, &ca, &t->err) ||
		!BigInt_createRefConst(words + 4, 2, &cr, &t->err) ||
		!BigInt_createRef(words + 1, 1, &ah, &t->err) ||
		!BigInt_createRef(words + 3, 1, &bh, &t->err) ||
		!BigInt_createRef(words + 4, 1, &small, &t->err)
	) {
		Test_assert(t, "refusal views", false);
		return;
	}

	BigInt missing = {};
	missing.length = 2;

	const BigIntDivRefusalRow rows[] = {
		{ "null a", DivMod, nullptr, b, &r, alloc, EGenericError_NullPointer, 0, 0 },
		{ "missing a data", DivMod, &missing, b, &r, alloc, EGenericError_NullPointer, 0, 0 },
		{ "missing b data", DivMod, &a, missing, &r, alloc, EGenericError_NullPointer, 1, 0 },
		{ "missing rem data", DivMod, &a, b, &missing, alloc, EGenericError_NullPointer, 2, 0 },
		{ "const a", DivMod, &ca, b, &r, alloc, EGenericError_ConstData, 0, 0 },
		{ "zero", DivMod, &a, zero, &r, alloc, EGenericError_InvalidParameter, 1, 0 },
		{ "zero mod", Modulo, &a, zero, nullptr, alloc, EGenericError_InvalidParameter, 1, 2 },
		{ "alias", DivMod, &a, a, &r, alloc, EGenericError_InvalidParameter, 1, 1 },
		{ "alias div", Divide, &a, a, nullptr, alloc, EGenericError_InvalidParameter, 1, 1 },
		{ "alias mod", Modulo, &a, a, nullptr, &fail, EGenericError_InvalidParameter, 1, 1 },
		{ "b inside a", DivMod, &a, ah, &r, alloc, EGenericError_InvalidParameter, 1, 1 },
		{ "const rem", DivMod, &a, b, &cr, alloc, EGenericError_ConstData, 2, 0 },
		{ "rem aliases a", DivMod, &a, b, &a, alloc, EGenericError_InvalidParameter, 2, 0 },
		{ "rem aliases b", DivMod, &a, b, &b, alloc, EGenericError_InvalidParameter, 2, 2 },
		{ "rem inside a", DivMod, &a, b, &ah, alloc, EGenericError_InvalidParameter, 2, 0 },
		{ "rem inside b", DivMod, &a, b, &bh, alloc, EGenericError_InvalidParameter, 2, 2 },
		{ "a inside rem", DivMod, &ah, b, &a, alloc, EGenericError_InvalidParameter, 2, 0 },
		{ "b inside rem", DivMod, &a, bh, &b, alloc, EGenericError_InvalidParameter, 2, 2 },
		{ "short rem", DivMod, &a, b, &small, alloc, EGenericError_OutOfBounds, 2, 0 },
		{ "null allocator", DivMod, &a, b, &r, nullptr, EGenericError_NullPointer, 3, 0 },
		{ "no release", Divide, &a, b, nullptr, &incomplete, EGenericError_NullPointer, 2, 0 },
		{ "alloc fail", DivMod, &a, b, &r, &fail, EGenericError_OutOfMemory, 0, 0 },
		{ "alloc fail mod", Modulo, &a, b, nullptr, &fail, EGenericError_OutOfMemory, 0, 0 }
	};

	for(const BigIntDivRefusalRow &row : rows) {

		Error err = Error_none();

		Test_assert(
			t, row.name, Test_bigIntDivRefused(row, &err) && err.genericError == row.kind &&
			err.paramId == row.param && err.errorSubId == row.sub && Buffer_eq(data, original) &&
			Test_bigIntDivRefused(row, nullptr) && Buffer_eq(data, original)
		);
	}

	U64 adjBuf[3] = { 17, 3, 99 };
	BigInt adjABig = {}, adjBBig = {}, adjRBig = {};

	if (
		!BigInt_createRef(adjBuf, 1, &adjABig, &t->err) ||
		!BigInt_createRef(adjBuf + 1, 1, &adjBBig, &t->err) ||
		!BigInt_createRef(adjBuf + 2, 1, &adjRBig, &t->err)
	) {
		Test_assert(t, "BigInt_divMod adjacent createRef", false);
		return;
	}

	Test_assert(t, "BigInt_divMod adjacent views", BigInt_divMod(&adjABig, adjBBig, &adjRBig, t->alloc, NULL));
	Test_assert(t, "BigInt_divMod adjacent quotient", adjBuf[0] == 5);
	Test_assert(t, "BigInt_divMod adjacent divisor untouched", adjBuf[1] == 3);
	Test_assert(t, "BigInt_divMod adjacent remainder", adjBuf[2] == 2);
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

	Test_assert(t, "BigInt_div", BigInt_div(&aBig, threeBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_div quotient", BigInt_eq(aBig, quotientBig));

	aBuf[0] = 0xFFFFFFFFFFFFFFFF;
	aBuf[1] = 0xFFFFFFFFFFFFFFFF;

	Test_assert(t, "BigInt_mod", BigInt_mod(&aBig, sevenBig, t->alloc, &t->err));
	Test_assert(t, "BigInt_mod remainder", BigInt_eq(aBig, threeRemBig));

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
	Test_assert(t, "BigInt_mod padded divisor remainder", BigInt_eq(padABig, padRemBig));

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
	Test_assert(t, "BigInt_divMod e_rr null quotient", BigInt_eq(nullABig, nullQBig));
	Test_assert(t, "BigInt_divMod e_rr null remainder", BigInt_eq(nullRBig, nullRExpectedBig));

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
	Test_assert(t, "BigInt_divMod e_rr null Knuth quotient", BigInt_eq(knABig, knQBig));
	Test_assert(t, "BigInt_divMod e_rr null Knuth remainder", BigInt_eq(knRBig, knRExpectedBig));
}

extern "C" void Test_bigIntDivMod(Test *t) {

	Test_setModule(t, "BigInt_divMod");

	Test_bigIntDivFixed(t);
	Test_bigIntDivProperty(t);
	Test_bigIntDivExtreme(t);
	Test_bigIntDivErrors(t);
	Test_bigIntDivWrappers(t);
}
