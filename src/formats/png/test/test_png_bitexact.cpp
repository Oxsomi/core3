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

//formats/png/test/test_png_bitexact.cpp

//Pixel-exact oracle: every fixture's decoded bytes must match the expect list python computed while
// building it, and the header-only pass must agree with the full decode on every field it reports.

#include "test_png_shared.h"
#include "formats/png/png.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/container/texture_format.h"

static const U32 s_fmtIds[PngTestFmt_Count] = {
	ETextureFormatId_R8, ETextureFormatId_RG8, ETextureFormatId_RGBA8,
	ETextureFormatId_R16, ETextureFormatId_RG16, ETextureFormatId_RGBA16
};

static const U32 s_fmtBytes[PngTestFmt_Count] = { 1, 2, 4, 2, 4, 8 };

void Test_PngBitExact(Test *t) {

	Bool allOk = true;

	for(U32 i = 0; i < pngFixtureCount; ++i) {

		const PngFixture *fx = &pngFixtures[i];
		Buffer pixels = Buffer_createNull();
		PngInfo info;

		const Bool decoded = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixels, &t->err);
		const U64 outLen = (U64) fx->width * fx->height * s_fmtBytes[fx->outFmt];

		//One verdict per fixture: decode, reported fields and the exact pixel bytes.
		const Bool fieldsOk = decoded
			&& info.width == fx->width && info.height == fx->height
			&& info.textureFormatId == (U8) s_fmtIds[fx->outFmt]
			&& Buffer_length(pixels) == outLen
			&& outLen == fx->expectLen
			&& Buffer_eq(pixels, Buffer_createRefConst(fx->expect, outLen));

		if(!fieldsOk) {
			Test_print(t, fx->name);
			allOk = false;
		}

		if(pixels.ptr)
			t->alloc->free(t->alloc->ptr, pixels);
	}

	Test_assert(t, "bit-exact fixtures", allOk);
}

//The meta fixtures: readInfo must report dimensions, format, gAMA and pHYs, and the full decode
// result must match the fixture's decodeOk flag.
void Test_PngReadInfo(Test *t) {

	Bool allOk = true;

	for(U32 i = 0; i < pngInfoFixtureCount; ++i) {

		const PngInfoFixture *fx = &pngInfoFixtures[i];
		PngInfo info;

		//Refusals report locally: the harness fails an assert whenever its own Error is set.
		Error local = Error_none();

		const Bool readOk = Png_readInfo(fx->data, fx->dataLen, &info, &local);

		const Bool fieldsOk = readOk
			&& info.width == fx->width && info.height == fx->height
			&& info.textureFormatId == (U8) s_fmtIds[fx->outFmt]
			&& info.xPixPerM == fx->xPixPerM && info.yPixPerM == fx->yPixPerM
			&& info.gamma >= fx->gamma - 0.001f && info.gamma <= fx->gamma + 0.001f;

		Buffer pixels = Buffer_createNull();
		const Bool decoded = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixels, &local);

		if(pixels.ptr)
			t->alloc->free(t->alloc->ptr, pixels);

		if(!fieldsOk || decoded != fx->decodeOk) {
			Test_print(t, fx->name);
			allOk = false;
		}
	}

	Test_assert(t, "readinfo meta fixtures", allOk);

	//The header-only pass must agree with the full decode on every field it reports.
	allOk = true;

	for(U32 i = 0; i < pngFixtureCount; ++i) {

		const PngFixture *fx = &pngFixtures[i];
		PngInfo info;
		Error local = Error_none();

		const Bool readOk = Png_readInfo(fx->data, fx->dataLen, &info, &local);

		const Bool fieldsOk = readOk
			&& info.width == fx->width && info.height == fx->height
			&& info.textureFormatId == (U8) s_fmtIds[fx->outFmt];

		if(!fieldsOk) {
			Test_print(t, fx->name);
			allOk = false;
		}
	}

	Test_assert(t, "readinfo fixture headers", allOk);
}

//Decoding twice must be deterministic (no state leaks between calls).
void Test_PngRepeatability(Test *t) {

	Bool allOk = true;

	for(U32 i = 0; i < pngFixtureCount; ++i) {

		const PngFixture *fx = &pngFixtures[i];
		Buffer pixelsA = Buffer_createNull();
		Buffer pixelsB = Buffer_createNull();
		PngInfo info;

		const Bool okA = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixelsA, &t->err);
		const Bool okB = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixelsB, &t->err);

		if(!okA || !okB || Buffer_length(pixelsA) != Buffer_length(pixelsB) || !Buffer_eq(pixelsA, pixelsB)) {
			Test_print(t, fx->name);
			allOk = false;
		}

		if(pixelsA.ptr)
			t->alloc->free(t->alloc->ptr, pixelsA);

		if(pixelsB.ptr)
			t->alloc->free(t->alloc->ptr, pixelsB);
	}

	Test_assert(t, "repeatability", allOk);
}
