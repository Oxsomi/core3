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

#include <assert.h>    //macOS libc++: stdlib.h must be seen at global scope before C headers inside a namespace

namespace oxc { namespace c {
	#include "test_jpeg_shared.h"
	#include "types/container/buffer.h"
	#include "types/container/texture_format.h"
	#include "types/container/log.h"
	#include "types/container/test/basic_alloc.h"
}}

extern "C" void Test_JpegBitExact(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "formats_jpeg_bitexact");

	const Allocator alloc = BasicAllocator_instance;
	const U32 scales[JPEG_FIXTURE_SCALE_COUNT] = { 1, 2, 4, 8 };

	for(U32 f = 0; f < jpegFixtureCount; ++f) {

		const JpegFixture *fx = &jpegFixtures[f];
		const JpegFixtureExpected *exp = &jpegFixtureExpected[f];

		//readInfo first: dimensions, component count and format must match the encoder settings.
		JpegInfo info;
		Error e_rr = Error_none();

		if(!Test_assert(t, "readInfo", Jpeg_readInfo(fx->data, fx->length, &info, &e_rr)))
			continue;

		Test_assert(t, "readInfo", info.width == fx->width && info.height == fx->height);
		Test_assert(t, "readInfo", info.fullWidth == fx->width && info.fullHeight == fx->height);
		Test_assert(t, "readInfo", info.componentCount == fx->componentCount);
		Test_assert(t, "readInfo", info.scale == 1);

		const U8 expFmt = fx->componentCount == 1 ? (U8) ETextureFormatId_R8 : (U8) ETextureFormatId_RGBA8;

		Test_assert(t, "readInfo", info.textureFormatId == expFmt);

		for(U32 s = 0; s < sizeof(scales) / sizeof(scales[0]); ++s) {

			const U32 scale = scales[s];

			Buffer pixels = Buffer_createNull();
			JpegInfo ourInfo;
			e_rr = Error_none();

			const Bool ok = Jpeg_decode(fx->data, fx->length, &alloc, scale, &ourInfo, &pixels, &e_rr);

			if(!Test_assert(t, "decode", ok)) {

				Log_debugLn(t->alloc, "%s scale %u: decode failed: generic %u subId %u param %u",
					fx->name, scale, (U32) e_rr.genericError, e_rr.errorSubId, e_rr.paramId
				);

				if(pixels.ptr)
					alloc.free(alloc.ptr, pixels);

				continue;
			}

			Test_assert(t, "scaledInfo", ourInfo.width == exp->width[s] && ourInfo.height == exp->height[s]);
			Test_assert(t, "scaledInfo", ourInfo.fullWidth == fx->width && ourInfo.fullHeight == fx->height);
			Test_assert(t, "scaledInfo", ourInfo.scale == (U8) scale);

			//Row-packed output: one byte per sample for gray, four for YCbCr.
			const U64 expLen = (U64) exp->width[s] * exp->height[s] * (fx->componentCount == 1 ? 1 : 4);

			if(!Test_assert(t, "pixelLength", Buffer_length(pixels) == expLen))
				Log_debugLn(t->alloc, "%s scale %u: %u bytes, expected %u", fx->name, scale,
					(U32) Buffer_length(pixels), (U32) expLen
				);

			const U32 crc = Buffer_crc32c(pixels);

			if(!Test_assert(t, "bitExact", crc == exp->crc[s]))
				Log_debugLn(t->alloc, "%s scale %u: crc %08X, expected %08X", fx->name, scale, crc, exp->crc[s]);

			alloc.free(alloc.ptr, pixels);
		}
	}
}
