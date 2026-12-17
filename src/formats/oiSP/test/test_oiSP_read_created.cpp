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

//formats/oiSP/test/test_oiSP_read_created.cpp
//SPFile_read refuses an output made by SPFile_create, leaving that file untouched and freeable.

#include <inttypes.h>
#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiSP/sp_file.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/container/test/basic_alloc.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

struct SPReadCreatedCount {
	I64 live;
};

static Bool spReadCreatedAlloc(void *ctx, U64 length, Buffer *output, Error *e_rr) {
	SPReadCreatedCount *count = static_cast<SPReadCreatedCount*>(ctx);
	const Bool ok = BasicAllocator_instance.alloc(BasicAllocator_instance.ptr, length, output, e_rr);

	if(ok)
		++count->live;
	return ok;
}

static void spReadCreatedFree(void *ctx, Buffer buf) {
	BasicAllocator_instance.free(BasicAllocator_instance.ptr, buf);
	--static_cast<SPReadCreatedCount*>(ctx)->live;
}

//Create with flags, read the source stream into it, check the refusal and the cleanup
static void spReadCreatedRow(
	Test *t, StreamRef *stream, ESPSettingsFlags flags,
	const C8 *createdName, const C8 *refusedName, const C8 *untouchedName, const C8 *liveName
) {
	SPReadCreatedCount count{};
	const Allocator counted = { .ptr = &count, .alloc = spReadCreatedAlloc, .free = spReadCreatedFree };
	SPFile created{};

	if(!Test_assert(t, createdName, SPFile_create(flags, &counted, &created, &t->err)))
		return;

	const DLEntryStream *streamsBefore = created.names.entryStreams.ptr;
	const CharString *stringsBefore = created.names.entryStrings.ptr;
	const U8 *cacheBefore = created.names.cache.ptr;
	U64 readOff = 0;
	Error err = Error_none();
	const Bool refused =
		!SPFile_read(stream, &readOff, false, &counted, &created, &err) &&
		err.genericError == EGenericError_InvalidParameter && err.paramId == 4 && err.errorSubId == 1;

	if(!Test_assert(t, refusedName, refused)) {
		//The red run saves the leak: how many allocations the accepted read left standing
		CharString report = CharString_createNull();

		if(CharString_format(&counted, &report, NULL, "live allocations standing after the read: %" PRIi64, count.live)) {
			Test_print(t, report.ptr);
			CharString_free(&report, &counted);
		}
	}

	Test_assert(t, untouchedName,
		created.names.entryStreams.ptr == streamsBefore &&
		created.names.entryStrings.ptr == stringsBefore &&
		created.names.cache.ptr == cacheBefore
	);

	//The caller frees the created file; every allocation it made has to be back
	SPFile_free(&created, &counted);
	Test_assert(t, liveName, count.live == 0);
}

extern "C" void Test_SPReadIntoCreated(Test *t) {
	Test_setModule(t, "SPFile: a read into a created file is refused and leaves it usable");

	//A valid empty pipeline file to read in, built and written with the suite allocator
	SPFile src{};
	StreamRef *stream = NULL;
	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	U64 writeOff = 0;
	Bool setup = true;

	setup &= Test_assert(t, "createSource", SPFile_create(ESPSettingsFlags_None, t->alloc, &src, &t->err));
	setup &= Test_assert(t, "finalizeSource", SPFile_finalize(&src, t->alloc, &t->err));
	setup &= Test_assert(t, "sourceStream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err));
	setup &= Test_assert(t, "writeSource", SPFile_write(&src, t->alloc, stream, &writeOff, &t->err));

	if(!setup)
		goto clean;

	//The same read into a normally created file and into a CreateNoReserve file

	spReadCreatedRow(t, stream, ESPSettingsFlags_None,
		"reserveCreate", "readRefused", "createdUntouched", "liveZeroAfterFree"
	);

	spReadCreatedRow(t, stream, ESPSettingsFlags_CreateNoReserve,
		"noReserveCreate", "noReserveReadRefused", "noReserveCreatedUntouched", "noReserveLiveZeroAfterFree"
	);

clean:
	SPFile_free(&src, t->alloc);
	RefPtr_dec(&stream);
}
