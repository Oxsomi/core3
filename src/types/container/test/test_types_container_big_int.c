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

//types/container/test/test_types_container_big_int.c

#include "test_types_container_shared.h"
#include "types/base/string_read_helper.h"
#include "types/container/string.h"
#include "types/container/big_int.h"
#include "types/container/u128.h"

static const U64 mulParams[][2] = {
	{ 0x0123456789ABCDEF, 0xFEDCBA9876543210 },
	{ 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF },
	{ 0x2ABA5DA1FDF6DB0F, 0xE1147CF49D662B78 },
	{ 0x04D7A36BB020207F, 0xAC03EB4D2257AED9 },
	{ 0xC9DB73597154808E, 0xCE841590CDB048A4 }
};

static const U64 mulResult[][2] = {
	{ 0x2236D88FE5618CF0, 0x0121FA00AD77D742 },
	{ 0x0000000000000001, 0xFFFFFFFFFFFFFFFE },
	{ 0xE9F1BC96FD7C3408, 0x259137B5CA1EDC29 },
	{ 0xAFD5326D0A7ADDA7, 0x0340F4C6AD1EF492 },
	{ 0x3191981675EA4AF8, 0xA2D6BCFAA1676325 }
};

static const U64 addResult[][2] = {
	{ 0x235A1DF76F0D5ADF, 0xFFFEB49923CC0952 },
	{ 0x0000000000000000, 0xFFFFFFFFFFFFFFFE },
	{ 0x14AC1A38FB730F17, 0x06A5B4AA678507A2 },
	{ 0xB4ACD5D8BA9AFE26, 0xAF44E013CF76A36B },
	{ 0xFB6D0B6FE73ECB86, 0x715AD28B6F17ABC9 }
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

void Test_bigIntCmp(Test *t) {

	Test_setModule(t, "BigInt_cmp");

	//Ascending values as BigInt limbs, least significant first, which is the order BigInt itself uses.
	//These were U128s handed to BigInt_createRefConst through a (const U64*) cast, but on every non-Windows
	// target U128 is __uint128_t, and reading that object through a U64 lvalue is an aliasing violation.
	//At -O0 nothing acted on it; a Release build read stale limbs instead, so every comparison that had to
	// fall through to the low limb returned the wrong answer.
	//The limbs are the actual subject here, so there is nothing to convert in the first place.

	static const U64 compares[][2] = {
		{ 0x0000000000000000, 0x0000000000000000 },
		{ 0x0000000000000001, 0x0000000000000000 },
		{ 0x000000007FFFFFFF, 0x0000000000000000 },
		{ 0x0000000080000000, 0x0000000000000000 },
		{ 0x0000000080000001, 0x0000000000000000 },
		{ 0x00000000FFFFFFFF, 0x0000000000000000 },
		{ 0x00000001FFFFFFFF, 0x0000000000000000 },
		{ 0x00000001FFFFFFFF, 0x0000000000000001 },
		{ 0x00000001FFFFFFFF, 0x00000000FFFFFFFF },
		{ 0x00000001FFFFFFFF, 0x00000001FFFFFFFF },
		{ 0x00000001FFFFFFFF, 0xFFFFFFFFFFFFFFFF }
	};

	for (U64 i = 1; i < sizeof(compares) / sizeof(compares[0]); ++i) {
		BigInt aBig = { 0 }, bBig = { 0 };

		if (!BigInt_createRefConst(compares[i - 1], 2, &aBig, &t->err)) {
			Test_assert(t, "BigInt_createRefConst", false);
			continue;
		}

		if (!BigInt_createRefConst(compares[i], 2, &bBig, &t->err)) {
			Test_assert(t, "BigInt_createRefConst", false);
			continue;
		}

		Test_assert(t, "BigInt_cmp", BigInt_cmp(aBig, bBig) == ECompareResult_Lt);
		Test_assert(t, "BigInt_cmp", BigInt_cmp(bBig, aBig) == ECompareResult_Gt);
	}
}

typedef struct BigIntDecRefusal {
	const BigIntStringify *stringify;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
} BigIntDecRefusal;

//One dec row: wraps limbs, stringifies to decimal and compares against expected.
static Bool Test_decRow(Test *t, const U64 *limbs, U64 len, Bool leadingZeros, const C8 *expected) {

	BigInt value = { 0 };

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

void Test_bigIntString(Test *t) {

	Test_setModule(t, "BigInt string");

	CharString tmp = CharString_createNull();

	//createFromString

	for (U64 i = 0; i < sizeof(stringified) / sizeof(stringified[0]); ++i) {
		BigInt aBig = { 0 }, bBig = { 0 };

		const CharString text    = CharString_createRefCStrConst(stringified[i]);
		const BigIntCreate create = { .text = &text, .bitCount = 128, .alloc = t->alloc, .big = &aBig };

		if (!BigInt_createFromString(&create, &t->err)) {
			Test_assert(t, "BigInt_createFromString ref", false);
			continue;
		}

		if (!BigInt_createRefConst(&mulParams[i][0], 2, &bBig, &t->err)) {
			BigInt_free(&aBig, t->alloc);
			Test_assert(t, "BigInt_createFromString ref", false);
			continue;
		}

		Test_assert(t, "BigInt_createFromString", !BigInt_neq(aBig, bBig));
		BigInt_free(&aBig, t->alloc);
	}

	//toString

	for (U64 i = 0; i < sizeof(stringified) / sizeof(stringified[0]) && i < EIntEncoding_Count; ++i) {
		BigInt bBig = { 0 };

		if (!BigInt_createRefConst(&mulParams[i][0], 2, &bBig, &t->err)) {
			Test_assert(t, "BigInt_toString createRef", false);
			continue;
		}

		BigIntStringify spec = { .leadingZeros = false, .alloc = t->alloc, .result = &tmp };

		if (!BigInt_toString(&spec, (EIntEncoding)i, bBig, &t->err)) {
			Test_assert(t, "BigInt_toString", false);
			continue;
		}

		const CharString ref = CharString_createRefCStrConst(stringified[i]);
		Test_assert(t, "BigInt_toString", CharString_equalsStringSensitive(&ref, &tmp));
		CharString_free(&tmp, t->alloc);
	}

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
		BigInt parsed = { 0 };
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
	BigInt failVal = { 0 };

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

void Test_bigIntMul(Test *t) {

	Test_setModule(t, "BigInt_mul");

	for (U64 i = 0; i < sizeof(mulParams) / sizeof(mulParams[0]); ++i) {
		BigInt aBig = { 0 }, bBig = { 0 }, cBig = { 0 };
		U64 temp[4] = { mulParams[i][0], 0, mulParams[i][1], 0 };

		if (
			!BigInt_createRef(&temp[0], 2, &aBig, &t->err)         ||
			!BigInt_createRefConst(&temp[2], 2, &bBig, &t->err)    ||
			!BigInt_createRefConst(&mulResult[i][0], 2, &cBig, &t->err)
		) {
			Test_assert(t, "BigInt_mul createRef", false);
			continue;
		}

		Test_assert(t, "BigInt_mul",    BigInt_mul(&aBig, bBig, t->alloc, NULL));
		Test_assert(t, "BigInt_mul eq", !BigInt_neq(aBig, cBig));
	}
}

void Test_bigIntAdd(Test *t) {

	Test_setModule(t, "BigInt_add");

	for (U64 i = 0; i < sizeof(mulParams) / sizeof(mulParams[0]); ++i) {

		BigInt aBig = { 0 }, bBig = { 0 }, cBig = { 0 };
		U64 temp[2] = { mulParams[i][0], mulParams[i][1] };

		if (
			!BigInt_createRef(&temp[0], 2, &aBig, &t->err)                 ||
			!BigInt_createRefConst(&mulResult[i][0], 2, &bBig, &t->err)    ||
			!BigInt_createRefConst(&addResult[i][0], 2, &cBig, &t->err)
		) {
			Test_assert(t, "BigInt_add createRef", false);
			continue;
		}

		Test_assert(t, "BigInt_add", BigInt_add(&aBig, bBig));
		Test_assert(t, "BigInt_add", !BigInt_neq(aBig, cBig));
	}
}

void Test_bigIntSub(Test *t) {

	Test_setModule(t, "BigInt_sub");

	for (U64 i = 0; i < sizeof(mulParams) / sizeof(mulParams[0]); ++i) {
		BigInt aBig = { 0 }, bBig = { 0 }, cBig = { 0 };
		U64 temp[2] = { addResult[i][0], addResult[i][1] };

		if (
			!BigInt_createRef(&temp[0], 2, &cBig, &t->err)                 ||
			!BigInt_createRefConst(&mulParams[i][0], 2, &aBig, &t->err)    ||
			!BigInt_createRefConst(&mulResult[i][0], 2, &bBig, &t->err)
		) {
			Test_assert(t, "BigInt_sub createRef", false);
			continue;
		}

		// c - b == a
		Test_assert(t, "BigInt_sub", BigInt_sub(&cBig, bBig));
		Test_assert(t, "BigInt_sub", !BigInt_neq(aBig, cBig));

		// Restore c to addResult, then c - a == b
		temp[0] = addResult[i][0];
		temp[1] = addResult[i][1];

		Test_assert(t, "BigInt_sub", BigInt_sub(&cBig, aBig));
		Test_assert(t, "BigInt_sub", !BigInt_neq(bBig, cBig));
	}
}

void Test_bigIntLsh(Test *t) {

	Test_setModule(t, "BigInt_lsh");

	const U64 base[2] = { mulParams[1][0], mulParams[1][1] };

	for (U16 n = 1; n <= 127; ++n) {
		BigInt aBig = { 0 };
		U64 temp[2] = { base[0], base[1] };

		if (!BigInt_createRef(&temp[0], 2, &aBig, &t->err)) {
			Test_assert(t, "BigInt_lsh createRef", false);
			continue;
		}

		// Compute expected via U64 arithmetic
		U64 expLo, expHi;

		if (n < 64) {
			expLo = base[0] << n;
			expHi = (base[1] << n) | (base[0] >> (64 - n));
		}
		else {
			expLo = 0;
			expHi = base[0] << (n - 64);
		}

		BigInt expBig = { 0 };
		U64 expTemp[2] = { expLo, expHi };

		if (!BigInt_createRefConst(&expTemp[0], 2, &expBig, &t->err)) {
			Test_assert(t, "BigInt_lsh createRef", false);
			continue;
		}

		Test_assert(t, "BigInt_lsh",    BigInt_lsh(&aBig, n));
		Test_assert(t, "BigInt_lsh eq", !BigInt_neq(aBig, expBig));
	}
}

void Test_bigIntRsh(Test *t) {

	Test_setModule(t, "BigInt_rsh");

	const U64 base[2] = { mulParams[1][0], mulParams[1][1] };

	for (U16 n = 1; n <= 127; ++n) {
		BigInt aBig = { 0 };
		U64 temp[2] = { base[0], base[1] };

		if (!BigInt_createRef(&temp[0], 2, &aBig, &t->err)) {
			Test_assert(t, "BigInt_rsh createRef", false);
			continue;
		}

		// Compute expected via U64 arithmetic
		U64 expLo, expHi;

		if (n < 64) {
			expHi = base[1] >> n;
			expLo = (base[0] >> n) | (base[1] << (64 - n));
		}
		else {
			expHi = 0;
			expLo = base[1] >> (n - 64);
		}

		BigInt expBig = { 0 };
		U64 expTemp[2] = { expLo, expHi };

		if (!BigInt_createRefConst(&expTemp[0], 2, &expBig, &t->err)) {
			Test_assert(t, "BigInt_rsh createRef", false);
			continue;
		}

		Test_assert(t, "BigInt_rsh",    BigInt_rsh(&aBig, n));
		Test_assert(t, "BigInt_rsh eq", !BigInt_neq(aBig, expBig));
	}
}

void Test_bigIntBitScan(Test *t) {

	Test_setModule(t, "BigInt_bitScan");

	const U64 base[2] = { mulParams[1][0], mulParams[1][1] };

	for (U16 n = 1; n <= 127; ++n) {
		U64 expLo, expHi;

		if (n < 64) {
			expHi = base[1] >> n;
			expLo = (base[0] >> n) | (base[1] << (64 - n));
		}
		else {
			expHi = 0;
			expLo = base[1] >> (n - 64);
		}

		U64 expTemp[2] = { expLo, expHi };
		BigInt aBig    = { 0 };

		if (!BigInt_createRefConst(&expTemp[0], 2, &aBig, &t->err)) {
			Test_assert(t, "BigInt_bitScan createRef", false);
			continue;
		}

		const U16 got      = BigInt_bitScan(aBig);
		const U16 expected = (U16) (127 - n);
		Test_assert(t, "BigInt_bitScan", got == expected);
	}

	//The lowest set bit, with every bit above it set too so it isn't found by accident.

	for (U16 p = 0; p < 128; ++p) {

		U64 limbs[2] = { 0, 0 };

		for (U16 b = p; b < 128; ++b)
			limbs[b >> 6] |= (U64) 1 << (b & 63);

		BigInt aBig = { 0 };

		if (!BigInt_createRefConst(&limbs[0], 2, &aBig, &t->err)) {
			Test_assert(t, "BigInt_bitScanReverse createRef", false);
			continue;
		}

		Test_assert(t, "BigInt_bitScanReverse", BigInt_bitScanReverse(aBig) == p);
	}

	const U64 zero[2] = { 0, 0 };
	BigInt zeroBig = { 0 };

	if (Test_assert(t, "BigInt zero createRef", BigInt_createRefConst(&zero[0], 2, &zeroBig, &t->err))) {
		Test_assert(t, "BigInt_bitScan zero", BigInt_bitScan(zeroBig) == U16_MAX);
		Test_assert(t, "BigInt_bitScanReverse zero", BigInt_bitScanReverse(zeroBig) == U16_MAX);
	}
}

static void Test_bigIntBoundaries(Test *t) {

	Test_setModule(t, "BigInt boundaries");

	U64 limbs[] = { U64_MAX, U64_MAX, 0 }, one = 1;
	BigInt value = { 0 }, increment = { 0 }, copy = { 0 };

	if (!Test_assert(
		t, "create arithmetic refs",
		BigInt_createRef(limbs, 3, &value, &t->err) && BigInt_createRef(&one, 1, &increment, &t->err)
	))
		return;

	Test_assert(
		t, "carry propagates across extra limbs",
		BigInt_add(&value, increment) && !limbs[0] && !limbs[1] && limbs[2] == 1
	);

	limbs[0] = limbs[1] = 0;
	limbs[2] = 1;

	Test_assert(
		t, "borrow propagates across extra limbs",
		BigInt_sub(&value, increment) && limbs[0] == U64_MAX && limbs[1] == U64_MAX && !limbs[2]
	);

	if (Test_assert(t, "copy succeeds", BigInt_createCopy(&value, t->alloc, &copy, &t->err))) {
		Test_assert(t, "copy preserves source", limbs[0] == U64_MAX && limbs[1] == U64_MAX && !limbs[2]);
		Test_assert(t, "copy preserves value", copy.data[0] == U64_MAX && copy.data[1] == U64_MAX);
	}

	BigInt_free(&copy, t->alloc);

	const C8 *decimals[] = { "10", "255", "1000000", "18446744073709551615", "18446744073709551616" };
	const U64 expected[] = { 10, 255, 1000000, U64_MAX };

	for(U64 i = 0; i < sizeof(decimals) / sizeof(decimals[0]); ++i) {

		const CharString text = CharString_createRefCStrConst(decimals[i]);
		BigInt parsed = { 0 };
		const BigIntCreate create = { .text = &text, .bitCount = i < 3 ? 0 : 64, .alloc = t->alloc, .big = &parsed };
		const Bool ok = BigInt_createFromDec(&create, NULL);

		Test_assert(t, "decimal width and overflow", ok == (i < 4));

		if(ok && i < 4)
			Test_assert(t, "decimal value", parsed.data[0] == expected[i]);

		BigInt_free(&parsed, t->alloc);
	}

	for(U64 bit = 0; bit < 192; ++bit) {

		limbs[0] = limbs[1] = limbs[2] = 0;
		limbs[bit >> 6] = (U64) 1 << (bit & 63);

		for(EIntEncoding encoding = EIntEncoding_Oct; encoding <= EIntEncoding_Nyto; ++encoding) {

			CharString text = CharString_createNull();
			BigInt parsed = { 0 };
			const BigIntStringify stringify = { .alloc = t->alloc, .result = &text };
			const BigIntCreate create = { .text = &text, .bitCount = 192, .alloc = t->alloc, .big = &parsed };

			if (Test_assert(t, "format bit across limbs", BigInt_toString(&stringify, encoding, value, &t->err))) {

				if (Test_assert(t, "parse formatted bit", BigInt_createFromBase2Type(&create, encoding, &t->err)))
					Test_assert(t, "bit round trip", !BigInt_neq(value, parsed));
			}

			BigInt_free(&parsed, t->alloc);
			CharString_free(&text, t->alloc);
		}
	}

	limbs[0] = limbs[1] = limbs[2] = 0;

	CharString zeroText = CharString_createNull();
	const CharString expectedZero = CharString_createRefCStrConst("0x0");
	const BigIntStringify stringify = { .alloc = t->alloc, .result = &zeroText };

	Test_assert(
		t, "zero formats as one digit",
		BigInt_toString(&stringify, EIntEncoding_Hex, value, &t->err) &&
		CharString_equalsStringSensitive(&zeroText, &expectedZero)
	);

	CharString_free(&zeroText, t->alloc);
	limbs[0] = 0xFFF;

	Test_assert(t, "format reused string first value", BigInt_toString(&stringify, EIntEncoding_Hex, value, &t->err));

	limbs[0] = 0x100;

	const CharString reusedExpected = CharString_createRefCStrConst("0x100");

	Test_assert(
		t, "format reused string clears previous digits",
		BigInt_toString(&stringify, EIntEncoding_Hex, value, &t->err) &&
		CharString_equalsStringSensitive(&zeroText, &reusedExpected)
	);

	CharString_free(&zeroText, t->alloc);

	const CharString max128 = CharString_createRefCStrConst("340282366920938463463374607431768211455");
	const CharString overflow128 = CharString_createRefCStrConst("340282366920938463463374607431768211456");
	U128 parsed128 = U128_createFromDec(max128, t->alloc, &t->err);

	Test_assert(t, "U128 maximum decimal", U128_lo(parsed128) == U64_MAX && U128_hi(parsed128) == U64_MAX);

	Error overflowError = Error_none();

	parsed128 = U128_createFromDec(overflow128, t->alloc, &overflowError);

	Test_assert(t, "U128 decimal overflow", overflowError.genericError && !U128_lo(parsed128) && !U128_hi(parsed128));
}

void Test_bigInt(Test *t) {
	Test_bigIntCmp(t);
	Test_bigIntString(t);
	Test_bigIntMul(t);
	Test_bigIntAdd(t);
	Test_bigIntSub(t);
	Test_bigIntLsh(t);
	Test_bigIntRsh(t);
	Test_bigIntBitScan(t);
	Test_bigIntBoundaries(t);
}
