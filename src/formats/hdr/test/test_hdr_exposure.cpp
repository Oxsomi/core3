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

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/hdr/hdr_file.h"
	#include "types/test/test.h"
	#include "types/container/job_queue.h"
}}

using namespace oxc::c;

//The parallel read is tested on the queue size the C tests use; Web without pthreads runs JobQueue inline

#if _PLATFORM_TYPE == PLATFORM_WEB && !defined(__EMSCRIPTEN_PTHREADS__)
	static const U32 threads = 1;
#else
	static const U32 threads = 4;
#endif

//A 2 x 2 image of four flat scanline pixels, the pixel bytes the CRLF row in test_hdr_fixes.c uses

static const U8 pixels[16] = {
	0x80, 0x40, 0x20, 129,
	0x81, 0x40, 0x20, 129,
	0x82, 0x40, 0x20, 129,
	0x83, 0x40, 0x20, 129
};

//One row per behaviour: a padded value reads with the exposure it names, a refusal refuses with its own error pair

struct ExposureRow {
	const C8 *name;
	const C8 *header;
	F32 exposure;
	U32 paramId;
	U32 errorSubId;
};

//Builds a whole file at an offset from a header string and the pixels, so a row only names what is different about it

static U64 makeFile(const CharString header, C8 *dst, const U64 offset) {

	const U64 headLen = CharString_length(header);

	Buffer_memcpy(Buffer_createRef(dst + offset, headLen), Buffer_createRefConst(header.ptr, headLen));
	Buffer_memcpy(
		Buffer_createRef(dst + offset + headLen, sizeof(pixels)), Buffer_createRefConst(pixels, sizeof(pixels))
	);

	return offset + headLen + sizeof(pixels);
}

//Reads a file through the serial or parallel entry, returning the exposure and the end offset

static Bool readExposure(Test *t, const CharString file, JobQueue *jobs, F32 *exposure, U64 *offOut) {

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	StreamRef *src = NULL, *sink = NULL;
	HDRInfo info = HDRInfo{};
	U64 off = 0;
	Bool ok = false;

	if(!Test_assert(t, "stream", MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(file.ptr, CharString_length(file)), 0, 0, EMemoryStreamFlags_None, &memType, &src, &t->err
	)))
		goto clean;

	if(!Test_assert(t, "sink", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &sink, &t->err)))
		goto clean;

	ok = jobs ?
		HDR_readParallel(src, &off, EHDRReadFlags_None, &info, sink, 0, jobs, t->alloc, &t->err) :
		HDR_read(src, &off, EHDRReadFlags_None, &info, sink, 0, t->alloc, &t->err);

	if(ok) {
		*exposure = info.exposure;
		*offOut = off;
	}

clean:
	RefPtr_dec(&sink);
	RefPtr_dec(&src);
	return ok;
}

extern "C" void Test_HDRExposurePaddedValues(Test *t) {

	Test_setModule(t, "HDR EXPOSURE value: spaces and tabs around the number");

	const ExposureRow rows[] = {
		{ "leading space", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE= 2\n\n-Y 2 +X 2\n", 2 },
		{ "trailing space", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=2 \n\n-Y 2 +X 2\n", 2 },
		{ "tabbed value", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=\t2\t\n\n-Y 2 +X 2\n", 2 },
		{ "space and tab", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE= \t2 \t\n\n-Y 2 +X 2\n", 2 },
		{ "repeated multiply", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE= 2\nEXPOSURE=2\nEXPOSURE= 3\n\n-Y 2 +X 2\n", 12 },
		{ "crlf unrelated lines", "#?RADIANCE\r\nGAMMA=1.0\r\nFORMAT=32-bit_rle_rgbe\r\nEXPOSURE= 2\r\n\r\n-Y 2 +X 2\r\n", 2 }
	};

	for(U32 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		C8 file[128] = { 0 };
		const U64 len = makeFile(CharString_createRefCStrConst(rows[i].header), file, 0);

		F32 exposure = 0;
		U64 off = 0;

		Test_assert(
			t, rows[i].name,
			readExposure(t, CharString_createRefCStrConst(file), NULL, &exposure, &off) &&
			exposure == rows[i].exposure && off == len
		);
	}
}

//The parallel entry parses the header with the same parser, so a padded value reads there too

extern "C" void Test_HDRExposureParallelPath(Test *t) {

	Test_setModule(t, "HDR EXPOSURE value: the parallel read path parses it too");

	JobQueue jobs = JobQueue{};

	if(!Test_assert(t, "setup jobs", JobQueue_create(threads, t->alloc, &jobs, &t->err)))
		return;

	C8 file[128] = { 0 };
	const U64 len = makeFile(
		CharString_createRefCStrConst("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE= 2\n\n-Y 2 +X 2\n"), file, 0
	);

	F32 exposure = 0;
	U64 off = 0;

	Test_assert(t, "parallel read", readExposure(t, CharString_createRefCStrConst(file), &jobs, &exposure, &off) &&
		exposure == 2 && off == len
	);

	JobQueue_free(&jobs);
}

//Every refusal starts at a nonzero offset, so an offset that did not move after the refusal is visible

extern "C" void Test_HDRExposureRefusals(Test *t) {

	Test_setModule(t, "HDR EXPOSURE value: unparseable and non positive values refuse");

	const ExposureRow rows[] = {
		{ "unparseable", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=abc\n", 0, 0, 9 },
		{ "empty", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=\n", 0, 0, 9 },
		{ "zero", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=0\n", 0, 0, 10 },
		{ "negative", "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=-2\n", 0, 0, 10 }
	};

	const U64 start = 3;
	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	StreamRef *sink = NULL;

	if(!Test_assert(t, "sink", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &sink, &t->err)))
		return;

	for(U32 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		C8 file[128] = { 0 };
		const U64 len = makeFile(CharString_createRefCStrConst(rows[i].header), file, start);

		StreamRef *src = NULL;
		HDRInfo info = HDRInfo{};
		U64 off = start;
		Error err = Error_none();

		if(Test_assert(t, rows[i].name, MemoryStream_createFromBufferRegion(
			Buffer_createRefConst(file, len), 0, 0, EMemoryStreamFlags_None, &memType, &src, &t->err
		))) {
			const Bool ok = HDR_read(src, &off, EHDRReadFlags_None, &info, sink, 0, t->alloc, &err);

			Test_assert(t, rows[i].name,
				!ok && err.genericError == EGenericError_InvalidParameter &&
				err.paramId == rows[i].paramId && err.errorSubId == rows[i].errorSubId &&
				off == start && info.exposure == 0 && RefPtr_data(sink, OxStream)->size == 0
			);
		}

		RefPtr_dec(&src);
	}

	RefPtr_dec(&sink);
}
