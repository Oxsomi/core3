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

#include "types/container/job_queue.hpp"
#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/hdr/hdr_file.h"
	#include "types/container/test/failing_stream.h"
	#include "test_hdr_shared.h"
}}

using namespace oxc::c;

extern "C" void Test_HDRParallelInfo(Test *t) {

	Test_setModule(t, "HDR_readParallel: info after a failure");

	static const C8 file[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n\x40\x40\x40";        //Ends with a 0 exponent

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	StreamRef *src = NULL, *sink = NULL;
	oxc::JobQueue queue;

	const Bool setup =
		queue.init(HDR_TEST_THREADS, *t->alloc, &t->err) &&
		MemoryStream_createFromBufferRegion(
			Buffer_createRefConst(file, sizeof(file)), 0, 0, EMemoryStreamFlags_None, &memType, &src, &t->err
		) &&
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &sink, &t->err);

	if(Test_assert(t, "setup", setup)) {

		HDRInfo info{};
		info.w = 123;
		U64 off = 0;

		FailingStream_arm(sink, 1);
		const Bool failed = !HDR_readParallel(
			src, &off, EHDRReadFlags_None, &info, sink, 0, queue.handle(), t->alloc, NULL
		);

		Test_assert(t, "failed write keeps info", failed && info.w == 123 && !off);

		FailingStream_arm(sink, 0);
		const Bool read = HDR_readParallel(
			src, &off, EHDRReadFlags_None, &info, sink, 0, queue.handle(), t->alloc, &t->err
		);

		Test_assert(t, "success fills info", read && info.w == 1 && info.h == 1 && off == sizeof(file));
	}

	RefPtr_dec(&sink);
	RefPtr_dec(&src);
}
