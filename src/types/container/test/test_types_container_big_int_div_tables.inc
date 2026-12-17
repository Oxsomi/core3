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

//types/container/test/test_types_container_big_int_div_tables.inc

// Expected quotients and remainders are Python floor division and modulo, e.g.
//   python3 -I -c "a = 2**96 + 13; b = 2**95 + 5; print(a // b, a % b)"

typedef struct BigIntDivCase {
	const C8 *name;
	const U64 *a;
	U64 aWords;
	const U64 *b;
	U64 bWords;
	const U64 *q;
	U64 qWords;
	const U64 *r;
	U64 rWords;
} BigIntDivCase;

// F00: 0 / 7
static const U64 bigIntDivCase00A[] = {
	0x0000000000000000,
};

static const U64 bigIntDivCase00B[] = {
	0x0000000000000007,
};

static const U64 bigIntDivCase00Q[] = {
	0x0000000000000000,
};

static const U64 bigIntDivCase00R[] = {
	0x0000000000000000,
};

// F01: 0 / 2-word
static const U64 bigIntDivCase01A[] = {
	0x0000000000000000,
};

static const U64 bigIntDivCase01B[] = {
	0x0000000000000001, 0x8000000000000000,
};

static const U64 bigIntDivCase01Q[] = {
	0x0000000000000000,
};

static const U64 bigIntDivCase01R[] = {
	0x0000000000000000, 0x0000000000000000,
};

// F03: x / x
static const U64 bigIntDivCase03A[] = {
	0x0123456789ABCDEF,
};

static const U64 bigIntDivCase03B[] = {
	0x0123456789ABCDEF,
};

static const U64 bigIntDivCase03Q[] = {
	0x0000000000000001,
};

static const U64 bigIntDivCase03R[] = {
	0x0000000000000000,
};

// F05: 2-word / single-word
static const U64 bigIntDivCase05A[] = {
	0x0123456789ABCDEF, 0xFEDCBA9876543210,
};

static const U64 bigIntDivCase05B[] = {
	0x0123456789ABCDEF,
};

static const U64 bigIntDivCase05Q[] = {
	0x000000000000D2F1, 0x00000000000000E0,
};

static const U64 bigIntDivCase05R[] = {
	0x000000000000E1F0,
};

// F06: 3-word / 2-word
static const U64 bigIntDivCase06A[] = {
	0x05FD146CFDAA8D85, 0x73A2544A2CFE19DE, 0xB6B5CFC2E0C0526D,
};

static const U64 bigIntDivCase06B[] = {
	0xBA459CFEFFEA1BB6, 0xE6C2804E7FE7E201,
};

static const U64 bigIntDivCase06Q[] = {
	0xCAB1E0238A542289, 0x0000000000000000, 0x0000000000000000,
};

static const U64 bigIntDivCase06R[] = {
	0x842AFC55BDFB8D1F, 0xB32A2423B3C60536,
};

// F07: 4-word / 3-word
static const U64 bigIntDivCase07A[] = {
	0xCABFF4B0E5ED9B23, 0x43FB23949D8EE8D5, 0x614CB76FCA9D6044, 0xEF0E30118950CB84,
};

static const U64 bigIntDivCase07B[] = {
	0x1EA9B64C8C4AE989, 0xE724523826ED3E1A, 0xCD2904100FE022E6,
};

static const U64 bigIntDivCase07Q[] = {
	0x2A4B6BB6CF799F17, 0x0000000000000001, 0x0000000000000000, 0x0000000000000000,
};

static const U64 bigIntDivCase07R[] = {
	0x9FA6DC099B6588D4, 0x3DAB09B20BF27BF7, 0x960450DAFDCFB753,
};

// F08: 6-word / 4-word
static const U64 bigIntDivCase08A[] = {
	0x8129F335196F0A24, 0x23405D0F73BBDD30, 0xC88D80053519E68A, 0x01AAB75D2A5537C7,
	0x7788D75ABB648C68, 0xE3D5CA4EF85C5F70,
};

static const U64 bigIntDivCase08B[] = {
	0x1B2DD739F1260B13, 0x59176886CDAEE3C5, 0xC9CD51BAA971EF42, 0x82068BFC85889C1C,
};

static const U64 bigIntDivCase08Q[] = {
	0x2171CBFFF4F5CBC1, 0xC09259C6BED70E2F, 0x0000000000000001, 0x0000000000000000,
	0x0000000000000000, 0x0000000000000000,
};

static const U64 bigIntDivCase08R[] = {
	0xBF9399696BC99FD1, 0xD1666D4E34306461, 0x37834FB1113CD444, 0x7D73165745FA23D4,
};

// F08b: 3-word < 4-word
static const U64 bigIntDivCase12A[] = {
	0xC3FE9C1DED5A663B, 0xA7B64249B4B03C37, 0xFB4C92976F4EB18F,
};

static const U64 bigIntDivCase12B[] = {
	0x793935CD96C068A1, 0x5308E7DC7083E030, 0x5153A626437CEBF0, 0xA4F6DBE891F0EE27,
};

static const U64 bigIntDivCase12Q[] = {
	0x0000000000000000, 0x0000000000000000, 0x0000000000000000,
};

static const U64 bigIntDivCase12R[] = {
	0xC3FE9C1DED5A663B, 0xA7B64249B4B03C37, 0xFB4C92976F4EB18F, 0x0000000000000000,
};

// F10: identical top words
static const U64 bigIntDivCase14A[] = {
	0xFFFFFFFFFFFFFFFF, 0x8000000000000000,
};

static const U64 bigIntDivCase14B[] = {
	0x0000000000000001, 0x8000000000000000,
};

static const U64 bigIntDivCase14Q[] = {
	0x0000000000000001, 0x0000000000000000,
};

static const U64 bigIntDivCase14R[] = {
	0xFFFFFFFFFFFFFFFE, 0x0000000000000000,
};

// F11: constructed add-back, estimate 3 vs true 2
static const U64 bigIntDivCase16A[] = {
	0x0000000000000000, 0x8000000000000000, 0x0000000000000001,
};

static const U64 bigIntDivCase16B[] = {
	0xFFFFFFFFFFFFFFFF, 0x8000000000000000,
};

static const U64 bigIntDivCase16Q[] = {
	0x0000000000000002, 0x0000000000000000, 0x0000000000000000,
};

static const U64 bigIntDivCase16R[] = {
	0x0000000000000002, 0x7FFFFFFFFFFFFFFE,
};

// F34: U64_MAX / 1
static const U64 bigIntDivCase38A[] = {
	0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase38B[] = {
	0x0000000000000001,
};

static const U64 bigIntDivCase38Q[] = {
	0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase38R[] = {
	0x0000000000000000,
};

// F35: U64_MAX / 2
static const U64 bigIntDivCase39A[] = {
	0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase39B[] = {
	0x0000000000000002,
};

static const U64 bigIntDivCase39Q[] = {
	0x7FFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase39R[] = {
	0x0000000000000001,
};

// F36: (U64_MAX - 1) / U64_MAX
static const U64 bigIntDivCase40A[] = {
	0xFFFFFFFFFFFFFFFE,
};

static const U64 bigIntDivCase40B[] = {
	0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase40Q[] = {
	0x0000000000000000,
};

static const U64 bigIntDivCase40R[] = {
	0xFFFFFFFFFFFFFFFE,
};

// F37: U64_MAX / (U64_MAX - 1)
static const U64 bigIntDivCase41A[] = {
	0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase41B[] = {
	0xFFFFFFFFFFFFFFFE,
};

static const U64 bigIntDivCase41Q[] = {
	0x0000000000000001,
};

static const U64 bigIntDivCase41R[] = {
	0x0000000000000001,
};

// C0: vTop 0x80000000 2-word divisor, shift 0, Q 0xFFFFFFFF, R b - 2: the raw estimate overshoots by 2 at the
// final digit and the D3 loop steps it down, and by 1 at the earlier digit which the add-back corrects
static const U64 bigIntDivCase42A[] = {
	0xFFFFFFFEFFFFFFFE, 0x80000000FFFFFFFF,
};

static const U64 bigIntDivCase42B[] = {
	0xFFFFFFFFFFFFFFFF, 0x0000000080000000,
};

static const U64 bigIntDivCase42Q[] = {
	0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase42R[] = {
	0xFFFFFFFFFFFFFFFD, 0x0000000080000000,
};

// C: vTop 0x80000000 2-word, Q 0xFFFFFFFF, R b-1: vTop 0x80000000 two word divisor, estimate 0xFFFFFFFF, r = b - 1
static const U64 bigIntDivCase43A[] = {
	0xFFFFFFFEFFFFFFFF, 0xDEADBEEFFFFFFFFF, 0x0000000080000000,
};

static const U64 bigIntDivCase43B[] = {
	0xFFFFFFFFFFFFFFFF, 0x80000000DEADBEEF,
};

static const U64 bigIntDivCase43Q[] = {
	0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase43R[] = {
	0xFFFFFFFFFFFFFFFE, 0x80000000DEADBEEF,
};

// C: vTop 0x80000000 4-word, Q 0xFFFFFFFF, R b-1: same shape as C1 with a four word divisor
static const U64 bigIntDivCase44A[] = {
	0xFFFFFFFEFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xDEADBEEFFFFFFFFF,
	0x0000000080000000,
};

static const U64 bigIntDivCase44B[] = {
	0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x80000000DEADBEEF,
};

static const U64 bigIntDivCase44Q[] = {
	0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase44R[] = {
	0xFFFFFFFFFFFFFFFE, 0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF, 0x80000000DEADBEEF,
};

// C: vTop 0xFFFFFFFF 2-word, random R: vTop 0xFFFFFFFF two word divisor, random remainder
static const U64 bigIntDivCase45A[] = {
	0xE8FAEBDEC00225C5, 0x4F7B5AFAF65C76D1, 0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase45B[] = {
	0x80AE4887B779CCE7, 0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase45Q[] = {
	0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase45R[] = {
	0xB22F677F777BF2AC, 0x4F7B5AFB75AE2E49,
};

// C: vTop 0xFFFFFFFF 3-word, random R: vTop 0xFFFFFFFF three word divisor, random remainder
static const U64 bigIntDivCase46A[] = {
	0xCA3BBFD95A3DBE28, 0x043AF524D0752263, 0xE19025B257F2C9B4, 0x000000003C39B184,
	0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase46B[] = {
	0x4599084033652481, 0x3C39B18513CAEE88, 0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase46Q[] = {
	0x00000000FFFFFFFF, 0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase46R[] = {
	0xDC6FA3988DA2E2A9, 0x3EDD9BE0D20C2D2C, 0x09FEE8AFE9EAFE76,
};

// M2a: 2-word / 64 bit divisor, vTop 0x60000000 shift 1: Knuth path, two digits, Q 0xFFFFFFFF, R b - 1
static const U64 bigIntDivCase47A[] = {
	0xDEADBEEEFFFFFFFF, 0x0000000060000000,
};

static const U64 bigIntDivCase47B[] = {
	0x60000000DEADBEEF,
};

static const U64 bigIntDivCase47Q[] = {
	0x00000000FFFFFFFF,
};

static const U64 bigIntDivCase47R[] = {
	0x60000000DEADBEEE,
};

// M2b: 4-word / 64 bit divisor, vTop 0xFFFFFFFF shift 0: Knuth path with m = two digits, random quotient and remainder
static const U64 bigIntDivCase48A[] = {
	0x8000000000000001, 0x0F0F0F0F0F0F0F0F,
	0xFEDCBA9876543210, 0x0123456789ABCDEF,
};

static const U64 bigIntDivCase48B[] = {
	0xFFFFFFFF00000001,
};

static const U64 bigIntDivCase48Q[] = {
	0xFA942DC795959596, 0x88888888740DA740,
	0x012345678ACF1357,
};

static const U64 bigIntDivCase48R[] = {
	0x1B0167CE6A6A6A6B,
};

// Z1: padded 2-word divisor holding 5 on the short path, Q 20, R 0: the zero high word is padding, not a zero divisor
static const U64 bigIntDivCase50A[] = {
	0x0000000000000064, 0x0000000000000000,
};

static const U64 bigIntDivCase50B[] = {
	0x0000000000000005, 0x0000000000000000,
};

static const U64 bigIntDivCase50Q[] = {
	0x0000000000000014, 0x0000000000000000,
};

static const U64 bigIntDivCase50R[] = {
	0x0000000000000000, 0x0000000000000000,
};

// Z2: 2-word divisor 2^64 with a zero low word on the Knuth path, Q 2^64 + 3, R 7
static const U64 bigIntDivCase51A[] = {
	0x0000000000000007, 0x0000000000000003, 0x0000000000000001,
};

static const U64 bigIntDivCase51B[] = {
	0x0000000000000000, 0x0000000000000001,
};

static const U64 bigIntDivCase51Q[] = {
	0x0000000000000003, 0x0000000000000001, 0x0000000000000000,
};

static const U64 bigIntDivCase51R[] = {
	0x0000000000000007, 0x0000000000000000,
};

// Z3: 256-bit dividend over a 4-word divisor holding 10, R 5: the three zero high words are padding, not a zero divisor
static const U64 bigIntDivCase52A[] = {
	0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF,
	0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF,
};

static const U64 bigIntDivCase52B[] = {
	0x000000000000000A, 0x0000000000000000,
	0x0000000000000000, 0x0000000000000000,
};

static const U64 bigIntDivCase52Q[] = {
	0x9999999999999999, 0x9999999999999999,
	0x9999999999999999, 0x1999999999999999,
};

static const U64 bigIntDivCase52R[] = {
	0x0000000000000005, 0x0000000000000000,
	0x0000000000000000, 0x0000000000000000,
};

static const BigIntDivCase bigIntDivCases[] = {
	{ "division 00", bigIntDivCase00A, 1, bigIntDivCase00B, 1, bigIntDivCase00Q, 1, bigIntDivCase00R, 1 },
	{ "division 01", bigIntDivCase01A, 1, bigIntDivCase01B, 2, bigIntDivCase01Q, 1, bigIntDivCase01R, 2 },
	{ "division 03", bigIntDivCase03A, 1, bigIntDivCase03B, 1, bigIntDivCase03Q, 1, bigIntDivCase03R, 1 },
	{ "division 05", bigIntDivCase05A, 2, bigIntDivCase05B, 1, bigIntDivCase05Q, 2, bigIntDivCase05R, 1 },
	{ "division 06", bigIntDivCase06A, 3, bigIntDivCase06B, 2, bigIntDivCase06Q, 3, bigIntDivCase06R, 2 },
	{ "division 07", bigIntDivCase07A, 4, bigIntDivCase07B, 3, bigIntDivCase07Q, 4, bigIntDivCase07R, 3 },
	{ "division 08", bigIntDivCase08A, 6, bigIntDivCase08B, 4, bigIntDivCase08Q, 6, bigIntDivCase08R, 4 },
	{ "division 12", bigIntDivCase12A, 3, bigIntDivCase12B, 4, bigIntDivCase12Q, 3, bigIntDivCase12R, 4 },
	{ "division 14", bigIntDivCase14A, 2, bigIntDivCase14B, 2, bigIntDivCase14Q, 2, bigIntDivCase14R, 2 },
	{ "division 16", bigIntDivCase16A, 3, bigIntDivCase16B, 2, bigIntDivCase16Q, 3, bigIntDivCase16R, 2 },
	{ "division 38", bigIntDivCase38A, 1, bigIntDivCase38B, 1, bigIntDivCase38Q, 1, bigIntDivCase38R, 1 },
	{ "division 39", bigIntDivCase39A, 1, bigIntDivCase39B, 1, bigIntDivCase39Q, 1, bigIntDivCase39R, 1 },
	{ "division 40", bigIntDivCase40A, 1, bigIntDivCase40B, 1, bigIntDivCase40Q, 1, bigIntDivCase40R, 1 },
	{ "division 41", bigIntDivCase41A, 1, bigIntDivCase41B, 1, bigIntDivCase41Q, 1, bigIntDivCase41R, 1 },
	{ "division 42", bigIntDivCase42A, 2, bigIntDivCase42B, 2, bigIntDivCase42Q, 1, bigIntDivCase42R, 2 },
	{ "division 43", bigIntDivCase43A, 3, bigIntDivCase43B, 2, bigIntDivCase43Q, 1, bigIntDivCase43R, 2 },
	{ "division 44", bigIntDivCase44A, 5, bigIntDivCase44B, 4, bigIntDivCase44Q, 1, bigIntDivCase44R, 4 },
	{ "division 45", bigIntDivCase45A, 3, bigIntDivCase45B, 2, bigIntDivCase45Q, 1, bigIntDivCase45R, 2 },
	{ "division 46", bigIntDivCase46A, 5, bigIntDivCase46B, 3, bigIntDivCase46Q, 2, bigIntDivCase46R, 3 },
	{ "division 47", bigIntDivCase47A, 2, bigIntDivCase47B, 1, bigIntDivCase47Q, 1, bigIntDivCase47R, 1 },
	{ "division 48", bigIntDivCase48A, 4, bigIntDivCase48B, 1, bigIntDivCase48Q, 3, bigIntDivCase48R, 1 },
	{ "division 50", bigIntDivCase50A, 2, bigIntDivCase50B, 2, bigIntDivCase50Q, 2, bigIntDivCase50R, 2 },
	{ "division 51", bigIntDivCase51A, 3, bigIntDivCase51B, 2, bigIntDivCase51Q, 3, bigIntDivCase51R, 2 },
	{ "division 52", bigIntDivCase52A, 4, bigIntDivCase52B, 4, bigIntDivCase52Q, 4, bigIntDivCase52R, 4 },
};
