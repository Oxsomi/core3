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

//formats/inflate/test/test_inflate_adler32.cpp
//Adler-32 values pinned to python's zlib.adler32; every implementation this CPU and build support must agree.

#include "test_inflate_shared.h"
#include "types/container/buffer.h"
#include "types/base/buffer_base.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/base/platform_types.h"
#include "types/math/rand.h"

//The longest length below (two blocks of 5552 bytes and one more) and 16 bytes of room for the misaligned starts.
#define INFLATE_ADLER32_SCRATCH (2 * 5552 + 1 + 16)

static Bool adler32Is(const Buffer buf, EHashImplFlags only, U32 want) {
	U32 hash = 0;
	return Buffer_adler32Impl(buf, only, &hash, NULL) && hash == want;
}

//The portable implementation is the reference the others are checked against.

static Bool adler32Agrees(const Buffer buf, EHashImplFlags only) {
	U32 want = 0;
	return Buffer_adler32Impl(buf, EHashImplFlags_SWSlow, &want, NULL) && adler32Is(buf, only, want);
}

void Test_inflateAdler32(Test *t) {

	//A distinct byte per index, so a dropped or transposed byte changes the hash; 0xFF bytes give the largest sums.

	static U8 pattern[INFLATE_ADLER32_SCRATCH];
	static U8 ffs[INFLATE_ADLER32_SCRATCH];
	static U8 zeros[5552];        //Zero by construction
	static U8 maxA0[11200];

	for(U64 i = 0; i < INFLATE_ADLER32_SCRATCH; ++i) {
		pattern[i] = (U8) (i * 31 + 7);
		ffs[i] = 0xFF;
	}

	//256 bytes 0xFF and one 0xEF take a0 to 65520, zeros up to 5600 make the largest a1, then 0xFF to the end.

	for(U64 i = 0; i < sizeof(maxA0); ++i)
		maxA0[i] = (U8) ((i < 256 || i >= 5600) ? 0xFF : (i == 256 ? 0xEF : 0x00));

	//Pinned: empty, three bytes, the pangram, 300 pattern bytes, 5552 zeros, the largest block sum with a0 at its
	// maximum and 0xFF runs around the 5552 byte blocks.

	const Buffer pinned[11] = {
		Buffer_createRefConst(pattern, 0),
		Buffer_createRefConst("abc", 3),
		Buffer_createRefConst("The quick brown fox jumps over the lazy dog", 43),
		Buffer_createRefConst(pattern, 300),
		Buffer_createRefConst(zeros, sizeof(zeros)),
		Buffer_createRefConst(maxA0, sizeof(maxA0)),
		Buffer_createRefConst(ffs, 5551),
		Buffer_createRefConst(ffs, 5552),
		Buffer_createRefConst(ffs, 5553),
		Buffer_createRefConst(ffs, 2 * 5552),
		Buffer_createRefConst(ffs, 2 * 5552 + 1)
	};

	static const U32 pinnedWant[11] = {
		0x00000001, 0x024D0127, 0x5BDC0FDA, 0xC3A99543, 0x15B00001, 0x7895CB5A,
		0x56039A8D, 0xF18F9B8C, 0x8E299C8B, 0xFF6F3726, 0x37A33825
	};

	//1 MiB and 13 pseudo random bytes, so the last block ends between vector steps.

	const U64 bigLen = (1 << 20) + 13;
	Buffer big = Buffer_createNull();

	if(!Test_assert(t, "adler32 alloc", Buffer_createUninitializedBytes(bigLen + 16, t->alloc, &big, &t->err)))
		return;

	U32 seed = Random_seed(5552, 65521);

	for(U64 i = 0; i < bigLen + 16; ++i)
		big.ptrNonConst[i] = (U8) Random_nextInt(&seed, 256);

	//SWSlow everywhere and SWFast on SIMD builds; Adler-32 has no hash instruction or I32x8 implementation.

	const EHashImplFlags supported = Buffer_adler32Supported();
	const Bool hasFast = !!(supported & EHashImplFlags_SWFast);

	Test_assert(t, "adler32 supports SWSlow", !!(supported & EHashImplFlags_SWSlow));
	Test_assert(t, "adler32 supports SWFast on SIMD builds", hasFast == (_SIMD != SIMD_NONE));
	Test_assert(t, "adler32 supports nothing else", !(supported & ~(EHashImplFlags_SWFast | EHashImplFlags_SWSlow)));

	//One assert per implementation: the pinned values, then SWSlow's hash from every start 0 to 15 at every length up
	// to 300 and around the 5552 byte blocks, over the pattern, the 0xFF run and the random bytes.

	static const C8 *const implRows[EHashImpl_Count] = {
		"adler32 HW matches", "adler32 SWFastest matches", "adler32 SWFast matches", "adler32 SWSlow matches"
	};

	static const U64 bounds[4] = { 5551, 5552, 5553, 2 * 5552 + 1 };

	for(U8 i = 0; i < EHashImpl_Count; ++i) {

		const EHashImplFlags only = (EHashImplFlags) (1 << i);

		if(!(supported & only))
			continue;

		Bool match = true;

		for(U8 j = 0; j < 11; ++j)
			match &= adler32Is(pinned[j], only, pinnedWant[j]);

		for(U8 start = 0; start < 16; ++start) {

			for(U64 len = 0; len <= 300; ++len)
				match &= adler32Agrees(Buffer_createRefConst(pattern + start, len), only);

			for(U8 j = 0; j < 4; ++j) {
				match &= adler32Agrees(Buffer_createRefConst(pattern + start, bounds[j]), only);
				match &= adler32Agrees(Buffer_createRefConst(ffs + start, bounds[j]), only);
			}

			match &= adler32Agrees(Buffer_createRefConst(big.ptr + start, bigLen), only);
		}

		Test_assert(t, implRows[i], match);
	}

	//Buffer_adler32 runs the fastest one.

	Bool defaultMatch = true;

	for(U8 j = 0; j < 11; ++j)
		defaultMatch &= Buffer_adler32(pinned[j]) == pinnedWant[j];

	Test_assert(t, "adler32 default matches", defaultMatch);

	//A mixed set runs its supported member; refusals leave the output untouched: an empty set, only unsupported bits,
	// an unknown bit, a null output.

	const Buffer abc = pinned[1];
	const EHashImplFlags hwOrSlow = (EHashImplFlags) (EHashImplFlags_HW | EHashImplFlags_SWSlow);
	const EHashImplFlags missing = (EHashImplFlags) (EHashImplFlags_HW | EHashImplFlags_SWFastest);

	Test_assert(t, "adler32 mixed allowed set runs", adler32Is(abc, hwOrSlow, 0x024D0127));

	U32 untouched = 0xA5A5A5A5;
	Error err = Error_none();

	Bool refused = !Buffer_adler32Impl(abc, EHashImplFlags_None, &untouched, &err);
	refused &= err.genericError == EGenericError_UnsupportedOperation;
	Test_assert(t, "adler32 empty allowed set is refused", refused && untouched == 0xA5A5A5A5);

	err = Error_none();
	refused = !Buffer_adler32Impl(abc, missing, &untouched, &err);
	refused &= err.genericError == EGenericError_UnsupportedOperation;
	Test_assert(t, "adler32 unsupported allowed set is refused", refused && untouched == 0xA5A5A5A5);

	err = Error_none();
	refused = !Buffer_adler32Impl(abc, (EHashImplFlags) (1 << EHashImpl_Count), &untouched, &err);
	refused &= err.genericError == EGenericError_InvalidEnum && err.paramId == 1;
	Test_assert(t, "adler32 unknown allowed bit is refused", refused && untouched == 0xA5A5A5A5);

	err = Error_none();
	refused = !Buffer_adler32Impl(abc, EHashImplFlags_All, NULL, &err);
	refused &= err.genericError == EGenericError_NullPointer && err.paramId == 2;
	Test_assert(t, "adler32 null output is refused", refused);

	Buffer_free(&big, t->alloc);
}
