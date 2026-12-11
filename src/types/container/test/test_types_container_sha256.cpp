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

//types/container/test/test_types_container_sha256.cpp

#include "types/container/buffer.hpp"

//test.h has an extern "C" guard, so it is included inside oxc::c
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/platform_types.h"

	//True when Buffer_sha256 and Buffer_sha256Fallback digest the same bytes to the same 32 bytes

	static Bool sha256NativeMatchesFallback(const U8 *data, U64 len) {

		U32 native[8];
		U32 fallback[8];

		Buffer_sha256(Buffer_createRefConst(data, len), native);
		Buffer_sha256Fallback(Buffer_createRefConst(data, len), fallback);

		return Buffer_eq(Buffer_createRefConst(native, 32), Buffer_createRefConst(fallback, 32));
	}
}}

using namespace oxc::c;

extern "C" void Test_sha256Impl(Test *t) {

	Test_setModule(t, "SHA256Impl");

	//One deterministic pattern feeds every row, which index into it

	U8 pattern[512];

	for(U64 i = 0; i < sizeof(pattern); ++i)
		pattern[i] = (U8) ((i * 7 + 3) % 256);

	//Padding boundary lengths around the block transitions

	static const U64 boundaryLens[] = { 54, 55, 56, 57, 63, 64, 65 };

	Bool boundariesOk = true;

	for(U64 v = 0; v < sizeof(boundaryLens) / sizeof(boundaryLens[0]); ++v)
		boundariesOk &= sha256NativeMatchesFallback(pattern, boundaryLens[v]);

	Test_assert(t, "SHA256: native equals fallback at padding boundaries", boundariesOk);

	//Unaligned offsets over every length up to 300

	static const U8 offsets[] = { 0, 1, 3, 7 };

	Bool offsetsOk = true;

	for(U64 len = 0; len <= 300; ++len)
		for(U64 o = 0; o < sizeof(offsets); ++o)
			offsetsOk &= sha256NativeMatchesFallback(pattern + offsets[o], len);

	Test_assert(t, "SHA256: native equals fallback, lengths 0-300, offsets 0/1/3/7", offsetsOk);

	//1 MiB through the test allocator; a failed create leaves the buffer null and the && short circuits

	Buffer big = Buffer_createNull();
	const Bool bigAllocOk = Buffer_createUninitializedBytes(MEGA, t->alloc, &big, NULL);

	for(U64 i = 0; i < Buffer_length(big); ++i)
		big.ptrNonConst[i] = (U8) ((i * 7 + 3) % 256);

	Test_assert(t, "SHA256: native equals fallback on 1 MiB", bigAllocOk && sha256NativeMatchesFallback(big.ptr, MEGA));

	//A null output must return without writing; a NULL dereference would fail the suite here

	Buffer_sha256(Buffer_createRefConst("abc", 3), NULL);

	Buffer_free(&big, t->alloc);
}
