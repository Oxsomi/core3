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

//types/container/test/test_types_container_big_int.cpp

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/big_int.h"
}}

using namespace oxc::c;

typedef struct BigIntDecRow {
	U64 limbs[3];
	U8 len;
	const C8 *expected;
} BigIntDecRow;

static const BigIntDecRow decRows[] = {
	{ { 0, 0, 0 }, 1, "0" },
	{ { 0x3B9AC9FF, 0, 0 }, 1, "999999999" },
	{ { 0x3B9ACA00, 0, 0 }, 1, "1000000000" },
	{ { 0x0DE0B6B3A7640005, 0, 0 }, 1, "1000000000000000005" },
	{ { 0, 1, 0 }, 2, "18446744073709551616" },
	{ { 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0 }, 2, "340282366920938463463374607431768211455" },
	{ { 0, 0, 1 }, 3, "340282366920938463463374607431768211456" }
};

static const BigIntDecRow decLZRows[] = {
	{ { 5, 0, 0 }, 3, "0000000000000000000000000000000000000000000000000000000005" },
	{ { 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0 }, 2, "340282366920938463463374607431768211455" }
};

typedef struct BigIntDecRefusal {
	const BigIntStringify *stringify;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
} BigIntDecRefusal;

static Bool Test_decRow(Test *t, const BigIntDecRow *row, Bool leadingZeros) {

	BigInt value{};

	if(!BigInt_createRefConst(row->limbs, row->len, &value, &t->err))
		return false;

	const CharString ref = CharString_createRefCStrConst(row->expected);
	CharString out = CharString_createNull();
	const BigIntStringify spec = { .leadingZeros = leadingZeros, .alloc = t->alloc, .result = &out };

	const Bool ok = BigInt_dec(&spec, value, &t->err);
	const Bool matches = ok && CharString_equalsStringSensitive(&ref, &out);

	if(ok)
		CharString_free(&out, t->alloc);

	return matches;
}

static Bool Test_decRefusal(const BigIntDecRefusal *row, Test *t) {

	BigInt value{};

	if(!BigInt_createRefConst(decRows[0].limbs, decRows[0].len, &value, &t->err))
		return false;

	Error err = Error_none();

	const Bool refused = !BigInt_dec(row->stringify, value, &err);

	return refused && err.genericError == row->genericError && err.paramId == row->paramId &&
		err.errorSubId == row->errorSubId;
}

static Bool Test_decReuse(Test *t) {

	U64 limbs[] = { 5 };
	BigInt value{};

	if(!BigInt_createRefConst(limbs, 1, &value, &t->err))
		return false;

	CharString out{};

	if(!CharString_create('7', 30, t->alloc, &out, &t->err))
		return false;

	const BigIntStringify spec = { .leadingZeros = true, .alloc = t->alloc, .result = &out };
	const Bool ok = BigInt_dec(&spec, value, &t->err);
	const CharString ref = CharString_createRefCStrConst("00000000000000000005");
	const Bool matches = ok && CharString_equalsStringSensitive(&ref, &out);

	CharString_free(&out, t->alloc);

	return matches;
}

extern "C" void Test_bigIntDec(Test *t) {

	Test_setModule(t, "BigInt_dec");

	Test_assert(t, "BigInt_dec zero", Test_decRow(t, &decRows[0], false));
	Test_assert(t, "BigInt_dec group max", Test_decRow(t, &decRows[1], false));
	Test_assert(t, "BigInt_dec group boundary", Test_decRow(t, &decRows[2], false));
	Test_assert(t, "BigInt_dec interior zero group", Test_decRow(t, &decRows[3], false));
	Test_assert(t, "BigInt_dec two limbs", Test_decRow(t, &decRows[4], false));
	Test_assert(t, "BigInt_dec 128 bit max", Test_decRow(t, &decRows[5], false));
	Test_assert(t, "BigInt_dec three limbs", Test_decRow(t, &decRows[6], false));

	Test_assert(t, "BigInt_dec leadingZeros three limbs", Test_decRow(t, &decLZRows[0], true));
	Test_assert(t, "BigInt_dec leadingZeros exact fit", Test_decRow(t, &decLZRows[1], true));
	Test_assert(t, "BigInt_dec reused result", Test_decReuse(t));

	CharString refStr = CharString_createRefCStrConst("keep me");
	const CharString keepRef = CharString_createRefCStrConst("keep me");
	const BigIntStringify nullResultSpec = { .leadingZeros = false, .alloc = t->alloc, .result = NULL };
	const BigIntStringify refSpec = { .leadingZeros = false, .alloc = t->alloc, .result = &refStr };

	const BigIntDecRefusal decRefusals[] = {
		{ NULL, EGenericError_NullPointer, 0, 0 },
		{ &nullResultSpec, EGenericError_NullPointer, 0, 0 },
		{ &refSpec, EGenericError_InvalidOperation, 0, 0 }
	};

	Test_assert(t, "BigInt_dec refusal null stringify", Test_decRefusal(&decRefusals[0], t));
	Test_assert(t, "BigInt_dec refusal null result", Test_decRefusal(&decRefusals[1], t));
	Test_assert(t, "BigInt_dec refusal const result", Test_decRefusal(&decRefusals[2], t));

	Test_assert(t, "BigInt_dec refusal untouched", CharString_equalsStringSensitive(&keepRef, &refStr));
}
