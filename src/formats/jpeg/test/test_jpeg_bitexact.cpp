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

//formats/jpeg/test/test_jpeg_bitexact.cpp
//Every generated fixture decoded at 1/1, 1/2, 1/4 and 1/8 against the stored dimensions and CRC32C.

#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "test_jpeg_shared.h"
	#include "types/container/texture_format.h"
}}

using namespace oxc::c;

extern "C" void Test_JpegBitExact(Test *t) {

	const U32 scales[] = { 1, 2, 4, 8 };
	const C8 *names[] = { "full", "half", "quarter", "eighth" };

	for(U32 f = 0; f < jpegFixtureCount; ++f) {

		const JpegFixture *fx = &jpegFixtures[f];
		const JpegFixtureExpected *exp = &jpegFixtureExpected[f];
		const U8 format = fx->componentCount == 1 ? (U8) ETextureFormatId_R8 : (U8) ETextureFormatId_RGBA8;

		Test_setModule(t, fx->name);
		JpegInfo info = {};
		Error e_rr = Error_none();

		Test_assert(
			t, "readInfo", Jpeg_readInfo(fx->data, fx->length, &info, &e_rr) &&
			info.width == fx->width && info.height == fx->height &&
			info.fullWidth == fx->width && info.fullHeight == fx->height &&
			info.componentCount == fx->componentCount && info.textureFormatId == format && info.scale == 1 &&
			info.xPixPerM == fx->pixelsPerM && info.yPixPerM == fx->pixelsPerM
		);

		for(U32 s = 0; s < JPEG_FIXTURE_SCALE_COUNT; ++s) {

			oxc::Buffer pixels(*t->alloc);
			JpegInfo decoded = {};
			e_rr = Error_none();

			const U64 length = (U64) exp->width[s] * exp->height[s] * (fx->componentCount == 1 ? 1 : 4);

			Test_assert(
				t, names[s], Jpeg_decode(fx->data, fx->length, t->alloc, scales[s], &decoded, &pixels.handle(), &e_rr) &&
				decoded.width == exp->width[s] && decoded.height == exp->height[s] &&
				decoded.fullWidth == fx->width && decoded.fullHeight == fx->height && decoded.scale == scales[s] &&
				decoded.componentCount == fx->componentCount && decoded.textureFormatId == format &&
				decoded.xPixPerM == fx->pixelsPerM && decoded.yPixPerM == fx->pixelsPerM &&
				Buffer_length(pixels.handle()) == length && pixels.crc32c() == exp->crc[s]
			);
		}
	}
}
