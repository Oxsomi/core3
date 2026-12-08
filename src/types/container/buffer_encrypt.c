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

//types/container/buffer_encrypt.c

#include "types/base/error.h"
#include "types/base/atomic.h"
#include "types/container/buffer_encrypt.h"
#include "types/container/buffer.h"
#include "types/container/host_crypto.h"
#include "types/container/simd/aes_encryption_helpers.h"
#include "types/math/u128_base.h"
#include "types/math/vec4i_swizzle.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"
#include "types/math/type_cast.h"
#include "types/base/endianness.h"

#if _ARCH == ARCH_X86_64
	#include <immintrin.h>
#endif

//-1: Uninitialized
//0: No support (No fallback yet though)
//1: Support for AES-NI
//2: Support for AES-NI, VAES, AVX2, VPCLMUL, AVX512VL, AVX512BM, or NEON, whose 8 block kernel runs on register pairs
//3: Support for AES-NI, VAES, AVX2, VPCLMUL, AVX512VL, AVX512BM, AVX512F, AVX512DQ
static I8 cryptoState = -1;

#if _SIMD == SIMD_SSE
	void SIMD_createCryptoState() {

		if (cryptoState >= 0)
			return;

		//Zeroed, and leaf 7 gets an array of its own further down.
		//cpuid leaves the output untouched when the leaf is above the CPU's maximum, so a shared array would
		// have the leaf 1 values read back as leaf 7 feature bits on any part that stops before leaf 7.
		//That reads SSSE3 as VAES and part of the initial APIC ID as AVX512VL, which differs per hardware
		// thread, so the selected crypto path would depend on which thread got here first.

		U32 cpuInfo[4] = { 0 };

		Platform_getCPUId(1, cpuInfo);

		Bool hasAES = (cpuInfo[2] & (1 << 25)) != 0;
		Bool hasPCLMUL = (cpuInfo[2] & (1 << 1)) != 0;
		Bool hasOSXSave = (cpuInfo[2] & (1 << 27)) != 0;

		if (!hasAES || !hasPCLMUL) {
			cryptoState = 0;
			return;
		}

		if (!hasOSXSave || (_xgetbv(0) & 0x6) != 0x6) {
			cryptoState = 1;    // AES-NI only
			return;
		}

		U32 cpuInfo7[4] = { 0 };

		Platform_getCPUId(7, cpuInfo7);

		Bool hasAVX2 = (cpuInfo7[1] & (1 << 5)) != 0;
		Bool hasAVX512F = (cpuInfo7[1] & (1 << 16)) != 0;
		Bool hasAVX512BW = (cpuInfo7[1] & (1 << 30)) != 0;
		Bool hasAVX512DQ = (cpuInfo7[1] & (1 << 17)) != 0;
		Bool hasAVX512VL = (cpuInfo7[1] & (1u << 31)) != 0;
		Bool hasVAES = (cpuInfo7[2] & (1 << 9)) != 0;
		Bool hasVPCLMUL = (cpuInfo7[2] & (1 << 10)) != 0;

		Bool osHasZMM = (_xgetbv(0) & 0xE0) == 0xE0;

		if (!(hasVAES && hasAVX2 && hasVPCLMUL && hasAVX512VL && osHasZMM && hasAVX512BW)) {
			cryptoState = 1;                //AES-NI only
			return;
		}

		if (hasAVX512F && hasAVX512DQ) {
			cryptoState = 3;                //512-bit path
			return;
		}

		cryptoState = 2;                    //256-bit VAES path
	}
#elif _SIMD == SIMD_NEON
	void SIMD_createCryptoState() { cryptoState = 2; }        //A NEON build requires the crypto extension
#else
	void SIMD_createCryptoState() { }        //TODO: Use this for presence of crypto in the first place
#endif

//Explanation of algorithm; AES256 GCM + GMAC
//https://www.alexeyshmalko.com/20200319144641/
//https://www.youtube.com/watch?v=V2TlG3JbGp0
//https://www.youtube.com/watch?v=g_eY7JXOc8U
//
//The final algorithm is basically the following:
//
//- Init key using CSPRNG if not available
//- Init H: aes256(0, key)
//
//- Tag: 0
//- Foreach additional data block padded to 16-byte with 0s:
//    - tag = GHASH(tag XOR additional data block)
//
//- IV (Initial vector) = Generate CSPRNG of 12-bytes (if not provided)
//- Store iv in result
//
//- Foreach plaindata block at i padded to 16-byte with 0s:
//    - Eki = encrypt(IV append U32BE(i + 2))
//    - store (cyphertext[i] = plainText[i] XOR Eki) in result
//    - tag = GHASH(tag XOR cyphertext[i])
//
//- tag = GHASH(combine(U64BE(additionalDataBits), U64BE(plainTextBits)) XOR tag)
//- tag = tag XOR aes256(IV with U32BE(1) appended)
//
//- Store tag in result
//
//For "encrypt" we use AES CTR as explained by the intel paper:
//https://www.intel.com/content/dam/doc/white-paper/advanced-encryption-standard-new-instructions-set-paper.pdf

//AES_subWord can be used by as fallback for encryption.
//No lookup tables, those are unsafe.
//TODO: Speedup this fallback, it's made to be a reference & to be secure.
//        Since most devices have AES-NI, no time was spent optimizing this.
//        If you're encrypting a lot of data... goodluck and see you in 2039
//          (Don't use for perf critical without AES-NI support)
//        Investigate Bitslicing, Boyar-Peralta or something like it.

static inline U8 AES_xtime(U8 x) {
	return (U8) ((x << 1) ^ ((x >> 7) * 0x1B));
}

static inline U8 AES_gfMul(U8 a, U8 b) {
	U8 r = 0;

	for (int i = 0; i < 8; i++) {
		r ^= (U8) (-(b & 1) & a);
		a = AES_xtime(a);
		b >>= 1;
	}
	return r;
}

static inline U8 AES_gfInv(U8 x) {
	U8 x2   = AES_gfMul(x, x);
	U8 x4   = AES_gfMul(x2, x2);
	U8 x8   = AES_gfMul(x4, x4);
	U8 x16  = AES_gfMul(x8, x8);
	U8 x32  = AES_gfMul(x16, x16);
	U8 x64  = AES_gfMul(x32, x32);
	U8 x128 = AES_gfMul(x64, x64);
	U8 x192 = AES_gfMul(x128, x64);
	U8 x224 = AES_gfMul(x192, x32);
	U8 x240 = AES_gfMul(x224, x16);
	U8 x248 = AES_gfMul(x240, x8);
	U8 x252 = AES_gfMul(x248, x4);
	U8 x254 = AES_gfMul(x252, x2);
	return x254;
}

static inline U8 AES_affine(U8 x) {
	U8 y = x;
	y ^= (x << 1) | (x >> 7);
	y ^= (x << 2) | (x >> 6);
	y ^= (x << 3) | (x >> 5);
	y ^= (x << 4) | (x >> 4);
	return y ^ 0x63;
}

static inline U8 AES_sbox(U8 x) {
	return AES_affine(AES_gfInv(x));
}

MIGHT_BE_UNUSED static inline U32 AES_subWord(U32 w) {
	return
		((U32) AES_sbox((U8) (w >>  0)) <<  0) |
		((U32) AES_sbox((U8) (w >>  8)) <<  8) |
		((U32) AES_sbox((U8) (w >> 16)) << 16) |
		((U32) AES_sbox((U8) (w >> 24)) << 24);
}

//The AES steps take the round keys on both sides of them, since ARM's AESE XORs the one before SubBytes and x86's AESENC
// the one after MixColumns. A kernel runs AES_whiten(s, k[0]), AES_round(s, k[i - 1], k[i]) for each round and
// AES_roundLast(s, k[n - 1], k[n]), and each backend XORs every key once.

#if _SIMD == SIMD_NEON
	#include "types/container/simd/neon/neon_buffer_encrypt.inc.h"
	#define HAS_AESx2
	#define HAS_CLMUL64x2
#elif _SIMD == SIMD_SSE
	#include "types/container/simd/sse/sse_buffer_encrypt.inc.h"
	#define HAS_AESx2
	#define HAS_AESx4
	#define HAS_CLMUL64x2
	#define HAS_CLMUL64x4
#else
	#include "types/container/simd/none/none_buffer_encrypt.inc.h"
#endif

//Key expansion for AES256
//Implemented from the official intel AES-NI paper + Additional paper by S. Gueron appendix A
//https://link.springer.com/content/pdf/10.1007/978-3-642-03317-9_4.pdf
//https://www.samiam.org/key-schedule.html
static inline I32x4 AESEncryptionContext_expandKeyN(I32x4 im1, const I32x4 im2) {

	I32x4 im4 = im1;

	for(U8 i = 0; i < 3; ++i) {
		im4 = I32x4_lshElementsConst(im4, 1);
		im1 = I32x4_xor(im1, im4);
	}

	return I32x4_xor(im1, im2);
}

static inline I32x4 AESEncryptionContext_expandKey1(const I32x4 im1, const I32x4 im2) {
	return AESEncryptionContext_expandKeyN(im1, I32x4_wwww(im2));
}

static inline I32x4 AESEncryptionContext_expandKey2(const I32x4 im1, const I32x4 im3) {
	return AESEncryptionContext_expandKeyN(im3, I32x4_zzzz(AES_keyGenAssist(im1, 0)));
}

static inline void AESEncryptionContext_expandKey(
	const U32 *restrict key, I32x4 *restrict k/*[15]*/, const EBufferEncryptionType encryptionType
) {

	k[0] = I32x4_load4(key);

	if(encryptionType == EBufferEncryptionType_AES256GCM)
		k[1] = I32x4_load4(key + 4);

	//Only use AESEncryptionContext_expandKey1 for AES128,

	if(encryptionType == EBufferEncryptionType_AES128GCM) {

		I32x4 im1 = k[0];

		for (U8 i = 0; i < 10; ++i)
			k[i + 1] = (im1 = AESEncryptionContext_expandKey1(im1, AES_keyGenAssist(im1, i + 1)));

		return;
	}

	//AESEncryptionContext_expandKey2 and 1 are also used for AES256

	I32x4 im1 = k[0];
	I32x4 im3 = k[1];

	for (U8 i = 0, j = 2; i < 7; ++i, j += 2) {

		k[j] = (im1 = AESEncryptionContext_expandKey1(im1, AES_keyGenAssist(im3, i + 1)));

		if(j + 1 < 15)
			k[j + 1] = (im3 = AESEncryptionContext_expandKey2(im1, im3));
	}
}

//AES block encryption.
//Don't use this plainly, it's a part of the larger AES256-CTR algorithm
__forceinline__ static I32x4 AESEncryptionContext_blockHash(
	I32x4 a,
	const I32x4 *restrict k/*[15]*/,
	const EBufferEncryptionType type
) {

	a = AES_whiten(a, k[0]);
	a = AES_round(a, k[0], k[1]);
	a = AES_round(a, k[1], k[2]);
	a = AES_round(a, k[2], k[3]);
	a = AES_round(a, k[3], k[4]);
	a = AES_round(a, k[4], k[5]);
	a = AES_round(a, k[5], k[6]);
	a = AES_round(a, k[6], k[7]);
	a = AES_round(a, k[7], k[8]);
	a = AES_round(a, k[8], k[9]);

	if (type == EBufferEncryptionType_AES256GCM) {
		a = AES_round(a, k[9], k[10]);
		a = AES_round(a, k[10], k[11]);
		a = AES_round(a, k[11], k[12]);
		a = AES_round(a, k[12], k[13]);
		return AES_roundLast(a, k[13], k[14]);
	}

	return AES_roundLast(a, k[9], k[10]);
}

typedef struct I32x4x2 {
	I32x4 a, b;
} I32x4x2;

typedef struct I32x4x3 {
	I32x4 a, b, c;
} I32x4x3;

typedef struct I32x4x4 {
	I32x4 a, b, c, d;
} I32x4x4;

typedef struct I32x4x5 {
	I32x4 a, b, c, d, e;
} I32x4x5;

__forceinline__ static I32x4x2 AESEncryptionContext_blockHash2(
	I32x4 a, I32x4 b, const I32x4 *restrict k/*[15]*/, const EBufferEncryptionType type
) {

	a = AES_whiten(a, k[0]);
	b = AES_whiten(b, k[0]);

	a = AES_round(a, k[0], k[1]);
	b = AES_round(b, k[0], k[1]);

	a = AES_round(a, k[1], k[2]);
	b = AES_round(b, k[1], k[2]);

	a = AES_round(a, k[2], k[3]);
	b = AES_round(b, k[2], k[3]);

	a = AES_round(a, k[3], k[4]);
	b = AES_round(b, k[3], k[4]);

	a = AES_round(a, k[4], k[5]);
	b = AES_round(b, k[4], k[5]);

	a = AES_round(a, k[5], k[6]);
	b = AES_round(b, k[5], k[6]);

	a = AES_round(a, k[6], k[7]);
	b = AES_round(b, k[6], k[7]);

	a = AES_round(a, k[7], k[8]);
	b = AES_round(b, k[7], k[8]);

	a = AES_round(a, k[8], k[9]);
	b = AES_round(b, k[8], k[9]);

	if (type == EBufferEncryptionType_AES256GCM) {

		a = AES_round(a, k[9], k[10]);
		b = AES_round(b, k[9], k[10]);

		a = AES_round(a, k[10], k[11]);
		b = AES_round(b, k[10], k[11]);

		a = AES_round(a, k[11], k[12]);
		b = AES_round(b, k[11], k[12]);

		a = AES_round(a, k[12], k[13]);
		b = AES_round(b, k[12], k[13]);

		I32x4x2 res = { AES_roundLast(a, k[13], k[14]), AES_roundLast(b, k[13], k[14]) };
		return res;
	}

	I32x4x2 res = { AES_roundLast(a, k[9], k[10]), AES_roundLast(b, k[9], k[10]) };
	return res;
}

__forceinline__ static I32x4x4 AESEncryptionContext_blockHash4(
	I32x4 a, I32x4 b, I32x4 c, I32x4 d, const I32x4 *restrict k/*[15]*/, const EBufferEncryptionType type
) {

	a = AES_whiten(a, k[0]);
	b = AES_whiten(b, k[0]);
	c = AES_whiten(c, k[0]);
	d = AES_whiten(d, k[0]);

	a = AES_round(a, k[0], k[1]);
	b = AES_round(b, k[0], k[1]);
	c = AES_round(c, k[0], k[1]);
	d = AES_round(d, k[0], k[1]);

	a = AES_round(a, k[1], k[2]);
	b = AES_round(b, k[1], k[2]);
	c = AES_round(c, k[1], k[2]);
	d = AES_round(d, k[1], k[2]);

	a = AES_round(a, k[2], k[3]);
	b = AES_round(b, k[2], k[3]);
	c = AES_round(c, k[2], k[3]);
	d = AES_round(d, k[2], k[3]);

	a = AES_round(a, k[3], k[4]);
	b = AES_round(b, k[3], k[4]);
	c = AES_round(c, k[3], k[4]);
	d = AES_round(d, k[3], k[4]);

	a = AES_round(a, k[4], k[5]);
	b = AES_round(b, k[4], k[5]);
	c = AES_round(c, k[4], k[5]);
	d = AES_round(d, k[4], k[5]);

	a = AES_round(a, k[5], k[6]);
	b = AES_round(b, k[5], k[6]);
	c = AES_round(c, k[5], k[6]);
	d = AES_round(d, k[5], k[6]);

	a = AES_round(a, k[6], k[7]);
	b = AES_round(b, k[6], k[7]);
	c = AES_round(c, k[6], k[7]);
	d = AES_round(d, k[6], k[7]);

	a = AES_round(a, k[7], k[8]);
	b = AES_round(b, k[7], k[8]);
	c = AES_round(c, k[7], k[8]);
	d = AES_round(d, k[7], k[8]);

	a = AES_round(a, k[8], k[9]);
	b = AES_round(b, k[8], k[9]);
	c = AES_round(c, k[8], k[9]);
	d = AES_round(d, k[8], k[9]);

	if (type == EBufferEncryptionType_AES256GCM) {

		a = AES_round(a, k[9], k[10]);
		b = AES_round(b, k[9], k[10]);
		c = AES_round(c, k[9], k[10]);
		d = AES_round(d, k[9], k[10]);

		a = AES_round(a, k[10], k[11]);
		b = AES_round(b, k[10], k[11]);
		c = AES_round(c, k[10], k[11]);
		d = AES_round(d, k[10], k[11]);

		a = AES_round(a, k[11], k[12]);
		b = AES_round(b, k[11], k[12]);
		c = AES_round(c, k[11], k[12]);
		d = AES_round(d, k[11], k[12]);

		a = AES_round(a, k[12], k[13]);
		b = AES_round(b, k[12], k[13]);
		c = AES_round(c, k[12], k[13]);
		d = AES_round(d, k[12], k[13]);

		I32x4x4 res = {
			AES_roundLast(a, k[13], k[14]),
			AES_roundLast(b, k[13], k[14]),
			AES_roundLast(c, k[13], k[14]),
			AES_roundLast(d, k[13], k[14])
		};

		return res;
	}

	I32x4x4 res = {
		AES_roundLast(a, k[9], k[10]),
		AES_roundLast(b, k[9], k[10]),
		AES_roundLast(c, k[9], k[10]),
		AES_roundLast(d, k[9], k[10])
	};

	return res;
}

__forceinline__ static I32x4x2 AESEncryptionContext_blockHashAndGhash(
	I32x4 a,        //ivi
	I32x4 H,
	I32x4 b,        //prevState
	I32x4 tag,
	const I32x4 *restrict k,
	const EBufferEncryptionType type
) {
	//Manual interleaving because you can't trust MSVC to generate proper code unfortunately.

	b = I32x4_xor(b, tag);
	a = AES_whiten(a, k[0]);

	b = I32x4_swapEndianness(b);
	a = AES_round(a, k[0], k[1]);
	a = AES_round(a, k[1], k[2]);
	I32x4 clmul01 = I32x4_clmul64Const(b, H, 0x01);
	a = AES_round(a, k[2], k[3]);
	a = AES_round(a, k[3], k[4]);
	I32x4 clmul10 = I32x4_clmul64Const(b, H, 0x10);
	a = AES_round(a, k[4], k[5]);
	a = AES_round(a, k[5], k[6]);
	I32x4 clmul00 = I32x4_clmul64Const(b, H, 0x00);
	a = AES_round(a, k[6], k[7]);
	a = AES_round(a, k[7], k[8]);
	I32x4 clmul11 = I32x4_clmul64Const(b, H, 0x11);
	a = AES_round(a, k[8], k[9]);

	if (type == EBufferEncryptionType_AES256GCM) {

		a = AES_round(a, k[9], k[10]);

		clmul01 = I32x4_xor(clmul01, clmul10);
		a = AES_round(a, k[10], k[11]);

		I32x4 tmp1 = I32x4_lshElementsConst(clmul01, 2);
		I32x4 tmp3 = I32x4_rshElementsConst(clmul01, 2);
		a = AES_round(a, k[11], k[12]);

		I32x4 t0 = I32x4_xor(clmul00, tmp1);
		I32x4 t1 = I32x4_xor(clmul11, tmp3);
		a = AES_round(a, k[12], k[13]);

		I32x4 tmp0 = I32x4_lsh32Const(t0, 1);
		I32x4 tmp4 = I32x4_rsh32Const(t0, 31);
		I32x4 tmp2 = I32x4_lsh32Const(t1, 1);
		I32x4 tmp6 = I32x4_rsh32Const(t1, 31);
		a = AES_roundLast(a, k[13], k[14]);

		I32x4 tmp7 = I32x4_rshElementsConst(tmp4, 3);
		tmp6 = I32x4_lshElementsConst(tmp6, 1);
		I32x4 tmp5 = I32x4_lshElementsConst(tmp4, 1);

		tmp0 = I32x4_or(tmp0, tmp5);
		tmp2 = I32x4_or(tmp2, tmp6);
		tmp5 = I32x4_lsh32Const(tmp0, 31);
		tmp6 = I32x4_lsh32Const(tmp0, 30);
		tmp4 = I32x4_or(tmp2, tmp7);
		tmp7 = I32x4_lsh32Const(tmp0, 25);

		tmp5 = I32x4_xor(tmp5, tmp6);
		tmp5 = I32x4_xor(tmp5, tmp7);

		tmp6 = I32x4_lshElementsConst(tmp5, 3);
		tmp3 = I32x4_rshElementsConst(tmp5, 1);
		tmp5 = I32x4_xor(tmp0, tmp6);

		tmp0 = I32x4_rsh32Const(tmp5, 1);
		tmp1 = I32x4_rsh32Const(tmp5, 2);
		tmp2 = I32x4_rsh32Const(tmp5, 7);

		tmp0 = I32x4_xor(tmp0, tmp5);        //0 ^ 5
		tmp1 = I32x4_xor(tmp1, tmp2);        //1 ^ 2
		tmp3 = I32x4_xor(tmp3, tmp4);        //3 ^ 4
		tmp0 = I32x4_xor(tmp0, tmp1);        //0 ^ 1 ^ 2 ^ 5
		tmp0 = I32x4_xor(tmp0, tmp3);        //0 ^ 1 ^ 2 ^ 3 ^ 4 ^ 5

		b = I32x4_swapEndianness(tmp0);

	} else {
		a = AES_roundLast(a, k[9], k[10]);

		clmul01 = I32x4_xor(clmul01, clmul10);
		b = AESEncryptionContext_ghashReduceClMul(clmul00, clmul01, clmul11);
	}

	I32x4x2 ab = { a, b };
	return ab;
}

__forceinline__ static I32x4x3 AESEncryptionContext_blockHashAndGhash2(
	I32x4 a0,
	I32x4 a1,
	I32x4 H,
	I32x4 H2,
	I32x4 b0,
	I32x4 b1,
	I32x4 tag,
	const I32x4 *restrict k,
	const EBufferEncryptionType type
) {
	//Manual interleaving because you can't trust MSVC to generate proper code unfortunately.

	b0 = I32x4_xor(b0, tag);

	a0 = AES_whiten(a0, k[0]);
	a1 = AES_whiten(a1, k[0]);

	b0 = I32x4_swapEndianness(b0);
	b1 = I32x4_swapEndianness(b1);

	a0 = AES_round(a0, k[0], k[1]);
	a1 = AES_round(a1, k[0], k[1]);

	I32x4 clmul01_0 = I32x4_clmul64Const(b0, H2, 0x01);
	I32x4 clmul10_0 = I32x4_clmul64Const(b0, H2, 0x10);
	clmul01_0 = I32x4_xor(clmul01_0, clmul10_0);

	a0 = AES_round(a0, k[1], k[2]);
	a1 = AES_round(a1, k[1], k[2]);

	I32x4 clmul01_1 = I32x4_clmul64Const(b1, H, 0x01);
	I32x4 clmul10_1 = I32x4_clmul64Const(b1, H, 0x10);
	clmul01_1 = I32x4_xor(clmul01_1, clmul10_1);

	a0 = AES_round(a0, k[2], k[3]);
	a1 = AES_round(a1, k[2], k[3]);

	I32x4 clmul00_0 = I32x4_clmul64Const(b0, H2, 0x00);
	I32x4 clmul00_1 = I32x4_clmul64Const(b1, H, 0x00);

	a0 = AES_round(a0, k[3], k[4]);
	a1 = AES_round(a1, k[3], k[4]);

	I32x4 clmul11_0 = I32x4_clmul64Const(b0, H2, 0x11);
	I32x4 clmul11_1 = I32x4_clmul64Const(b1, H, 0x11);

	a0 = AES_round(a0, k[4], k[5]);
	a1 = AES_round(a1, k[4], k[5]);
	a0 = AES_round(a0, k[5], k[6]);
	a1 = AES_round(a1, k[5], k[6]);

	a0 = AES_round(a0, k[6], k[7]);
	a1 = AES_round(a1, k[6], k[7]);
	a0 = AES_round(a0, k[7], k[8]);
	a1 = AES_round(a1, k[7], k[8]);

	a0 = AES_round(a0, k[8], k[9]);
	a1 = AES_round(a1, k[8], k[9]);

	I32x4 b;

	if (type == EBufferEncryptionType_AES256GCM) {

		a0 = AES_round(a0, k[9], k[10]);
		a1 = AES_round(a1, k[9], k[10]);

		clmul01_0 = I32x4_xor(clmul01_0, clmul01_1);
		clmul00_0 = I32x4_xor(clmul00_0, clmul00_1);

		a0 = AES_round(a0, k[10], k[11]);
		a1 = AES_round(a1, k[10], k[11]);

		clmul11_0 = I32x4_xor(clmul11_0, clmul11_1);
		I32x4 tmp1 = I32x4_lshElementsConst(clmul01_0, 2);
		a0 = AES_round(a0, k[11], k[12]);
		a1 = AES_round(a1, k[11], k[12]);

		I32x4 tmp3 = I32x4_rshElementsConst(clmul01_0, 2);
		I32x4 t0 = I32x4_xor(clmul00_0, tmp1);
		a0 = AES_round(a0, k[12], k[13]);
		a1 = AES_round(a1, k[12], k[13]);

		I32x4 t1 = I32x4_xor(clmul11_0, tmp3);
		I32x4 tmp0 = I32x4_lsh32Const(t0, 1);
		I32x4 tmp4 = I32x4_rsh32Const(t0, 31);
		I32x4 tmp2 = I32x4_lsh32Const(t1, 1);
		a0 = AES_roundLast(a0, k[13], k[14]);
		a1 = AES_roundLast(a1, k[13], k[14]);

		I32x4 tmp6 = I32x4_rsh32Const(t1, 31);
		I32x4 tmp7 = I32x4_rshElementsConst(tmp4, 3);
		tmp6 = I32x4_lshElementsConst(tmp6, 1);
		I32x4 tmp5 = I32x4_lshElementsConst(tmp4, 1);

		tmp0 = I32x4_or(tmp0, tmp5);
		tmp2 = I32x4_or(tmp2, tmp6);
		tmp5 = I32x4_lsh32Const(tmp0, 31);
		tmp6 = I32x4_lsh32Const(tmp0, 30);
		tmp4 = I32x4_or(tmp2, tmp7);
		tmp7 = I32x4_lsh32Const(tmp0, 25);

		tmp5 = I32x4_xor(tmp5, tmp6);
		tmp5 = I32x4_xor(tmp5, tmp7);

		tmp6 = I32x4_lshElementsConst(tmp5, 3);
		tmp3 = I32x4_rshElementsConst(tmp5, 1);
		tmp5 = I32x4_xor(tmp0, tmp6);

		tmp0 = I32x4_rsh32Const(tmp5, 1);
		tmp1 = I32x4_rsh32Const(tmp5, 2);
		tmp2 = I32x4_rsh32Const(tmp5, 7);

		tmp0 = I32x4_xor(tmp0, tmp5);        //0 ^ 5
		tmp1 = I32x4_xor(tmp1, tmp2);        //1 ^ 2
		tmp3 = I32x4_xor(tmp3, tmp4);        //3 ^ 4
		tmp0 = I32x4_xor(tmp0, tmp1);        //0 ^ 1 ^ 2 ^ 5
		tmp0 = I32x4_xor(tmp0, tmp3);        //0 ^ 1 ^ 2 ^ 3 ^ 4 ^ 5

		b = I32x4_swapEndianness(tmp0);

	} else {

		a0 = AES_roundLast(a0, k[9], k[10]);
		a1 = AES_roundLast(a1, k[9], k[10]);

		clmul01_0 = I32x4_xor(clmul01_0, clmul01_1);
		clmul00_0 = I32x4_xor(clmul00_0, clmul00_1);
		clmul11_0 = I32x4_xor(clmul11_0, clmul11_1);
		
		b = AESEncryptionContext_ghashReduceClMul(clmul00_0, clmul01_0, clmul11_0);
	}

	I32x4x3 abc = { a0, a1, b };
	return abc;
}

__forceinline__ static I32x4x5 AESEncryptionContext_blockHashAndGhash4(
	I32x4 a0,
	I32x4 a1,
	I32x4 a2,
	I32x4 a3,
	I32x4 H,
	I32x4 H2,
	I32x4 H3,
	I32x4 H4,
	I32x4 b0,
	I32x4 b1,
	I32x4 b2,
	I32x4 b3,
	I32x4 tag,
	const I32x4 *restrict k,
	const EBufferEncryptionType type
) {
	//Manual interleaving because you can't trust MSVC to generate proper code unfortunately.

	b0 = I32x4_xor(b0, tag);

	a0 = AES_whiten(a0, k[0]);
	a1 = AES_whiten(a1, k[0]);
	a2 = AES_whiten(a2, k[0]);
	a3 = AES_whiten(a3, k[0]);

	b0 = I32x4_swapEndianness(b0);
	b1 = I32x4_swapEndianness(b1);
	b2 = I32x4_swapEndianness(b2);
	b3 = I32x4_swapEndianness(b3);

	a0 = AES_round(a0, k[0], k[1]);
	a1 = AES_round(a1, k[0], k[1]);

	I32x4 clmul01_0 = I32x4_clmul64Const(b0, H4, 0x01);
	I32x4 clmul10_0 = I32x4_clmul64Const(b0, H4, 0x10);
	clmul01_0 = I32x4_xor(clmul01_0, clmul10_0);

	a2 = AES_round(a2, k[0], k[1]);
	a3 = AES_round(a3, k[0], k[1]);

	I32x4 clmul01_1 = I32x4_clmul64Const(b1, H3, 0x01);
	I32x4 clmul10_1 = I32x4_clmul64Const(b1, H3, 0x10);
	clmul01_1 = I32x4_xor(clmul01_1, clmul10_1);

	a0 = AES_round(a0, k[1], k[2]);
	a1 = AES_round(a1, k[1], k[2]);

	I32x4 clmul01_2 = I32x4_clmul64Const(b2, H2, 0x01);
	I32x4 clmul10_2 = I32x4_clmul64Const(b2, H2, 0x10);
	clmul01_2 = I32x4_xor(clmul01_2, clmul10_2);

	a2 = AES_round(a2, k[1], k[2]);
	a3 = AES_round(a3, k[1], k[2]);

	I32x4 clmul01_3 = I32x4_clmul64Const(b3, H, 0x01);
	I32x4 clmul10_3 = I32x4_clmul64Const(b3, H, 0x10);
	clmul01_3 = I32x4_xor(clmul01_3, clmul10_3);

	a0 = AES_round(a0, k[2], k[3]);
	a1 = AES_round(a1, k[2], k[3]);

	I32x4 clmul00_0 = I32x4_clmul64Const(b0, H4, 0x00);
	I32x4 clmul00_1 = I32x4_clmul64Const(b1, H3, 0x00);

	a2 = AES_round(a2, k[2], k[3]);
	a3 = AES_round(a3, k[2], k[3]);

	I32x4 clmul00_2 = I32x4_clmul64Const(b2, H2, 0x00);
	I32x4 clmul00_3 = I32x4_clmul64Const(b3, H, 0x00);

	a0 = AES_round(a0, k[3], k[4]);
	a1 = AES_round(a1, k[3], k[4]);

	I32x4 clmul11_0 = I32x4_clmul64Const(b0, H4, 0x11);
	I32x4 clmul11_1 = I32x4_clmul64Const(b1, H3, 0x11);

	a2 = AES_round(a2, k[3], k[4]);
	a3 = AES_round(a3, k[3], k[4]);

	I32x4 clmul11_2 = I32x4_clmul64Const(b2, H2, 0x11);
	I32x4 clmul11_3 = I32x4_clmul64Const(b3, H, 0x11);

	a0 = AES_round(a0, k[4], k[5]);
	a1 = AES_round(a1, k[4], k[5]);
	a2 = AES_round(a2, k[4], k[5]);
	a3 = AES_round(a3, k[4], k[5]);

	a0 = AES_round(a0, k[5], k[6]);
	a1 = AES_round(a1, k[5], k[6]);
	a2 = AES_round(a2, k[5], k[6]);
	a3 = AES_round(a3, k[5], k[6]);

	a0 = AES_round(a0, k[6], k[7]);
	a1 = AES_round(a1, k[6], k[7]);
	a2 = AES_round(a2, k[6], k[7]);
	a3 = AES_round(a3, k[6], k[7]);

	a0 = AES_round(a0, k[7], k[8]);
	a1 = AES_round(a1, k[7], k[8]);
	a2 = AES_round(a2, k[7], k[8]);
	a3 = AES_round(a3, k[7], k[8]);

	a0 = AES_round(a0, k[8], k[9]);
	a1 = AES_round(a1, k[8], k[9]);
	a2 = AES_round(a2, k[8], k[9]);
	a3 = AES_round(a3, k[8], k[9]);

	I32x4 b;

	if (type == EBufferEncryptionType_AES256GCM) {

		a0 = AES_round(a0, k[9], k[10]);
		a1 = AES_round(a1, k[9], k[10]);
		a2 = AES_round(a2, k[9], k[10]);
		a3 = AES_round(a3, k[9], k[10]);

		clmul01_0 = I32x4_xor(clmul01_0, clmul01_1);
		clmul00_0 = I32x4_xor(clmul00_0, clmul00_1);
		clmul01_2 = I32x4_xor(clmul01_2, clmul01_3);
		clmul00_2 = I32x4_xor(clmul00_2, clmul00_3);

		a0 = AES_round(a0, k[10], k[11]);
		a1 = AES_round(a1, k[10], k[11]);
		a2 = AES_round(a2, k[10], k[11]);
		a3 = AES_round(a3, k[10], k[11]);

		clmul01_0 = I32x4_xor(clmul01_0, clmul01_2);
		clmul00_0 = I32x4_xor(clmul00_0, clmul00_2);
		clmul11_0 = I32x4_xor(clmul11_0, clmul11_1);
		clmul11_2 = I32x4_xor(clmul11_2, clmul11_3);

		I32x4 tmp1 = I32x4_lshElementsConst(clmul01_0, 2);
		a0 = AES_round(a0, k[11], k[12]);
		a1 = AES_round(a1, k[11], k[12]);

		clmul11_0 = I32x4_xor(clmul11_0, clmul11_2);
		I32x4 tmp3 = I32x4_rshElementsConst(clmul01_0, 2);
		I32x4 t0 = I32x4_xor(clmul00_0, tmp1);
		a2 = AES_round(a2, k[11], k[12]);
		a3 = AES_round(a3, k[11], k[12]);

		I32x4 t1 = I32x4_xor(clmul11_0, tmp3);
		I32x4 tmp0 = I32x4_lsh32Const(t0, 1);
		I32x4 tmp4 = I32x4_rsh32Const(t0, 31);
		I32x4 tmp2 = I32x4_lsh32Const(t1, 1);
		a0 = AES_round(a0, k[12], k[13]);
		a1 = AES_round(a1, k[12], k[13]);

		I32x4 tmp6 = I32x4_rsh32Const(t1, 31);
		I32x4 tmp7 = I32x4_rshElementsConst(tmp4, 3);
		tmp6 = I32x4_lshElementsConst(tmp6, 1);
		I32x4 tmp5 = I32x4_lshElementsConst(tmp4, 1);
		a2 = AES_round(a2, k[12], k[13]);
		a3 = AES_round(a3, k[12], k[13]);

		tmp0 = I32x4_or(tmp0, tmp5);
		tmp2 = I32x4_or(tmp2, tmp6);
		tmp5 = I32x4_lsh32Const(tmp0, 31);
		tmp6 = I32x4_lsh32Const(tmp0, 30);
		tmp4 = I32x4_or(tmp2, tmp7);
		tmp7 = I32x4_lsh32Const(tmp0, 25);

		a0 = AES_roundLast(a0, k[13], k[14]);
		a1 = AES_roundLast(a1, k[13], k[14]);

		tmp5 = I32x4_xor(tmp5, tmp6);
		tmp5 = I32x4_xor(tmp5, tmp7);

		a2 = AES_roundLast(a2, k[13], k[14]);
		a3 = AES_roundLast(a3, k[13], k[14]);

		tmp6 = I32x4_lshElementsConst(tmp5, 3);
		tmp3 = I32x4_rshElementsConst(tmp5, 1);
		tmp5 = I32x4_xor(tmp0, tmp6);

		tmp0 = I32x4_rsh32Const(tmp5, 1);
		tmp1 = I32x4_rsh32Const(tmp5, 2);
		tmp2 = I32x4_rsh32Const(tmp5, 7);

		tmp0 = I32x4_xor(tmp0, tmp5);        //0 ^ 5
		tmp1 = I32x4_xor(tmp1, tmp2);        //1 ^ 2
		tmp3 = I32x4_xor(tmp3, tmp4);        //3 ^ 4
		tmp0 = I32x4_xor(tmp0, tmp1);        //0 ^ 1 ^ 2 ^ 5
		tmp0 = I32x4_xor(tmp0, tmp3);        //0 ^ 1 ^ 2 ^ 3 ^ 4 ^ 5

		b = I32x4_swapEndianness(tmp0);

	} else {

		a0 = AES_roundLast(a0, k[9], k[10]);
		a1 = AES_roundLast(a1, k[9], k[10]);
		a2 = AES_roundLast(a2, k[9], k[10]);
		a3 = AES_roundLast(a3, k[9], k[10]);

		clmul01_0 = I32x4_xor(clmul01_0, clmul01_1);
		clmul00_0 = I32x4_xor(clmul00_0, clmul00_1);
		clmul11_0 = I32x4_xor(clmul11_0, clmul11_1);

		clmul01_2 = I32x4_xor(clmul01_2, clmul01_3);
		clmul00_2 = I32x4_xor(clmul00_2, clmul00_3);
		clmul11_2 = I32x4_xor(clmul11_2, clmul11_3);

		clmul01_0 = I32x4_xor(clmul01_0, clmul01_2);
		clmul00_0 = I32x4_xor(clmul00_0, clmul00_2);
		clmul11_0 = I32x4_xor(clmul11_0, clmul11_2);
		
		b = AESEncryptionContext_ghashReduceClMul(clmul00_0, clmul01_0, clmul11_0);
	}

	I32x4x5 abcde = { a0, a1, a2, a3, b };
	return abcde;
}

#ifdef HAS_CLMUL64x2
	void AESEncryptionContext_ghashN2(I32x4 *restrict a, const I32x4 *restrict H, U8 N, I32x4 *restrict clmuls);
	void AESEncryptionContext_blocks8(
		U32 *restrict counterForIv,
		I32x4 *restrict *restrict next,
		I32x4 *restrict end,
		I32x4 iv,
		const I32x4 *restrict H,
		const I32x4 *restrict k,
		I32x4 *restrict tag,
		const Bool isEncrypt,
		const EBufferEncryptionType encryptionType
	);

	void AESEncryptionContext_ghashTable2(I32x4 *restrict H);
	void AESEncryptionContext_ghashTable2_4(I32x4 *restrict H, I32x4 H2, I32x4 H3, I32x4 H4);
#endif

#ifdef HAS_CLMUL64x4
	void AESEncryptionContext_ghashN4(I32x4 *restrict a, const I32x4 *restrict H, U8 N, I32x4 *restrict clmuls);
	void AESEncryptionContext_blocks16(
		U32 *restrict counterForIv,
		I32x4 *restrict *restrict next,
		I32x4 *restrict end,
		I32x4 iv,
		const I32x4 *restrict H,
		const I32x4 *restrict k,
		I32x4 *restrict tag,
		const Bool isEncrypt,
		const EBufferEncryptionType encryptionType
	);

	void AESEncryptionContext_ghashTable4(I32x4 *restrict H, I32x4 H2, I32x4 H3, I32x4 H4);
#endif

static inline I32x4 AESEncryptionContext_ghashN(I32x4 *restrict a, const I32x4 *restrict H, U8 N, U8 use256Or512) {

	(void) use256Or512;

	I32x4 clmuls[3];

	#ifdef HAS_CLMUL64x4
		//cryptoState >= 3: has cmul64x2 + clmul64x4
		if(cryptoState >= 3 && N >= 4 && (use256Or512 & 2))
			AESEncryptionContext_ghashN4(a, H, N, clmuls);
		else
	#endif

	#ifdef HAS_CLMUL64x2
	
		//cryptoState >= 2: I32x8 is there (VAES and VPCLMULQDQ on x64, register pairs on ARM)
		//ghashN2 holds 8 blocks, so 16 without the 16 block kernel hash below, still as one batch on 128 bit multiplies.
		if(cryptoState >= 2 && N >= 2 && N <= 8 && (use256Or512 & 1))
			AESEncryptionContext_ghashN2(a, H, N, clmuls);

		else

	#endif

	{
		for (U32 i = 0; i < N; ++i)
			a[i] = I32x4_swapEndianness(a[i]);

		I32x4 clmul00[16];
		I32x4 clmul11[16];

		//Not using fused here because it seems the dependency chain will be too short otherwise to hide latency
		//Maybe after merging ghash and aes?
		I32x4 clmul01[16];
		I32x4 clmul10[16];

		//Looks a bit odd, but it's to allow multiple clmuls to run in parallel.
		//Then, it'll be xored later.
		//If we do clmulNN[i] ^= it creates a dependency, stalling everything.

		for (U32 i = 0; i < N; ++i) {
			I32x4 Hi = H[N - 1 - i];
			clmul00[i] = I32x4_clmul64Const(a[i], Hi, 0x00);
			clmul01[i] = I32x4_clmul64Const(a[i], Hi, 0x01);
			clmul10[i] = I32x4_clmul64Const(a[i], Hi, 0x10);
			clmul11[i] = I32x4_clmul64Const(a[i], Hi, 0x11);
		}

		if (N > 1) {

			for (U32 i = 0; i < (U32) (N >> 1); ++i) {
				U32 left = i << 1;
				clmul00[left] = I32x4_xor(clmul00[left], clmul00[left | 1]);
				clmul01[left] = I32x4_xor(clmul01[left], clmul01[left | 1]);
				clmul10[left] = I32x4_xor(clmul10[left], clmul10[left | 1]);
				clmul11[left] = I32x4_xor(clmul11[left], clmul11[left | 1]);
			}

			if (N > 2) {

				for (U32 i = 0; i < (U32) (N >> 2); ++i) {
					U32 left = i << 2;
					clmul00[left] = I32x4_xor(clmul00[left], clmul00[left | 2]);
					clmul01[left] = I32x4_xor(clmul01[left], clmul01[left | 2]);
					clmul10[left] = I32x4_xor(clmul10[left], clmul10[left | 2]);
					clmul11[left] = I32x4_xor(clmul11[left], clmul11[left | 2]);
				}

				if (N > 4) {

					for (U32 i = 0; i < (U32) (N >> 3); ++i) {
						U32 left = i << 3;
						clmul00[left] = I32x4_xor(clmul00[left], clmul00[left | 4]);
						clmul01[left] = I32x4_xor(clmul01[left], clmul01[left | 4]);
						clmul10[left] = I32x4_xor(clmul10[left], clmul10[left | 4]);
						clmul11[left] = I32x4_xor(clmul11[left], clmul11[left | 4]);
					}

					if (N > 8) {
						clmul00[0] = I32x4_xor(clmul00[0], clmul00[8]);
						clmul01[0] = I32x4_xor(clmul01[0], clmul01[8]);
						clmul10[0] = I32x4_xor(clmul10[0], clmul10[8]);
						clmul11[0] = I32x4_xor(clmul11[0], clmul11[8]);
					}
				}
			}
		}

		clmuls[0] = clmul00[0];
		clmuls[1] = I32x4_xor(clmul01[0], clmul10[0]);
		clmuls[2] = clmul11[0];
	}

	return AESEncryptionContext_ghashReduceClMul(clmuls[0], clmuls[1], clmuls[2]);
}

static inline void AESEncryptionContext_updateTagN(
	AESEncryptionContext *restrict ctx, const I32x4 *restrict CTi, const U8 N, U8 use256Or512
) {
	
	I32x4 v[16];

	v[0] = I32x4_xor(CTi[0], ctx->tag);

	for (U8 i = 1; i < N; ++i)
		v[i] = CTi[i];

	ctx->tag = AESEncryptionContext_ghashN(v, ctx->keyCtx->H, N, use256Or512);
}

//Safe fetch a block (even if <16 bytes are left)
static inline I32x4 AESEncryptionContext_fetchBlockTail(const void *restrict dat, const U64 leftOver) {
	I32x4 v = I32x4_zero();
	Buffer_memcpy(Buffer_createRef(&v, sizeof(v)), Buffer_createRefConst(dat, leftOver));
	return v;
}

static inline void AESEncryptionContext_updateTagTail(AESEncryptionContext *restrict ctx, I32x4 CTi, const U8 leftOver) {
	Buffer_unsetAllBits(Buffer_createRef(((U8*) &CTi + leftOver), 16 - leftOver), NULL);
	CTi = I32x4_xor(CTi, ctx->tag);
	ctx->tag = AESEncryptionContext_ghashN(&CTi, ctx->keyCtx->H, 1, 0);
}

//Hash in the additional data
//This could be something like sender + receiver ip address
//This data could allow the dev to discard invalid packets for example
//And verify that this is the data the original message was signed with
void Buffer_aesExpertUpdateAADFast(AESEncryptionContext *restrict ctx, Buffer additionalData, U8 blockSize, U8 use256Or512) {

	const U64 len = Buffer_length(additionalData);

	if (!len)
		return;

	U64 next = 0;
	const I32x4 *restrict ptr = (const I32x4* restrict)additionalData.ptr;

	//TODO: Re-enable this block size only for AAD (Need to update the size in keyCtx->H and AESEncryptionContext_updateTagN)
	//        Would also need to update the switch case that points to Buffer_aesExpertExpandHash,
	//        AESEncryptionContext_ghashN2 and AESEncryptionContext_ghashN4
	//This giant block size actually helps because we have no other work to schedule unlike a real AES+GHASH pipeline.

	/*
	if (blockSize >= 64 && use256Or512) {
		while (next + 1024 <= len) {

			I32x4 v[64];

			for (U32 i = 0; i < 64; ++i)
				v[i] = ptr[(next >> 4) | i];

			AESEncryptionContext_updateTagN(ctx, v, 64, use256Or512);
			next += 1024;
		}
	}

	if (blockSize >= 32 && use256Or512) {
		while (next + 512 <= len) {

			I32x4 v[32];

			for (U32 i = 0; i < 32; ++i)
				v[i] = ptr[(next >> 4) | i];

			AESEncryptionContext_updateTagN(ctx, v, 32, use256Or512);
			next += 512;
		}
	}*/

	if (blockSize >= 16) {
		while (next + 256 <= len) {

			I32x4 v[16];

			for (U32 i = 0; i < 16; ++i)
				v[i] = ptr[(next >> 4) | i];

			AESEncryptionContext_updateTagN(ctx, v, 16, use256Or512);
			next += 256;
		}
	}

	if (blockSize >= 8) {
		while (next + 128 <= len) {

			I32x4 v[8];

			for (U32 i = 0; i < 8; ++i)
				v[i] = ptr[(next >> 4) | i];

			AESEncryptionContext_updateTagN(ctx, v, 8, use256Or512);
			next += 128;
		}
	}

	if (blockSize >= 4) {
		while (next + 64 <= len) {

			I32x4 v[4];

			for (U32 i = 0; i < 4; ++i)
				v[i] = ptr[(next >> 4) | i];

			AESEncryptionContext_updateTagN(ctx, v, 4, use256Or512);
			next += 64;
		}
	}

	if (blockSize >= 2) {
		while (next + 32 <= len) {

			I32x4 v[2];

			for (U32 i = 0; i < 2; ++i)
				v[i] = ptr[(next >> 4) | i];

			AESEncryptionContext_updateTagN(ctx, v, 2, use256Or512);
			next += 32;
		}
	}

	while (next + 16 <= len) {
		I32x4 v = ptr[next >> 4];
		AESEncryptionContext_updateTagN(ctx, &v, 1, false);
		next += 16;
	}

	if (next < len)
		AESEncryptionContext_updateTagTail(
			ctx, AESEncryptionContext_fetchBlockTail(ptr + (next >> 4), len & 15), (U8) (len & 15)
		);
}

//What the expert updates have seen, kept in AESEncryptionContext::state.

typedef enum EAESContextState {
	EAESContextState_Data        = 1 << 0,        //Data was added, so AAD is no longer accepted
	EAESContextState_PartialData = 1 << 1,        //Data ended on a partial block, so no more data is accepted
	EAESContextState_PartialAAD  = 1 << 2,        //AAD ended on a partial block, so no more AAD is accepted
	EAESContextState_Refused     = 1 << 3         //An update was refused or Finalize ran, so nothing more is accepted
} EAESContextState;

//A wiped key context's batch size is zero, which no created one has.

static inline Bool AESEncryptionContext_hasKey(const AESEncryptionContext *restrict ctx) {
	return ctx->keyCtx && ctx->keyCtx->blockSizeMax;
}

//The public updates check what the fast paths take on trust, which would otherwise silently break GCM: aligned input,
// AAD before data, a partial block only as the last of each, and a counter that can't wrap into the one that masks the
// tag (offsetInBlocks + blocks <= 2^32 - 2). A refusal poisons the message for every later call and its Finalize.

static Bool AESEncryptionContext_accept(
	AESEncryptionContext *restrict ctx, Buffer input, U32 offsetInBlocks, Bool isData
) {

	if (!ctx)
		return false;

	if (!AESEncryptionContext_hasKey(ctx))
		ctx->state |= EAESContextState_Refused;

	if (ctx->state & EAESContextState_Refused)
		return false;

	const U64 len = Buffer_length(input);
	Bool accept = !len || !((U64) input.ptr & 15);

	if (isData) {
		const U64 blocks = (len + 15) >> 4;
		accept &= !(ctx->state & EAESContextState_PartialData) && blocks <= (((U64) 1 << 32) - 2) - offsetInBlocks;
		ctx->state |= EAESContextState_Data | ((len & 15) ? EAESContextState_PartialData : 0);
	}

	else {
		accept &= !(ctx->state & (EAESContextState_Data | EAESContextState_PartialAAD));
		ctx->state |= (len & 15) ? EAESContextState_PartialAAD : 0;
	}

	if (!accept)
		ctx->state |= EAESContextState_Refused;

	return accept;
}

//The batch size and path never exceed what the key's creation expanded H for.

static U8 AESEncryptionContext_blockSize(const AESEncryptionContext *restrict ctx, U8 blockSizeMax) {
	return blockSizeMax < ctx->keyCtx->blockSizeMax ? blockSizeMax : ctx->keyCtx->blockSizeMax;
}

Bool Buffer_aesExpertUpdateAAD(AESEncryptionContext *restrict ctx, Buffer data, U8 blockSizeMax, U8 use256Or512) {

	if (!AESEncryptionContext_accept(ctx, data, 0, false))
		return false;

	Buffer_aesExpertUpdateAADFast(
		ctx, data, AESEncryptionContext_blockSize(ctx, blockSizeMax), use256Or512 & ctx->keyCtx->use256Or512
	);

	return true;
}

static inline void Buffer_aesExpertExpandHash(AESKeyContext *restrict keyCtx, U8 blockSizeMax, U8 use256Or512) {

	(void) use256Or512;

	//Compute H^2

	I32x4 H = I32x4_swapEndianness(keyCtx->H[0]);
	keyCtx->H[1] = AESEncryptionContext_ghashN(&H, keyCtx->H, 1, 0);
	keyCtx->H[1] = I32x4_swapEndianness(keyCtx->H[1]);

	if (blockSizeMax == 2)
		return;

	//Compute H^3 and H^4 which are computed by doing:
	//ghashParallel2((H, H2), (H2, H2)) = (H3, H4)
	//This is !NOT! the same as ghashN, as that reduces multiple blocks into one, where here we want to keep them parallel.
	
	#ifdef HAS_CLMUL64x2
		if (cryptoState >= 2 && use256Or512)
			AESEncryptionContext_ghashTable2(keyCtx->H);
		else
	#endif

	{
		I32x4 clmul00[2];
		I32x4 clmul01[2];
		I32x4 clmul10[2];
		I32x4 clmul11[2];

		I32x4 H1 = keyCtx->H[0];
		I32x4 H2 = keyCtx->H[1];

		clmul01[0] = I32x4_clmul64Const(H1, H2, 0x01);
		clmul01[1] = I32x4_clmul64Const(H2, H2, 0x01);
		clmul10[0] = I32x4_clmul64Const(H1, H2, 0x10);
		clmul10[1] = I32x4_clmul64Const(H2, H2, 0x10);

		clmul00[0] = I32x4_clmul64Const(H1, H2, 0x00);
		clmul00[1] = I32x4_clmul64Const(H2, H2, 0x00);
		clmul11[0] = I32x4_clmul64Const(H1, H2, 0x11);
		clmul11[1] = I32x4_clmul64Const(H2, H2, 0x11);

		clmul01[0] = I32x4_xor(clmul01[0], clmul10[0]);
		clmul01[1] = I32x4_xor(clmul01[1], clmul10[1]);

		keyCtx->H[2] = I32x4_swapEndianness(AESEncryptionContext_ghashReduceClMul(clmul00[0], clmul01[0], clmul11[0]));
		keyCtx->H[3] = I32x4_swapEndianness(AESEncryptionContext_ghashReduceClMul(clmul00[1], clmul01[1], clmul11[1]));
	}
				
	if (blockSizeMax == 4)
		return;

	//Compute H^5, H^6, H^7, H^8 which are computed using:
	//ghashParallel4((H2, H3, H3, H4), (H3, H3, H4, H4)) = (H5, H6, H7, H8)
	//ghashParallel4((H4, H5, H5, H6), (H5, H5, H6, H6)) = (H9, H10, H11, H12)
	//ghashParallel4((H6, H7, H7, H8), (H7, H7, H8, H8)) = (H13, H14, H15, H16)
	//It follows the same pattern for all others, so this loop is easy.

	for (U8 i = 4, j = 1; i < blockSizeMax; i += 4, j += 2) {

		I32x4 H2 = keyCtx->H[j + 0];        //[1] = H2, [3] = H4, [5] = H6
		I32x4 H3 = keyCtx->H[j + 1];        //[2] = H3, [4] = H5, [6] = H7
		I32x4 H4 = keyCtx->H[j + 2];        //[3] = H4, [5] = H6, [7] = H8

		//This is one of the only ones that needs the 512 bit element shifts, which need AVX512BW
		//TODO: This seems to currently underperform the 256-bit version.

		#if defined(HAS_CLMUL64x4) && false
			if (cryptoState >= 3 && (use256Or512 & 2))
				AESEncryptionContext_ghashTable4(&keyCtx->H[i], H2, H3, H4);
			else
		#endif

		//Two I32x8 clmuls

		#ifdef HAS_CLMUL64x2
			if (cryptoState >= 2 && use256Or512)
				AESEncryptionContext_ghashTable2_4(&keyCtx->H[i], H2, H3, H4);
			else
		#endif

		//Four 128-bit muls

		{
			I32x4 clmul00[4];
			I32x4 clmul01[4];
			I32x4 clmul10[4];
			I32x4 clmul11[4];

			clmul01[0] = I32x4_clmul64Const(H2, H3, 0x01);
			clmul10[0] = I32x4_clmul64Const(H2, H3, 0x10);
			clmul01[1] = I32x4_clmul64Const(H3, H3, 0x01);
			clmul10[1] = I32x4_clmul64Const(H3, H3, 0x10);
			clmul01[2] = I32x4_clmul64Const(H3, H4, 0x01);
			clmul10[2] = I32x4_clmul64Const(H3, H4, 0x10);
			clmul01[3] = I32x4_clmul64Const(H4, H4, 0x01);
			clmul10[3] = I32x4_clmul64Const(H4, H4, 0x10);

			clmul00[0] = I32x4_clmul64Const(H2, H3, 0x00);
			clmul11[0] = I32x4_clmul64Const(H2, H3, 0x11);
			clmul00[1] = I32x4_clmul64Const(H3, H3, 0x00);
			clmul11[1] = I32x4_clmul64Const(H3, H3, 0x11);
			clmul00[2] = I32x4_clmul64Const(H3, H4, 0x00);
			clmul11[2] = I32x4_clmul64Const(H3, H4, 0x11);
			clmul00[3] = I32x4_clmul64Const(H4, H4, 0x00);
			clmul11[3] = I32x4_clmul64Const(H4, H4, 0x11);

			clmul01[0] = I32x4_xor(clmul01[0], clmul10[0]);
			clmul01[1] = I32x4_xor(clmul01[1], clmul10[1]);
			clmul01[2] = I32x4_xor(clmul01[2], clmul10[2]);
			clmul01[3] = I32x4_xor(clmul01[3], clmul10[3]);

			keyCtx->H[i + 0] = I32x4_swapEndianness(AESEncryptionContext_ghashReduceClMul(clmul00[0], clmul01[0], clmul11[0]));
			keyCtx->H[i + 1] = I32x4_swapEndianness(AESEncryptionContext_ghashReduceClMul(clmul00[1], clmul01[1], clmul11[1]));
			keyCtx->H[i + 2] = I32x4_swapEndianness(AESEncryptionContext_ghashReduceClMul(clmul00[2], clmul01[2], clmul11[2]));
			keyCtx->H[i + 3] = I32x4_swapEndianness(AESEncryptionContext_ghashReduceClMul(clmul00[3], clmul01[3], clmul11[3]));
		}
	}
}

static AtomicI64 Buffer_aesStateValue = { 0 };

//A kernel with a wrong result (an emulated CPU is the usual cause) writes unreadable data or accepts a forged tag.
//The known answer test runs once on first use, so a process that never encrypts never pays for it.
//No lock: racing first callers each run it and the first result wins, and only an untested state is replaced.

Bool Buffer_aesEnabled() {

	I64 state = AtomicI64_load(&Buffer_aesStateValue);

	if (state == EBufferAesState_Untested) {

		const I64 result = Buffer_aesSelfTest() ? EBufferAesState_Passed : EBufferAesState_Failed;
		state = AtomicI64_cmpStore(&Buffer_aesStateValue, EBufferAesState_Untested, result);

		if(state == EBufferAesState_Untested)
			state = result;
	}

	return state == EBufferAesState_Passed;
}

void Buffer_aesSetEnabled(Bool enabled) {
	AtomicI64_store(&Buffer_aesStateValue, enabled ? EBufferAesState_Passed : EBufferAesState_Failed);
}

EBufferAesState Buffer_aesState() {
	return (EBufferAesState) AtomicI64_load(&Buffer_aesStateValue);
}

void Buffer_aesResetState() {
	AtomicI64_store(&Buffer_aesStateValue, EBufferAesState_Untested);
}

//Buffer_aesExpertCreateKey without the enabled check, which the known answer test can't pass since it runs inside it.

static Bool Buffer_aesExpertCreateKeyInternal(
	EBufferEncryptionType type,
	AESEncryptionKey key,
	I64 streamSizeHint,
	U64 oneTimeHint,
	U8 use256Or512Override,
	U8 *restrict blockSizeMax,
	U8 *restrict use256Or512,
	AESKeyContext *restrict keyCtx,
	Error *restrict e_rr
) {

	Bool s_uccess = true;

	//Initialize crypto state

	SIMD_createCryptoState();

	if (!keyCtx)
		retError(clean, Error_nullPointer(7, "Buffer_aesExpertCreateKey()::keyCtx is required"));

	if ((U64) type >= EBufferEncryptionType_Count)
		retError(clean, Error_invalidEnum(
			0, (U64) type, EBufferEncryptionType_Count, "Buffer_aesExpertCreateKey()::type is out of bounds"
		));

	//Here we detect what block size we should use, and whether the 8 or 16 block kernel should be used if available.

	U8 blockSize = 16;
	Bool detect = false;

	U8 use256Or512Real = use256Or512Override;

	#if _SIMD == SIMD_NEON
		use256Or512Real &= 1;
	#elif _SIMD != SIMD_SSE
		use256Or512Real = 0;
	#endif

	switch (streamSizeHint) {

		case -16:
		case -8:
		case -4:
		case -2:
		case -1:
			blockSize = (U8) -streamSizeHint;
			break;

		case 0:
		default:

			if(streamSizeHint < 0)
				retError(clean, Error_invalidEnum(
					2, (U64) -streamSizeHint, 16,
					"Buffer_aesExpertCreateKey()::streamSizeHint must be -16, -8, -4, -2, -1 or a positive number"
				));

			//We'll try to find the optimal size, this is mostly just the largest batch size available
			// but might need certain crypto flags to be set properly.
			detect = true;

			//As for the stream size hint, we always assume we want to do the most blocks we can as it has no negative effect

			break;
	}

	if (cryptoState <= 1 || !use256Or512Real) {
		blockSize = U8_min(blockSize, 4);
		use256Or512Real = 0;
	}

	else if (cryptoState <= 2 || use256Or512Real < 2) {
		blockSize = U8_min(blockSize, 8);
		use256Or512Real &= 1;
	}

	else {
		blockSize = U8_min(blockSize, 16);
		use256Or512Real &= 3;
	}

	//oneTimeHint to determine efficient blockSize from what's available.
	//Basically we try to minimize all of the setup here, from expandKey, blockHashes, ghashes, etc.
	//NOTE: This needs to be kept up to date probably.

	if (detect && streamSizeHint >= 0 && oneTimeHint) {

		if (oneTimeHint <= 128)        //Too small for the 8 and 16 block kernels, whose wide vectors also cost x64 clock
			use256Or512Real = 0;

		//Here are the optimal sizes:
		//NEO: 2, 2, 2, 2, 4, 8...
		//
		//SSE: 1, 1, 2, 2, 4...
		//256: 1, 1, 2, 2, 4, 8...
		//512: 1, 1, 2, 2, 4, 8, 8, 16...

		blockSize = oneTimeHint <= 32 ? 1 : (oneTimeHint <= 128 ? 2 : 4);

		if (!use256Or512Real) {
			#if _SIMD == SIMD_NEON
				blockSize = oneTimeHint <= 128 ? 2 : 4;
			#endif
		}

		else if(use256Or512Real & 2)
			blockSize = oneTimeHint <= 256 ? blockSize : (oneTimeHint <= 1024 ? 8 : 16);

		else if(use256Or512Real & 1)
			blockSize = oneTimeHint <= 256 ? blockSize : 8;
	}

	if (use256Or512) *use256Or512 = use256Or512Real;
	if (blockSizeMax) *blockSizeMax = blockSize;

	keyCtx->encryptionType = type;
	keyCtx->blockSizeMax = blockSize;
	keyCtx->use256Or512 = use256Or512Real;

	//Get key that's gonna be used for aes blocks

	AESEncryptionContext_expandKey(key.u32x8, keyCtx->key, type);

	//Prepare ghash

	keyCtx->H[0] = AESEncryptionContext_blockHash(I32x4_zero(), keyCtx->key, type);
	keyCtx->H[0] = I32x4_swapEndianness(keyCtx->H[0]);

	switch (blockSize) {
		case 2:        Buffer_aesExpertExpandHash(keyCtx,  2, use256Or512Real);    break;
		case 4:        Buffer_aesExpertExpandHash(keyCtx,  4, use256Or512Real);    break;
		case 8:        Buffer_aesExpertExpandHash(keyCtx,  8, use256Or512Real);    break;
		case 16:       Buffer_aesExpertExpandHash(keyCtx, 16, use256Or512Real);    break;
	}

clean:
	Buffer_clearAllSecure(Buffer_createRef(&key, sizeof(key)));        //The caller's key arrives as a copy on our stack
	return s_uccess;
}

Bool Buffer_aesExpertCreateKey(
	EBufferEncryptionType type,
	AESEncryptionKey key,
	I64 streamSizeHint,
	U64 oneTimeHint,
	U8 use256Or512Override,
	U8 *restrict blockSizeMax,
	U8 *restrict use256Or512,
	AESKeyContext *restrict keyCtx,
	Error *restrict e_rr
) {

	Bool s_uccess = true;

	if(!Buffer_aesEnabled())
		retError(clean, Error_unsupportedOperation(
			0, "Buffer_aesExpertCreateKey() AES is disabled, its known answer test failed"
		));

	gotoIfError3(clean, Buffer_aesExpertCreateKeyInternal(
		type, key, streamSizeHint, oneTimeHint, use256Or512Override, blockSizeMax, use256Or512, keyCtx, e_rr
	));

clean:
	Buffer_clearAllSecure(Buffer_createRef(&key, sizeof(key)));        //The caller's key arrives as a copy on our stack

	if (!s_uccess)
		Buffer_aesExpertFreeKey(keyCtx);

	return s_uccess;
}

void Buffer_aesExpertFreeKey(AESKeyContext *keyCtx) {
	if (keyCtx)
		Buffer_clearAllSecure(Buffer_createRef(keyCtx, sizeof(*keyCtx)));
}

//Leaves no iv, tag or tag mask behind for a buffer overflow to reach later, and closes the message.
//Its key context may serve other messages, so only Buffer_aesExpertFreeKey wipes that.

static inline void AESEncryptionContext_clear(AESEncryptionContext *restrict ctx) {
	Buffer_clearAllSecure(Buffer_createRef(&ctx->iv, sizeof(ctx->iv)));
	Buffer_clearAllSecure(Buffer_createRef(&ctx->tag, sizeof(ctx->tag)));
	Buffer_clearAllSecure(Buffer_createRef(&ctx->EKY0, sizeof(ctx->EKY0)));
	ctx->state = EAESContextState_Refused;
}

Bool Buffer_aesExpertBegin(const AESKeyContext *restrict keyCtx, I32x4 iv, AESEncryptionContext *restrict ctx) {

	if (!ctx)
		return false;

	ctx->keyCtx = keyCtx;
	ctx->iv = iv;
	ctx->tag = I32x4_zero();
	ctx->state = 0;

	if (!AESEncryptionContext_hasKey(ctx)) {
		AESEncryptionContext_clear(ctx);
		return false;
	}

	//The tag is masked by counter 1, since the data's counters start at 2

	const I32x4 Y0 = I32x4_setWCopy(iv, I32_swapEndianness(1));
	ctx->EKY0 = AESEncryptionContext_blockHash(Y0, keyCtx->key, keyCtx->encryptionType);
	return true;
}

//Checked before anything is generated or handed to the host: key, iv and tag are required, unless a key context replaces
// the key. Then there's no key to give or generate, and the key context has to be a live one of the type.

static Bool AESEncryptionContext_checkKey(const BufferEncrypt *restrict encrypt, Error *restrict e_rr) {

	Bool s_uccess = true;
	const AESKeyContext *keyCtx = encrypt->keyCtx;

	if (keyCtx && encrypt->constDecrypt.key)
		retError(clean, Error_invalidParameter(
			7, 0, "AESEncryptionContext_checkKey()::keyCtx replaces key, which has to be NULL"
		));

	if (keyCtx && (encrypt->flags & EBufferEncryptionFlags_GenerateKey))
		retError(clean, Error_invalidParameter(
			7, 1, "AESEncryptionContext_checkKey()::keyCtx leaves no key to generate"
		));

	if (keyCtx && (keyCtx->encryptionType != encrypt->type || !keyCtx->blockSizeMax))
		retError(clean, Error_invalidParameter(
			7, 2, "AESEncryptionContext_checkKey()::keyCtx has to be a live key context of type"
		));

	if ((!keyCtx && !encrypt->constDecrypt.key) || !encrypt->constDecrypt.iv || !encrypt->constDecrypt.tag)
		retError(clean, Error_nullPointer(
			!keyCtx && !encrypt->constDecrypt.key ? 4 : (!encrypt->constDecrypt.iv ? 5 : 6),
			"AESEncryptionContext_checkKey()::encrypt->key (or keyCtx), iv and tag are required"
		));

clean:
	return s_uccess;
}

//Begins the message on encrypt's key context, or on localKey made from its key, and hashes the additional data.

static inline Bool AESEncryptionContext_create(
	const BufferEncrypt *restrict encrypt,
	AESKeyContext *restrict localKey,
	AESEncryptionContext *restrict ctx,
	Error *restrict e_rr
) {

	Bool s_uccess = true;

	if (encrypt->target && Buffer_isConstRef(*encrypt->target))
		retError(clean, Error_constData(0, 0, "AESEncryptionContext_create()::decrypt->target needs to be writable"));

	if(encrypt->additionalData && Buffer_length(*encrypt->additionalData) >= (U64_MAX >> 3))
		retError(clean, Error_unsupportedOperation(
			0,
			"AESEncryptionContext_create()::->additionalData has a limit of U32_MAX  bits to avoid bit length issues in GMAC"
		));

	if(encrypt->additionalData && (U64) (void*) encrypt->additionalData->ptr & 15)
		retError(clean, Error_unsupportedOperation(
			0, "AESEncryptionContext_create()::->additionalData was misaligned, expecting 16-byte alignment"
		));

	if(encrypt->target && (U64) (void*) encrypt->target->ptr & 15)
		retError(clean, Error_unsupportedOperation(
			0, "AESEncryptionContext_create()::->target was misaligned, expecting 16-byte alignment"
		));

	const U64 targetLen = !encrypt->target ? 0 : Buffer_length(*encrypt->target);

	//Since we have a 12-byte IV, we have a 4-byte block counter.
	//This block counter runs out in (4Gi - 3) * sizeof(Block) aka ~4Gi * 16 = ~64GiB.
	//When the IV block counter runs out it would basically repeat the same block xor pattern again.
	//-3 because we start at 2 since 1 is used at the end for verification (and 0 is skipped).

	if(targetLen > (4 * GIBI - 3) * sizeof(I32x4))
		retError(clean, Error_unsupportedOperation(
			0,
			"AESEncryptionContext_create()::target has a limit of 64GB - 48 bytes to avoid block counter re-use.\n"
			"If file size exceeds 64GB encrypt in blocks with a unique IV each 64GB block"
		));

	AESEncryptionKey key;
	U64 blockHint = targetLen + (encrypt->additionalData ? Buffer_length(*encrypt->additionalData) : 0);

	if(blockHint >> 63)
		retError(clean, Error_unsupportedOperation(
			0, "AESEncryptionContext_create()::target + additional data is limited to 63-bit"
		));

	const AESKeyContext *keyCtx = encrypt->keyCtx;

	if (!keyCtx) {

		if (encrypt->type == EBufferEncryptionType_AES256GCM)
			Buffer_memcpy(
				Buffer_createRef(&key, sizeof(key)),
				Buffer_createRefConst(encrypt->constDecrypt.key, sizeof(key))
			);

		else Buffer_memcpy(
			Buffer_createRef(&key, sizeof(I32x4)),
			Buffer_createRefConst(encrypt->constDecrypt.key, sizeof(I32x4))
		);

		gotoIfError3(clean, Buffer_aesExpertCreateKeyInternal(
			encrypt->type, key, 0, blockHint, U8_MAX, NULL, NULL, localKey, e_rr
		));

		keyCtx = localKey;
	}

	if (!Buffer_aesExpertBegin(keyCtx, *encrypt->constDecrypt.iv, ctx))
		retError(clean, Error_invalidState(0, "AESEncryptionContext_create() couldn't begin the message"));

	const U8 use256Or512 = keyCtx->use256Or512;

	if (encrypt->additionalData)
		switch (keyCtx->blockSizeMax) {
			case 1:        Buffer_aesExpertUpdateAADFast(ctx, *encrypt->additionalData,   1, use256Or512);    break;
			case 2:        Buffer_aesExpertUpdateAADFast(ctx, *encrypt->additionalData,   2, use256Or512);    break;
			case 4:        Buffer_aesExpertUpdateAADFast(ctx, *encrypt->additionalData,   4, use256Or512);    break;
			case 8:        Buffer_aesExpertUpdateAADFast(ctx, *encrypt->additionalData,   8, use256Or512);    break;
			case 16:       Buffer_aesExpertUpdateAADFast(ctx, *encrypt->additionalData,  16, use256Or512);    break;
		}

clean:
	Buffer_clearAllSecure(Buffer_createRef(&key, sizeof(key)));
	return s_uccess;
}

typedef union AESEncryptionContextLengths {
	I32x4 vec;
	U64 arr[2];
} AESEncryptionContextLengths;

Bool Buffer_aesExpertFinalize(AESEncryptionContext *restrict ctx, U64 aadLen, U64 dataLen, I32x4 expectTag) {

	//A refused update, an earlier Finalize or a freed key context leaves no tag to give: a zero one verifies nothing

	if ((ctx->state & EAESContextState_Refused) || !AESEncryptionContext_hasKey(ctx)) {
		AESEncryptionContext_clear(ctx);
		return false;
	}

	//Add length of inputs into the message too (lengths are in bits)

	AESEncryptionContextLengths lengths = { 0 };

	lengths.arr[0] = U64_swapEndianness(aadLen << 3);
	lengths.arr[1] = U64_swapEndianness(dataLen << 3);

	I32x4 tag = I32x4_xor(ctx->tag, lengths.vec);
	ctx->tag = AESEncryptionContext_ghashN(&tag, ctx->keyCtx->H, 1, 0);

	//Finish up by adding the iv into the key (this already has blockId 1 in it)

	ctx->tag = I32x4_xor(ctx->tag, ctx->EKY0);

	tag = ctx->tag;
	AESEncryptionContext_clear(ctx);
	ctx->tag = tag;

	return I32x4_eq4(tag, expectTag);
}

__forceinline__ static void AESEncryptionContext_handleBlocks(
	AESEncryptionContext *restrict ctx,
	U8 *restrict targetPtr,
	U64 targetLen,
	Bool isEncrypt,
	U32 offsetInBlocks,
	U8 blockSizeMax,
	U8 use256Or512
) {

	(void) use256Or512;

	if (!targetLen)
		return;

	const AESKeyContext *restrict keyCtx = ctx->keyCtx;

	I32x4 *restrict next = (I32x4 *restrict)targetPtr;
	I32x4 *restrict end = (I32x4 *restrict)(targetPtr + targetLen);        //Can be misaligned

	U32 counterForIv = offsetInBlocks + 2;

	I32x4 iv = ctx->iv;

	//Batch 16

	#if defined(HAS_CLMUL64x4) && defined(HAS_AESx4)
		if (blockSizeMax > 8 && (use256Or512 & 2) && next + 16 <= end)
			AESEncryptionContext_blocks16(
				&counterForIv, &next, end, iv, keyCtx->H, keyCtx->key, &ctx->tag, isEncrypt, keyCtx->encryptionType
			);
	#endif

	if (next >= end)
		return;

	//Batch 8

	#if defined(HAS_CLMUL64x2) && defined(HAS_AESx2)
		if (blockSizeMax > 4 && (use256Or512 & 1) && next + 8 <= end)
			AESEncryptionContext_blocks8(
				&counterForIv, &next, end, iv, keyCtx->H, keyCtx->key, &ctx->tag, isEncrypt, keyCtx->encryptionType
			);
	#endif

	if (next >= end)
		return;
	
	//The counter holds the counter block with each lane byte swapped, so its count in w is native: a lane add steps it, and
	// swapping back gives the block.

	const I32x4 one = I32x4_create4(0, 0, 0, 1);
	const I32x4 two = I32x4_create4(0, 0, 0, 2);
	I32x4 counter = I32x4_setWCopy(I32x4_swapEndianness32(iv), (I32) counterForIv);

	//Batch 4

	if(blockSizeMax > 2 && next + 4 <= end) {

		//Prologue

		I32x4 prevState[4];
		I32x4 H = keyCtx->H[0];
		I32x4 H2 = keyCtx->H[1];
		I32x4 H3 = keyCtx->H[2];
		I32x4 H4 = keyCtx->H[3];

		//Don't waste time on a ghash that's not gonna be used
		//I manually unrolled this and optimized the instruction order, because MSVC really can't compile well at alll.

		{
			I32x4 ivi0 = I32x4_swapEndianness32(counter);
			I32x4 ivi1 = I32x4_swapEndianness32(I32x4_add(counter, one));
			counter = I32x4_add(counter, two);
			I32x4 ivi2 = I32x4_swapEndianness32(counter);
			I32x4 ivi3 = I32x4_swapEndianness32(I32x4_add(counter, one));
			counter = I32x4_add(counter, two);

			I32x4x4 ab = AESEncryptionContext_blockHash4(ivi0, ivi1, ivi2, ivi3, keyCtx->key, keyCtx->encryptionType);

			I32x4 a = I32x4_xor(ab.a, next[0]);
			I32x4 b = I32x4_xor(ab.b, next[1]);
			I32x4 c = I32x4_xor(ab.c, next[2]);
			I32x4 d = I32x4_xor(ab.d, next[3]);

			if (!isEncrypt) {            //Decryption, we use the input (ciphertext)
				prevState[0] = next[0];
				prevState[1] = next[1];
				prevState[2] = next[2];
				prevState[3] = next[3];
			}

			else {                        //Encryption, we use the output (ciphertext)
				prevState[0] = a;
				prevState[1] = b;
				prevState[2] = c;
				prevState[3] = d;
			}

			next[0] = a;
			next[1] = b;
			next[2] = c;
			next[3] = d;
			next += 4;
		}

		//Contents

		while (next + 4 <= end) {

			I32x4 ivi0 = I32x4_swapEndianness32(counter);
			I32x4 ivi1 = I32x4_swapEndianness32(I32x4_add(counter, one));
			counter = I32x4_add(counter, two);
			I32x4 ivi2 = I32x4_swapEndianness32(counter);
			I32x4 ivi3 = I32x4_swapEndianness32(I32x4_add(counter, one));
			counter = I32x4_add(counter, two);

			I32x4x5 ab = AESEncryptionContext_blockHashAndGhash4(
				ivi0, ivi1, ivi2, ivi3,
				H, H2, H3, H4,
				prevState[0], prevState[1], prevState[2], prevState[3],
				ctx->tag,
				keyCtx->key,
				keyCtx->encryptionType
			);

			ctx->tag = ab.e;

			I32x4 a = I32x4_xor(ab.a, next[0]);
			I32x4 b = I32x4_xor(ab.b, next[1]);
			I32x4 c = I32x4_xor(ab.c, next[2]);
			I32x4 d = I32x4_xor(ab.d, next[3]);

			if (!isEncrypt) {                //Decryption, we use the input (ciphertext)
				prevState[0] = next[0];
				prevState[1] = next[1];
				prevState[2] = next[2];
				prevState[3] = next[3];
			}

			else {                            //Encryption, we use the output (ciphertext)
				prevState[0] = a;
				prevState[1] = b;
				prevState[2] = c;
				prevState[3] = d;
			}

			next[0] = a;
			next[1] = b;
			next[2] = c;
			next[3] = d;
			next += 4;
		}

		//Epilogue

		{
			I32x4 a = I32x4_xor(prevState[0], ctx->tag);
			I32x4 b = prevState[1];
			I32x4 c = prevState[2];
			I32x4 d = prevState[3];

			a = I32x4_swapEndianness(a);
			b = I32x4_swapEndianness(b);
			c = I32x4_swapEndianness(c);
			d = I32x4_swapEndianness(d);

			I32x4 clmul01a = I32x4_clmul64Const(a, H4, 0x01);
			I32x4 clmul10a = I32x4_clmul64Const(a, H4, 0x10);
			clmul01a = I32x4_xor(clmul01a, clmul10a);

			I32x4 clmul01b = I32x4_clmul64Const(b, H3, 0x01);
			I32x4 clmul10b = I32x4_clmul64Const(b, H3, 0x10);
			clmul01b = I32x4_xor(clmul01b, clmul10b);

			I32x4 clmul01c = I32x4_clmul64Const(c, H2, 0x01);
			I32x4 clmul10c = I32x4_clmul64Const(c, H2, 0x10);
			clmul01c = I32x4_xor(clmul01c, clmul10c);

			I32x4 clmul01d = I32x4_clmul64Const(d, H, 0x01);
			I32x4 clmul10d = I32x4_clmul64Const(d, H, 0x10);
			clmul01d = I32x4_xor(clmul01d, clmul10d);

			I32x4 clmul00a = I32x4_clmul64Const(a, H4, 0x00);
			I32x4 clmul00b = I32x4_clmul64Const(b, H3, 0x00);
			I32x4 clmul00c = I32x4_clmul64Const(c, H2, 0x00);
			I32x4 clmul00d = I32x4_clmul64Const(d, H, 0x00);

			I32x4 clmul11a = I32x4_clmul64Const(a, H4, 0x11);
			I32x4 clmul11b = I32x4_clmul64Const(b, H3, 0x11);
			I32x4 clmul11c = I32x4_clmul64Const(c, H2, 0x11);
			I32x4 clmul11d = I32x4_clmul64Const(d, H, 0x11);

			clmul11a = I32x4_xor(clmul11a, clmul11b);
			clmul00a = I32x4_xor(clmul00a, clmul00b);
			clmul01a = I32x4_xor(clmul01a, clmul01b);

			clmul11c = I32x4_xor(clmul11c, clmul11d);
			clmul00c = I32x4_xor(clmul00c, clmul00d);
			clmul01c = I32x4_xor(clmul01c, clmul01d);

			clmul11a = I32x4_xor(clmul11a, clmul11c);
			clmul00a = I32x4_xor(clmul00a, clmul00c);
			clmul01a = I32x4_xor(clmul01a, clmul01c);

			ctx->tag = AESEncryptionContext_ghashReduceClMul(clmul00a, clmul01a, clmul11a);
		}
	}

	if (next >= end)
		return;
	
	//Batch 2
	
	if(blockSizeMax > 1 && next + 2 <= end) {

		//Prologue

		I32x4 prevState[2];
		I32x4 H = keyCtx->H[0];
		I32x4 H2 = keyCtx->H[1];

		//Don't waste time on a ghash that's not gonna be used
		//I manually unrolled this and optimized the instruction order, because MSVC really can't compile well at alll.

		{

			I32x4 ivi0 = I32x4_swapEndianness32(counter);
			I32x4 ivi1 = I32x4_swapEndianness32(I32x4_add(counter, one));
			counter = I32x4_add(counter, two);

			I32x4x2 ab = AESEncryptionContext_blockHash2(ivi0, ivi1, keyCtx->key, keyCtx->encryptionType);

			I32x4 a = I32x4_xor(ab.a, next[0]);
			I32x4 b = I32x4_xor(ab.b, next[1]);

			if (!isEncrypt) {            //Decryption, we use the input (ciphertext)
				prevState[0] = next[0];
				prevState[1] = next[1];
			}

			else {                        //Encryption, we use the output (ciphertext)
				prevState[0] = a;
				prevState[1] = b;
			}

			next[0] = a;
			next[1] = b;
			next += 2;
		}

		//Contents

		while (next + 2 <= end) {

			I32x4 ivi0 = I32x4_swapEndianness32(counter);
			I32x4 ivi1 = I32x4_swapEndianness32(I32x4_add(counter, one));
			counter = I32x4_add(counter, two);

			I32x4x3 ab = AESEncryptionContext_blockHashAndGhash2(
				ivi0, ivi1,
				H, H2,
				prevState[0], prevState[1],
				ctx->tag,
				keyCtx->key,
				keyCtx->encryptionType
			);

			ctx->tag = ab.c;

			I32x4 a = I32x4_xor(ab.a, next[0]);
			I32x4 b = I32x4_xor(ab.b, next[1]);

			if (!isEncrypt) {                //Decryption, we use the input (ciphertext)
				prevState[0] = next[0];
				prevState[1] = next[1];
			}

			else {                            //Encryption, we use the output (ciphertext)
				prevState[0] = a;
				prevState[1] = b;
			}

			next[0] = a;
			next[1] = b;
			next += 2;
		}

		//Epilogue

		{
			I32x4 a = I32x4_xor(prevState[0], ctx->tag);
			I32x4 b = prevState[1];

			a = I32x4_swapEndianness(a);
			b = I32x4_swapEndianness(b);

			I32x4 clmul01a = I32x4_clmul64Const(a, H2, 0x01);
			I32x4 clmul10a = I32x4_clmul64Const(a, H2, 0x10);
			clmul01a = I32x4_xor(clmul01a, clmul10a);

			I32x4 clmul01b = I32x4_clmul64Const(b, H, 0x01);
			I32x4 clmul10b = I32x4_clmul64Const(b, H, 0x10);
			clmul01b = I32x4_xor(clmul01b, clmul10b);

			I32x4 clmul00b = I32x4_clmul64Const(b, H, 0x00);
			I32x4 clmul00a = I32x4_clmul64Const(a, H2, 0x00);
			I32x4 clmul11b = I32x4_clmul64Const(b, H, 0x11);
			I32x4 clmul11a = I32x4_clmul64Const(a, H2, 0x11);

			clmul11a = I32x4_xor(clmul11a, clmul11b);
			clmul00a = I32x4_xor(clmul00a, clmul00b);
			clmul01a = I32x4_xor(clmul01a, clmul01b);

			ctx->tag = AESEncryptionContext_ghashReduceClMul(clmul00a, clmul01a, clmul11a);
		}
	}

	if (next >= end)
		return;

	//Batch 1

	I32x4 H = keyCtx->H[0];
	I32x4 prevState = I32x4_zero();
	U8 prevBlock = 0;

	//Don't waste time on a ghash that's not gonna be used
	//I manually unrolled this and optimized the instruction order, because MSVC really can't compile well at alll.

	if (next + 1 <= end) {

		//Prologue

		I32x4 ivi = I32x4_swapEndianness32(counter);
		counter = I32x4_add(counter, one);
		I32x4 a = AESEncryptionContext_blockHash(ivi, keyCtx->key, keyCtx->encryptionType);
		a = I32x4_xor(a, next[0]);

		if (!isEncrypt)                //Decryption, we use the input (ciphertext)
			prevState = next[0];

		else prevState = a;        //Encryption, we use the output (ciphertext)

		next[0] = a;
		++next;
		prevBlock = 1;

		//Contents

		while (next + 1 <= end) {

			ivi = I32x4_swapEndianness32(counter);
			counter = I32x4_add(counter, one);

			I32x4x2 ab = AESEncryptionContext_blockHashAndGhash(
				ivi, H, prevState, ctx->tag, keyCtx->key, keyCtx->encryptionType
			);

			ctx->tag = ab.b;

			a = I32x4_xor(ab.a, next[0]);

			if (!isEncrypt)                    //Decryption, we use the input (ciphertext)
				prevState = next[0];

			else prevState = a;            //Encryption, we use the output (ciphertext)

			next[0] = a;
			++next;
			prevBlock = 1;
		}

		//(No need to handle ghash yet, still have the tail)
	}

	//Tail (needs slower copy)

	if (next != end) {

		U8 leftOver = (U8) (targetLen & 15);

		I32x4 a;
		I32x4 v;
		
		if (prevBlock) {

			I32x4 ivi = I32x4_swapEndianness32(counter);

			I32x4x2 ab = AESEncryptionContext_blockHashAndGhash(
				ivi, H, prevState, ctx->tag, keyCtx->key, keyCtx->encryptionType
			);

			ctx->tag = ab.b;
			a = ab.a;

			v = I32x4_zero();
			Buffer_memcpy(Buffer_createRef(&v, leftOver), Buffer_createRefConst(next, leftOver));

			a = I32x4_xor(a, v);

		} else {

			I32x4 ivi = I32x4_swapEndianness32(counter);
			a = AESEncryptionContext_blockHash(ivi, keyCtx->key, keyCtx->encryptionType);

			Buffer_memcpy(Buffer_createRef(&v, leftOver), Buffer_createRefConst(next, leftOver));
			a = I32x4_xor(a, v);
		}

		if (!isEncrypt)                    //Decryption, we use the input (ciphertext)
			prevState = v;

		else prevState = a;            //Encryption, we use the output (ciphertext)

		Buffer_memcpy(Buffer_createRef(next, leftOver), Buffer_createRefConst(&a, leftOver));
		prevBlock = 1;

		Buffer_unsetAllBits(Buffer_createRef(((U8*) &prevState + leftOver), 16 - leftOver), NULL);
	}

	if (prevBlock) {
		I32x4 b = I32x4_xor(prevState, ctx->tag);
		b = I32x4_swapEndianness(b);
		I32x4 clmul01 = I32x4_clmul64Const(b, H, 0x01);
		I32x4 clmul10 = I32x4_clmul64Const(b, H, 0x10);
		I32x4 clmul00 = I32x4_clmul64Const(b, H, 0x00);
		I32x4 clmul11 = I32x4_clmul64Const(b, H, 0x11);
		clmul01 = I32x4_xor(clmul01, clmul10);
		ctx->tag = AESEncryptionContext_ghashReduceClMul(clmul00, clmul01, clmul11);
	}
}

static inline void Buffer_prefetch(Buffer data) {
	(void) data;
	#if _SIMD == SIMD_SSE
		if (data.ptr) {
			if (Buffer_length(data) > 256)
				_mm_prefetch((const char*) data.ptr, _MM_HINT_T0);
		}
	#endif
}

static inline void Buffer_aesExpertEncUpdateFast(
	AESEncryptionContext *restrict ctx, Buffer data, U32 offsetInBlocks, U8 blockSizeMax, U8 use256Or512
) {
	Buffer_prefetch(data);
	AESEncryptionContext_handleBlocks(
		ctx, data.ptrNonConst, Buffer_length(data), true, offsetInBlocks, blockSizeMax, use256Or512
	);
}

static inline void Buffer_aesExpertDecUpdateFast(
	AESEncryptionContext *restrict ctx, Buffer data, U32 offsetInBlocks, U8 blockSizeMax, U8 use256Or512
) {
	Buffer_prefetch(data);
	AESEncryptionContext_handleBlocks(
		ctx, data.ptrNonConst, Buffer_length(data), false, offsetInBlocks, blockSizeMax, use256Or512
	);
}

Bool Buffer_aesExpertEncUpdate(
	AESEncryptionContext *restrict ctx, Buffer data, U32 offsetInBlocks, U8 blockSizeMax, U8 use256Or512
) {

	if (!AESEncryptionContext_accept(ctx, data, offsetInBlocks, true))
		return false;

	Buffer_aesExpertEncUpdateFast(
		ctx, data, offsetInBlocks, AESEncryptionContext_blockSize(ctx, blockSizeMax), use256Or512 & ctx->keyCtx->use256Or512
	);

	return true;
}

Bool Buffer_aesExpertDecUpdate(
	AESEncryptionContext *restrict ctx, Buffer data, U32 offsetInBlocks, U8 blockSizeMax, U8 use256Or512
) {

	if (!AESEncryptionContext_accept(ctx, data, offsetInBlocks, true))
		return false;

	Buffer_aesExpertDecUpdateFast(
		ctx, data, offsetInBlocks, AESEncryptionContext_blockSize(ctx, blockSizeMax), use256Or512 & ctx->keyCtx->use256Or512
	);

	return true;
}

static inline Bool AESEncryptionContext_encrypt(const BufferEncrypt *restrict encrypt, Error *restrict e_rr) {

	Bool s_uccess = true;
	AESKeyContext localKey;

	gotoIfError3(clean, AESEncryptionContext_checkKey(encrypt, e_rr));

	//Generate iv & context

	I32x4_setWRef(encrypt->nonConstEncrypt.iv, 0);

	if(!(encrypt->flags & EBufferEncryptionFlags_StopCreateIv)) {

		if(!Buffer_csprng(Buffer_createRef(encrypt->nonConstEncrypt.iv, 12)))
			retError(clean, Error_invalidState(0, "AESEncryptionContext_encrypt() couldn't generate iv"));
	}

	if(encrypt->flags & EBufferEncryptionFlags_GenerateKey) {

		const U8 len = encrypt->type == EBufferEncryptionType_AES128GCM ? 4 : 8;

		if(!Buffer_csprng(Buffer_createRef(encrypt->nonConstEncrypt.key, sizeof(U32) * len)))
			retError(clean, Error_invalidState(1, "AESEncryptionContext_encrypt() couldn't generate key"));
	}

	//Key and IV are generated above by OxC3 either way; only the GCM itself is handed off.
	//A false return means the host couldn't service it (no bridge, too big, subtle refused),
	// so the software path below runs unchanged.
	//The host takes raw keys only, so a key context stays on the software path.
	//See types/container/host_crypto.h.

	#if _PLATFORM_TYPE == PLATFORM_WEB && defined(_OXC3_HOST_CRYPTO)
		if(!encrypt->keyCtx && HostCrypto_aesGcm(encrypt, true))
			goto clean;
	#endif

	if (encrypt->target)
		Buffer_prefetch(*encrypt->target);

	AESEncryptionContext ctx;
	gotoIfError3(clean, AESEncryptionContext_create(encrypt, &localKey, &ctx, e_rr));

	const U8 blockSizeMax = ctx.keyCtx->blockSizeMax, use256Or512 = ctx.keyCtx->use256Or512;

	if(encrypt->target)
		switch (blockSizeMax) {
			case 1:        Buffer_aesExpertEncUpdateFast(&ctx, *encrypt->target, 0,   1, use256Or512);    break;
			case 2:        Buffer_aesExpertEncUpdateFast(&ctx, *encrypt->target, 0,   2, use256Or512);    break;
			case 4:        Buffer_aesExpertEncUpdateFast(&ctx, *encrypt->target, 0,   4, use256Or512);    break;
			case 8:        Buffer_aesExpertEncUpdateFast(&ctx, *encrypt->target, 0,   8, use256Or512);    break;
			case 16:       Buffer_aesExpertEncUpdateFast(&ctx, *encrypt->target, 0,  16, use256Or512);    break;
		}

	//Finish encryption by appending tag for authentication / verification that the data isn't messed with

	U64 aadLen = encrypt->additionalData ? Buffer_length(*encrypt->additionalData) : 0;
	U64 dataLen = encrypt->target ? Buffer_length(*encrypt->target) : 0;
	Buffer_aesExpertFinalize(&ctx, aadLen, dataLen, I32x4_zero());
	*encrypt->nonConstEncrypt.tag = ctx.tag;
	ctx.tag = I32x4_zero();

clean:

	//A key generated for an encryption that didn't happen protects nothing, so it doesn't outlive the failure

	if (!s_uccess && (encrypt->flags & EBufferEncryptionFlags_GenerateKey) && encrypt->nonConstEncrypt.key)
		Buffer_clearAllSecure(Buffer_createRef(
			encrypt->nonConstEncrypt.key, encrypt->type == EBufferEncryptionType_AES128GCM ? 16 : 32
		));

	if (!encrypt->keyCtx)
		Buffer_aesExpertFreeKey(&localKey);

	return s_uccess;
}

Bool Buffer_encryptAuto(
	Buffer *restrict target,
	const Buffer *restrict additionalData,
	Bool generateKey,
	U32 *restrict key,
	I32x4 *restrict tag,
	I32x4 *restrict iv,
	Error *restrict e_rr
) {
	BufferEncrypt encrypt = (BufferEncrypt) {
		.target = target,
		.additionalData = additionalData,
		.type = EBufferEncryptionType_AES256GCM,
		.flags = generateKey ? EBufferEncryptionFlags_GenerateKey : 0,
		.nonConstEncrypt = {
			.key = key,
			.tag = tag,
			.iv = iv
		}
	};

	return Buffer_encryptAdvanced(&encrypt, e_rr);
}

Bool Buffer_decryptAuto(
	Buffer *restrict target,
	const Buffer *restrict additionalData,
	const U32 *restrict key,
	I32x4 tag,
	I32x4 iv,
	Error *restrict e_rr
) {
	BufferEncrypt decrypt = (BufferEncrypt) {
		.target = target,
		.additionalData = additionalData,
		.type = EBufferEncryptionType_AES256GCM,
		.flags = EBufferEncryptionFlags_None,
		.constDecrypt = {
			.key = key,
			.tag = &tag,
			.iv = &iv
		}
	};

	return Buffer_decryptAdvanced(&decrypt, e_rr);
}

Bool Buffer_encryptAdvanced(const BufferEncrypt *restrict encrypt, Error *restrict e_rr) {

	Bool s_uccess = true;

	//Checked before anything is generated, since the web target can hand the GCM to the host instead.

	if(!Buffer_aesEnabled())
		retError(clean, Error_unsupportedOperation(
			0, "Buffer_encryptAdvanced() AES is disabled, its known answer test failed"
		));

	if(!encrypt)
		retError(clean, Error_nullPointer(0, "Buffer_encryptAdvanced()::encrypt must be non zero"));

	if(encrypt->flags & EBufferEncryptionFlags_Invalid)
		retError(clean, Error_invalidEnum(
			3, (U64) encrypt->flags, ((U64) 1 << EBufferEncryptionFlags_Count) - 1,
			"Buffer_encryptAdvanced()::flags are invalid"
		));

	gotoIfError3(clean, AESEncryptionContext_encrypt(encrypt, e_rr));

clean:
	return s_uccess;
}

static inline Bool AESEncryptionContext_decrypt(const BufferEncrypt *restrict decrypt, Error *restrict e_rr) {

	Bool s_uccess = true;
	AESKeyContext localKey;

	gotoIfError3(clean, AESEncryptionContext_checkKey(decrypt, e_rr));

	//Create context

	//As with encrypt.
	//A tag mismatch also comes back false, and the software path below then rejects it for the same reason,
	// so authentication failures stay authentication failures.

	#if _PLATFORM_TYPE == PLATFORM_WEB && defined(_OXC3_HOST_CRYPTO)
		if(!decrypt->keyCtx && HostCrypto_aesGcm(decrypt, false))
			goto clean;
	#endif

	if (decrypt->target)
		Buffer_prefetch(*decrypt->target);

	AESEncryptionContext ctx;
	gotoIfError3(clean, AESEncryptionContext_create(decrypt, &localKey, &ctx, e_rr));

	const U8 blockSizeMax = ctx.keyCtx->blockSizeMax, use256Or512 = ctx.keyCtx->use256Or512;

	if(decrypt->target)
		switch (blockSizeMax) {
			case 1:        Buffer_aesExpertDecUpdateFast(&ctx, *decrypt->target, 0,   1, use256Or512);    break;
			case 2:        Buffer_aesExpertDecUpdateFast(&ctx, *decrypt->target, 0,   2, use256Or512);    break;
			case 4:        Buffer_aesExpertDecUpdateFast(&ctx, *decrypt->target, 0,   4, use256Or512);    break;
			case 8:        Buffer_aesExpertDecUpdateFast(&ctx, *decrypt->target, 0,   8, use256Or512);    break;
			case 16:       Buffer_aesExpertDecUpdateFast(&ctx, *decrypt->target, 0,  16, use256Or512);    break;
		}

	U64 aadLen = decrypt->additionalData ? Buffer_length(*decrypt->additionalData) : 0;
	U64 dataLen = decrypt->target ? Buffer_length(*decrypt->target) : 0;

	//Check if the tag is the same, if not, then it has been tempered with
	//On a mismatch ctx.tag is the valid tag for the forged input, so it's wiped like the plaintext, by a store that can't be
	// optimized out as dead.

	if(!Buffer_aesExpertFinalize(&ctx, aadLen, dataLen, *decrypt->constDecrypt.tag)) {

		Buffer_clearAllSecure(Buffer_createRef(&ctx.tag, sizeof(ctx.tag)));

		if(decrypt->target)
			Buffer_clearAllSecure(*decrypt->target);

		retError(clean, Error_invalidState(0, "AESEncryptionContext_decrypt() GMAC tag is invalid"));
	}

	Buffer_clearAllSecure(Buffer_createRef(&ctx.tag, sizeof(ctx.tag)));

clean:
	if (!decrypt->keyCtx)
		Buffer_aesExpertFreeKey(&localKey);

	return s_uccess;
}

Bool Buffer_decryptAdvanced(const BufferEncrypt *restrict decrypt, Error *restrict e_rr) {

	Bool s_uccess = true;

	if(!Buffer_aesEnabled())
		retError(clean, Error_unsupportedOperation(
			0, "Buffer_decryptAdvanced() AES is disabled, its known answer test failed"
		));

	if (!decrypt)
		retError(clean, Error_nullPointer(0, "Buffer_decryptAdvanced()::decrypt must be non zero"));

	if (decrypt->flags)
		retError(clean, Error_invalidParameter(3, 0, "Buffer_decryptAdvanced()::flags are invalid"));

	gotoIfError3(clean, AESEncryptionContext_decrypt(decrypt, e_rr));

clean:
	return s_uccess;
}

//The short vectors: test cases 4 (AES128) and 16 (AES256) of the GCM specification (McGrew and Viega).
//AES128 takes the first half of the key, which AES256 repeats.
//Neither the additional data nor the data ends on a block, so both tail paths are checked.

static const U8 Buffer_aesSelfTestKey[32] = {
	0xFE, 0xFF, 0xE9, 0x92, 0x86, 0x65, 0x73, 0x1C, 0x6D, 0x6A, 0x8F, 0x94, 0x67, 0x30, 0x83, 0x08,
	0xFE, 0xFF, 0xE9, 0x92, 0x86, 0x65, 0x73, 0x1C, 0x6D, 0x6A, 0x8F, 0x94, 0x67, 0x30, 0x83, 0x08
};

static const U8 Buffer_aesSelfTestIv[12] = {
	0xCA, 0xFE, 0xBA, 0xBE, 0xFA, 0xCE, 0xDB, 0xAD, 0xDE, 0xCA, 0xF8, 0x88
};

static const U8 Buffer_aesSelfTestAad[20] = {
	0xFE, 0xED, 0xFA, 0xCE, 0xDE, 0xAD, 0xBE, 0xEF, 0xFE, 0xED, 0xFA, 0xCE, 0xDE, 0xAD, 0xBE, 0xEF,
	0xAB, 0xAD, 0xDA, 0xD2
};

static const U8 Buffer_aesSelfTestPlain[60] = {
	0xD9, 0x31, 0x32, 0x25, 0xF8, 0x84, 0x06, 0xE5, 0xA5, 0x59, 0x09, 0xC5, 0xAF, 0xF5, 0x26, 0x9A,
	0x86, 0xA7, 0xA9, 0x53, 0x15, 0x34, 0xF7, 0xDA, 0x2E, 0x4C, 0x30, 0x3D, 0x8A, 0x31, 0x8A, 0x72,
	0x1C, 0x3C, 0x0C, 0x95, 0x95, 0x68, 0x09, 0x53, 0x2F, 0xCF, 0x0E, 0x24, 0x49, 0xA6, 0xB5, 0x25,
	0xB1, 0x6A, 0xED, 0xF5, 0xAA, 0x0D, 0xE6, 0x57, 0xBA, 0x63, 0x7B, 0x39
};

static const U8 Buffer_aesSelfTestCipher[EBufferEncryptionType_Count][60] = {

	[EBufferEncryptionType_AES256GCM] = {
		0x52, 0x2D, 0xC1, 0xF0, 0x99, 0x56, 0x7D, 0x07, 0xF4, 0x7F, 0x37, 0xA3, 0x2A, 0x84, 0x42, 0x7D,
		0x64, 0x3A, 0x8C, 0xDC, 0xBF, 0xE5, 0xC0, 0xC9, 0x75, 0x98, 0xA2, 0xBD, 0x25, 0x55, 0xD1, 0xAA,
		0x8C, 0xB0, 0x8E, 0x48, 0x59, 0x0D, 0xBB, 0x3D, 0xA7, 0xB0, 0x8B, 0x10, 0x56, 0x82, 0x88, 0x38,
		0xC5, 0xF6, 0x1E, 0x63, 0x93, 0xBA, 0x7A, 0x0A, 0xBC, 0xC9, 0xF6, 0x62
	},

	[EBufferEncryptionType_AES128GCM] = {
		0x42, 0x83, 0x1E, 0xC2, 0x21, 0x77, 0x74, 0x24, 0x4B, 0x72, 0x21, 0xB7, 0x84, 0xD0, 0xD4, 0x9C,
		0xE3, 0xAA, 0x21, 0x2F, 0x2C, 0x02, 0xA4, 0xE0, 0x35, 0xC1, 0x7E, 0x23, 0x29, 0xAC, 0xA1, 0x2E,
		0x21, 0xD5, 0x14, 0xB2, 0x54, 0x66, 0x93, 0x1C, 0x7D, 0x8F, 0x6A, 0x5A, 0xAC, 0x84, 0xAA, 0x05,
		0x1B, 0xA3, 0x0B, 0x39, 0x6A, 0x0A, 0xAC, 0x97, 0x3D, 0x58, 0xE0, 0x91
	}
};

static const U8 Buffer_aesSelfTestTag[EBufferEncryptionType_Count][16] = {

	[EBufferEncryptionType_AES256GCM] = {
		0x76, 0xFC, 0x6E, 0xCE, 0x0F, 0x4E, 0x17, 0x68, 0xCD, 0xDF, 0x88, 0x53, 0xBB, 0x2D, 0x55, 0x1B
	},

	[EBufferEncryptionType_AES128GCM] = {
		0x5B, 0xC9, 0x4F, 0xBC, 0x32, 0x21, 0xA5, 0xDB, 0x94, 0xFA, 0xE9, 0x5A, 0xE7, 0x12, 0x1A, 0x47
	}
};

//The long message reaches the batched kernels, which the short vectors are too short for.
//Its data (47 blocks and a partial one) runs every batch size of a width,
// and its additional data (31 and a partial) every hash batch.
//The key is that of IEEE 802.1AE test 2.1.2, whose halves differ, so a key schedule reading the wrong half fails.
//AES128 takes its first half.
//The tags come from an independent AES-GCM implementation, over the bytes Buffer_aesSelfTestFill gives.

#define AES_SELF_TEST_AAD_LENGTH 500
#define AES_SELF_TEST_DATA_LENGTH 764

static const U8 Buffer_aesSelfTestLongKey[32] = {
	0xE3, 0xC0, 0x8A, 0x8F, 0x06, 0xC6, 0xE3, 0xAD, 0x95, 0xA7, 0x05, 0x57, 0xB2, 0x3F, 0x75, 0x48,
	0x3C, 0xE3, 0x30, 0x21, 0xA9, 0xC7, 0x2B, 0x70, 0x25, 0x66, 0x62, 0x04, 0xC6, 0x9C, 0x0B, 0x72
};

static const U8 Buffer_aesSelfTestLongIv[12] = {
	0x12, 0x15, 0x35, 0x24, 0xC0, 0x89, 0x5E, 0x81, 0xB2, 0xC2, 0x84, 0x65
};

static const U8 Buffer_aesSelfTestLongTag[EBufferEncryptionType_Count][16] = {

	[EBufferEncryptionType_AES256GCM] = {
		0xB4, 0xB0, 0xE9, 0x0C, 0x95, 0x34, 0x2B, 0xE2, 0xE8, 0x11, 0xCA, 0x2A, 0x9F, 0xCA, 0x01, 0x9A
	},

	[EBufferEncryptionType_AES128GCM] = {
		0xF5, 0x19, 0x59, 0x4D, 0x1D, 0x01, 0x6A, 0xE6, 0x5A, 0xC5, 0xB2, 0x2E, 0xBE, 0xFF, 0x51, 0x69
	}
};

//The top byte of each step of a linear congruential generator, so no block of the long message repeats another.

static void Buffer_aesSelfTestFill(U8 *ptr, U64 length, U32 *seed) {
	for (U64 i = 0; i < length; ++i) {
		*seed = *seed * 1664525 + 1013904223;
		ptr[i] = (U8) (*seed >> 24);
	}
}

//Encrypts and decrypts plain in place through one kernel width and batch size hint.
//The encryption has to give expectTag (and expectCipher when non NULL); recordCipher, when non NULL, receives the ciphertext.
//The decryption has to refuse a tag with any one word changed, then accept the genuine one.
//False when the width ran and got anything wrong; true when it matched or this CPU doesn't run the width.

static Bool Buffer_aesSelfTestRun(
	EBufferEncryptionType type,
	AESEncryptionKey key,
	I32x4 iv,
	U8 width,
	I8 blockSizeHint,
	Buffer aad,
	Buffer data,
	Buffer plain,
	const U8 *expectCipher,
	U8 *recordCipher,
	const U8 *expectTag
) {

	const U64 aadLen = Buffer_length(aad), dataLen = Buffer_length(data);
	Buffer_memcpy(data, plain);

	AESKeyContext keyCtx = (AESKeyContext) { 0 };
	AESEncryptionContext ctx = (AESEncryptionContext) { 0 };
	U8 blockSizeMax = 0, use256Or512 = 0;
	Bool passed = false;

	if(!Buffer_aesExpertCreateKeyInternal(
		type, key, blockSizeHint, 0, width, &blockSizeMax, &use256Or512, &keyCtx, NULL
	))
		goto clean;

	if(use256Or512 != width) {
		passed = true;
		goto clean;
	}

	if (
		!Buffer_aesExpertBegin(&keyCtx, iv, &ctx) ||
		!Buffer_aesExpertUpdateAAD(&ctx, aad, blockSizeMax, use256Or512) ||
		!Buffer_aesExpertEncUpdate(&ctx, data, 0, blockSizeMax, use256Or512)
	)
		goto clean;

	Buffer_aesExpertFinalize(&ctx, aadLen, dataLen, I32x4_zero());

	if (
		!Buffer_eq(Buffer_createRefConst(&ctx.tag, sizeof(ctx.tag)), Buffer_createRefConst(expectTag, 16)) ||
		(expectCipher && !Buffer_eq(data, Buffer_createRefConst(expectCipher, dataLen)))
	)
		goto clean;

	if(recordCipher)
		Buffer_memcpy(Buffer_createRef(recordCipher, dataLen), data);

	//Each forgery finalizes a copy of the message, so a compare that only looks at part of the tag fails here.

	I32x4 tag = I32x4_zero();
	Buffer_memcpy(Buffer_createRef(&tag, sizeof(tag)), Buffer_createRefConst(expectTag, 16));

	if (
		!Buffer_aesExpertBegin(&keyCtx, iv, &ctx) ||
		!Buffer_aesExpertUpdateAAD(&ctx, aad, blockSizeMax, use256Or512) ||
		!Buffer_aesExpertDecUpdate(&ctx, data, 0, blockSizeMax, use256Or512)
	)
		goto clean;

	for (U8 i = 0; i < 4; ++i) {

		AESEncryptionContext forged = ctx;
		const I32x4 flip = I32x4_create4(i == 0, i == 1, i == 2, i == 3);

		if(Buffer_aesExpertFinalize(&forged, aadLen, dataLen, I32x4_xor(tag, flip)))
			goto clean;
	}

	if(Buffer_aesExpertFinalize(&ctx, aadLen, dataLen, tag))
		passed = Buffer_eq(data, plain);

clean:
	Buffer_aesExpertFreeKey(&keyCtx);
	return passed;
}

Bool Buffer_aesSelfTest() {

	//The short vectors run at -16, the largest batch each width allows.

	static const U8 widths[] = { 0, 1, 3 };

	//The first run records the ciphertext every later one has to give.
	//Batch size 2 runs the batch 2 loop, which a larger batch leaves at most one pass of.

	static const U8 longWidths[] = { 0, 0, 0, 1, 3 };
	static const I8 longHints[] = { -1, -2, -16, -16, -16 };

	alignas(16) U8 shortAad[32] = { 0 };
	alignas(16) U8 aad[512] = { 0 };
	alignas(16) U8 plain[768] = { 0 };
	alignas(16) U8 data[768] = { 0 };
	alignas(16) U8 cipher[768] = { 0 };

	Buffer_memcpy(
		Buffer_createRef(shortAad, sizeof(Buffer_aesSelfTestAad)),
		Buffer_createRefConst(Buffer_aesSelfTestAad, sizeof(Buffer_aesSelfTestAad))
	);

	U32 seed = 1;
	Buffer_aesSelfTestFill(aad, AES_SELF_TEST_AAD_LENGTH, &seed);
	Buffer_aesSelfTestFill(plain, AES_SELF_TEST_DATA_LENGTH, &seed);

	AESEncryptionKey key = (AESEncryptionKey) { 0 }, longKey = (AESEncryptionKey) { 0 };
	I32x4 iv = I32x4_zero(), longIv = I32x4_zero();

	Buffer_memcpy(Buffer_createRef(&key, sizeof(key)), Buffer_createRefConst(Buffer_aesSelfTestKey, 32));
	Buffer_memcpy(Buffer_createRef(&iv, 12), Buffer_createRefConst(Buffer_aesSelfTestIv, 12));
	Buffer_memcpy(Buffer_createRef(&longKey, sizeof(longKey)), Buffer_createRefConst(Buffer_aesSelfTestLongKey, 32));
	Buffer_memcpy(Buffer_createRef(&longIv, 12), Buffer_createRefConst(Buffer_aesSelfTestLongIv, 12));

	for (U8 type = 0; type < EBufferEncryptionType_Count; ++type) {

		for (U8 i = 0; i < sizeof(widths) / sizeof(widths[0]); ++i)
			if(!Buffer_aesSelfTestRun(
				(EBufferEncryptionType) type, key, iv, widths[i], -16,
				Buffer_createRef(shortAad, sizeof(Buffer_aesSelfTestAad)),
				Buffer_createRef(data, sizeof(Buffer_aesSelfTestPlain)),
				Buffer_createRefConst(Buffer_aesSelfTestPlain, sizeof(Buffer_aesSelfTestPlain)),
				Buffer_aesSelfTestCipher[type], NULL, Buffer_aesSelfTestTag[type]
			))
				return false;

		for (U8 i = 0; i < sizeof(longWidths) / sizeof(longWidths[0]); ++i)
			if(!Buffer_aesSelfTestRun(
				(EBufferEncryptionType) type, longKey, longIv, longWidths[i], longHints[i],
				Buffer_createRef(aad, AES_SELF_TEST_AAD_LENGTH),
				Buffer_createRef(data, AES_SELF_TEST_DATA_LENGTH),
				Buffer_createRefConst(plain, AES_SELF_TEST_DATA_LENGTH),
				i ? cipher : NULL, i ? NULL : cipher, Buffer_aesSelfTestLongTag[type]
			))
				return false;
	}

	return true;
}
