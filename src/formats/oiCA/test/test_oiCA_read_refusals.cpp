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

//formats/oiCA/test/test_oiCA_read_refusals.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_combine.h"
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_file.h"
	#include "formats/oiCA/ca_lookup.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

//Copies the archive, patches one byte or appends trailing zero bytes, reads it back and returns the read result

static Bool Test_caReadPatched(Test *t, const Buffer file, U64 off, U8 value, U64 extra, Error *err) {

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	const U64 size = Buffer_length(file);
	CAFile result{};
	StreamRef *stream = NULL;
	Buffer copy = Buffer_createNull();
	Bool ok = false;

	if(!Test_assert(t, "copy", Buffer_createEmptyBytes(size + extra, t->alloc, &copy, &t->err)))
		return false;

	Buffer_memcpy(Buffer_createRef(copy.ptrNonConst, size), Buffer_createRefConst(file.ptr, size));
	if(off != U64_MAX)
		copy.ptrNonConst[off] = value;

	if(!Test_assert(t, "stream", MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(copy.ptr, size + extra), 0, 0, EMemoryStreamFlags_None, &memType, &stream, &t->err
	)))
		goto clean;

	ok = CAFile_read(stream, NULL, 0, NULL, t->alloc, &result, err);

clean:
	RefPtr_dec(&stream);
	Buffer_free(&copy, t->alloc);
	CAFile_free(&result, t->alloc);

	return ok;
}

//Names oiDL at 16 (flags 17, count 20), content oiDL at 48 (flags 49, count 52)

static const struct {
	const C8 *name;
	U64 off;
	U8 value;
	U64 extra;
	EGenericError g;
	U32 p, s;
} rows[] = {
	{ "extra data", U64_MAX, 0, 16, EGenericError_InvalidState, 0, 1 },
	{ "names count", 20, 3, 0, EGenericError_InvalidState, 0, 3 },
	{ "content count", 52, 0, 0, EGenericError_InvalidState, 0, 4 },
	{ "names type", 17, 0, 0, EGenericError_InvalidState, 0, 5 },
	{ "content type", 49, 2, 0, EGenericError_InvalidState, 0, 6 },
};

//Counts every allocation made through the inner allocator and keeps the live count

typedef struct LiveAllocCounter {
	const Allocator *inner;
	U64 live;
} LiveAllocCounter;

static Bool LiveAllocCounter_alloc(void *ptr, U64 length, Buffer *output, Error *e_rr) {

	LiveAllocCounter *counter = (LiveAllocCounter*) ptr;
	Bool ok = counter->inner->alloc(counter->inner->ptr, length, output, e_rr);

	if(ok)
		++counter->live;

	return ok;
}

static void LiveAllocCounter_free(void *ptr, Buffer buf) {
	LiveAllocCounter *counter = (LiveAllocCounter*) ptr;
	counter->inner->free(counter->inner->ptr, buf);
	--counter->live;
}

//Both archives hold the longest allowed name (96 chars, .bin) with unequal data, so the conflict is real;
//the generated name-1.bin exceeds the maximum, CAFile_add refuses it and the combine fails

static void Test_caRenameRefusalLeak(Test *t) {

	CAFile ca{};
	CAFile cb{};
	CAFile c{};
	CAHandle hA = CAHandle_Invalid;
	CAHandle hB = CAHandle_Invalid;
	LiveAllocCounter counter{};
	Allocator alloc{};
	oxc::String nameA(alloc);
	oxc::String nameB(alloc);
	oxc::Buffer dataA(alloc);
	oxc::Buffer dataB(alloc);
	C8 longName[CAFile_maxFileNameSize + 1];
	Error err = Error_none();

	counter.inner = t->alloc;
	alloc.ptr = &counter;
	alloc.alloc = LiveAllocCounter_alloc;
	alloc.free = LiveAllocCounter_free;

	for(U64 i = 0; i < CAFile_maxFileNameSize - 4; ++i)
		longName[i] = 'n';

	longName[CAFile_maxFileNameSize - 4] = '.';
	longName[CAFile_maxFileNameSize - 3] = 'b';
	longName[CAFile_maxFileNameSize - 2] = 'i';
	longName[CAFile_maxFileNameSize - 1] = 'n';
	longName[CAFile_maxFileNameSize] = '\0';

	if(!Test_assert(t, "Rename refusal: create",
		CAFile_create(&kCASettings, 2, 2, &alloc, &ca, &t->err) &&
		CAFile_create(&kCASettings, 2, 2, &alloc, &cb, &t->err)
	))
		goto clean;

	if(!Test_assert(t, "Rename refusal: names",
		nameA.createCopy(longName, &t->err) && nameB.createCopy(longName, &t->err)
	))
		goto clean;

	if(!Test_assert(t, "Rename refusal: data",
		dataA.createEmptyBytes(64, &t->err) && dataB.createEmptyBytes(64, &t->err)
	))
		goto clean;

	for(U64 i = 0; i < 64; ++i) {
		dataA.handle().ptrNonConst[i] = (U8) i;
		dataB.handle().ptrNonConst[i] = (U8) i + 128;
	}

	hA = CAFile_addFile(&ca, CAHandle_Root, &nameA.handle(), 0, &alloc, &t->err);
	hB = CAFile_addFile(&cb, CAHandle_Root, &nameB.handle(), 0, &alloc, &t->err);

	if(!Test_assert(t, "Rename refusal: add",
		hA != CAHandle_Invalid && hB != CAHandle_Invalid &&
		CAFile_setData(&ca, hA, &alloc, &dataA.handle(), &t->err) &&
		CAFile_setData(&cb, hB, &alloc, &dataB.handle(), &t->err)
	))
		goto clean;

	if(!Test_assert(t, "Rename refusal: combine refused",
		!CAFile_combine(&ca, &cb, EArchiveCombineMode_Rename, EArchiveCombineFlags_None, &alloc, &c, &err)
	))
		goto clean;

	Test_assert(t, "Rename refusal: source archives survive",
		CAFile_resolveFile(&ca, oxc::StringView(longName).handle()) != CAHandle_Invalid &&
		CAFile_resolveFile(&cb, oxc::StringView(longName).handle()) != CAHandle_Invalid
	);

	CAFile_free(&ca, &alloc);
	CAFile_free(&cb, &alloc);

	Test_assert(t, "Rename refusal: live count is 0", counter.live == 0);

clean:
	CAFile_free(&ca, &alloc);
	CAFile_free(&cb, &alloc);
}

extern "C" void Test_CAReadRefusals(Test *t) {

	Test_setModule(t, "CAFile_read refusal ids");

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	CAFile ca{};
	StreamRef *stream = NULL;
	Buffer file = Buffer_createNull();
	U64 off = 0;
	const MemoryStream *ms = NULL;
	U64 size = 0;

	if(!Test_assert(t, "create", CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)))
		return;

	CharString name = CharString_createRefCStrConst("a");

	if(!Test_assert(t, "add", CAFile_addFile(&ca, CAHandle_Root, &name, 0, t->alloc, &t->err) != CAHandle_Invalid))
		goto clean;

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &stream, &t->err)))
		goto clean;

	if(!Test_assert(t, "write", CAFile_write(&ca, NULL, stream, &off, t->alloc, &t->err)))
		goto clean;

	ms = RefPtr_data(stream, MemoryStream);
	size = ms->parent.size;
	if(!Test_assert(t, "copy", Buffer_createEmptyBytes(size, t->alloc, &file, &t->err)))
		goto clean;

	Buffer_memcpy(Buffer_createRef(file.ptrNonConst, size), Buffer_createRefConst(ms->data.ptr, size));

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
		Error err = Error_none();
		Test_assert(t, rows[i].name, !Test_caReadPatched(t, file, rows[i].off, rows[i].value, rows[i].extra, &err) &&
			err.genericError == rows[i].g && err.paramId == rows[i].p && err.errorSubId == rows[i].s
		);
	}

	Test_caRenameRefusalLeak(t);

clean:
	CAFile_free(&ca, t->alloc);
	RefPtr_dec(&stream);
	Buffer_free(&file, t->alloc);
}
