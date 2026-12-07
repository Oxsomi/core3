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

//formats/jpeg/test/test_jpeg_handbuilt.cpp
//Byte-by-byte streams pinning DC prediction, restart reset, DC clamping and the reduced kernels.

#include <assert.h>    //macOS libc++: stdlib.h must be seen at global scope before C headers inside a namespace

namespace oxc { namespace c {
	#include "test_jpeg_shared.h"
	#include "types/container/buffer.h"
	#include "types/container/texture_format.h"
	#include "types/container/log.h"
	#include "types/container/test/basic_alloc.h"
	#include "test_jpeg_handbuilt_data.h"
}}

using namespace oxc;
using namespace oxc::c;

typedef struct HbFixture {

	const char *name;
	const U8 *data;
	U64 length;
	const U8 *expect;
	U64 expectLength;
	U32 width, height;
	U8 componentCount;

} HbFixture;

#define HB_FX(nm, w, h, n) { #nm, nm, sizeof(nm), nm##_exp, sizeof(nm##_exp), w, h, n }

static const HbFixture hbFixtures[] = {

	HB_FX(hb_gray1_neg, 1, 1, 1),      //DC -8, q 16: -16 clamps through the wrap table to 112
	HB_FX(hb_gray1_pos, 1, 1, 1),      //DC +2: +4 -> 132
	HB_FX(hb_gray1_big, 1, 1, 1),      //DC +255: 510 clamps to 255
	HB_FX(hb_gray_rst, 32, 1, 1),      //32x1, DRI 2: predictor [+5, +3] RST0 [+5, +1], reset visible
	HB_FX(hb_color420, 16, 16, 3),     //16x16 4:2:0, DC-only, per-component predictors
	HB_FX(hb_gray_ac, 8, 8, 1),        //AC at zigzag 1, 17 (ZRL) and 63 through the full islow kernel

};

static const U32 hbFixtureCount = sizeof(hbFixtures) / sizeof(hbFixtures[0]);

extern "C" void Test_JpegHandBuilt(oxc::c::Test *t) {

	Test_setModule(t, "formats_jpeg_handbuilt");

	const Allocator alloc = BasicAllocator_instance;
	Error e_rr = Error_none();

	for(U32 f = 0; f < hbFixtureCount; ++f) {

		const HbFixture *fx = &hbFixtures[f];

		Buffer pixels = Buffer_createNull();
		JpegInfo info;

		const Bool ok = Jpeg_decode(fx->data, fx->length, &alloc, 1, &info, &pixels, &e_rr);

		if(!Test_assert(t, "decode", ok)) {

			if(pixels.ptr)
				alloc.free(alloc.ptr, pixels);

			continue;
		}

		Test_assert(t, "info", info.width == fx->width && info.height == fx->height);
		Test_assert(t, "info", info.componentCount == fx->componentCount);

		const U8 expFmt = fx->componentCount == 1 ? (U8) ETextureFormatId_R8 : (U8) ETextureFormatId_RGBA8;

		Test_assert(t, "info", info.textureFormatId == expFmt);

		Bool same = Buffer_length(pixels) == fx->expectLength;

		if(same) {

			const U8 *a = pixels.ptr, *b = fx->expect;

			for(U64 i = 0; i < fx->expectLength && same; ++i) {

				if(a[i] != b[i]) {

					Log_debugLn(t->alloc, "%s: diff at byte %u: own %u, expected %u", fx->name, (U32) i, a[i], b[i]);
					same = false;
				}
			}
		}

		Test_assert(t, "pixels", same);

		alloc.free(alloc.ptr, pixels);
	}

	//DC-only invariance across the reduced kernels: the 1x1 streams decode to the same single
	// sample at every scale, because a DC-only block is a constant and every kernel reproduces it.
	{
		const U32 scales[] = { 2, 4, 8 };

		for(U32 s = 0; s < 3; ++s) {

			Buffer pixels = Buffer_createNull();
			JpegInfo info;

			const Bool ok = Jpeg_decode(hb_gray1_pos, sizeof(hb_gray1_pos), &alloc, scales[s], &info, &pixels,
				&e_rr
			);

			if(!Test_assert(t, "scale decode", ok)) {

				if(pixels.ptr)
					alloc.free(alloc.ptr, pixels);

				continue;
			}

			Test_assert(t, "scale size", info.width == 1 && info.height == 1);
			Test_assert(t, "scale pixel", Buffer_length(pixels) == 1 && pixels.ptr[0] == hb_gray1_pos_exp[0]);

			alloc.free(alloc.ptr, pixels);
		}
	}

	//The restart stream at 1/2: 16 samples, each still its MCU's block value (nearest picks the
	// block the source pixel lands in, and the block is constant).
	{
		Buffer pixels = Buffer_createNull();
		JpegInfo info;

		const Bool ok = Jpeg_decode(hb_gray_rst, sizeof(hb_gray_rst), &alloc, 2, &info, &pixels, &e_rr);

		if(Test_assert(t, "rst scale decode", ok)) {

			Bool same = info.width == 16 && Buffer_length(pixels) == 16;

			for(U64 i = 0; i < 16 && same; ++i)
				same = pixels.ptr[i] == hb_gray_rst_exp[i * 2];

			Test_assert(t, "rst scale pixels", same);
		}

		if(pixels.ptr)
			alloc.free(alloc.ptr, pixels);
	}
}
