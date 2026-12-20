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

//formats/jpeg/test/test_jpeg_shared.h

#pragma once

#include "types/base/types.h"
#include "types/test/test.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "formats/jpeg/jpeg.h"

//One encoded fixture with the metadata Jpeg_readInfo must report. Generated;
//do not edit by hand.
typedef struct JpegFixture {

	const char *name;
	const U8 *data;
	U64 length;

	U32 width, height;
	U8 componentCount;
	U8 hSamp, vSamp;        //Of the first (luma) component
	I32 pixelsPerM;
	U16 restartInterval;    //MCUs, 0 when the stream has no DRI

} JpegFixture;

extern const JpegFixture jpegFixtures[];
extern const U32 jpegFixtureCount;

enum { JPEG_FIXTURE_SCALE_COUNT = 4 };

//What the reference decoder produced for each fixture at each scale: scaled dimensions and the
// CRC32C of the output pixels.
typedef struct JpegFixtureExpected {
	U32 width[JPEG_FIXTURE_SCALE_COUNT], height[JPEG_FIXTURE_SCALE_COUNT];
	U32 crc[JPEG_FIXTURE_SCALE_COUNT];
} JpegFixtureExpected;

extern const JpegFixtureExpected jpegFixtureExpected[];

void Test_JpegBitExact(Test *t);
void Test_JpegHandBuilt(Test *t);
void Test_JpegRejects(Test *t);
void Test_JpegMutationFuzz(Test *t);
