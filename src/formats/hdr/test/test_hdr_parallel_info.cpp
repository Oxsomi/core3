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

//formats/hdr/test/test_hdr_parallel_info.cpp
//HDR_readParallel fills the caller's HDRInfo only after the decode and the output write both succeeded.

#include "types/container/job_queue.hpp"
#include "types/container/memory_stream.hpp"

//The C headers below ride on the C++ wrappers' types: test.h's Test, the HDR declarations, the texture format
// enum, the failing stream helper and the shared thread count all live in oxc::c once these are in.

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/hdr/hdr_file.h"
	#include "types/container/texture_format.h"
	#include "types/container/test/failing_stream.h"
	#include "test_hdr_shared.h"
}}

using namespace oxc::c;

//The header both files carry: 8 wide, 2 high, 32-bit RLE RGBE, no EXPOSURE line, so exposure reads back 1.

static const C8 kHeader[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 8\n";

//One good adaptive scanline: the marker, then per plane a run of one texel and a run of seven.

static const U8 kGoodRow[] = {
	0x02, 0x02, 0x00, 0x08,
	0x81, 0x40, 0x87, 0x60,
	0x81, 0x40, 0x87, 0x60,
	0x81, 0x40, 0x87, 0x60,
	0x81, 0x40, 0x87, 0x60
};

//The bad scanline: the same adaptive marker, then a zero count byte, which the scan job refuses as a zero
// length run. The trailing bytes keep the file long enough for HDR_checkRows to pass before the scan starts.

static const U8 kBadRow[] = { 0x02, 0x02, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

//Bytes ahead of the HDR file in the stream. The reader starts the file at *off, so a nonzero *off proves a
// refused read left the caller's offset where the caller put it, and these bytes are never looked at.

static const U8 kPrefix[] = { 0x11, 0x22, 0x33, 0x44, 0x55 };

//The seeded metadata: distinct values, so a read that fills info in early cannot pass for an untouched one.

static const HDRInfo kSeeded = { 111, 222, (U8) ETextureFormatId_RGBA8u, { 0 }, 7.5f };

//The whole file in one buffer: the prefix, the header, then rowCount copies of the row bytes.

static Bool Test_makeFile(Test *t, const U8 *row, U64 rowLen, U64 rowCount, oxc::Buffer &file) {

	const U64 prefixLen = sizeof(kPrefix);
	const U64 headerLen = sizeof(kHeader) - 1;
	const U64 len = prefixLen + headerLen + rowLen * rowCount;

	if(!file.createEmptyBytes(len, &t->err))
		return false;

	U8 *dst = file.handle().ptrNonConst;

	Buffer_memcpy(Buffer_createRef(dst, prefixLen), Buffer_createRefConst(kPrefix, prefixLen));
	Buffer_memcpy(Buffer_createRef(dst + prefixLen, headerLen), Buffer_createRefConst(kHeader, headerLen));

	for(U64 i = 0; i < rowCount; ++i)
		Buffer_memcpy(
			Buffer_createRef(dst + prefixLen + headerLen + i * rowLen, rowLen), Buffer_createRefConst(row, rowLen)
		);

	return true;
}

struct RefusalRow {
	const C8 *name;
	const U8 *row;
	U64 rowLen, rowCount;
	HDRInfo seed;
	Bool armWrite;
	EGenericError expected;
};

//One refusal per row: the read is refused, and the caller's info and offset come back exactly as they went in

static void Test_refusal(Test *t, const oxc::MemoryStreamType &types, oxc::JobQueue &queue, const RefusalRow &r) {

	oxc::Buffer file = oxc::Buffer(*t->alloc);
	oxc::MemoryStream in;
	StreamRef *sink = NULL;
	HDRInfo info = r.seed;
	U64 off = sizeof(kPrefix);
	Error err = Error_none();

	if (
		Test_assert(t, "refusal file", Test_makeFile(t, r.row, r.rowLen, r.rowCount, file)) &&
		Test_assert(t, "refusal stream", oxc::MemoryStream::fromBufferRegion(
			file, types, in, 0, 0, &err
		)) &&
		Test_assert(t, "refusal sink", MemoryStream_create(
			0, EMemoryStreamFlags_WriteResize, &types.type, &sink, &err
		))
	) {
		if(r.armWrite)
			FailingStream_arm(sink, 1);

		const Bool ok = HDR_readParallel(
			in.handle(), &off, EHDRReadFlags_None, &info, sink, 0, queue.handle(), t->alloc, &err
		);

		Test_assert(t, r.name,
			!ok && err.genericError == r.expected && err.paramId == 0 && err.errorSubId == 0 &&
			info.w == r.seed.w && info.h == r.seed.h && info.textureFormatId == r.seed.textureFormatId &&
			info.exposure == r.seed.exposure && off == sizeof(kPrefix)
		);
	}

	RefPtr_dec(&sink);
}

extern "C" void Test_HDRParallelInfo(Test *t) {

	Test_setModule(t, "HDR parallel read: info only after success");

	oxc::MemoryStreamType types(t->alloc);
	oxc::JobQueue queue;
	HDRInfo info = { 0 };
	U64 off = 0;
	Error err = Error_none();

	if(!Test_assert(t, "queue", queue.init(HDR_TEST_THREADS, *t->alloc, &err)))
		return;

	//Each refusal starts from the seed or from zero, and a refused read must leave both alone

	static const RefusalRow rows[] = {
		{ "bad run refused, info untouched from zero", kBadRow, sizeof(kBadRow), 1, { 0 }, 0,
			EGenericError_InvalidParameter
		},
		{ "bad run refused, seeded metadata and offset kept", kBadRow, sizeof(kBadRow), 1, kSeeded, 0,
			EGenericError_InvalidParameter
		},
		{ "failed output write keeps metadata and offset", kGoodRow, sizeof(kGoodRow), 2, kSeeded, 1,
			EGenericError_InvalidState
		}
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		Test_refusal(t, types, queue, rows[i]);

	//A valid read through the same queue still fills the info and moves the offset past the whole file

	{
		oxc::Buffer file = oxc::Buffer(*t->alloc);
		oxc::MemoryStream in;
		StreamRef *sink = NULL;

		info = { 0 };
		off = sizeof(kPrefix);

		if (
			Test_assert(t, "good file", Test_makeFile(t, kGoodRow, sizeof(kGoodRow), 2, file)) &&
			Test_assert(t, "good stream", oxc::MemoryStream::fromBufferRegion(
				file, types, in, 0, 0, &err
			)) &&
			Test_assert(t, "good sink", MemoryStream_create(
				0, EMemoryStreamFlags_WriteResize, &types.type, &sink, &err
			))
		) {
			const Bool ok = HDR_readParallel(
				in.handle(), &off, EHDRReadFlags_None, &info, sink, 0, queue.handle(), t->alloc, &err
			);

			Test_assert(t, "valid input fills info",
				ok && info.w == 8 && info.h == 2 && info.textureFormatId == (U8) ETextureFormatId_RGBA32f &&
				info.exposure == 1.0f && off == sizeof(kPrefix) + sizeof(kHeader) - 1 + sizeof(kGoodRow) * 2
			);
		}

		RefPtr_dec(&sink);
	}

	Test_assert(t, "queue stays usable", queue.isSuccess());
}
