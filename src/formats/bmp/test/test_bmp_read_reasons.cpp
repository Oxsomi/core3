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

//formats/bmp/test/test_bmp_read_reasons.cpp

#include "types/container/memory_stream.hpp"
#include <cstddef>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/bmp/bmp_file.h"
	#include "formats/bmp/bmp_headers.h"
}}

using namespace oxc::c;

static U64 makeBmpBytes(U8 *dst) {

	const U32 masks[3] = { 0x00FF0000, 0x0000FF00, 0x000000FF };
	const U32 offsetData = (U32) (sizeof(BMPHeadersCombined) + sizeof(masks));
	const U32 fileSize = offsetData + 2 * 2 * sizeof(U32);

	BMPHeadersCombined hdr = {
		.header = { .fileType = BMP_MAGIC, .fileSize = fileSize, .offsetData = offsetData },
		.info = { .headerSize = sizeof(BMPInfoHeader), .width = 2, .height = 2, .planes = 1, .bitCount = 32, .compression = 3 }
	};

	Buffer_memcpy(Buffer_createRef(dst, sizeof(hdr)), Buffer_createRefConst(&hdr, sizeof(hdr)));
	Buffer_memcpy(Buffer_createRef(dst + sizeof(hdr), sizeof(masks)), Buffer_createRefConst(masks, sizeof(masks)));
	return fileSize;
}

struct RefusalRow {
	const C8 *name;
	U64 offset, size, value;
	U32 subId;
};

static void assertRefusal(Test *t, const oxc::MemoryStreamType &types, const RefusalRow *row) {

	U8 file[82]{};
	const U64 length = makeBmpBytes(file);

	if(row->size)
		Buffer_memcpy(Buffer_createRef(file + row->offset, row->size), Buffer_createRefConst(&row->value, row->size));

	oxc::Buffer bytes(*t->alloc);
	oxc::MemoryStream stream;
	BMPInfo info{};
	U64 off{}, dataOffset{};
	Error e = Error_none();

	if (
		bytes.createEmptyBytes(length, &e) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(file, length)) &&
		oxc::MemoryStream::fromBufferRegion(bytes, types, stream, 0, 0, &e)
	)
		BMP_read(stream.handle(), &off, &dataOffset, &info, t->alloc, &e);

	Test_assert(
		t, row->name, e.genericError == EGenericError_InvalidParameter && e.paramId == 0 && e.errorSubId == row->subId
	);
}

extern "C" void Test_BMPReadReasons(Test *t) {

	Test_setModule(t, "BMP read: refusal sub ids");
	const oxc::MemoryStreamType types(t->alloc);

	//Each row breaks one field of a valid 2x2 32 bit BITFIELDS file.
	static const RefusalRow rows[] = {
		{ "planes 2", offsetof(BMPHeadersCombined, info.planes), sizeof(U16), 2, 1 },

		//I32_MIN passes the zero height test.
		{ "height I32_MIN", offsetof(BMPHeadersCombined, info.height), sizeof(I32), 0x80000000, 2 },
		{ "bitCount 8", offsetof(BMPHeadersCombined, info.bitCount), sizeof(U16), 8, 3 },
		{ "BITFIELDS on 24 bit", offsetof(BMPHeadersCombined, info.bitCount), sizeof(U16), 24, 4 },
		{ "masks not BGRA8", sizeof(BMPHeadersCombined), sizeof(U32), 0xFF000000, 5 },
		{ "fileSize 81", offsetof(BMPHeader, fileSize), sizeof(U32), 81, 6 },
		{ "compressedSize 15", offsetof(BMPHeadersCombined, info.compressedSize), sizeof(U32), 15, 7 },
		{ "fileSize 83", offsetof(BMPHeader, fileSize), sizeof(U32), 83, 8 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		assertRefusal(t, types, &rows[i]);
}
