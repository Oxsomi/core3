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

//formats/oiSP/test/test_oiSP_write_names.cpp

//The writer refuses the names its reader refuses before any byte is written; 32767-byte names still round trip.

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiSP/sp_file.h"
	#include "formats/oiDL/dl_file.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Build an SPFile holding the given names, so a write refusal is not another error
static Bool SPWriteName_build(Test *t, SPFile *sp, CharString *names, U64 count) {

	if(!Test_assert(t, "create", SPFile_create(ESPSettingsFlags_None, t->alloc, sp, &t->err)))
		return false;

	U32 id = U32_MAX;

	for(U64 i = 0; i < count; ++i)
		if(!Test_assert(t, "addString", SPFile_addString(sp, &names[i], t->alloc, &id, &t->err)))
			return false;

	return true;
}

static void SPWriteName_refuse(Test *t, const C8 *row, SPFile *sp, U32 paramId, U32 errorSubId) {

	U64 off = 16;
	Error err = Error_none();
	const Bool ok = SPFile_write(sp, t->alloc, NULL, &off, &err);

	Test_assert(t, row,
		!ok && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == paramId && err.errorSubId == errorSubId && off == 16
	);
}

static void SPWriteName_refuseStream(Test *t, const C8 *row, SPFile *sp, U32 paramId, U32 errorSubId) {

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *stream = NULL;

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		return;

	U64 off = 16;
	Error err = Error_none();
	const Bool ok = SPFile_write(sp, t->alloc, stream, &off, &err);
	const U64 size = RefPtr_data(stream, OxStream)->size;

	RefPtr_dec(&stream);

	Test_assert(t, row,
		!ok && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == paramId && err.errorSubId == errorSubId && off == 16 && size == 0
	);
}

extern "C" void Test_SPWriteNameLimits(Test *t) {

	Test_setModule(t, "SPFile: the writer refuses the names the reader refuses");

	//C++ refuses a goto that crosses a declaration, so every local is declared up front

	C8 longName[32768];
	C8 shortName[32767];
	C8 multiName[32768];
	C8 manyName[32767];
	CharString entry = CharString_createNull();
	SPFile sp{};
	SPFile readBack{};
	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *stream = NULL;
	U64 off = 0;
	U64 readOff = 0;
	Bool manyAdded = true;

	for(U64 i = 0; i < sizeof(longName); ++i)
		longName[i] = 'a';

	for(U64 i = 0; i < sizeof(shortName); ++i)
		shortName[i] = 'b';

	for(U64 i = 0; i < sizeof(multiName); i += 2) {
		multiName[i] = (C8) 0xC3;
		multiName[i + 1] = (C8) 0xA9;
	}

	//A name of 32768 encoded bytes is refused, size mode and into a stream, before any byte is written

	entry = CharString_createRefSizedConst(longName, sizeof(longName), false);

	if(!Test_assert(t, "build long", SPWriteName_build(t, &sp, &entry, 1)))
		goto clean;

	SPWriteName_refuse(t, "name32768RefusedSize", &sp, 1, 0);
	SPWriteName_refuseStream(t, "name32768RefusedStream", &sp, 1, 0);

	SPFile_free(&sp, t->alloc);

	//A name of 32767 encoded bytes is under the limit and has to round trip

	entry = CharString_createRefSizedConst(shortName, sizeof(shortName), false);

	if(!Test_assert(t, "build short", SPWriteName_build(t, &sp, &entry, 1)))
		goto clean;

	if(!Test_assert(t, "stream short", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		goto clean;

	off = 0;

	if(!Test_assert(t, "write short", SPFile_write(&sp, t->alloc, stream, &off, &t->err)))
		goto clean;

	SPFile_free(&sp, t->alloc);

	if(Test_assert(t, "read short", SPFile_read(stream, &readOff, false, t->alloc, &readBack, &t->err))) {

		Test_assert(t, "name32767WritesAndReadsBack",
			readBack.names.entryStrings.length == 1 &&
			CharString_length(readBack.names.entryStrings.ptr[0]) == 32767
		);

		SPFile_free(&readBack, t->alloc);
	}

	RefPtr_dec(&stream);

	//The cap counts encoded bytes: 16384 two-byte code points are 32768 bytes and refused

	entry = CharString_createRefSizedConst(multiName, sizeof(multiName), false);

	if(!Test_assert(t, "build multi", SPWriteName_build(t, &sp, &entry, 1)))
		goto clean;

	SPWriteName_refuse(t, "multiByteName32768BytesRefused", &sp, 1, 0);

	SPFile_free(&sp, t->alloc);

	//Many legal names that together exceed the small-entry cache are refused as a set

	if(!Test_assert(t, "create many", SPFile_create(ESPSettingsFlags_None, t->alloc, &sp, &t->err)))
		goto clean;

	for(U64 i = 0; i < 33 && manyAdded; ++i) {

		U32 id = U32_MAX;

		for(U64 j = 0; j < sizeof(manyName); ++j)
			manyName[j] = 'x';

		manyName[0] = (C8) ('A' + i % 26);
		manyName[1] = (C8) ('A' + i / 26);

		entry = CharString_createRefSizedConst(manyName, sizeof(manyName), false);

		manyAdded = SPFile_addString(&sp, &entry, t->alloc, &id, &t->err);
	}

	Test_assert(t, "addString many", manyAdded);

	if(!manyAdded)
		goto clean;

	Test_assert(t, "manyNamesPastCache", !DLFile_canReadFullyLoaded(&sp.names));

	SPWriteName_refuse(t, "manyNamesPastCacheRefused", &sp, 2, 0);

	SPFile_free(&sp, t->alloc);

clean:
	SPFile_free(&sp, t->alloc);
}
