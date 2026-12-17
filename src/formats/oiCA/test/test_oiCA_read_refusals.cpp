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

//Allocator wrapper that fails with its own subId once armed; the state lives in the caller's local struct

struct AddFailState {
	const Allocator *base;
	Bool fail;
	U32 subId;
};

extern "C" {

static Bool AddFail_alloc(void *state, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	AddFailState *st = (AddFailState*) state;

	if(st->fail)
		retError(clean, Error_outOfMemory(st->subId, "AddFail_alloc() injected failure"));

	gotoIfError3(clean, st->base->alloc(st->base->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void AddFail_free(void *state, Buffer buf) {
	AddFailState *st = (AddFailState*) state;
	st->base->free(st->base->ptr, buf);
}

}

//A refused CAFile_add must leave the rows, the DL entries, the folder counts and the version untouched,
// and a later add with the allocator disarmed must succeed

extern "C" void Test_CAAddRollback(Test *t) {

	Test_setModule(t, "CAFile_add refusal rollback");

	const Allocator *base = t->alloc;
	AddFailState st = { base, false, 0 };
	const Allocator failAlloc = { &st, AddFail_alloc, AddFail_free };

	CAFile ca{};
	CAHandle hD = CAHandle_Invalid;
	Error err = Error_none();

	//files list has room (capacity 4) but the content list is exactly full (capacity 3)

	{
		if(!Test_assert(t, "file refusal setup", CAFile_create(&kCASettings, 2, 2, base, &ca, &t->err)))
			return;

		CharString nD = CharString_createRefCStrConst("d");
		CharString nE = CharString_createRefCStrConst("e");
		CharString nA = CharString_createRefCStrConst("a");
		CharString nF = CharString_createRefCStrConst("f");
		CharString nB = CharString_createRefCStrConst("b");

		if(!Test_assert(t, "file refusal setup",
			(hD = CAFile_addFolder(&ca, CAHandle_Root, &nD, base, &t->err)) != CAHandle_Invalid &&
			CAFile_addFile(&ca, hD, &nE, 0, base, &t->err) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nA, 0, base, &t->err) != CAHandle_Invalid &&
			CAFile_addFile(&ca, hD, &nF, 0, base, &t->err) != CAHandle_Invalid
		))
			goto clean;

		st.subId = 1;
		st.fail = true;
		Bool refused = CAFile_addFile(&ca, CAHandle_Root, &nB, 0, &failAlloc, &err) == CAHandle_Invalid;
		st.fail = false;

		Test_assert(t, "file refusal outOfMemory id", refused && err.genericError == EGenericError_OutOfMemory &&
			err.paramId == 0 && err.errorSubId == 1
		);

		Test_assert(t, "file refusal rows and entries unchanged",
			ca.files.length == 3 && DLFile_entryCount(&ca.content) == 3 && DLFile_entryCount(&ca.names) == 5
		);

		Test_assert(t, "file refusal parent counts unchanged",
			ca.folders.ptr[0].fileCount == 1 && ca.folders.ptr[0].fileOffset == 2 &&
			ca.folders.ptr[1].fileCount == 2 && ca.folders.ptr[1].fileOffset == 0
		);

		Test_assert(t, "file refusal version unchanged", CAFile_version(&ca) == 4);
		Test_assert(t, "file refusal later add succeeds",
			CAFile_addFile(&ca, CAHandle_Root, &nB, 0, &failAlloc, &t->err) != CAHandle_Invalid
		);

		CAFile_free(&ca, base);
	}

	//names list is exactly full (capacity 5) while files and content still have room

	{
		if(!Test_assert(t, "name refusal setup", CAFile_create(&kCASettings, 2, 2, base, &ca, &t->err)))
			goto clean;

		CharString nD = CharString_createRefCStrConst("d");
		CharString nA = CharString_createRefCStrConst("a");
		CharString nB = CharString_createRefCStrConst("b");
		CharString nC = CharString_createRefCStrConst("c");
		CharString nE = CharString_createRefCStrConst("e");

		if(!Test_assert(t, "name refusal setup",
			(hD = CAFile_addFolder(&ca, CAHandle_Root, &nD, base, &t->err)) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nA, 0, base, &t->err) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nB, 0, base, &t->err) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nC, 0, base, &t->err) != CAHandle_Invalid
		))
			goto clean;

		st.subId = 2;
		st.fail = true;
		Bool refused = CAFile_addFile(&ca, CAHandle_Root, &nE, 0, &failAlloc, &err) == CAHandle_Invalid;
		st.fail = false;

		Test_assert(t, "name refusal outOfMemory id", refused && err.genericError == EGenericError_OutOfMemory &&
			err.paramId == 0 && err.errorSubId == 2
		);

		Test_assert(t, "name refusal rows and entries unchanged",
			ca.files.length == 3 && DLFile_entryCount(&ca.content) == 3 && DLFile_entryCount(&ca.names) == 5
		);

		Test_assert(t, "name refusal parent counts unchanged",
			ca.folders.ptr[0].fileCount == 3 && ca.folders.ptr[0].fileOffset == 0
		);

		Test_assert(t, "name refusal version unchanged", CAFile_version(&ca) == 4);
		Test_assert(t, "name refusal later add succeeds",
			CAFile_addFile(&ca, CAHandle_Root, &nE, 0, &failAlloc, &t->err) != CAHandle_Invalid
		);

		CAFile_free(&ca, base);
	}

	//first child folder in a non-root folder while the names list is exactly full

	{
		if(!Test_assert(t, "folder refusal setup", CAFile_create(&kCASettings, 2, 2, base, &ca, &t->err)))
			goto clean;

		CharString nD = CharString_createRefCStrConst("d");
		CharString nA = CharString_createRefCStrConst("a");
		CharString nB = CharString_createRefCStrConst("b");
		CharString nC = CharString_createRefCStrConst("c");
		CharString nX = CharString_createRefCStrConst("x");

		if(!Test_assert(t, "folder refusal setup",
			(hD = CAFile_addFolder(&ca, CAHandle_Root, &nD, base, &t->err)) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nA, 0, base, &t->err) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nB, 0, base, &t->err) != CAHandle_Invalid &&
			CAFile_addFile(&ca, CAHandle_Root, &nC, 0, base, &t->err) != CAHandle_Invalid
		))
			goto clean;

		st.subId = 3;
		st.fail = true;
		Bool refused = CAFile_addFolder(&ca, hD, &nX, &failAlloc, &err) == CAHandle_Invalid;
		st.fail = false;

		Test_assert(t, "folder refusal outOfMemory id", refused && err.genericError == EGenericError_OutOfMemory &&
			err.paramId == 0 && err.errorSubId == 3
		);

		Test_assert(t, "folder refusal rows and entries unchanged",
			ca.files.length == 3 && DLFile_entryCount(&ca.content) == 3 && DLFile_entryCount(&ca.names) == 5 &&
			ca.folders.length == 2
		);

		Test_assert(t, "folder refusal parent counts unchanged",
			ca.folders.ptr[1].dirCount == 0 && ca.folders.ptr[1].dirOffset == 0
		);

		Test_assert(t, "folder refusal version unchanged", CAFile_version(&ca) == 4);
		Test_assert(t, "folder refusal later add succeeds",
			CAFile_addFolder(&ca, hD, &nX, &failAlloc, &t->err) != CAHandle_Invalid
		);

		CAFile_free(&ca, base);
	}

clean:
	CAFile_free(&ca, base);
}
