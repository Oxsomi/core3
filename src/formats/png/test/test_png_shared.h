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

//formats/png/test/test_png_shared.h

#pragma once
#include "types/base/types.h"
#include "types/base/error.h"
#include "types/test/test.h"

//The suite entries (test_png_bitexact.cpp, test_png_rejects.cpp, called from test_png_main.cpp).
void Test_PngBitExact(Test *t);
void Test_PngReadInfo(Test *t);
void Test_PngRepeatability(Test *t);
void Test_PngRejectsCorrupt(Test *t);
void Test_PngRejectsNull(Test *t);
void Test_PngMutationFuzz(Test *t);

//Output layout a fixture expects, as an index into the ETextureFormatId mapping in the test TUs.
//Kept independent of that enum's numeric values so the generated fixture table stays stable.
typedef enum PngTestFmt {

	PngTestFmt_R8,
	PngTestFmt_RG8,
	PngTestFmt_RGBA8,
	PngTestFmt_R16,
	PngTestFmt_RG16,
	PngTestFmt_RGBA16,

	PngTestFmt_Count

} PngTestFmt;

//One embedded PNG fixture (see gen_fixtures.py): the file bytes, the expected output format and
// dimensions, and the exact pixel bytes computed independently in python.
typedef struct PngFixture {
	const C8 *name;
	const U8 *data;
	U64 dataLen;
	PngTestFmt outFmt;
	U32 width, height;
	const U8 *expect;
	U64 expectLen;
} PngFixture;

extern const PngFixture pngFixtures[];
extern const U32 pngFixtureCount;

//Crafted files that must be rejected. Each row carries the Png_decode refusal, and whether Png_readInfo
// refuses it and with which sub-ID.
typedef struct PngBadFixture {
	const C8 *name;
	const U8 *data;
	U64 dataLen;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
	Bool infoRejects;
	U32 infoSubId;
} PngBadFixture;

extern const PngBadFixture pngBadFixtures[];
extern const U32 pngBadFixtureCount;

//A file used only by Test_PngReadInfo: the dimensions/format it must report before IDAT, the
// gAMA/pHYs values it carries, and whether a full decode is also expected to succeed.
typedef struct PngInfoFixture {
	const C8 *name;
	const U8 *data;
	U64 dataLen;
	PngTestFmt outFmt;
	U32 width, height;
	F32 gamma;
	I32 xPixPerM, yPixPerM;
	Bool decodeOk;
} PngInfoFixture;

extern const PngInfoFixture pngInfoFixtures[];
extern const U32 pngInfoFixtureCount;
