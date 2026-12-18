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

//formats/hdr/test/test_hdr_rgbe_refusals.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/hdr/hdr_file.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Writes the 16 bytes as a 4 x 1 RGBE image into a resizable sink and, when the write succeeds,
// reads the sink back with KeepRGBE; matching says whether the bytes read back equal the input.

struct RgbeWriteRow {
	Bool wrote;
	Error err;
	Bool matching;
};

static RgbeWriteRow rgbeWriteRow(Test *t, const U8 *bytes, const oxc::MemoryStreamType &types) {

	RgbeWriteRow row = { false, Error_none(), false };
	oxc::Buffer source(*t->alloc);
	oxc::MemoryStream src;
	U64 off{};
	Error e = Error_none();

	if (
		!source.createEmptyBytes(16, &e) ||
		!Buffer_memcpy(source.handle(), Buffer_createRefConst(bytes, 16)) ||
		!oxc::MemoryStream::fromBufferRegion(source, types, src, 0, 16, &e)
	)
		return row;

	MemoryStreamRef *rawSink = NULL;

	if(!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &rawSink, &e))
		return row;

	oxc::RefPtr<MemoryStream> sink = oxc::RefPtr<MemoryStream>::adopt(rawSink);
	row.wrote = HDR_write(sink.handle(), &off, EHDRWriteFlags_SourceIsRGBE, 4, 1, t->alloc, src.handle(), 0, &row.err);

	if(!row.wrote)
		return row;

	MemoryStreamRef *rawReadSink = NULL;

	if(!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &rawReadSink, &e))
		return row;

	oxc::RefPtr<MemoryStream> readSink = oxc::RefPtr<MemoryStream>::adopt(rawReadSink);
	oxc::Buffer read(*t->alloc);
	HDRInfo info{};
	U64 readOff{};

	if(!HDR_read(sink.handle(), &readOff, EHDRReadFlags_KeepRGBE, &info, readSink.handle(), 0, t->alloc, &e))
		return row;

	RefPtr *readRef = readSink.steal();

	if(!MemoryStream_move(&readRef, &read.handle(), &e))
		return row;

	row.matching = Buffer_eq(read.handle(), Buffer_createRefConst(bytes, 16));
	return row;
}

extern "C" void Test_HDRWriteRgbeRepeat(Test *t) {

	Test_setModule(t, "HDR_write RGBE flat scanline refusals");
	const oxc::MemoryStreamType types(t->alloc);

	static const U8 markerFirst[] = {10, 20, 30, 129, 1, 1, 1, 2, 40, 50, 60, 129, 70, 80, 90, 129};
	static const U8 markerLast[] = {10, 20, 30, 129, 40, 50, 60, 129, 70, 80, 90, 129, 1, 1, 1, 9};
	static const U8 firstAllowed[] = {1, 1, 1, 2, 40, 50, 60, 129, 70, 80, 90, 129, 70, 80, 90, 129};
	static const U8 thirdByteDiffers[] = {10, 20, 30, 129, 1, 1, 2, 2, 40, 50, 60, 129, 70, 80, 90, 129};

	const RgbeWriteRow r1 = rgbeWriteRow(t, markerFirst, types);
	Test_assert(t, "repeat marker at texel 1 is refused: refused", !r1.wrote);
	Test_assert(t, "repeat marker at texel 1 is refused: genericError", r1.err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "repeat marker at texel 1 is refused: paramId", r1.err.paramId == 6);
	Test_assert(t, "repeat marker at texel 1 is refused: errorSubId", r1.err.errorSubId == 1);

	const RgbeWriteRow r2 = rgbeWriteRow(t, markerLast, types);
	Test_assert(t, "repeat marker at the last texel is refused: refused", !r2.wrote);
	Test_assert(
		t, "repeat marker at the last texel is refused: genericError", r2.err.genericError == EGenericError_InvalidParameter
	);

	Test_assert(t, "repeat marker at the last texel is refused: paramId", r2.err.paramId == 6);
	Test_assert(t, "repeat marker at the last texel is refused: errorSubId", r2.err.errorSubId == 1);

	const RgbeWriteRow r3 = rgbeWriteRow(t, firstAllowed, types);
	Test_assert(t, "first texel 1,1,1 is kept: write true", r3.wrote);
	Test_assert(t, "first texel 1,1,1 is kept: read back equals input", r3.matching);

	const RgbeWriteRow r4 = rgbeWriteRow(t, thirdByteDiffers, types);
	Test_assert(t, "1,1,2 is no marker: write true", r4.wrote);
	Test_assert(t, "1,1,2 is no marker: read back equals input", r4.matching);
}
