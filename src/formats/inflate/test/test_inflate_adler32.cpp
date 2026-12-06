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
//Adler-32 values pinned to python's zlib.adler32; native and fallback must agree at every length.

#include "test_inflate_shared.h"
#include "types/container/buffer.h"
#include "types/base/buffer_base.h"
#include "types/base/allocator.h"

void Test_inflateAdler32(Test *t) {

	//Scratch with a distinct byte per index, so a dropped or transposed byte changes the hash.
	//Sized for the longest boundary length below plus guard room.
	static U8 buf[16720];

	for(U64 i = 0; i < sizeof(buf); ++i)
		buf[i] = (U8) (i * 31 + 7);

	//Known vectors: empty, three bytes, the 43-byte pangram, a 300-byte pattern run and one
	// past NMAX (5552 zero bytes, where the fallback's chunk reduction first kicks in).
	static U8 zeros[5552];    //zero by construction

	const Buffer bEmpty = Buffer_createRefConst(buf, 0);
	const Buffer bAbc = Buffer_createRefConst("abc", 3);
	const Buffer bFox = Buffer_createRefConst("The quick brown fox jumps over the lazy dog", 43);
	const Buffer bPat = Buffer_createRefConst(buf, 300);
	const Buffer bZeros = Buffer_createRefConst(zeros, 5552);

	const Bool vectorsOk =
		Buffer_adler32(bEmpty) == 0x00000001 && Buffer_adler32Fallback(bEmpty) == 0x00000001
		&& Buffer_adler32(bAbc) == 0x024D0127 && Buffer_adler32Fallback(bAbc) == 0x024D0127
		&& Buffer_adler32(bFox) == 0x5BDC0FDA && Buffer_adler32Fallback(bFox) == 0x5BDC0FDA
		&& Buffer_adler32(bPat) == 0xC3A99543 && Buffer_adler32Fallback(bPat) == 0xC3A99543
		&& Buffer_adler32(bZeros) == 0x15B00001 && Buffer_adler32Fallback(bZeros) == 0x15B00001;

	Test_assert(t, "adler32 known vectors", vectorsOk);

	//Backend agreement over the sweep: every length from empty to 300.
	Bool agree = true;

	for(U64 len = 0; len <= 300; ++len) {

		const Buffer b = Buffer_createRefConst(buf, len);

		if(Buffer_adler32(b) != Buffer_adler32Fallback(b))
			agree = false;
	}

	//And over the block boundaries: one below NMAX, NMAX itself, one past it, past two NMAX, and
//three chunks deep.
	static const U64 bounds[6] = { 5551, 5552, 5553, 11104, 11105, 16656 };

	for(U32 i = 0; i < 6; ++i) {

		const Buffer b = Buffer_createRefConst(buf, bounds[i]);

		if(Buffer_adler32(b) != Buffer_adler32Fallback(b))
			agree = false;
	}

	Test_assert(t, "adler32 native == fallback", agree);

	//A run of one repeated byte (0xFF) at the chunk-edge lengths, pinned to python's zlib.adler32.
	{
		static U8 ffs[11105];

		for(U64 i = 0; i < sizeof(ffs); ++i)
			ffs[i] = 0xFF;

		static const U64 lens[4] = { 5551, 5552, 5553, 11104 };
		static const U32 want[4] = { 0x56039A8D, 0xF18F9B8C, 0x8E299C8B, 0xFF6F3726 };

		Bool ok = true;

		for(U32 i = 0; i < 4; ++i) {

			const Buffer b = Buffer_createRefConst(ffs, lens[i]);

			ok = ok && Buffer_adler32(b) == want[i] && Buffer_adler32Fallback(b) == want[i];
		}

		Test_assert(t, "adler32 0xFF runs", ok);

		//Largest chunk sum with a0 at its maximum (65520), pinned to python's zlib.adler32.
		{
			static U8 overflow[11200];

			for(U64 i = 0; i < 256; ++i)
				overflow[i] = 0xFF;

			overflow[256] = 0xEF;

			for(U64 i = 257; i < 5600; ++i)
				overflow[i] = 0x00;

			for(U64 i = 5600; i < sizeof(overflow); ++i)
				overflow[i] = 0xFF;

			const Buffer b = Buffer_createRefConst(overflow, sizeof(overflow));
			const Bool pinned = Buffer_adler32(b) == 0x7895CB5A && Buffer_adler32Fallback(b) == 0x7895CB5A;

			Test_assert(t, "adler32 0xFF chunk at max a0", pinned);
		}
	}
}
