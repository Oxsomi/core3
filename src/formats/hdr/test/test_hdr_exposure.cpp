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

//formats/hdr/test/test_hdr_exposure.cpp

#include "types/container/buffer.hpp"
#include "types/container/memory_stream.hpp"
#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "formats/hdr/hdr_file.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_HDRExposureValues(Test *t) {

	Test_setModule(t, "HDR: EXPOSURE values");

	static const struct {
		const C8 *name, *lines;
		F32 exposure;        //0 if it should be refused
		U32 errorSubId;
	} rows[] = {
		{ "leading space", "EXPOSURE= 2\n", 2, 0 },
		{ "trailing space", "EXPOSURE=2 \n", 2, 0 },
		{ "tabs", "EXPOSURE=\t2\t\n", 2, 0 },
		{ "repeated", "EXPOSURE= 2\nEXPOSURE= 3\n", 6, 0 },
		{ "not a number", "EXPOSURE=abc\n", 0, 11 },
		{ "empty", "EXPOSURE=\n", 0, 11 },
		{ "zero", "EXPOSURE=0\n", 0, 12 },
		{ "negative", "EXPOSURE=-2\n", 0, 12 }
	};

	static const U8 pixel[4] = { 0x80, 0x40, 0x20, 129 };

	const oxc::MemoryStreamType memType(t->alloc);

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		oxc::String file(*t->alloc);
		oxc::Buffer bytes(*t->alloc);
		oxc::MemoryStream src;
		MemoryStreamRef *sinkRaw = NULL;

		const Bool setup =
			file.format(&t->err, "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n%s\n-Y 1 +X 1\n", rows[i].lines) &&
			file.append(oxc::StringView((const C8*) pixel, sizeof(pixel)), &t->err) &&
			bytes.createUninitializedBytes(Buffer_length(CharString_bufferConst(file.handle())), &t->err) &&
			Buffer_memcpy(bytes.handle(), CharString_bufferConst(file.handle())) &&
			oxc::MemoryStream::fromBufferRegion(bytes, memType, src, 0, 0, &t->err) &&
			MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType.type, &sinkRaw, &t->err);

		const oxc::RefPtr<MemoryStream> sink = oxc::RefPtr<MemoryStream>::adopt(sinkRaw);

		if(Test_assert(t, rows[i].name, setup)) {

			HDRInfo info{};
			U64 off = 0;
			Error err = Error_none();
			const Bool read = HDR_read(src.handle(), &off, EHDRReadFlags_None, &info, sink.handle(), 0, t->alloc, &err);

			if(rows[i].exposure)
				Test_assert(t, rows[i].name, read && info.exposure == rows[i].exposure);

			else Test_assert(t, rows[i].name,
				!read && err.genericError == EGenericError_InvalidParameter && !err.paramId &&
				err.errorSubId == rows[i].errorSubId && !off
			);
		}
	}
}
