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
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_file.h"
	#include "formats/oiCA/ca_props.h"
	#include "types/test/test.h"
	#include "types/container/test/basic_alloc.h"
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

typedef struct CAReadFailAlloc {
	const Allocator *alloc;
	U64 calls, live, failAt;
} CAReadFailAlloc;

static Bool CAReadFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	CAReadFailAlloc *state = (CAReadFailAlloc*) allocator;

	if(++state->calls == state->failAt)
		retError(clean, Error_outOfMemory(0, "CAReadFail_alloc() injected allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void CAReadFail_free(void *allocator, Buffer buffer) {
	CAReadFailAlloc *state = (CAReadFailAlloc*) allocator;
	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

//Builds an archive with a few files holding data and writes it to a new stream

static Bool Test_caFailArchive(Test *t, const RefPtrType *memType, StreamRef **streamOut) {

	CAFile ca{};
	U64 off = 0;
	Bool ok = false;
	StreamRef *stream = NULL;

	if(!Test_assert(t, "create", CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)))
		return false;

	static const C8 *const fileNames[] = { "f0", "f1", "f2" };

	for(U64 i = 0; i < 3; ++i) {

		CharString name = CharString_createRefCStrConst(fileNames[i]);
		Buffer data = Buffer_createRefConst("abcdefghijklmnop", 16);

		if(!Test_assert(t, "add", CAFile_addFile(&ca, CAHandle_Root, &name, 0, t->alloc, &t->err) != CAHandle_Invalid))
			goto clean;

		if(!Test_assert(t, "data", CAFile_setData(&ca, CAHandle_makeFile(i), t->alloc, &data, &t->err)))
			goto clean;
	}

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, memType, &stream, &t->err)))
		goto clean;

	if(!Test_assert(t, "write", CAFile_write(&ca, NULL, stream, &off, t->alloc, &t->err)))
		goto clean;

	ok = true;
	*streamOut = stream;

clean:
	CAFile_free(&ca, t->alloc);
	return ok;
}

//Every allocation from the first one after CAFile_create on must refuse the read, zero the output.
//The clean path frees the half built archive (ca_file.h: CAFile_read frees caFile on failure).

extern "C" void Test_CAReadFailAfterCreate(Test *t) {

	Test_setModule(t, "CAFile_read allocation failure");

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	StreamRef *stream = NULL;
	CAReadFailAlloc state = { .alloc = t->alloc, .failAt = U64_MAX };
	const Allocator alloc = { .ptr = &state, .alloc = CAReadFail_alloc, .free = CAReadFail_free };
	Error err = Error_none();
	CAFile result{};
	Bool ok = false;
	U64 total = 0;

	if(!Test_assert(t, "archive", Test_caFailArchive(t, &memType, &stream)))
		return;

	//Counting run: never fails, records every allocation size and the total count
	ok = CAFile_read(stream, NULL, 0, NULL, &alloc, &result, &err);

	CAFile_free(&result, &alloc);

	Test_assert(t, "counting read", ok && !state.live);

	total = state.calls;

	for(U64 k = 1; k <= total; ++k) {

		state.failAt = k;
		state.calls = 0;
		state.live = 0;
		err = Error_none();

		ok = CAFile_read(stream, NULL, 0, NULL, &alloc, &result, &err);

		Test_assert(t, "refusal after create", !ok && err.genericError == EGenericError_OutOfMemory &&
			!result.folders.ptr && !result.files.ptr && !result.names.entryStreams.ptr &&
			!result.content.entryStreams.ptr && !state.live && AtomicI64_load(&stream->refCount) == 1
		);

		CAFile_free(&result, &alloc);
	}

	RefPtr_dec(&stream);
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

clean:
	CAFile_free(&ca, t->alloc);
	RefPtr_dec(&stream);
	Buffer_free(&file, t->alloc);
}
