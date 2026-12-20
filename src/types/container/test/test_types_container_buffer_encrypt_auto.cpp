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

//types/container/test/test_types_container_buffer_encrypt_auto.cpp

#include "types/math/vec4i.hpp"
#include "types/container/buffer.hpp"
#include "types/container/string.hpp"

//The C test framework and the buffer encryption header both carry extern "C" guards, so both go inside
// oxc::c after the wrappers; the encryption header has no C++ wrapper, so it goes here raw.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/buffer_encrypt.h"
}}

//This TU exercises the C Buffer_encryptAuto / Buffer_decryptAuto and I32x4 API directly, so the whole
// oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//Tests for Buffer_encryptAuto and Buffer_decryptAuto, the automatic AES256GCM entry points: round trips
// across boundaries, tag tamper rows, create-step refusals, auth-only rows and NIST SP 800-38D vectors.

//NIST SP 800-38D GCM spec test vector 14, AES-256-GCM, empty additional data.
static const U8 nist14Key[32] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const U8 nist14Iv[12] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const U8 nist14Pt[16] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const U8 nist14Ct[16] = {
	0xCE, 0xA7, 0x40, 0x3D, 0x4D, 0x60, 0x6B, 0x6E, 0x07, 0x4E, 0xC5, 0xD3, 0xBA, 0xF3, 0x9D, 0x18
};

static const U8 nist14Tag[16] = {
	0xD0, 0xD1, 0xC8, 0xA7, 0x99, 0x99, 0x6B, 0xF0, 0x26, 0x5B, 0x98, 0xB5, 0xD4, 0x8A, 0xB9, 0x19
};

//NIST SP 800-38D GCM spec test vector 16 material, 60-byte plaintext.
static const U8 nist16tKey[32] = {
	0xFE, 0xFF, 0xE9, 0x92, 0x86, 0x65, 0x73, 0x1C, 0x6D, 0x6A, 0x8F, 0x94, 0x67, 0x30, 0x83, 0x08,
	0xFE, 0xFF, 0xE9, 0x92, 0x86, 0x65, 0x73, 0x1C, 0x6D, 0x6A, 0x8F, 0x94, 0x67, 0x30, 0x83, 0x08
};

static const U8 nist16tIv[12] = {
	0xCA, 0xFE, 0xBA, 0xBE, 0xFA, 0xCE, 0xDB, 0xAD, 0xDE, 0xCA, 0xF8, 0x88
};

static const U8 nist16tAad[20] = {
	0xFE, 0xED, 0xFA, 0xCE, 0xDE, 0xAD, 0xBE, 0xEF, 0xFE, 0xED, 0xFA, 0xCE, 0xDE, 0xAD, 0xBE, 0xEF,
	0xAB, 0xAD, 0xDA, 0xD2
};

static const U8 nist16tPt[60] = {
	0xD9, 0x31, 0x32, 0x25, 0xF8, 0x84, 0x06, 0xE5, 0xA5, 0x59, 0x09, 0xC5, 0xAF, 0xF5, 0x26, 0x9A,
	0x86, 0xA7, 0xA9, 0x53, 0x15, 0x34, 0xF7, 0xDA, 0x2E, 0x4C, 0x30, 0x3D, 0x8A, 0x31, 0x8A, 0x72,
	0x1C, 0x3C, 0x0C, 0x95, 0x95, 0x68, 0x09, 0x53, 0x2F, 0xCF, 0x0E, 0x24, 0x49, 0xA6, 0xB5, 0x25,
	0xB1, 0x6A, 0xED, 0xF5, 0xAA, 0x0D, 0xE6, 0x57, 0xBA, 0x63, 0x7B, 0x39
};

static const U8 nist16tCt[60] = {
	0x52, 0x2D, 0xC1, 0xF0, 0x99, 0x56, 0x7D, 0x07, 0xF4, 0x7F, 0x37, 0xA3, 0x2A, 0x84, 0x42, 0x7D,
	0x64, 0x3A, 0x8C, 0xDC, 0xBF, 0xE5, 0xC0, 0xC9, 0x75, 0x98, 0xA2, 0xBD, 0x25, 0x55, 0xD1, 0xAA,
	0x8C, 0xB0, 0x8E, 0x48, 0x59, 0x0D, 0xBB, 0x3D, 0xA7, 0xB0, 0x8B, 0x10, 0x56, 0x82, 0x88, 0x38,
	0xC5, 0xF6, 0x1E, 0x63, 0x93, 0xBA, 0x7A, 0x0A, 0xBC, 0xC9, 0xF6, 0x62
};

static const U8 nist16tTag[16] = {
	0x76, 0xFC, 0x6E, 0xCE, 0x0F, 0x4E, 0x17, 0x68, 0xCD, 0xDF, 0x88, 0x53, 0xBB, 0x2D, 0x55, 0x1B
};

//A fixed 16-byte additional data pattern, reused by most rows

static const U8 aad16[16] = {
	0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF
};

//The zero buffer a failed decrypt leaves its target as, sized for the largest tamper envelope

static const U8 zero64[64] = { 0 };

//A zero key, the reference for checking a generated key is nonzero

static const U32 zeroKey[8] = { 0 };

//Fills a writable buffer with a deterministic pattern, so round trips can prove the ciphertext differs

static void fillPattern(Buffer buf) {

	U8 *const ptr = buf.ptrNonConst;

	for (U64 i = 0; i < Buffer_length(buf); ++i)
		ptr[i] = (U8) (i * 31 + 7);
}

//One round trip: fill, encrypt under a generated key, decrypt back, and verify every output invariant

static void runRoundTrip(Test *t, U64 size, const Buffer aad) {

	Error err = Error_none();

	Buffer target = Buffer_createNull();

	const Bool targetCreated = Buffer_createUninitializedBytes(size, t->alloc, &target, &err);
	Test_assert(t, "Round trip create", targetCreated);

	if (!targetCreated)
		return;

	fillPattern(target);

	Buffer pt = Buffer_createNull();

	const Bool plaintextCreated = Buffer_createCopy(target, t->alloc, &pt, &err);
	Test_assert(t, "Round trip plaintext copy", plaintextCreated);

	if (!plaintextCreated) {
		Buffer_free(&target, t->alloc);
		return;
	}

	U32 key[8] = { 0 };
	I32x4 iv = I32x4_zero();
	I32x4 tag = I32x4_zero();

	Test_assert(t, "Round trip encrypt", Buffer_encryptAuto(&target, &aad, true, key, &tag, &iv, &err));
	Test_assert(t, "Round trip length unchanged", Buffer_length(target) == size);

	//A 1 byte ciphertext matches its plaintext 1 time in 256 under a random key, from 8 bytes on that is 2^-64

	if (size >= 8)
		Test_assert(t, "Round trip ciphertext differs", Buffer_neq(target, pt));

	Test_assert(t, "Round trip iv w lane zero", I32x4_w(iv) == 0);
	Test_assert(t, "Round trip iv nonzero", I32x4_any(iv));
	Test_assert(t, "Round trip tag nonzero", I32x4_any(tag));
	Test_assert(t, "Round trip key nonzero", Buffer_neq(
		Buffer_createRefConst(key, sizeof(key)), Buffer_createRefConst(zeroKey, sizeof(zeroKey))
	));

	Test_assert(t, "Round trip decrypt", Buffer_decryptAuto(&target, &aad, key, tag, iv, &err));
	Test_assert(t, "Round trip plaintext restored", Buffer_eq(target, pt));
	Test_assert(t, "Round trip length after decrypt", Buffer_length(target) == size);

	Buffer_free(&pt, t->alloc);
	Buffer_free(&target, t->alloc);
}

//The same plaintext encrypted twice under generated keys, which must give different ivs, keys and ciphertexts

static void runTwice(Test *t, const Buffer aad) {

	Error err = Error_none();

	Buffer target = Buffer_createNull();

	Test_assert(t, "Twice create", Buffer_createUninitializedBytes(32, t->alloc, &target, &err));

	fillPattern(target);

	U32 key1[8] = { 0 };
	I32x4 iv1 = I32x4_zero();
	I32x4 tag1 = I32x4_zero();

	Test_assert(t, "Twice first encrypt", Buffer_encryptAuto(&target, &aad, true, key1, &tag1, &iv1, &err));

	Buffer ct1 = Buffer_createNull();

	Test_assert(t, "Twice first ct copy", Buffer_createCopy(target, t->alloc, &ct1, &err));

	fillPattern(target);

	U32 key2[8] = { 0 };
	I32x4 iv2 = I32x4_zero();
	I32x4 tag2 = I32x4_zero();

	Test_assert(t, "Twice second encrypt", Buffer_encryptAuto(&target, &aad, true, key2, &tag2, &iv2, &err));

	Test_assert(t, "Twice iv differs", I32x4_neq4(iv1, iv2));
	Test_assert(t, "Twice key differs", Buffer_neq(
		Buffer_createRefConst(key1, sizeof(key1)), Buffer_createRefConst(key2, sizeof(key2))
	));

	Test_assert(t, "Twice ciphertext differs", Buffer_neq(ct1, target));

	Buffer_free(&ct1, t->alloc);
	Buffer_free(&target, t->alloc);
}

//One tamper row: decrypt a mutated copy of a valid envelope, which must fail authentication with
// InvalidState and zero the target

static void runTamper(
	Test *t,
	const C8 *label,
	Buffer envelope,
	const Buffer *aad,
	const U32 *key,
	I32x4 tag,
	I32x4 iv,
	U64 length,
	Bool flipCtBit,
	Bool flipTagBit,
	Bool flipIvBit
) {

	I32x4 tagLocal = tag;
	I32x4 ivLocal = iv;

	Error err = Error_none();

	Buffer ct = Buffer_createNull();

	//CharString_format needs an empty result, and CharString_free resets to empty, so one label buffer is
	// reused across the four rows; the caller label is kept so a failure still names the tamper scenario.
	CharString section = CharString_createNull();

	CharString_format(t->alloc, &section, NULL, "%s copy", label);
	Test_assert(t, section.ptr, Buffer_createCopy(
		Buffer_createRef(envelope.ptrNonConst, length), t->alloc, &ct, &err
	));

	CharString_free(&section, t->alloc);

	if (flipCtBit)
		ct.ptrNonConst[0] ^= 1;

	if (flipTagBit)
		tagLocal = I32x4_xor(tagLocal, I32x4_create4(0, 0, 0, (I32) 0x01000000));

	if (flipIvBit)
		ivLocal = I32x4_xor(ivLocal, I32x4_create4(1, 0, 0, 0));

	CharString_format(t->alloc, &section, NULL, "%s decrypt refused", label);
	Test_assert(t, section.ptr, !Buffer_decryptAuto(&ct, aad, key, tagLocal, ivLocal, &err));
	CharString_free(&section, t->alloc);

	CharString_format(t->alloc, &section, NULL, "%s invalid state", label);
	Test_assert(t, section.ptr, err.genericError == EGenericError_InvalidState && err.errorSubId == 0);
	CharString_free(&section, t->alloc);

	CharString_format(t->alloc, &section, NULL, "%s zeroed", label);
	Test_assert(t, section.ptr, Buffer_eq(ct, Buffer_createRefConst(zero64, length)));
	CharString_free(&section, t->alloc);

	Buffer_free(&ct, t->alloc);
}

extern "C" void Test_bufferEncryptAuto(Test *t) {

	Test_setModule(t, "bufferEncryptAuto");

	Error err = Error_none();

	//A fixed 16-byte additional data buffer, 16-byte aligned, reused by most rows

	Buffer aad = Buffer_createNull();

	Test_assert(t, "Setup additional data", Buffer_createCopy(
		Buffer_createRefConst(aad16, sizeof(aad16)), t->alloc, &aad, &err
	));

	//Round trips across block and chunk boundaries, each under a freshly generated key

	const U64 sizes[7] = { 0, 1, 15, 16, 17, 1023, 65537 };

	for (U64 i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
		runRoundTrip(t, sizes[i], aad);

	//The same plaintext encrypted twice gives a different iv, key and ciphertext

	runTwice(t, aad);

	//NIST SP 800-38D vector 14 decrypted with the independent key, iv and tag

	{
		U32 key[8] = { 0 };

		Buffer_memcpy(Buffer_createRef(key, sizeof(key)), Buffer_createRefConst(nist14Key, sizeof(nist14Key)));

		I32x4 iv = I32x4_zero();

		Buffer_memcpy(Buffer_createRef(&iv, 12), Buffer_createRefConst(nist14Iv, 12));

		const I32x4 tag = I32x4_load4(nist14Tag);

		Buffer target = Buffer_createNull();

		Test_assert(t, "Nist14 ct copy", Buffer_createCopy(
			Buffer_createRefConst(nist14Ct, sizeof(nist14Ct)), t->alloc, &target, &err
		));

		Test_assert(t, "Nist14 decrypt", Buffer_decryptAuto(&target, NULL, key, tag, iv, &err));
		Test_assert(t, "Nist14 plaintext", Buffer_eq(target, Buffer_createRefConst(nist14Pt, sizeof(nist14Pt))));
		Test_assert(t, "Nist14 length", Buffer_length(target) == sizeof(nist14Pt));

		Buffer_free(&target, t->alloc);
	}

	//NIST SP 800-38D vector 16 material, 60-byte plaintext, decrypted the same way

	{
		U32 key[8] = { 0 };

		Buffer_memcpy(Buffer_createRef(key, sizeof(key)), Buffer_createRefConst(nist16tKey, sizeof(nist16tKey)));

		I32x4 iv = I32x4_zero();

		Buffer_memcpy(Buffer_createRef(&iv, 12), Buffer_createRefConst(nist16tIv, 12));

		const I32x4 tag = I32x4_load4(nist16tTag);

		Buffer aadBuf = Buffer_createNull();

		Test_assert(t, "Nist16t aad copy", Buffer_createCopy(
			Buffer_createRefConst(nist16tAad, sizeof(nist16tAad)), t->alloc, &aadBuf, &err
		));

		Buffer target = Buffer_createNull();

		Test_assert(t, "Nist16t ct copy", Buffer_createCopy(
			Buffer_createRefConst(nist16tCt, sizeof(nist16tCt)), t->alloc, &target, &err
		));

		Test_assert(t, "Nist16t decrypt", Buffer_decryptAuto(&target, &aadBuf, key, tag, iv, &err));
		Test_assert(t, "Nist16t plaintext", Buffer_eq(target, Buffer_createRefConst(nist16tPt, sizeof(nist16tPt))));
		Test_assert(t, "Nist16t length", Buffer_length(target) == sizeof(nist16tPt));

		Buffer_free(&aadBuf, t->alloc);
		Buffer_free(&target, t->alloc);
	}

	//A valid 33-byte envelope under a generated key, for the tamper rows

	Buffer envelope = Buffer_createNull();

	Test_assert(t, "Tamper setup create", Buffer_createUninitializedBytes(33, t->alloc, &envelope, &err));

	fillPattern(envelope);

	const U32 wrongKey[8] = {
		0xA5A5A5A5, 0xA5A5A5A5, 0xA5A5A5A5, 0xA5A5A5A5,
		0xA5A5A5A5, 0xA5A5A5A5, 0xA5A5A5A5, 0xA5A5A5A5
	};

	U32 envKey[8] = { 0 };
	I32x4 envIv = I32x4_zero();
	I32x4 envTag = I32x4_zero();

	Test_assert(t, "Tamper setup encrypt", Buffer_encryptAuto(&envelope, &aad, true, envKey, &envTag, &envIv, &err));

	runTamper(t, "Tamper ct bit", envelope, &aad, envKey, envTag, envIv, 33, true, false, false);
	runTamper(t, "Tamper tag bit", envelope, &aad, envKey, envTag, envIv, 33, false, true, false);
	runTamper(t, "Tamper iv bit", envelope, &aad, envKey, envTag, envIv, 33, false, false, true);
	runTamper(t, "Tamper truncate", envelope, &aad, envKey, envTag, envIv, 32, false, false, false);
	runTamper(t, "Tamper wrong key", envelope, &aad, wrongKey, envTag, envIv, 33, false, false, false);

	//Appending one byte to the envelope makes the same key, iv and tag fail

	{
		Buffer envelopeApp = Buffer_createNull();

		Test_assert(t, "Tamper append create", Buffer_createUninitializedBytes(34, t->alloc, &envelopeApp, &err));

		Test_assert(t, "Tamper append copy", Buffer_memcpy(
			Buffer_createRef(envelopeApp.ptrNonConst, 33), Buffer_createRefConst(envelope.ptrNonConst, 33)
		));

		envelopeApp.ptrNonConst[33] = 0x5A;

		runTamper(t, "Tamper append", envelopeApp, &aad, envKey, envTag, envIv, 34, false, false, false);

		Buffer_free(&envelopeApp, t->alloc);
	}

	//A flipped additional data byte makes the same envelope fail

	Buffer aadFlipped = Buffer_createNull();

	Test_assert(t, "Tamper flipped aad copy", Buffer_createCopy(aad, t->alloc, &aadFlipped, &err));

	aadFlipped.ptrNonConst[0] ^= 1;

	runTamper(t, "Tamper wrong aad", envelope, &aadFlipped, envKey, envTag, envIv, 33, false, false, false);

	//Encrypt refusals: the create step rejects malformed input before any encryption happens

	//One shared 32-byte target and its pattern, reused by every refusal block, so no block re-creates
	// the same boilerplate; the target-untouched rows assert below that it still equals the pattern.

	Buffer refusalTarget = Buffer_createNull();
	Buffer refusalPattern = Buffer_createNull();

	Test_assert(t, "Refusal target create", Buffer_createUninitializedBytes(32, t->alloc, &refusalTarget, &err));

	fillPattern(refusalTarget);

	Test_assert(t, "Refusal target pattern", Buffer_createCopy(refusalTarget, t->alloc, &refusalPattern, &err));

	//A NULL key without key generation is reported as null pointer parameter 4

	{
		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal null key", !Buffer_encryptAuto(&refusalTarget, &aad, false, NULL, &tag, &iv, &err));

		Test_assert(t, "Encrypt refusal null key error",
			err.genericError == EGenericError_NullPointer
			&& err.paramId == 4
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal null key target", Buffer_eq(refusalTarget, refusalPattern));
		Test_assert(t, "Encrypt refusal null key tag", I32x4_eq4(tag, I32x4_zero()));
		Test_assert(t, "Encrypt refusal null key iv w", I32x4_w(iv) == 0);
	}

	//A NULL tag is reported as null pointer parameter 6, and the caller key stays untouched

	{

		U32 key[8] = {
			0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A,
			0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A
		};

		const U32 keyBefore[8] = {
			0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A,
			0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A, 0x5A5A5A5A
		};

		I32x4 iv = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal null tag", !Buffer_encryptAuto(&refusalTarget, &aad, false, key, NULL, &iv, &err));

		Test_assert(t, "Encrypt refusal null tag error",
			err.genericError == EGenericError_NullPointer
			&& err.paramId == 6
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal null tag target", Buffer_eq(refusalTarget, refusalPattern));

		Bool keySame = true;

		for (U64 i = 0; i < 8; ++i)
			keySame &= key[i] == keyBefore[i];

		Test_assert(t, "Encrypt refusal null tag key", keySame);
		Test_assert(t, "Encrypt refusal null tag iv w", I32x4_w(iv) == 0);
	}

	//A NULL iv fails the iv generation before the create step, as invalid state sub id 0

	{
		U32 key[8] = { 0 };
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal null iv", !Buffer_encryptAuto(&refusalTarget, &aad, false, key, &tag, NULL, &err));

		Test_assert(t, "Encrypt refusal null iv error",
			err.genericError == EGenericError_InvalidState
			&& err.paramId == 0
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal null iv target", Buffer_eq(refusalTarget, refusalPattern));
		Test_assert(t, "Encrypt refusal null iv tag", I32x4_eq4(tag, I32x4_zero()));
	}

	//A NULL key with key generation fails the key generation, as invalid state sub id 1

	{
		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal null key gen", !Buffer_encryptAuto(&refusalTarget, &aad, true, NULL, &tag, &iv, &err));

		Test_assert(t, "Encrypt refusal null key gen error",
			err.genericError == EGenericError_InvalidState
			&& err.paramId == 0
			&& err.errorSubId == 1
		);

		Test_assert(t, "Encrypt refusal null key gen target", Buffer_eq(refusalTarget, refusalPattern));
		Test_assert(t, "Encrypt refusal null key gen tag", I32x4_eq4(tag, I32x4_zero()));
		Test_assert(t, "Encrypt refusal null key gen iv w", I32x4_w(iv) == 0);
	}

	//A misaligned target is refused as an unsupported operation

	{
		Buffer base = Buffer_createNull();

		Test_assert(t, "Encrypt refusal misaligned base", Buffer_createUninitializedBytes(48, t->alloc, &base, &err));

		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();
		U32 key[8] = { 0 };

		Buffer mis = Buffer_createRef(base.ptrNonConst + 1, 32);

		err = Error_none();

		Test_assert(t, "Encrypt refusal misaligned", !Buffer_encryptAuto(&mis, &aad, false, key, &tag, &iv, &err));
		Test_assert(t, "Encrypt refusal misaligned error",
			err.genericError == EGenericError_UnsupportedOperation
			&& err.paramId == 0
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal misaligned length", Buffer_length(mis) == 32);
		Test_assert(t, "Encrypt refusal misaligned tag", I32x4_eq4(tag, I32x4_zero()));

		Buffer_free(&base, t->alloc);
	}

	//A misaligned additional data buffer is refused as an unsupported operation

	{
		Buffer misAad = Buffer_createRef(aad.ptrNonConst + 1, 16);

		U32 key[8] = { 0 };
		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal misaligned aad", !Buffer_encryptAuto(
			&refusalTarget, &misAad, false, key, &tag, &iv, &err
		));

		Test_assert(t, "Encrypt refusal misaligned aad error",
			err.genericError == EGenericError_UnsupportedOperation
			&& err.paramId == 0
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal misaligned aad target", Buffer_eq(refusalTarget, refusalPattern));
		Test_assert(t, "Encrypt refusal misaligned aad tag", I32x4_eq4(tag, I32x4_zero()));
	}

	//A target one byte past the block counter limit is refused, without allocating the limit itself

	{
		const U64 limit = (4 * GIBI - 3) * sizeof(I32x4);

		Buffer small = Buffer_createNull();

		Test_assert(t, "Encrypt refusal limit small", Buffer_createUninitializedBytes(64, t->alloc, &small, &err));

		Buffer over = Buffer_createRef(small.ptrNonConst, limit + 1);

		U32 key[8] = { 0 };
		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal limit", !Buffer_encryptAuto(&over, &aad, false, key, &tag, &iv, &err));
		Test_assert(t, "Encrypt refusal limit error",
			err.genericError == EGenericError_UnsupportedOperation
			&& err.paramId == 0
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal limit length", Buffer_length(over) == limit + 1);
		Test_assert(t, "Encrypt refusal limit tag", I32x4_eq4(tag, I32x4_zero()));

		Buffer_free(&small, t->alloc);
	}

	//A const target is refused as const data

	{
		Buffer con = Buffer_createRefConst(zero64, 33);

		U32 key[8] = { 0 };
		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Encrypt refusal const", !Buffer_encryptAuto(&con, &aad, false, key, &tag, &iv, &err));
		Test_assert(t, "Encrypt refusal const error",
			err.genericError == EGenericError_ConstData
			&& err.paramId == 0
			&& err.errorSubId == 0
		);

		Test_assert(t, "Encrypt refusal const length", Buffer_length(con) == 33);
		Test_assert(t, "Encrypt refusal const tag", I32x4_eq4(tag, I32x4_zero()));
	}

	//Decrypt refusals: the same create step guards the decrypt path

	//A NULL key is reported as null pointer parameter 4

	{
		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		err = Error_none();

		Test_assert(t, "Decrypt refusal null key", !Buffer_decryptAuto(&refusalTarget, &aad, NULL, tag, iv, &err));
		Test_assert(t, "Decrypt refusal null key error",
			err.genericError == EGenericError_NullPointer
			&& err.paramId == 4
			&& err.errorSubId == 0
		);

		Test_assert(t, "Decrypt refusal null key target", Buffer_eq(refusalTarget, refusalPattern));
	}

	Buffer_free(&refusalPattern, t->alloc);
	Buffer_free(&refusalTarget, t->alloc);

	//Auth only: an empty target encrypts the additional data alone, and verifies it alone

	{
		U32 key[8] = { 0 };

		Buffer_memcpy(Buffer_createRef(key, sizeof(key)), Buffer_createRefConst(nist14Key, sizeof(nist14Key)));

		I32x4 iv = I32x4_zero();
		I32x4 tag = I32x4_zero();

		Test_assert(t, "Auth only encrypt", Buffer_encryptAuto(NULL, &aad, false, key, &tag, &iv, &err));
		Test_assert(t, "Auth only tag nonzero", I32x4_any(tag));
		Test_assert(t, "Auth only iv w lane zero", I32x4_w(iv) == 0);

		Test_assert(t, "Auth only verify", Buffer_decryptAuto(NULL, &aad, key, tag, iv, &err));

		//A flipped tag bit makes the same authentication fail

		err = Error_none();

		Test_assert(t, "Auth only bad tag", !Buffer_decryptAuto(
			NULL, &aad, key, I32x4_xor(tag, I32x4_create4(0, 0, 0, (I32) 0x01000000)), iv, &err
		));

		Test_assert(t, "Auth only bad tag error", err.genericError == EGenericError_InvalidState && err.errorSubId == 0);
	}

	Buffer_free(&aadFlipped, t->alloc);
	Buffer_free(&envelope, t->alloc);
	Buffer_free(&aad, t->alloc);
}
