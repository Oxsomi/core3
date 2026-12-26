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

//formats/decode/test/test_decode_main.c

#include "types/test/test.h"
#include "types/base/error.h"
#include "test_decode_shared.h"
#include "types/container/test/basic_alloc.h"

Bool TestDecode_countingRead(OxStream *stream, U64 offset, U64 length, Buffer buf, const Allocator *alloc, Error *e_rr) {
	TestDecodeCounter *counter = (TestDecodeCounter*) stream;
	counter->bytes += length;
	return Stream_read(counter->source, offset, length, buf, alloc, e_rr);
}

static Bool recordingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	RecordingAllocator *rec = (RecordingAllocator*) allocator;

	if(rec->sizeCount < sizeof(rec->sizes) / sizeof(rec->sizes[0]))
		rec->sizes[rec->sizeCount++] = length;

	if(++rec->calls == rec->failAt)
		retError(clean, Error_outOfMemory(0, "recordingAlloc() forced failure"));

	gotoIfError3(clean, rec->inner->alloc(rec->inner->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void recordingFree(void *allocator, Buffer buf) {
	RecordingAllocator *rec = (RecordingAllocator*) allocator;
	rec->inner->free(rec->inner->ptr, buf);
}

void TestDecode_recordingInit(RecordingAllocator *rec, const Allocator *inner) {
	*rec = (RecordingAllocator) { .alloc = { rec, recordingAlloc, recordingFree }, .inner = inner };
}

OXC3_TEST_MAIN(formats_decode) {

	const Allocator alloc = BasicAllocator_instance;
	Test t = (Test){ 0 };
	t.alloc = &alloc;

	//DecodeFormat_probe

	Test_DecodeProbeMagics(&t);
	Test_DecodeProbeId3(&t);
	Test_DecodeProbeStream(&t);
	Test_DecodeFormatTables(&t);

	//Backend selection

	Test_DecodeFindBackend(&t);

	//WAV through the decode layer

	Test_DecodeWavFormats(&t);
	Test_DecodeWavReadSeek(&t);
	Test_DecodeWavOffsetAndErrors(&t);
	Test_DecodeWavCrafted(&t);
	Test_DecodeWavLargeRead(&t);
	Test_DecodeWavAllocFailures(&t);
	Test_DecodeWavAdversarial(&t);

	BasicAllocator_checkLeakedMem(&t);
	return Test_end(&t);
}
