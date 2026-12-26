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

//formats/jpeg/test/test_jpeg_rejects.cpp
//Malformed and unsupported streams must be refused with an error, not decoded or crash.

#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "test_jpeg_shared.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "test_jpeg_handbuilt_data.h"
}}

using namespace oxc::c;

//A minimal valid gray 1x1 baseline stream (flat block: DC difference 0, then EOB); base for the
// single-byte variants, the truncation cases and the positive control.
static const U8 rj_validGray[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xC4, 0x00, 0x18, 0x10,
	0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00, 0x03, 0xD2, 0xF0, 0xF3,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x03,
	0xFF, 0xD9
};

//SOS references a quant table that was never defined.
static const U8 rj_missingQuant[] = {

	0xFF, 0xD8,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//SOS references a Huffman table that was never defined.
static const U8 rj_missingHuff[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};
//Over-subscribed DC table: five codes of length 2 need sum(bits[l] << (16 - l)) = 81920 > 2^16,
// so the canonical assignment would overlap code ranges. The parse refuses the table instead.
static const U8 rj_dhtKraft[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x18, 0x00,
	0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4,
	0xFF, 0xC4, 0x00, 0x18, 0x10,
	0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00, 0x03, 0xD2, 0xF0, 0xF3,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//DC table claiming 257 symbols: T.81 F.1 allows at most 256 per table, and the counts alone give
// it away before a single symbol is read.
static const U8 rj_dhtTooMany[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x01, 0x14, 0x00,
	0, 255, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0,
	0xFF, 0xC4, 0x00, 0x18, 0x10,
	0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00, 0x03, 0xD2, 0xF0, 0xF3,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//DC table with no symbols at all: it parses (Kraft holds trivially) but no code can ever decode,
// so the first block of the scan must fail rather than spin or read past the buffer.
static const U8 rj_huffNoSymbol[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x13, 0x00,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0xFF, 0xC4, 0x00, 0x18, 0x10,
	0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00, 0x03, 0xD2, 0xF0, 0xF3,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//8x8 gray whose AC table holds a single code, 0xF1 (run 15, size 1); the fourth symbol asks for
// 15 more coefficients, past the end of the 64-coefficient block.
static const U8 rj_runPast63[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x08, 0x00, 0x08, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xC4, 0x00, 0x14, 0x10,
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0xF1,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x00, 0x00,
	0xFF, 0xD9
};

//SOF0 whose component list holds the same id twice (1, 1, 2): T.81 B.2.2.1 requires unique
// component identifiers, so the frame header must be refused before anything decodes.
static const U8 rj_sofDupIds[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x01, 0x00, 0x01, 0x03, 0x01, 0x11, 0x00, 0x01, 0x11, 0x00, 0x02, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xC4, 0x00, 0x14, 0x10,
	0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00,
	0xFF, 0xDA, 0x00, 0x0C, 0x03, 0x01, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x3F, 0x00,
	0x00, 0x00,
	0xFF, 0xD9
};

//SOS that lists component id 1 twice: every identifier in a scan must be unique (T.81 B.2.3),
// so the scan header must be refused instead of decoding one component twice.
static const U8 rj_sosRepeat[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x01, 0x00, 0x01, 0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x00, 0x03, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xC4, 0x00, 0x14, 0x10,
	0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00,
	0xFF, 0xDA, 0x00, 0x0C, 0x03, 0x01, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x3F, 0x00,
	0x00, 0x00,
	0xFF, 0xD9
};

//A 12-bit code cut off by the end of the scan data (then EOI): the decode must refuse.
static const U8 rj_longCodeCut[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x14, 0x00,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
	0,
	0xFF, 0xC4, 0x00, 0x14, 0x10,
	1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0x00,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x00,
	0xFF, 0xD9
};

//A 4-bit code (within the fast table) cut off by the end of the scan data: the decode must refuse.
static const U8 rj_shortCodeCut[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x14, 0x00,
	0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0,
	0xFF, 0xC4, 0x00, 0x14, 0x10,
	0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x00,
	0xFF, 0xD9
};

//AC table with a 10-bit and a 16-bit code that share 9-bit prefix 0; the scan bits land in the
// unused part of that prefix's sub-table, which has no entry, and the decode must refuse.
static const U8 rj_gapRefusal[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x14, 0x00,
	0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0,
	0xFF, 0xC4, 0x00, 0x15, 0x10,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1,
	0x0F, 0x00,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x00, 0x08, 0x20, 0x00,
	0xFF, 0xD9
};

//AC table at the 256-symbol cap: 384 of 512 pool slots used, the guard holds and the scan decodes.
static const U8 rj_poolWorst[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xC4, 0x01, 0x13, 0x10,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 255,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x00, 0x00, 0x40,
	0xFF, 0xD9
};

extern "C" Bool Test_jpegFailAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr);

extern "C" void Test_JpegRejects(Test *t) {

	Test_setModule(t, "formats_jpeg_rejects");

	const U64 n = sizeof(rj_validGray);
	const struct RejectCase {
		const C8 *name;
		const U8 *data;
		U64 length;
		EGenericError kind;
		U32 subId;
		U32 offset = U32_MAX;
		U8 value = 0;
		U32 count = 1;
	} cases[] = {
		{ "empty", rj_validGray, 0, EGenericError_InvalidParameter, 1 },
		{ "short", rj_validGray, 1, EGenericError_InvalidParameter, 1 },
		{ "badSoi", rj_validGray, n, EGenericError_InvalidParameter, 1, 0, 0xFE },
		{ "earlyEoi", rj_validGray, n, EGenericError_InvalidParameter, 12, 3, 0xD9 },
		{ "sof1", rj_validGray, n, EGenericError_InvalidParameter, 8, 72, 0xC1 },
		{ "progressive", rj_validGray, n, EGenericError_InvalidParameter, 8, 72, 0xC2 },
		{ "sof3", rj_validGray, n, EGenericError_InvalidParameter, 8, 72, 0xC3 },
		{ "dqt16", rj_validGray, n, EGenericError_InvalidParameter, 5, 6, 0x10 },
		{ "dqtId4", rj_validGray, n, EGenericError_InvalidParameter, 5, 6, 4 },
		{ "zeroQuant", rj_validGray, n, EGenericError_InvalidParameter, 5, 7 },
		{ "fourComps", rj_validGray, n, EGenericError_InvalidParameter, 4, 80, 4 },
		{ "twoComps", rj_validGray, n, EGenericError_InvalidParameter, 4, 80, 2 },
		{ "precision12", rj_validGray, n, EGenericError_InvalidParameter, 3, 75, 12 },
		{ "sampling5", rj_validGray, n, EGenericError_InvalidParameter, 6, 82, 0x51 },
		{ "sampling0", rj_validGray, n, EGenericError_InvalidParameter, 6, 82 },
		{ "singleCompH2", rj_validGray, n, EGenericError_InvalidParameter, 8, 82, 0x21 },
		{ "zeroDims", rj_validGray, n, EGenericError_InvalidParameter, 2, 77 },
		{ "markerLen0", rj_validGray, n, EGenericError_InvalidParameter, 4, 74 },
		{ "dhtIdNibble", rj_validGray, n, EGenericError_InvalidParameter, 6, 88, 4 },
		{ "sosAcNibble", rj_validGray, n, EGenericError_InvalidParameter, 3, 151, 4 },
		{ "reservedAc", rj_validGray, n, EGenericError_InvalidState, 4, 140, 0x10 },
		{ "hugeDims", rj_validGray, n, EGenericError_InvalidState, 1, 76, 0xFF, 4 },
		{ "missingEoi", rj_validGray, n - 2, EGenericError_InvalidState, 6 },
		{ "extraEntropy", rj_validGray, n, EGenericError_InvalidState, 6, 156, 0 },
		{ "rstOutOfOrder", hb_gray_rst, sizeof(hb_gray_rst), EGenericError_InvalidState, 5, 165, 0xD1 },
		{ "dhtKraft", rj_dhtKraft, sizeof(rj_dhtKraft), EGenericError_InvalidParameter, 6 },
		{ "dhtTooMany", rj_dhtTooMany, sizeof(rj_dhtTooMany), EGenericError_InvalidParameter, 6 },
		{ "huffNoSymbol", rj_huffNoSymbol, sizeof(rj_huffNoSymbol), EGenericError_InvalidState, 4 },
		{ "runPast63", rj_runPast63, sizeof(rj_runPast63), EGenericError_InvalidState, 4 },
		{ "longCodeCut", rj_longCodeCut, sizeof(rj_longCodeCut), EGenericError_InvalidState, 4 },
		{ "shortCodeCut", rj_shortCodeCut, sizeof(rj_shortCodeCut), EGenericError_InvalidState, 4 },
		{ "gapRefusal", rj_gapRefusal, sizeof(rj_gapRefusal), EGenericError_InvalidState, 4 },
		{ "missingQuant", rj_missingQuant, sizeof(rj_missingQuant), EGenericError_InvalidState, 2 },
		{ "missingHuff", rj_missingHuff, sizeof(rj_missingHuff), EGenericError_InvalidState, 3 },
		{ "sofDupIds", rj_sofDupIds, sizeof(rj_sofDupIds), EGenericError_InvalidParameter, 9 },
		{ "sosRepeat", rj_sosRepeat, sizeof(rj_sosRepeat), EGenericError_InvalidParameter, 5 },
	};

	for(const RejectCase &row : cases) {

		oxc::Buffer input(*t->alloc), pixels(*t->alloc);

		if(row.length) {

			if(!Test_assert(t, "allocate fixture", input.createUninitializedBytes(row.length)))
				return;

			Buffer_memcpy(input.handle(), Buffer_createRefConst(row.data, row.length));

			if(row.offset != U32_MAX)
				for(U32 i = 0; i < row.count; ++i)
					input.handle().ptrNonConst[row.offset + i] = row.value;
		}

		const U8 *data = row.length ? input.handle().ptr : row.data;
		JpegInfo info = { 7, 8, 3, 4, 5, 6, 9, 10, -1 };
		const JpegInfo before = info;
		Error e_rr = Error_none();
		const Bool ok = Jpeg_decode(data, row.length, t->alloc, 1, &info, &pixels.handle(), &e_rr);

		Test_assert(
			t, row.name, !ok && e_rr.genericError == row.kind && !e_rr.paramId &&
			e_rr.errorSubId == row.subId && !pixels.handle().ptr &&
			info.width == before.width && info.height == before.height &&
			info.fullWidth == before.fullWidth && info.fullHeight == before.fullHeight &&
			info.componentCount == before.componentCount && info.scale == before.scale &&
			info.textureFormatId == before.textureFormatId && info.xPixPerM == before.xPixPerM &&
			info.yPixPerM == before.yPixPerM
		);
	}

	U8 filled[n + 1] = {};
	Buffer_memcpy(Buffer_createRef(filled, n), Buffer_createRefConst(rj_validGray, n));
	filled[n - 1] = 0xFF;
	filled[n] = 0xD9;

	const struct Control {
		const C8 *name;
		const U8 *data;
		U64 length;
	} controls[] = {
		{ "valid base", rj_validGray, n },
		{ "marker fill", filled, sizeof(filled) },
		{ "pool worst", rj_poolWorst, sizeof(rj_poolWorst) }
	};

	for(const Control &row : controls) {

		oxc::Buffer pixels(*t->alloc);
		JpegInfo info = {};

		Test_assert(
			t, row.name, Jpeg_decode(row.data, row.length, t->alloc, 1, &info, &pixels.handle(), nullptr) &&
			Buffer_length(pixels.handle()) == 1 && pixels.handle().ptr[0] == 128
		);
	}

	JpegInfo info = {};
	Test_assert(t, "optional readInfo error", Jpeg_readInfo(rj_validGray, n, &info, nullptr));

	Error e_rr = Error_none();
	Test_assert(
		t, "readInfo data", !Jpeg_readInfo(nullptr, n, &info, &e_rr) &&
		e_rr.genericError == EGenericError_NullPointer && !e_rr.paramId && !e_rr.errorSubId
	);

	e_rr = Error_none();
	Test_assert(
		t, "readInfo info", !Jpeg_readInfo(rj_validGray, n, nullptr, &e_rr) &&
		e_rr.genericError == EGenericError_NullPointer && e_rr.paramId == 2 && !e_rr.errorSubId
	);

	Allocator failAlloc = *t->alloc;
	failAlloc.alloc = Test_jpegFailAlloc;
	Allocator noAlloc = *t->alloc, noFree = *t->alloc;
	noAlloc.alloc = nullptr;
	noFree.free = nullptr;

	oxc::Buffer pixels(*t->alloc);
	Buffer *out = &pixels.handle();

	const struct ArgumentCase {
		const C8 *name;
		const U8 *data;
		const Allocator *alloc;
		U32 scale;
		JpegInfo *info;
		Buffer *output;
		EGenericError kind;
		U32 param;
		U32 subId;
	} args[] = {
		{ "data", nullptr, t->alloc, 1, &info, out, EGenericError_NullPointer, 0, 0 },
		{ "alloc", rj_validGray, nullptr, 1, &info, out, EGenericError_NullPointer, 2, 0 },
		{ "alloc callback", rj_validGray, &noAlloc, 1, &info, out, EGenericError_NullPointer, 2, 0 },
		{ "free callback", rj_validGray, &noFree, 1, &info, out, EGenericError_NullPointer, 2, 0 },
		{ "info", rj_validGray, t->alloc, 1, nullptr, out, EGenericError_NullPointer, 4, 0 },
		{ "pixels", rj_validGray, t->alloc, 1, &info, nullptr, EGenericError_NullPointer, 5, 0 },
		{ "scale zero", rj_validGray, t->alloc, 0, &info, out, EGenericError_InvalidParameter, 3, 2 },
		{ "scale three", rj_validGray, t->alloc, 3, &info, out, EGenericError_InvalidParameter, 3, 2 },
		{ "scale sixteen", rj_validGray, t->alloc, 16, &info, out, EGenericError_InvalidParameter, 3, 2 },
		{ "allocation failure", rj_validGray, &failAlloc, 1, &info, out, EGenericError_OutOfMemory, 0, 0 }
	};

	for(const ArgumentCase &row : args) {

		e_rr = Error_none();
		const Bool ok = Jpeg_decode(row.data, n, row.alloc, row.scale, row.info, row.output, &e_rr);

		Test_assert(
			t, row.name, !ok && !out->ptr && e_rr.genericError == row.kind &&
			e_rr.paramId == row.param && e_rr.errorSubId == row.subId
		);
	}

	Buffer dirty = Buffer_createRefConst(rj_validGray, n);
	e_rr = Error_none();

	Test_assert(
		t, "dirty output", !Jpeg_decode(rj_validGray, n, t->alloc, 1, &info, &dirty, &e_rr) &&
		e_rr.genericError == EGenericError_InvalidParameter && e_rr.paramId == 5 && e_rr.errorSubId == 1 &&
		dirty.ptr == rj_validGray && Buffer_length(dirty) == n
	);
}

static U64 fuzz_nextState(U64 *state) {
	*state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
	return *state >> 33;
}

//Offset just past the SOS header of a baseline stream, or U64_MAX when there is no scan.
static U64 fuzz_scanStart(const U8 *data, U64 length) {

	U64 pos = 2;

	while(pos + 4 <= length) {

		if(data[pos] != 0xFF) {
			++pos;
			continue;
		}

		const U8 marker = data[pos + 1];

		if(marker == 0xDA)
			return pos + 2 + ((U64) data[pos + 2] << 8 | data[pos + 3]);

		if(marker == 0xD9 || marker == 0x00 || marker == 0xFF || (marker >= 0xD0 && marker <= 0xD7)) {
			++pos;
			continue;
		}

		pos += 2 + ((U64) data[pos + 2] << 8 | data[pos + 3]);
	}

	return U64_MAX;
}

extern "C" void Test_JpegMutationFuzz(Test *t) {

	Test_setModule(t, "formats_jpeg_fuzz");

	const U64 perMode = 48;
	U64 attempts = 0, okCount = 0;

	for(U32 f = 0; f < jpegFixtureCount; ++f) {

		const JpegFixture *fx = &jpegFixtures[f];
		const U64 scanStart = fuzz_scanStart(fx->data, fx->length);

		if(scanStart == U64_MAX || scanStart + 2 >= fx->length)
			continue;

		U64 state = 0xDEADBEEF12345678ULL ^ ((U64) f * 0x9E3779B97F4A7C15ULL);

		for(U64 m = 0; m < perMode; ++m) {

			oxc::Buffer copy(*t->alloc);

			if(!Test_assert(t, "allocate scan", copy.createUninitializedBytes(fx->length)))
				return;

			Buffer_memcpy(copy.handle(), Buffer_createRefConst(fx->data, fx->length));

			const U64 span = fx->length - 2 - scanStart;
			const U64 hit = scanStart + fuzz_nextState(&state) % span;

			copy.handle().ptrNonConst[hit] ^= (U8) (fuzz_nextState(&state) | 1);

			JpegInfo info = { 0 };
			oxc::Buffer pixels(*t->alloc);
			Error local = Error_none();

			if(Jpeg_decode(copy.handle().ptr, fx->length, t->alloc, 1, &info, &pixels.handle(), &local))
				++okCount;

			++attempts;
		}
	}

	Test_assert(t, "mutation fuzz attempts", attempts == (U64) jpegFixtureCount * perMode);
	Test_assert(t, "mutation fuzz outcome mix", okCount > 0 && okCount < attempts);
}
