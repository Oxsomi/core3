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

//types/base/test/test_types_base_c8x.cpp
//Pins C8x2, C8x4 and C8x8 byte packing, including high-bit signed C8 inputs.

#include "types/base/c8.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_c8x(Test *test) {

	Test_setModule(test, "C8x");

	static_assert(sizeof(C8x2('A', 'B')) == sizeof(U16));
	static_assert(sizeof(C8x4('A', 'B', 'C', 'D')) == sizeof(U32));
	static_assert(sizeof(C8x8('A', 'B', 'C', 'D', 'E', 'F', 'G', 'H')) == sizeof(U64));
	static_assert(C8x2('A', 'B') == (U16) 0x4241);
	static_assert(C8x4('A', 'B', 'C', 'D') == 0x44434241u);
	static_assert(C8x8('A', 'B', 'C', 'D', 'E', 'F', 'G', 'H') == 0x4847464544434241ULL);
	static_assert(C8x2(0x80, 0x01) == (U16) 0x0180);

	Test_assert(test, "C8x2 ascii", C8x2('A', 'B') == 0x4241);
	Test_assert(test, "C8x4 ascii", C8x4('A', 'B', 'C', 'D') == 0x44434241u);
	Test_assert(test, "C8x8 ascii", C8x8('A', 'B', 'C', 'D', 'E', 'F', 'G', 'H') == 0x4847464544434241ULL);

	const C8 highBytes[] = "\x80\x81\x82\x83\x84\x85\x86\x87\xFF";
	const C8 lo = highBytes[0];
	const C8 hi = highBytes[8];
	volatile U8 wrap = 0xFF;

	const U64 packed8 = C8x8(
		highBytes[0], highBytes[1], highBytes[2], highBytes[3],
		highBytes[4], highBytes[5], highBytes[6], highBytes[7]
	);

	Test_assert(test, "C8x2 low byte high bit", C8x2(lo, (C8) 0x01) == (U16) 0x0180);
	Test_assert(test, "C8x2 high byte high bit", C8x2((C8) 0x01, lo) == (U16) 0x8001);
	Test_assert(test, "C8x2 high byte high bit as U32", (U32) C8x2((C8) 0x01, lo) == 0x8001u);
	Test_assert(test, "C8x4 all bytes high bit", C8x4(highBytes[0], highBytes[1], highBytes[2], highBytes[3]) == 0x83828180u);
	Test_assert(test, "C8x8 all bytes high bit", packed8 == 0x8786858483828180ULL);
	Test_assert(test, "C8x2 expression arguments", C8x2(0x40 + 0x40, 0x01 | 0x02) == (U16) 0x0380);
	Test_assert(test, "C8x2 operator precedence", C8x2(wrap + 1, wrap & 0x02) == (U16) 0x0200);

	Bool allBytes = true;

	for(U16 v = 0; v <= 0xFF; ++v) {
		const C8 byte = (C8) v;
		allBytes = allBytes && C8x2(byte, (C8) 0x00) == (U16) v;
		allBytes = allBytes && C8x2((C8) 0x00, byte) == (U16) (v << 8);
		allBytes = allBytes && C8x4(byte, byte, byte, byte) == (U32) v * 0x01010101u;
		allBytes = allBytes && C8x8(byte, byte, byte, byte, byte, byte, byte, byte) == (U64) v * 0x0101010101010101ULL;
	}

	Test_assert(test, "every byte value packs at every width", allBytes);
	Test_assert(test, "C8x2 all ones", C8x2(hi, hi) == (U16) 0xFFFF);
	Test_assert(test, "C8x4 all ones", C8x4(hi, hi, hi, hi) == 0xFFFFFFFFu);
	Test_assert(test, "C8x8 all ones", C8x8(hi, hi, hi, hi, hi, hi, hi, hi) == 0xFFFFFFFFFFFFFFFFULL);
}
