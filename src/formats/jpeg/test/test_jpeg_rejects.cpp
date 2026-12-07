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

#include <assert.h>    //macOS libc++: stdlib.h must be seen at global scope before C headers inside a namespace

namespace oxc { namespace c {
	#include "test_jpeg_shared.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/container/buffer.h"
	#include "types/container/log.h"
	#include "types/container/test/basic_alloc.h"
	#include "test_jpeg_handbuilt_data.h"
}}

using namespace oxc;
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

//SOF2 (progressive) with the same tables: must be rejected outright.
static const U8 rj_progressive[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC2, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x0A, 0x01, 0x01, 0x00, 0x02, 0x05, 0x00, 0x3F, 0x00,
	0x00,
	0xFF, 0xD9
};

//16-bit quant table (Pq=1).
static const U8 rj_dqt16[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x83, 0x01,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16, 0, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//Four components.
static const U8 rj_fourComps[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x01, 0x00, 0x01, 0x04, 0x01, 0x11, 0x00, 0x02, 0x11, 0x00, 0x03, 0x11, 0x00,
	0x04, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};
//Precision 12.
static const U8 rj_precision12[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//Sampling factor 5 on the luma component.
static const U8 rj_sampling5[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x51, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//Single component with h=2 (the spec requires 1x1 for a lone component).
static const U8 rj_singleCompH2[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x01, 0x00, 0x01, 0x01, 0x01, 0x21, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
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
//Scan data cut short: entropy ends mid-block with no EOI.
static const U8 rj_truncated[] = {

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
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00
};

//No EOI after complete scan data.
static const U8 rj_missingEoi[] = {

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
	0x03
};

//Zero-dimension frame.
static const U8 rj_zeroDims[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x11, 0x00,
	0xFF, 0xC4, 0x00, 0x21, 0x00,
	0, 0, 1, 2, 2, 3, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
	0xFF, 0xDA, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3F, 0x00,
	0x5F, 0x00,
	0xFF, 0xD9
};

//65535x65535 gray with a 1-byte scan: the declared MCU grid could never be coded in the bits the
// scan holds, so the decode must refuse before allocating the 4 GB pixel buffer.
static const U8 rj_hugeDims[] = {

	0xFF, 0xD8,
	0xFF, 0xDB, 0x00, 0x43, 0x00,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
	0xFF, 0xC0, 0x00, 0x0B, 0x08, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x01, 0x11, 0x00,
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

static Bool rj_nameIs(const C8 *a, const C8 *b) {

	while(*a && *b) {

		if(*a++ != *b++)
			return false;
	}

	return *a == *b;
}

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

//Single-byte variants of rj_validGray: each changes one byte (SOI, DQT id, SOF marker, SOF length,
// component count, sampling factors), so each violates exactly one rule.
static U8 rj_bufBadSoi[sizeof(rj_validGray)];
static U8 rj_bufDqtId4[sizeof(rj_validGray)];
static U8 rj_bufSof1[sizeof(rj_validGray)];
static U8 rj_bufSof3[sizeof(rj_validGray)];
static U8 rj_bufTwoComps[sizeof(rj_validGray)];
static U8 rj_bufSampling0[sizeof(rj_validGray)];
static U8 rj_bufMarkerLen0[sizeof(rj_validGray)];

//Two more single-byte variants: a DHT table id nibble of 4 and an SOS AC table selector of 4.
//Both are out of range and must be refused rather than aliased onto table 0.
static U8 rj_bufDhtIdNibble[sizeof(rj_validGray)];
static U8 rj_bufSosAcNibble[sizeof(rj_validGray)];

//The restart fixture with its first restart marker reordered: RST1 in place of RST0 breaks the
// group cycle even though every byte is a plausible marker (T.81 B.2.4.2).
static U8 rj_bufRstOutOfOrder[sizeof(hb_gray_rst)];

//Copy rj_validGray into dst and change one byte of it.
static void rj_patch(U8 *dst, U64 offset, U8 value) {

	for(U64 i = 0; i < sizeof(rj_validGray); ++i)
		dst[i] = rj_validGray[i];

	dst[offset] = value;
}

//Wraps an allocator and fails its Nth allocation, so decode failures are driven, not assumed.
struct rj_FailAlloc {
	const Allocator *inner;
	U64 failAt;    //1-based; 0 disarms
	U64 count;
};

static Bool rj_failAllocFn(void *self, U64 length, Buffer *output, Error *e_rr) {

	rj_FailAlloc *failing = (rj_FailAlloc*) self;
	Bool s_uccess = true;

	if(failing->failAt && ++failing->count == failing->failAt)
		retError(clean, Error_outOfMemory(0, "rj_failAllocFn() fails this allocation on purpose"));

	gotoIfError3(clean, failing->inner->alloc(failing->inner->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void rj_failFreeFn(void *self, Buffer buf) {

	const rj_FailAlloc *failing = (const rj_FailAlloc*) self;
	failing->inner->free(failing->inner->ptr, buf);
}

extern "C" void Test_JpegRejects(oxc::c::Test *t) {

	Test_setModule(t, "formats_jpeg_rejects");

	Error e_rr = Error_none();

	rj_patch(rj_bufBadSoi, 0, 0xFE);
	rj_patch(rj_bufDqtId4, 6, 0x04);
	rj_patch(rj_bufSof1, 72, 0xC1);
	rj_patch(rj_bufSof3, 72, 0xC3);
	rj_patch(rj_bufTwoComps, 80, 0x02);
	rj_patch(rj_bufSampling0, 82, 0x00);
	rj_patch(rj_bufMarkerLen0, 74, 0x00);
	rj_patch(rj_bufDhtIdNibble, 88, 0x04);
	rj_patch(rj_bufSosAcNibble, 151, 0x04);

	for(U64 i = 0; i < sizeof(hb_gray_rst); ++i)
		rj_bufRstOutOfOrder[i] = hb_gray_rst[i];

	Bool rstFound = false;

	for(U64 i = 0; i + 1 < sizeof(hb_gray_rst) && !rstFound; ++i) {

		if(rj_bufRstOutOfOrder[i] == 0xFF && rj_bufRstOutOfOrder[i + 1] == 0xD0) {

			rj_bufRstOutOfOrder[i + 1] = 0xD1;
			rstFound = true;
		}
	}

	Test_assert(t, "restart marker found in fixture", rstFound);

	struct RejectCase { const C8 *name; const U8 *data; U64 length; } cases[] = {

		{ "badSoi", rj_bufBadSoi, sizeof(rj_bufBadSoi) },
		{ "progressive", rj_progressive, sizeof(rj_progressive) },
		{ "sof1", rj_bufSof1, sizeof(rj_bufSof1) },
		{ "sof3", rj_bufSof3, sizeof(rj_bufSof3) },
		{ "dqt16", rj_dqt16, sizeof(rj_dqt16) },
		{ "dqtId4", rj_bufDqtId4, sizeof(rj_bufDqtId4) },
		{ "fourComps", rj_fourComps, sizeof(rj_fourComps) },
		{ "twoComps", rj_bufTwoComps, sizeof(rj_bufTwoComps) },
		{ "precision12", rj_precision12, sizeof(rj_precision12) },
		{ "sampling5", rj_sampling5, sizeof(rj_sampling5) },
		{ "sampling0", rj_bufSampling0, sizeof(rj_bufSampling0) },
		{ "singleCompH2", rj_singleCompH2, sizeof(rj_singleCompH2) },
		{ "dhtKraft", rj_dhtKraft, sizeof(rj_dhtKraft) },
		{ "dhtTooMany", rj_dhtTooMany, sizeof(rj_dhtTooMany) },
		{ "huffNoSymbol", rj_huffNoSymbol, sizeof(rj_huffNoSymbol) },
		{ "missingQuant", rj_missingQuant, sizeof(rj_missingQuant) },
		{ "missingHuff", rj_missingHuff, sizeof(rj_missingHuff) },
		{ "truncated", rj_truncated, sizeof(rj_truncated) },
		{ "missingEoi", rj_missingEoi, sizeof(rj_missingEoi) },
		{ "zeroDims", rj_zeroDims, sizeof(rj_zeroDims) },
		{ "hugeDims", rj_hugeDims, sizeof(rj_hugeDims) },
		{ "runPast63", rj_runPast63, sizeof(rj_runPast63) },
		{ "rstOutOfOrder", rj_bufRstOutOfOrder, sizeof(rj_bufRstOutOfOrder) },
		{ "markerLen0", rj_bufMarkerLen0, sizeof(rj_bufMarkerLen0) },
		{ "sofDupIds", rj_sofDupIds, sizeof(rj_sofDupIds) },
		{ "sosRepeat", rj_sosRepeat, sizeof(rj_sosRepeat) },
		{ "longCodeCut", rj_longCodeCut, sizeof(rj_longCodeCut) },
		{ "shortCodeCut", rj_shortCodeCut, sizeof(rj_shortCodeCut) },
		{ "gapRefusal", rj_gapRefusal, sizeof(rj_gapRefusal) },
		{ "dhtIdNibble", rj_bufDhtIdNibble, sizeof(rj_bufDhtIdNibble) },
		{ "sosAcNibble", rj_bufSosAcNibble, sizeof(rj_bufSosAcNibble) },
	};

	const U64 caseCount = sizeof(cases) / sizeof(cases[0]);

	for(U64 c = 0; c < caseCount; ++c) {

		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();
		e_rr = Error_none();

		const Bool ok = Jpeg_decode(cases[c].data, cases[c].length, t->alloc, 1, &info, &pixels, &e_rr);

		Test_assert(t, cases[c].name, !ok);
		Test_assert(t, "no pixels on reject", pixels.ptr == nullptr);

		if(rj_nameIs(cases[c].name, "hugeDims"))
			Test_assert(t, "hugeDims refused before allocation",
				e_rr.genericError == EGenericError_InvalidState && e_rr.errorSubId == 1
			);

		if(rj_nameIs(cases[c].name, "sofDupIds"))
			Test_assert(t, "sofDupIds refused at the frame header",
				e_rr.genericError == EGenericError_InvalidParameter && e_rr.errorSubId == 9
			);

		if(rj_nameIs(cases[c].name, "sosRepeat"))
			Test_assert(t, "sosRepeat refused at the scan header",
				e_rr.genericError == EGenericError_InvalidParameter && e_rr.errorSubId == 5
			);

		if(rj_nameIs(cases[c].name, "dhtIdNibble"))
			Test_assert(t, "dhtIdNibble refused as malformed DHT",
				e_rr.genericError == EGenericError_InvalidParameter && e_rr.errorSubId == 6
			);

		if(rj_nameIs(cases[c].name, "sosAcNibble"))
			Test_assert(t, "sosAcNibble refused at the scan header",
				e_rr.genericError == EGenericError_InvalidParameter && e_rr.errorSubId == 3
			);

		if(pixels.ptr)
			t->alloc->free(t->alloc->ptr, pixels);
	}

	//Positive control: the base stream still decodes to the one expected gray sample.
	{
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		const Bool ok = Jpeg_decode(rj_validGray, sizeof(rj_validGray), t->alloc, 1, &info, &pixels, &e_rr);

		Test_assert(t, "valid base decodes", ok);

		if(ok) {

			Test_assert(t, "valid base size", Buffer_length(pixels) == 1);
			Test_assert(t, "valid base value", pixels.ptr[0] == 128);
			t->alloc->free(t->alloc->ptr, pixels);
		}
	}

	//The adversarial table of the pool guard: 384 of the 512 slots in use, and the scan decodes.
	{
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		e_rr = Error_none();

		const Bool ok = Jpeg_decode(rj_poolWorst, sizeof(rj_poolWorst), t->alloc, 1, &info, &pixels, &e_rr);

		Test_assert(t, "pool worst decodes", ok);

		if(ok) {

			Test_assert(t, "pool worst size", Buffer_length(pixels) == 1);
			Test_assert(t, "pool worst value", pixels.ptr[0] == 128);
			t->alloc->free(t->alloc->ptr, pixels);
		}
	}

	//Scale must be one of 1, 2, 4, 8.
	for(U32 s = 0; s < 3; ++s) {

		const U32 bad = (s == 0) ? 3 : ((s == 1) ? 0 : 16);
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		const Bool ok = Jpeg_decode(rj_validGray, sizeof(rj_validGray), t->alloc, bad, &info, &pixels, &e_rr);

		Test_assert(t, "bad scale rejected", !ok);
		Test_assert(t, "no pixels on bad scale", pixels.ptr == nullptr);
	}

	//Null arguments.
	{
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		Test_assert(t, "null data rejected", !Jpeg_decode(nullptr, 4, t->alloc, 1, &info, &pixels, &e_rr));
		Test_assert(t, "null alloc rejected",
			!Jpeg_decode(rj_validGray, sizeof(rj_validGray), nullptr, 1, &info, &pixels, &e_rr)
		);

		Test_assert(t, "null info rejected",
			!Jpeg_decode(rj_validGray, sizeof(rj_validGray), t->alloc, 1, nullptr, &pixels, &e_rr)
		);

		Test_assert(t, "null pixels rejected",
			!Jpeg_decode(rj_validGray, sizeof(rj_validGray), t->alloc, 1, &info, nullptr, &e_rr)
		);

		Test_assert(t, "null readInfo rejected", !Jpeg_readInfo(nullptr, 4, &info, &e_rr));

		Test_assert(t, "null readInfo infoOut rejected",
			!Jpeg_readInfo(rj_validGray, sizeof(rj_validGray), nullptr, &e_rr)
		);
	}

	//A non-empty output buffer is refused; nothing is written into it.
	{
		const U8 junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createRefConst(junk, sizeof(junk));

		Test_assert(t, "dirty output rejected",
			!Jpeg_decode(rj_validGray, sizeof(rj_validGray), t->alloc, 1, &info, &pixels, &e_rr)
		);

		Test_assert(t, "dirty output untouched", pixels.ptr == junk && Buffer_length(pixels) == 8);
	}

	//infoOut is only written on success: a rejected scan leaves every field untouched.
	{
		JpegInfo info = { 7, 8, 3, 4, 5, 6, 9, 10, -1 };
		const JpegInfo before = info;
		Buffer pixels = Buffer_createNull();

		e_rr = Error_none();

		Test_assert(t, "infoOut untouched on reject",
			!Jpeg_decode(rj_missingEoi, sizeof(rj_missingEoi), t->alloc, 1, &info, &pixels, &e_rr)
		);

		Test_assert(t, "infoOut fields untouched",
			info.width == before.width && info.height == before.height
			&& info.fullWidth == before.fullWidth && info.fullHeight == before.fullHeight
			&& info.componentCount == before.componentCount && info.scale == before.scale
			&& info.textureFormatId == before.textureFormatId && info.xPixPerM == before.xPixPerM
			&& info.yPixPerM == before.yPixPerM
		);

		Test_assert(t, "infoOut reject no pixels", pixels.ptr == nullptr);
	}

	//Length edges: the walk guard rejects before it reads; inputs are never touched.
	{
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		e_rr = Error_none();

		Test_assert(t, "zero length rejected",
			!Jpeg_decode(rj_validGray, 0, t->alloc, 1, &info, &pixels, &e_rr)
		);

		Test_assert(t, "one byte length rejected",
			!Jpeg_decode(rj_validGray, 1, t->alloc, 1, &info, &pixels, &e_rr)
		);

		Test_assert(t, "short length no pixels", pixels.ptr == nullptr);
	}

	//The error out-parameter is optional: a success row may pass NULL.
	{
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		e_rr = Error_none();

		const Bool okNullErr = Jpeg_decode(
			rj_validGray, sizeof(rj_validGray), t->alloc, 1, &info, &pixels, nullptr
		);

		Test_assert(t, "null e_rr decode succeeds", okNullErr);

		if(okNullErr) t->alloc->free(t->alloc->ptr, pixels);
	}

	{
		JpegInfo info = { 0 };

		e_rr = Error_none();

		const Bool okNullErr = Jpeg_readInfo(rj_validGray, sizeof(rj_validGray), &info, nullptr);

		Test_assert(t, "null e_rr readInfo succeeds", okNullErr);
	}

	//Allocation failure is driven by a failing allocator, not by assumption.
	{
		rj_FailAlloc failing = { t->alloc, 1, 0 };
		Allocator failAlloc = { &failing, rj_failAllocFn, rj_failFreeFn };
		JpegInfo info = { 0 };
		Buffer pixels = Buffer_createNull();

		e_rr = Error_none();

		const Bool ok = Jpeg_decode(
			rj_validGray, sizeof(rj_validGray), &failAlloc, 1, &info, &pixels, &e_rr
		);

		Test_assert(t, "failing allocator rejected", !ok);
		Test_assert(t, "failing allocator out of memory", e_rr.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "failing allocator no pixels", pixels.ptr == nullptr);
	}
}
//Deterministic mutation fuzz over the scan data of the valid fixtures: single random byte XORs.
//Decode may succeed or fail; what must never happen is a crash or a leak.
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
			return pos + 4 + ((U64) data[pos + 2] << 8 | data[pos + 3]);

		if(marker == 0xD9 || marker == 0x00 || marker == 0xFF || (marker >= 0xD0 && marker <= 0xD7)) {

			++pos;
			continue;
		}

		pos += 2 + ((U64) data[pos + 2] << 8 | data[pos + 3]);
	}

	return U64_MAX;
}

extern "C" void Test_JpegMutationFuzz(oxc::c::Test *t) {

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

			Buffer copy;

			if(!t->alloc->alloc(t->alloc->ptr, fx->length, &copy, NULL))
				continue;

			Buffer_memcpy(Buffer_createRef(copy.ptrNonConst, fx->length),
				Buffer_createRefConst(fx->data, fx->length)
			);

			const U64 span = fx->length - 2 - scanStart;
			const U64 hit = scanStart + fuzz_nextState(&state) % span;

			copy.ptrNonConst[hit] ^= (U8) (fuzz_nextState(&state) | 1);

			JpegInfo info = { 0 };
			Buffer pixels = Buffer_createNull();
			Error local = Error_none();

			if(Jpeg_decode(copy.ptr, fx->length, t->alloc, 1, &info, &pixels, &local))
				++okCount;

			if(pixels.ptr)
				t->alloc->free(t->alloc->ptr, pixels);

			t->alloc->free(t->alloc->ptr, copy);
			++attempts;
		}
	}

	//Every attempt must have run to completion; some decodes succeed (benign coefficient
	// mutations), most fail. The value of the pass is what the sanitizer build refuses to see.
	Test_assert(t, "mutation fuzz attempts", attempts >= (U64) jpegFixtureCount * perMode / 2);
	Test_assert(t, "mutation fuzz outcome mix", okCount > 0 && okCount < attempts);
}
