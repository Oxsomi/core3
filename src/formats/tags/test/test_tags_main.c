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

//formats/tags/test/test_tags_main.c

#include "types/test/test.h"
#include "test_tags_shared.h"
#include "types/container/test/basic_alloc.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/buffer.h"
#include "test_tags_alloc.h"

static Bool failingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	FailingAllocator *failing = (FailingAllocator*) allocator;

	if(++failing->calls == failing->failAt)
		retError(clean, Error_outOfMemory(0, "failingAlloc() forced failure"));

	gotoIfError3(clean, failing->inner->alloc(failing->inner->ptr, length, output, e_rr));
	++failing->live;

clean:
	return s_uccess;
}

static void failingFree(void *allocator, Buffer buf) {
	FailingAllocator *failing = (FailingAllocator*) allocator;
	--failing->live;
	failing->inner->free(failing->inner->ptr, buf);
}

void TestTags_failingInit(FailingAllocator *failing, const Allocator *inner) {
	*failing = (FailingAllocator) { .alloc = { failing, failingAlloc, failingFree }, .inner = inner };
}

OXC3_TEST_MAIN(formats_tags) {

	const Allocator alloc = BasicAllocator_instance;
	Test t = (Test){ 0 };
	t.alloc = &alloc;

	//ID3

	Test_TagsGenreTable(&t);
	Test_TagsMp3Id3v2Frames(&t);
	Test_TagsMp3ManyFrames(&t);
	Test_TagsMp3Encodings(&t);
	Test_TagsMp3Id3v24(&t);
	Test_TagsMp3Unsync(&t);
	Test_TagsMp3PicturesAndComments(&t);
	Test_TagsMp3Id3v1(&t);
	Test_TagsMp3Errors(&t);
	Test_TagsMp3Truncation(&t);

	//FLAC

	Test_TagsFlacStreamInfo(&t);
	Test_TagsFlacVorbisComment(&t);
	Test_TagsFlacPicture(&t);
	Test_TagsFlacLeadingId3(&t);
	Test_TagsFlacErrors(&t);
	Test_TagsFlacTruncation(&t);
	Test_TagsReadDispatch(&t);
	Test_TagsAllocFailures(&t);

	BasicAllocator_checkLeakedMem(&t);
	return Test_end(&t);
}
