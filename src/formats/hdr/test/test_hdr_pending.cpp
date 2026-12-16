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

//formats/hdr/test/test_hdr_pending.cpp
//A failed HDR completion is reported again by the next PendingRead::begin, and never replaced by it.

#include "formats/hdr.hpp"
#include "types/container/job_queue.hpp"

namespace oxc { namespace c {
	#include "test_hdr_shared.h"
}}

using namespace oxc::c;
using namespace oxc::hdr;

//A valid 1 x 8 adaptive scanline: the opener, then four literal planes of eight texels.
//RGB 128, 64, 32 at exponent 136, so the decoded first texel is (128.5, 64.5, 32.5, 1).

static const U8 goodRow[] = {
	2, 2, 0, 8,
	8, 128, 128, 128, 128, 128, 128, 128, 128,
	8, 64, 64, 64, 64, 64, 64, 64, 64,
	8, 32, 32, 32, 32, 32, 32, 32, 32,
	8, 136, 136, 136, 136, 136, 136, 136, 136
};

//The same opener with a zero count in the first plane: the scan job's validation pass refuses it, and it writes
// nothing, because the scan validates every run before any decode job is pushed.

static const U8 badRow[] = { 2, 2, 0, 8, 0 };

static const C8 head[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 8\n";

extern "C" void Test_HDRPendingReadFailedCompletion(Test *t) {

	Test_setModule(t, "HDR pending read: a failed completion is not replaced");

	const U64 headLen = sizeof(head) - 1;
	const U64 goodLen = headLen + sizeof(goodRow);
	const U64 badLen = headLen + sizeof(badRow);
	const U64 outBytes = 8 * 4 * sizeof(F32);

	oxc::Buffer good(*t->alloc), bad(*t->alloc);
	oxc::Buffer outFirst(*t->alloc), outSecond(*t->alloc), outRetry(*t->alloc);
	oxc::JobQueue jobs;

	HDRInfo info = {};
	Error e = Error_none();
	U8 *sentinel = nullptr;
	EGenericError firstKind = EGenericError_None;
	U32 firstParam = 0, firstSub = 0;

	PendingRead read;      //Declared after the queue: its destructor still needs the queue

	if (
		!Test_assert(t, "setup queue", jobs.init(HDR_TEST_THREADS, *t->alloc, &e)) ||
		!Test_assert(t, "setup good input", good.createEmptyBytes(goodLen, &e)) ||
		!Test_assert(t, "setup bad input", bad.createEmptyBytes(badLen, &e)) ||
		!Test_assert(t, "setup first output", outFirst.createEmptyBytes(outBytes, &e)) ||
		!Test_assert(t, "setup second output", outSecond.createEmptyBytes(outBytes, &e)) ||
		!Test_assert(t, "setup retry output", outRetry.createEmptyBytes(outBytes, &e))
	)
		return;

	const Buffer headRef = Buffer_createRefConst(head, headLen);

	Test_assert(t, "fill good", Buffer_memcpy(good.handle(), headRef));
	Test_assert(t, "fill bad", Buffer_memcpy(bad.handle(), headRef));

	const Buffer goodRowRef = Buffer_createRef(good.handle().ptrNonConst + headLen, sizeof(goodRow));
	const Buffer badRowRef = Buffer_createRef(bad.handle().ptrNonConst + headLen, sizeof(badRow));

	Test_assert(t, "fill good row", Buffer_memcpy(goodRowRef, Buffer_createRefConst(goodRow, sizeof(goodRow))));
	Test_assert(t, "fill bad row", Buffer_memcpy(badRowRef, Buffer_createRefConst(badRow, sizeof(badRow))));

	sentinel = outSecond.handle().ptrNonConst;

	for(U64 i = 0; i < outBytes; ++i)
		sentinel[i] = 0xA5;

	//The bad input: begin succeeds, the completion fails, and the failure's own fields are what the next begin
	// has to hand back.

	Test_assert(t, "bad begin", read.begin(bad.handle(), outFirst.handle(), info, t->alloc, jobs.handle()));
	Test_assert(t, "bad end", !read.end(&e));

	firstKind = e.genericError;
	firstParam = e.paramId;
	firstSub = e.errorSubId;

	Test_assert(t, "bad completion refused", firstKind == EGenericError_InvalidParameter && firstParam == 0 && firstSub == 0);

	//The same bad input once more, so a first decode is pending when the second begin arrives.

	Test_assert(t, "bad begin again", read.begin(bad.handle(), outFirst.handle(), info, t->alloc, jobs.handle()));

	e = Error_none();

	Test_assert(
		t, "second begin refused",
		!read.begin(good.handle(), outSecond.handle(), info, t->alloc, jobs.handle(), EHDRReadFlags_None, &e)
	);

	Test_assert(t, "same completion error", e.genericError == firstKind && e.paramId == firstParam && e.errorSubId == firstSub);
	if(!Test_assert(t, "nothing active", !read.active()))
		return;

	Bool untouched = true;

	for(U64 i = 0; i < outBytes; ++i)
		if(sentinel[i] != 0xA5)
			untouched = false;

	Test_assert(t, "second output untouched", untouched);

	//An explicit retry now succeeds and decodes.

	Test_assert(t, "retry begin", read.begin(good.handle(), outRetry.handle(), info, t->alloc, jobs.handle()));
	if(!Test_assert(t, "retry end", read.end()))
		return;

	const F32 *pixels = (const F32*) outRetry.handle().ptr;

	Test_assert(
		t, "retry decoded",
		pixels[0] > 128 && pixels[0] < 129 && pixels[1] > 64 && pixels[1] < 65 &&
		pixels[2] > 32 && pixels[2] < 33 && pixels[3] == 1
	);

}
