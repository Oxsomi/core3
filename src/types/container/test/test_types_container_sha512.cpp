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

//types/container/test/test_types_container_sha512.cpp

#include "types/container/string.hpp"
#include "types/container/buffer.hpp"

//test.h has an extern "C" guard, so it is included inside oxc::c
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/endianness.h"
	#include "types/base/platform_types.h"

	//Fills dst[0..len) with pattern(i) = (i * 7 + 3) mod 256, the byte pattern the boundary
	// length rows and the 1 MiB input are built from.
	static void sha512_fillPattern(U8 *dst, U64 len) {
		for(U64 i = 0; i < len; ++i)
			dst[i] = (U8) ((i * 7 + 3) % 256);
	}
}}

using namespace oxc::c;

//Golden digests from python3 -I -c "import hashlib; print(hashlib.sha512(b'abc').hexdigest())".

//#define EXTRA_CHECKS

extern "C" void Test_sha512(Test *t) {

	using namespace oxc;

	Test_setModule(t, "SHA512");

	//Golden SHA-512 digests as big endian words, one row per input length.
	static const U64 resultHashes[][8] = {
		{
			0xCF83E1357EEFB8BD, 0xF1542850D66D8007, 0xD620E4050B5715DC, 0x83F4A921D36CE9CE,
			0x47D0D13C5D85F2B0, 0xFF8318D2877EEC2F, 0x63B931BD47417A81, 0xA538327AF927DA3E },
		{
			0xDDAF35A193617ABA, 0xCC417349AE204131, 0x12E6FA4E89A97EA2, 0x0A9EEEE64B55D39A,
			0x2192992A274FC1A8, 0x36BA3C23A3FEEBBD, 0x454D4423643CE80E, 0x2A9AC94FA54CA49F },
		{ //NIST example
			0x204A8FC6DDA82F0A, 0x0CED7BEB8E08A416, 0x57C16EF468B228A8, 0x279BE331A703C335,
			0x96FD15C13B1B07F9, 0xAA1D3BEA57789CA0, 0x31AD85C7A71DD703, 0x54EC631238CA3445 },
		{ //NIST example
			0x8E959B75DAE313DA, 0x8CF4F72814FC143F, 0x8F7779C6EB9F7FA1, 0x7299AEADB6889018,
			0x501D289E4900F7E4, 0x331B99DEC4B5433A, 0xC7D329EEB6DD2654, 0x5E96E55B874BE909 },
		{ //Padding ends exactly at the block end
			0x68CFFA6D0D76F309, 0xC9CE0D35280939F8, 0xE25990C43B7B086C, 0xCDF709BE35B07D4D,
			0xDBA599541FF2B1C1, 0x9D34EA49AEAFB965, 0x9ADB7AC3C0B078BB, 0x30A22D57FC6687EF },
		{ //Padding spills into a second block
			0xD0865C524D1DDDF7, 0xC23B799C413F5ADC, 0xD7CAEFD3F66A9B49, 0x750EC81066012C25,
			0xA8BCF94DDEA6DC52, 0x5691673097CA40E0, 0x101E897FC97218CF, 0xDB0704084E2BEF4B },
		{ //One byte into the second block
			0x606314353BD419F9, 0xF7720E8297F2AF8A, 0x9ED5F0BB0BED29B7, 0x16BF18E34577623A,
			0xE7EFFA46F496BD42, 0x82134E7E895284A4, 0x760A910D2AD8EC11, 0xE9DD75863058CD9C },
		{ //One byte short of a full block
			0xE0B6A20F1C0C8897, 0x0A9340152CD5A1C1, 0xECF3D3B8DE551027, 0x4187943807947354,
			0x0133B812706E5DBE, 0xC322C8C9523B6FC8, 0xC6D16EE626E87AD5, 0xFE3D2916AFEDC369 },
		{ //Data is exactly one block
			0x99B16F17AA0B969A, 0x5B8F08F367719D51, 0x6E330CCD2660B6F0, 0x688EC031DBC783DE,
			0x50A1CD185A2568DB, 0xA75070A2403D17D4, 0x741D163578515DFD, 0x2FF756DDFE4D47B1 },
		{ //One byte past a full block
			0xA1556E29185778AA, 0x5991E34B8884C840, 0xD589F0FBB4B8ED59, 0x0E51E9AC4EB03A00,
			0x8125000DB2671F8F, 0xE7F485B59A77B518, 0x670078ECB41A54B4, 0xCD02A7F1D2CA4C6D },
		{ //Padding ends exactly at the second block end
			0x18EE83F30261C3C6, 0x45D52AEE6A209105, 0xB25BBA39D33845EF, 0x48984CC238E4F216,
			0x61FB7BD7DD4336F7, 0x1C40FE87D95E5115, 0xD6C7BE52E0D3E7E7, 0x877D24500B5B58DF },
		{ //Padding spills into a third block
			0x9D60EE60D29EC4FA, 0x0B9690C04C1C2941, 0x3BBE3ED345639182, 0xD9D53DCC05926B77,
			0xB04F4FEC1562FB85, 0x182954C96B7CBB5D, 0x5E4410251FF4F352, 0xD09A2DA90419FB13 },
		{ //Data is exactly two blocks
			0xE49C208E41556E85, 0x9D1A52D14784A061, 0xC2D5AE2C8690A536, 0x0E9F9344F60861C1,
			0x362A9EC05A9F08A4, 0x167B3DA41BDD122A, 0x387413DD06976470, 0xE4BEFF5053F2AC71 },
		{
			0xE718483D0CE76964, 0x4E2E42C7BC15B463, 0x8E1F98B13B204428, 0x5632A803AFA973EB,
			0xDE0FF244877EA60A, 0x4CB0432CE577C31B, 0xEB009C5C2C49AA2E, 0x4EADB217AD8CC09B },
		{
			0x296E2267D74C278D, 0xAAAA940D17B0CFB7, 0x4A5083F8E069726D, 0x8C841CBE596E0431,
			0xCB7741A5B50F7166, 0x6CFD54BACB7B00AE, 0xA891499CF4EF6A03, 0xC8A83FE37C3F7BAF },
		{
			0x5CEA440E15BB8703, 0x35B1B34CF0CE6D95, 0x4F263D8CF5C9D24B, 0xFBF5E2D3BE44928E,
			0x047D54E5595DA5ED, 0x48B85326947B645E, 0x8BE1DBD7BF8DCEC4, 0x6BF68DF8678B4772 },
		{
			0x77DDD3A542E530FD, 0x047B8977C657BA6C, 0xE72F1492E360B2B2, 0x212CD264E75EC038,
			0x82E4FF0525517AB4, 0x207D14C70C2259BA, 0x88D4D335EE0E7E20, 0x543D22102AB1788C },
		{
			0x2BE2E788C8A8ADEA, 0xA9C89A7F78904CAC, 0xEA6E39297D75E057, 0x3A73C756234534D6,
			0x627AB4156B48A665, 0x7B29AB8BEB733340, 0x40AD39EAD81446BB, 0x09C70704EC707952 },
		{
			0x0E67910BCF0F9CCD, 0xE5464C63B9C850A1, 0x2A759227D16B040D, 0x98986D54253F9F34,
			0x322318E56B8FEB86, 0xC5FB2270ED87F312, 0x52F7F68493EE7597, 0x43909BD75E4BB544 },
		{
			0x4F3F095D015BE4A7, 0xA7CC0B8C04DA4AA0, 0x9E74351E3A97651F, 0x744C23716EBD9B3E,
			0x822E5077A01BAA5C, 0xC0ED45B9249E88AB, 0x343D4333539DF21E, 0xD229DA6F4A514E0F },
		{
			0xCA3DFF61BB23477A, 0xA6087B27508264A6, 0xF9126EE3A004F53C, 0xB8DB942ED345F2F2,
			0xD229B4B59C859220, 0xA1CF1913F34248E3, 0x803BAB650E849A3D, 0x9A709EDC09AE4A76 },
		{
			0x329C52AC62D1FE73, 0x1151F2B895A00475, 0x445EF74F50B979C6, 0xF7BB7CAE349328C1,
			0xD4CB4F7261A0AB43, 0xF936A24B000651D4, 0xA824FCDD577F211A, 0xEF8F806B16AFE8AF },
		{
			0x59F5E54FE299C6A8, 0x764C6B199E44924A, 0x37F59E2B56C3EBAD, 0x939B7289210DC8E4,
			0xC21B9720165B0F4D, 0x4374C90F1BF4FB4A, 0x5ACE17A116179801, 0x5052893A48C3D161 },
		{
			0xCE044BC9FD43269D, 0x5BBC946CBEBC3BB7, 0x11341115CC4ABDF2, 0xEDBC3FF2C57AD4B1,
			0x5DEB699BDA257FEA, 0x5AEF9C6E55FCF4CF, 0x9DC25A8C3CE25F2E, 0xFE90908379BFF7ED },
		{
			0xDA172279F3EBBDA9, 0x5F6B6E1E5F0EBEC6, 0x82C25D3D93561A16, 0x24C2FA9009D64C7E,
			0x9923F3B46BCAF11D, 0x39A531F43297992B, 0xA4155C7E827BD0F1, 0xE194AE7ED6DE4CAC },
		{
			0x14B1BE901CB43549, 0xB4D831E61E5F9DF1, 0xC791C85B50E85F9D, 0x6BC64135804AD43C,
			0xE8402750EDBE4E5C, 0x0FC170B99CF78B9F, 0x4ECB9C7E02A15791, 0x1D1BD1832D76784F },
		{
			0xFD05E13EB771F051, 0x90BD97D62647157E, 0xA8F1F6949A52BB6D, 0xAAEDBAD5F578EC59,
			0xB1B8D6C4A7ECB2FE, 0xCA6892B4DC138771, 0x670A0F3BD577EEA3, 0x26AED40AB7DD58B1 }
	};

	U8 data7[1001];
	U8 data8[1000];
	U8 data9[1005];

	Buffer_unsetAllBits(Buffer_createRef(data7, sizeof(data7)), NULL);
	Buffer_setAllToU8(Buffer_createRef(data8, sizeof(data8)), 0x41, NULL);
	Buffer_setAllToU8(Buffer_createRef(data9, sizeof(data9)), 0x55, NULL);

	//The pattern rows hash the same byte pattern at each length.
	static U8 pattern[256];
	static U8 bigPattern[1024 * 1024];

	sha512_fillPattern(pattern, sizeof(pattern));
	sha512_fillPattern(bigPattern, sizeof(bigPattern));

	CharString inputs[] = {
		{ { 0 }, 0, 0 },
		CharString_createRefCStrConst("abc"),
		CharString_createRefCStrConst("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
		CharString_createRefCStrConst(
			"abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
			"hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu"
		),
		CharString_createRefSizedConst((const C8*) pattern, 111, false),
		CharString_createRefSizedConst((const C8*) pattern, 112, false),
		CharString_createRefSizedConst((const C8*) pattern, 113, false),
		CharString_createRefSizedConst((const C8*) pattern, 127, false),
		CharString_createRefSizedConst((const C8*) pattern, 128, false),
		CharString_createRefSizedConst((const C8*) pattern, 129, false),
		CharString_createRefSizedConst((const C8*) pattern, 239, false),
		CharString_createRefSizedConst((const C8*) pattern, 240, false),
		CharString_createRefSizedConst((const C8*) pattern, 256, false),
		{ { 0 }, 0, 0 },        //1 million 'a', allocated below
		CharString_createRefSizedConst("\xBD", 1, true),
		CharString_createRefSizedConst((const C8*) bigPattern, sizeof(bigPattern), false),
		CharString_createRefSizedConst((const C8*) data7, 111, true),
		CharString_createRefSizedConst((const C8*) data7, 112, true),
		CharString_createRefSizedConst((const C8*) data7, 113, true),
		CharString_createRefSizedConst((const C8*) data7, 122, true),
		CharString_createRefSizedConst((const C8*) data7, 1000, true),
		CharString_createRefSizedConst((const C8*) data8, 1000, false),
		CharString_createRefSizedConst((const C8*) data9, 1005, false),
		#ifdef EXTRA_CHECKS
			{ { 0 }, 0, 0 },
			{ { 0 }, 0, 0 },
			{ { 0 }, 0, 0 },
			{ { 0 }, 0, 0 },
		#endif
	};

	//If any of these fail to allocate, it won't matter, because our test will fail anyways.
	//We don't want this to fail others, but we'll still Test_assert on allocation success
	Bool allocSuccess = CharString_create('a', MEGA, t->alloc, &inputs[13], NULL);

	#ifdef EXTRA_CHECKS
		allocSuccess &= CharString_create('\x5A', 536870912,  t->alloc, &inputs[24], NULL);
		allocSuccess &= CharString_create('\0',   1090519040, t->alloc, &inputs[25], NULL);
		allocSuccess &= CharString_create('\x42', 1610612798, t->alloc, &inputs[26], NULL);
		inputs[23] = CharString_createRefSizedConst(inputs[25].ptr, 1000000, true);
	#endif

	//Validate

	#ifndef EXTRA_CHECKS
		U64 validCount = 23;
	#else
		U64 validCount = sizeof(inputs) / sizeof(inputs[0]);
	#endif

	for(U64 i = 0; i < validCount; ++i) {

		U64 result[8];
		Buffer_sha512(CharString_bufferConst(inputs[i]), result);

		const Bool wordMatch = Buffer_eq(
			Buffer_createRefConst(result,          64),
			Buffer_createRefConst(resultHashes[i], 64)
		);

		Test_assert(t, "SHA512", wordMatch);
	}

	//Byte order: the first 16 bytes of the "abc" digest, fixed from the same hashlib run as the table.
	//A word-to-byte serialization with the wrong endianness fails here, not in the word compare.

	static const U8 abcBytes[16] = {
		0xDD, 0xAF, 0x35, 0xA1, 0x93, 0x61, 0x7A, 0xBA,
		0xCC, 0x41, 0x73, 0x49, 0xAE, 0x20, 0x41, 0x31
	};

	U64 result[8];
	U8 bytes[16];

	Buffer_sha512(CharString_bufferConst(inputs[1]), result);

	for(U64 w = 0; w < 2; ++w) {

		const U64 be = U64_swapEndianness(result[w]);

		Buffer_memcpy(
			Buffer_createRef(bytes + (w << 3), 8),
			Buffer_createRefConst(&be, 8)
		);
	}

	const Bool byteOrder = Buffer_eq(
		Buffer_createRefConst(bytes,    16),
		Buffer_createRefConst(abcBytes, 16)
	);

	Test_assert(t, "SHA512: Digest byte order", byteOrder);

	//Every implementation this CPU and build support digests the golden rows and every length up to 300 like the
	// portable one; one assert per implementation, so a broken one fails its own row.

	const EHashImplFlags supported = Buffer_sha512Supported();

	Test_assert(t, "SHA512: SWSlow is always supported", !!(supported & EHashImplFlags_SWSlow));
	Test_assert(t, "SHA512: Supported reports known bits only", !(supported & ~EHashImplFlags_All));
	Test_assert(t, "SHA512: SWFast on SIMD builds", !!(supported & EHashImplFlags_SWFast) == (_SIMD != SIMD_NONE));

	const Bool hasVec8i = !!(Platform_detectCPUFeatures() & ECPUFeatures_Vec8i);
	const Bool hasFastest = !!(supported & EHashImplFlags_SWFastest);
	Test_assert(t, "SHA512: SWFastest on SSE builds with AVX2", hasFastest == (_SIMD == SIMD_SSE && hasVec8i));

	const Bool hasSHA512 = !!(Platform_detectCPUFeatures() & ECPUFeatures_HwSHA512);
	const Bool hasHW = !!(supported & EHashImplFlags_HW);
	Test_assert(t, "SHA512: HW on NEON builds with SHA-512", hasHW == (_SIMD == SIMD_NEON && hasSHA512));

	static const C8 *const implRows[EHashImpl_Count] = {
		"SHA512: HW matches", "SHA512: SWFastest matches", "SHA512: SWFast matches", "SHA512: SWSlow matches"
	};

	static const C8 *const implSkipped[EHashImpl_Count] = {
		"HW: skipped, this CPU or build has none",
		"SWFastest: skipped, this CPU or build has none",
		"SWFast: skipped, this build has none",
		"SWSlow: skipped"
	};

	for(U8 i = 0; i < EHashImpl_Count; ++i) {

		const EHashImplFlags only = (EHashImplFlags) (1 << i);

		if(!(supported & only)) {
			Test_print(t, implSkipped[i]);
			continue;
		}

		Bool match = true;

		for(U64 j = 0; j < validCount; ++j) {

			U64 got[8];
			match &= Buffer_sha512Impl(CharString_bufferConst(inputs[j]), only, got, NULL);

			match &= Buffer_eq(
				Buffer_createRefConst(got, 64),
				Buffer_createRefConst(resultHashes[j], 64)
			);
		}

		for(U64 len = 0; len <= 300; ++len) {

			U64 got[8], want[8];
			match &= Buffer_sha512Impl(Buffer_createRefConst(bigPattern, len), only, got, NULL);
			match &= Buffer_sha512Impl(Buffer_createRefConst(bigPattern, len), EHashImplFlags_SWSlow, want, NULL);

			match &= Buffer_eq(
				Buffer_createRefConst(got, 64),
				Buffer_createRefConst(want, 64)
			);
		}

		Test_assert(t, implRows[i], match);
	}

	//A mixed set runs the fastest supported member, so unsupported bits beside a supported one are no refusal.

	const c::Buffer abc = CharString_bufferConst(inputs[1]);
	U64 mixed[8];

	const EHashImplFlags hwOrSlow = (EHashImplFlags) (EHashImplFlags_HW | EHashImplFlags_SWSlow);
	const Bool mixedRuns = Buffer_sha512Impl(abc, hwOrSlow, mixed, NULL);
	Test_assert(t, "SHA512: Mixed allowed set runs", mixedRuns && Buffer_eq(
		Buffer_createRefConst(mixed, 64),
		Buffer_createRefConst(resultHashes[1], 64)
	));

	//Refusals leave the output untouched: an empty set, only unsupported bits, an unknown bit, a null output.

	U64 untouched[8] = { 0 };
	const U64 zeros[8] = { 0 };
	Error err = Error_none();

	Bool refused = !Buffer_sha512Impl(abc, EHashImplFlags_None, untouched, &err);
	refused &= err.genericError == EGenericError_UnsupportedOperation;
	Test_assert(t, "SHA512: Empty allowed set is refused", refused && Buffer_eq(
		Buffer_createRefConst(untouched, 64),
		Buffer_createRefConst(zeros, 64)
	));

	const EHashImplFlags missing = (EHashImplFlags) (EHashImplFlags_All & ~supported);

	if(missing) {

		err = Error_none();
		refused = !Buffer_sha512Impl(abc, missing, untouched, &err);
		refused &= err.genericError == EGenericError_UnsupportedOperation;

		Test_assert(t, "SHA512: Unsupported allowed set is refused", refused && Buffer_eq(
			Buffer_createRefConst(untouched, 64),
			Buffer_createRefConst(zeros, 64)
		));
	}

	err = Error_none();
	refused = !Buffer_sha512Impl(abc, (EHashImplFlags) (1 << EHashImpl_Count), untouched, &err);
	refused &= err.genericError == EGenericError_InvalidEnum && err.paramId == 1;
	Test_assert(t, "SHA512: Unknown allowed bit is refused", refused && Buffer_eq(
		Buffer_createRefConst(untouched, 64),
		Buffer_createRefConst(zeros, 64)
	));

	err = Error_none();
	refused = !Buffer_sha512Impl(abc, EHashImplFlags_All, NULL, &err);
	Test_assert(
		t, "SHA512: Null output is refused", refused && err.genericError == EGenericError_NullPointer && err.paramId == 2
	);

	Test_assert(t, "SHA512: Alloc success", allocSuccess);

	//A null output is refused: the call returns before it writes anything.

	Buffer_sha512(CharString_bufferConst(inputs[1]), NULL);

	for(U64 i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i)
		CharString_free(&inputs[i], t->alloc);
}

extern "C" void Test_sha384(Test *t) {

	using namespace oxc;

	Test_setModule(t, "SHA384");

	//Golden SHA-384 digests; the 8-word shape keeps words 6 and 7 zero for the 48 byte digest.
	static const U64 resultHashes[][8] = {
		{
			0x38B060A751AC9638, 0x4CD9327EB1B1E36A, 0x21FDB71114BE0743, 0x4C0CC7BF63F6E1DA,
			0x274EDEBFE76F65FB, 0xD51AD2F14898B95B, 0x0000000000000000, 0x0000000000000000 },
		{
			0xCB00753F45A35E8B, 0xB5A03D699AC65007, 0x272C32AB0EDED163, 0x1A8B605A43FF5BED,
			0x8086072BA1E7CC23, 0x58BAECA134C825A7, 0x0000000000000000, 0x0000000000000000 },
		{ //Padding edge
			0x3E0CBF3AEE0E3AA7, 0x0415BEAE1BD12DD7, 0xDB821EFA446440F1, 0x2132EDFFCE76F635,
			0xE53526A111491E75, 0xEE8E27B9700EEC20, 0x0000000000000000, 0x0000000000000000 },
		{
			0x9D0E1809716474CB, 0x086E834E310A4A1C, 0xED149E9C00F24852, 0x7972CEC5704C2A5B,
			0x07B8B3DC38ECC4EB, 0xAE97DDD87F3D8985, 0x0000000000000000, 0x0000000000000000 }
	};

	//The 112 zero byte row is the padding edge.
	U8 zeros[113];

	Buffer_unsetAllBits(Buffer_createRef(zeros, sizeof(zeros)), NULL);

	CharString inputs[] = {
		{ { 0 }, 0, 0 },
		CharString_createRefCStrConst("abc"),
		CharString_createRefSizedConst((const C8*) zeros, 112, true),
		{ { 0 }, 0, 0 },        //1 million 'a', allocated below
	};

	//If any of these fail to allocate, it won't matter, because our test will fail anyways.
	//We don't want this to fail others, but we'll still Test_assert on allocation success
	Bool allocSuccess = CharString_create('a', MEGA, t->alloc, &inputs[3], NULL);

	//Validate

	U64 validCount = 4;

	for(U64 i = 0; i < validCount; ++i) {

		U64 result[8];
		Buffer_sha384(CharString_bufferConst(inputs[i]), result);

		const Bool wordMatch = Buffer_eq(
			Buffer_createRefConst(result,          48),
			Buffer_createRefConst(resultHashes[i], 48)
		);

		Test_assert(t, "SHA384", wordMatch);
	}

	//Byte order: the first 16 bytes of the "abc" digest, fixed from the same hashlib run as the table.
	//A word-to-byte serialization with the wrong endianness fails here, not in the word compare.

	static const U8 abcBytes[16] = {
		0xCB, 0x00, 0x75, 0x3F, 0x45, 0xA3, 0x5E, 0x8B,
		0xB5, 0xA0, 0x3D, 0x69, 0x9A, 0xC6, 0x50, 0x07
	};

	U64 result[8];
	U8 bytes[16];

	Buffer_sha384(CharString_bufferConst(inputs[1]), result);

	for(U64 w = 0; w < 2; ++w) {

		const U64 be = U64_swapEndianness(result[w]);

		Buffer_memcpy(
			Buffer_createRef(bytes + (w << 3), 8),
			Buffer_createRefConst(&be, 8)
		);
	}

	const Bool byteOrder = Buffer_eq(
		Buffer_createRefConst(bytes,    16),
		Buffer_createRefConst(abcBytes, 16)
	);

	Test_assert(t, "SHA384: Digest byte order", byteOrder);

	//Every implementation this CPU and build support digests the golden rows; SHA-384 shares the block functions.

	const EHashImplFlags supported = Buffer_sha512Supported();
	Bool match = true;

	for(U8 i = 0; i < EHashImpl_Count; ++i)
		for(U64 j = 0; j < validCount && (supported & (1 << i)); ++j) {

			U64 got[6];
			match &= Buffer_sha384Impl(CharString_bufferConst(inputs[j]), (EHashImplFlags) (1 << i), got, NULL);

			match &= Buffer_eq(
				Buffer_createRefConst(got, 48),
				Buffer_createRefConst(resultHashes[j], 48)
			);
		}

	Test_assert(t, "SHA384: Every supported implementation matches", match);

	Error err = Error_none();
	const Bool refused = !Buffer_sha384Impl(CharString_bufferConst(inputs[1]), EHashImplFlags_All, NULL, &err);
	Test_assert(
		t, "SHA384: Null output is refused", refused && err.genericError == EGenericError_NullPointer && err.paramId == 2
	);

	Test_assert(t, "SHA384: Alloc success", allocSuccess);

	//A null output is refused: the call returns before it writes anything.

	Buffer_sha384(CharString_bufferConst(inputs[1]), NULL);

	for(U64 i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i)
		CharString_free(&inputs[i], t->alloc);
}
