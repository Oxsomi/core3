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

//types/container/simd/buffer_simd_sha.inc.h

//SHA256
//Ported + cleaned up from https://github.com/noloader/SHA-Intrinsics/blob/master/sha256-x86.c

#include "types/container/log.h"
#include "types/base/endianness.h"

//Padding and block iteration live here once; each architecture supplies the compression:
// SIMD_SHA256_COMPRESS(state, blocks, blockCount) folds blockCount 64-byte blocks into the 8-word state in place.

#ifndef SIMD_SHA256_COMPRESS
	#error Define SIMD_SHA256_COMPRESS for this architecture; e.g. #define SIMD_SHA256_COMPRESS Buffer_sha256CompressHW
#endif

#ifndef SIMD_SHA256_SUFFIX
	#error Define SIMD_SHA256_SUFFIX for this architecture; e.g. #define SIMD_SHA256_SUFFIX(x) x##SSE
#endif

#ifndef SIMD_SHA256_LINKING
	#define SIMD_SHA256_LINKING static inline
#endif

//Writes the 64-bit big endian message bit length at the end of a padding block

SIMD_SHA256_LINKING void SIMD_SHA256_SUFFIX(Buffer_sha256WriteBitLength)(U8 *lenPtr, U64 messageBits) {
	const U64 swapped = U64_swapEndianness(messageBits);
	Buffer_memcpy(Buffer_createRef(lenPtr, sizeof(U64)), Buffer_createRefConst(&swapped, sizeof(swapped)));
}

SIMD_SHA256_LINKING void SIMD_SHA256_SUFFIX(Buffer_sha256)(const Buffer buf, U32 *output)  {

	U32 state[8];

	Buffer_memcpy(Buffer_createRef(state, sizeof(state)), Buffer_createRefConst(SHA256_STATE, sizeof(SHA256_STATE)));

	//Whole blocks go straight from the user buffer; only the padding goes through the stack block

	const U64 len = Buffer_length(buf);
	const U64 fullBlocks = len >> 6;

	if(fullBlocks)
		SIMD_SHA256_COMPRESS(state, buf.ptr, fullBlocks);

	U8 block[128];

	const U64 rem = len & 63;

	if(rem)
		Buffer_memcpy(Buffer_createRef(block, rem), Buffer_createRefConst(buf.ptr + (fullBlocks << 6), rem));

	block[rem] = 0x80;

	U64 blockCount = 1;

	//A tail of 56 bytes or more leaves no room for the length, so a second block carries it

	if(rem <= 55) {
		Buffer_unsetAllBits(Buffer_createRef(block + rem + 1, 55 - rem), NULL);
		SIMD_SHA256_SUFFIX(Buffer_sha256WriteBitLength)(block + 64 - sizeof(U64), len << 3);
	}

	else {

		Buffer_unsetAllBits(Buffer_createRef(block + rem + 1, 63 - rem), NULL);
		blockCount = 2;

		Buffer_unsetAllBits(Buffer_createRef(block + 64, 64 - sizeof(U64)), NULL);
		SIMD_SHA256_SUFFIX(Buffer_sha256WriteBitLength)(block + 128 - sizeof(U64), len << 3);
	}

	SIMD_SHA256_COMPRESS(state, block, blockCount);

	//Store output

	Buffer_memcpy(Buffer_createRef(output, sizeof(state)), Buffer_createRefConst(state, sizeof(state)));

	Buffer_clearAllSecure(Buffer_createRef(block, sizeof(block)));
}
