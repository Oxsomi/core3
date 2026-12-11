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
//BigInt_dec and U128_dec rows: decimal stringification of BigInt and U128, fixed vectors through refusals.

#include "types/container/string.hpp"
#include "types/math/vec4i.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/big_int.h"
	#include "types/container/u128.h"
}}

using namespace oxc::c;

//Fixed vectors: limbs (little endian), length in limbs, expected decimal.
static const U64 decFixed[][2] = {
	{ 0x0000000000000000, 0x0000000000000000 },  //Zero
	{ 0x0000000000000001, 0x0000000000000000 },  //One
	{ 0x0000000000000009, 0x0000000000000000 },  //Nine
	{ 0x000000000000000A, 0x0000000000000000 },  //Ten, one group
	{ 0xFFFFFFFFFFFFFFFF, 0x0000000000000000 },  //2**64 - 1
	{ 0x0000000000000000, 0x0000000000000001 },  //2**64
	{ 0x000000003B9AC9FF, 0x0000000000000000 },  //9 digit max
	{ 0x000000003B9ACA00, 0x0000000000000000 },  //First two group boundary
	{ 0x000000003B9ACA01, 0x0000000000000000 },  //9 digit boundary plus one
	{ 0x0DE0B6B3A7640005, 0x0000000000000000 },  //Interior all zero group
	{ 0x8AC7230489E7FFFF, 0x0000000000000000 },  //19 digit max
	{ 0x8AC7230489E80000, 0x0000000000000000 },  //10**19
	{ 0x8AC7230489E80001, 0x0000000000000000 },  //10**19 plus one
	{ 0x0000000000000000, 0x8000000000000000 },  //2**127
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF },  //2**128 - 1
	{ 0x098A224000000000, 0x4B3B4CA85A86C47A }  //10**38
};

static const U8 decFixedLen[] = { 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2 };

static const C8 *decFixedExp[] = {
	"0",
	"1",
	"9",
	"10",
	"18446744073709551615",
	"18446744073709551616",
	"999999999",
	"1000000000",
	"1000000001",
	"1000000000000000005",
	"9999999999999999999",
	"10000000000000000000",
	"10000000000000000001",
	"170141183460469231731687303715884105728",
	"340282366920938463463374607431768211455",
	"100000000000000000000000000000000000000"
};

//Wide all ones value: 64 limbs filled with U64_MAX in the test (2**4096-1).
static const C8 *decWideExp = (
	"10443888814131525066917527107166243825799642490473837803842334832839539079715574568488268119349975583408"
	"90106714439262837987573438185793607263236087851365277945956976543709998340361590134383718314428070011855"
	"94622637631883939771274567233468434458661749680790870580370407128404874011860911446797778359802900668693"
	"89768817877859469056301902609405995794534328234693030266964430590250159723998677142155416938355598852914"
	"86318237914434496734087811872639496475100189041349008417061675093668333850551032972088269550769983616369"
	"41193301521379682583718809183365675122131849284636812555022599830041234478486259567449219461702380650591"
	"32456108257318353800876086221028342701976982023131690176780066751954850799216364193702853751247840149071"
	"59135459982790513399611551794271106831134090584272884279791554849782954323534517065223269061394905987693"
	"00212296339568778287894844061600741294567491982305057164237715481632138063104590291613692670834285644073"
	"04478999719017814657634732238502672530598997959960907994692017746248177184498674556592501783290704731194"
	"33165550807568221846571746373296884912819520317457002440926616910874148385078411929804522981857338977648"
	"103126085903001302413467189726673216491511131602920781738033436090243804708340403154190335"
);

//leadingZeros pads to the digit bound of the storage width
static const U64 decLZLimbs[][3] = {
	{ 0x0000000000000005, 0x0000000000000000, 0x0000000000000000 },  //5 in 1 limb
	{ 0x0000000000000005, 0x0000000000000000, 0x0000000000000000 },  //5 in 3 limbs
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x0000000000000000 }  //2**128 - 1 in 2 limbs
};

static const U8 decLZLen[] = { 1, 3, 2 };

static const C8 *decLZExp[] = {
	"00000000000000000005",
	"0000000000000000000000000000000000000000000000000000000005",
	"340282366920938463463374607431768211455"
};

typedef struct BigIntDecRefusal {
	const BigIntStringify *stringify;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
} BigIntDecRefusal;

//One dec row: wraps limbs, stringifies to decimal and compares against expected.
static Bool Test_decRow(Test *t, const U64 *limbs, U64 len, Bool leadingZeros, const C8 *expected) {

	BigInt value{};

	if(!BigInt_createRefConst(limbs, len, &value, &t->err))
		return false;

	const CharString ref = CharString_createRefCStrConst(expected);
	CharString out = CharString_createNull();
	const BigIntStringify spec = { .leadingZeros = leadingZeros, .alloc = t->alloc, .result = &out };

	const Bool ok = BigInt_dec(&spec, value, &t->err);
	const Bool matches = ok && CharString_equalsStringSensitive(&ref, &out);

	if(ok)
		CharString_free(&out, t->alloc);

	return matches;
}

//One dec refusal row: the call fails with the row's kind, paramId and errorSubId.
static Bool Test_decRefusal(const BigIntDecRefusal *row, BigInt value) {

	Error err = Error_none();

	const Bool refused = !BigInt_dec(row->stringify, value, &err);

	return refused && err.genericError == row->genericError && err.paramId == row->paramId &&
		err.errorSubId == row->errorSubId;
}

extern "C" void Test_bigIntDec(Test *t) {

	Test_setModule(t, "BigInt_dec");

	//dec

	Bool fixedOk = true;

	for(U64 i = 0; i < sizeof(decFixed) / sizeof(decFixed[0]); ++i)
		fixedOk = Test_decRow(t, &decFixed[i][0], decFixedLen[i], false, decFixedExp[i]) && fixedOk;

	Test_assert(t, "BigInt_dec", fixedOk);

	U64 wideLimbs[64];
	const U64 wideLen = sizeof(wideLimbs) / sizeof(wideLimbs[0]);

	for(U64 i = 0; i < wideLen; ++i)
		wideLimbs[i] = U64_MAX;

	Test_assert(t, "BigInt_dec wide", Test_decRow(t, wideLimbs, wideLen, false, decWideExp));

	Bool leadingZerosOk = true;

	for(U64 i = 0; i < sizeof(decLZLimbs) / sizeof(decLZLimbs[0]); ++i)
		leadingZerosOk = Test_decRow(t, &decLZLimbs[i][0], decLZLen[i], true, decLZExp[i]) && leadingZerosOk;

	Test_assert(t, "BigInt_dec leadingZeros", leadingZerosOk);

	//Random decimals round trip: createFromDec parses them, dec writes them back.

	U64 state = 0x2545F4914F6CDD1D;
	Bool propOk = true;

	for(U64 i = 0; i < 24; ++i) {
		const U64 digitCount = 1 + i * 5;
		C8 text[118];

		for(U64 d = 0; d < digitCount; ++d) {
			state ^= state << 13;
			state ^= state >> 7;
			state ^= state << 17;
			const U64 digit = (state >> 33) % 10;
			text[d] = (C8) (d == 0 && digit == 0 ? '1' : '0' + digit);
		}

		text[digitCount] = '\0';

		const CharString ref = CharString_createRefCStrConst(text);
		BigInt parsed{};
		const BigIntCreate create = { .text = &ref, .bitCount = 0, .alloc = t->alloc, .big = &parsed };

		const Bool parsedOk = BigInt_createFromDec(&create, &t->err);

		propOk = parsedOk && Test_decRow(t, parsed.data, parsed.length, false, text) && propOk;

		BigInt_free(&parsed, t->alloc);
	}

	Test_assert(t, "BigInt_dec property", propOk);

	//dec refusals

	CharString refStr = CharString_createRefCStrConst("keep me");
	const CharString keepRef = CharString_createRefCStrConst("keep me");
	const BigIntStringify nullResultSpec = { .leadingZeros = false, .alloc = t->alloc, .result = NULL };
	const BigIntStringify refSpec = { .leadingZeros = false, .alloc = t->alloc, .result = &refStr };
	U64 failLimbs[] = { 5 };
	BigInt failVal{};

	const Bool failValOk = BigInt_createRefConst(&failLimbs[0], 1, &failVal, &t->err);

	Test_assert(t, "BigInt_dec refusal setup", failValOk);

	if(failValOk) {

		const BigIntDecRefusal decRefusals[] = {
			{ NULL, EGenericError_NullPointer, 0, 0 },  //stringify is null
			{ &nullResultSpec, EGenericError_NullPointer, 0, 0 },  //result is null
			{ &refSpec, EGenericError_InvalidOperation, 0, 0 }  //result cannot be resized
		};

		Bool refusalOk = true;

		for(U64 i = 0; i < sizeof(decRefusals) / sizeof(decRefusals[0]); ++i)
			refusalOk = Test_decRefusal(&decRefusals[i], failVal) && refusalOk;

		Test_assert(t, "BigInt_dec refusal", refusalOk);

		Test_assert(t, "BigInt_dec refusal untouched", CharString_equalsStringSensitive(&keepRef, &refStr));
	}
}

extern "C" void Test_u128Dec(Test *t) {

	Test_setModule(t, "U128_dec");

	//U128_dec

	CharString decText = CharString_createNull();
	const BigIntStringify decSpec = { .leadingZeros = false, .alloc = t->alloc, .result = &decText };
	const CharString decMaxRef = CharString_createRefCStrConst("340282366920938463463374607431768211455");

	Test_assert(t, "U128_dec", U128_dec(&decSpec, U128_createU64x2(U64_MAX, U64_MAX), &t->err));
	Test_assert(t, "U128_dec eq", CharString_equalsStringSensitive(&decMaxRef, &decText));

	CharString_free(&decText, t->alloc);

	const BigIntStringify padSpec = { .leadingZeros = true, .alloc = t->alloc, .result = &decText };
	const CharString padRef = CharString_createRefCStrConst("000000000000000000000000000000000000005");

	Test_assert(t, "U128_dec leadingZeros", U128_dec(&padSpec, U128_createU64x2(5, 0), &t->err));
	Test_assert(t, "U128_dec leadingZeros eq", CharString_equalsStringSensitive(&padRef, &decText));

	CharString_free(&decText, t->alloc);
}
