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

#include "test_png_shared.h"

#include "types/base/c8.hpp"

namespace oxc { namespace c {
	#include "formats/png/png.h"
	#include "types/container/texture_format.h"
}}

static const U32 s_fmtIds[PngTestFmt_Count] = {
	ETextureFormatId_R8, ETextureFormatId_RG8, ETextureFormatId_RGBA8,
	ETextureFormatId_R16, ETextureFormatId_RG16, ETextureFormatId_RGBA16
};

static const U32 s_fmtBytes[PngTestFmt_Count] = { 1, 2, 4, 2, 4, 8 };

void Test_PngBitExact(Test *t) {

	for(U32 i = 0; i < pngFixtureCount; ++i) {

		const PngFixture *fx = &pngFixtures[i];
		oxc::Buffer pixels(*t->alloc);
		PngInfo info{};

		const Bool decoded = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixels.handle(), &t->err);
		const U64 outLen = (U64) fx->width * fx->height * s_fmtBytes[fx->outFmt];

		const Bool fieldsOk = decoded &&
			info.width == fx->width && info.height == fx->height &&
			info.textureFormatId == (U8) s_fmtIds[fx->outFmt] &&
			Buffer_length(pixels.handle()) == outLen &&
			outLen == fx->expectLen &&
			Buffer_eq(pixels.handle(), Buffer_createRefConst(fx->expect, outLen));

		Test_assert(t, fx->name, fieldsOk);
	}
}

//The meta fixtures: readInfo must report dimensions, format, gAMA and pHYs, and the full decode
// result must match the fixture's decodeOk flag.
void Test_PngReadInfo(Test *t) {

	for(U32 i = 0; i < pngInfoFixtureCount; ++i) {

		const PngInfoFixture *fx = &pngInfoFixtures[i];
		PngInfo info{};

		//Refusals report locally: the harness fails an assert whenever its own Error is set.
		Error local = Error_none();

		const Bool readOk = Png_readInfo(fx->data, fx->dataLen, &info, &local);

		const Bool fieldsOk = readOk &&
			info.width == fx->width && info.height == fx->height &&
			info.textureFormatId == (U8) s_fmtIds[fx->outFmt] &&
			info.xPixPerM == fx->xPixPerM && info.yPixPerM == fx->yPixPerM &&
			info.gamma >= fx->gamma - 0.001f && info.gamma <= fx->gamma + 0.001f;

		oxc::Buffer pixels(*t->alloc);
		const Bool decoded = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixels.handle(), &local);

		Test_assert(t, fx->name, fieldsOk && decoded == fx->decodeOk);
	}

	for(U32 i = 0; i < pngFixtureCount; ++i) {

		const PngFixture *fx = &pngFixtures[i];
		PngInfo info{};
		PngInfo decoded{};
		oxc::Buffer pixels(*t->alloc);
		Error local = Error_none();

		Test_assert(t, fx->name,
			Png_readInfo(fx->data, fx->dataLen, &info, &local) &&
			Png_decode(fx->data, fx->dataLen, t->alloc, &decoded, &pixels.handle(), &local) &&
			Buffer_eq(Buffer_createRefConst(&info, sizeof(info)), Buffer_createRefConst(&decoded, sizeof(decoded)))
		);
	}
}

//Decoding twice must be deterministic (no state leaks between calls).
void Test_PngRepeatability(Test *t) {

	for(U32 i = 0; i < pngFixtureCount; ++i) {

		const PngFixture *fx = &pngFixtures[i];
		oxc::Buffer pixelsA(*t->alloc);
		oxc::Buffer pixelsB(*t->alloc);
		PngInfo info{};

		const Bool okA = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixelsA.handle(), &t->err);
		const Bool okB = Png_decode(fx->data, fx->dataLen, t->alloc, &info, &pixelsB.handle(), &t->err);

		Test_assert(t, fx->name, okA && okB && Buffer_eq(pixelsA.handle(), pixelsB.handle()));
	}
}
