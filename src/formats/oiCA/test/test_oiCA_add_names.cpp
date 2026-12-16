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

//formats/oiCA/test/test_oiCA_add_names.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_file.h"
	#include "formats/oiCA/ca_lookup.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

//Writes ca to a fresh memory stream and copies the written bytes into out

static Bool Test_caWriteCopy(CAFile *ca, const Allocator *alloc, Buffer *out, Error *e_rr) {

	StreamRef *stream = NULL;
	const RefPtrType memType = MemoryStream_makeType(alloc);

	if(!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &stream, e_rr))
		return false;

	U64 off = 0;
	Bool ok = CAFile_write(ca, NULL, stream, &off, alloc, e_rr);
	const MemoryStream *ms = RefPtr_data(stream, MemoryStream);
	U64 size = ms->parent.size;
	ok = ok && Buffer_createEmptyBytes(size, alloc, out, e_rr);

	if(ok)
		Buffer_memcpy(Buffer_createRef(out->ptrNonConst, size), Buffer_createRefConst(ms->data.ptr, size));
	RefPtr_dec(&stream);
	return ok;
}

//Names that are not valid UTF-8 are refused by add and rename, and a refused name leaves the archive as it was

static const struct { const C8 *name; Bool folder; EGenericError g; U32 p, s; } rows[] = {
	{ "addFolder refuses invalid utf8", true, EGenericError_InvalidParameter, 2, 1 },
	{ "rename refuses invalid utf8", false, EGenericError_InvalidParameter, 3, 1 },
};

static Bool Test_caRefuseName(CAFile *ca, CAHandle file, CharString *bad, Bool folder, const Allocator *alloc, Error *err) {
	if(folder)
		return CAFile_addFolder(ca, CAHandle_Root, bad, alloc, err) == CAHandle_Invalid;
	return !CAFile_rename(ca, file, alloc, bad, err);
}

extern "C" void Test_CAAddNames(Test *t) {

	Test_setModule(t, "CAFile_add name refusals");

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	CAFile ca{}, read{};
	CharString bad = CharString_createNull(), name = CharString_createNull(), good = CharString_createRefCStrConst("a.txt");
	Buffer before = Buffer_createNull(), after = Buffer_createNull();
	StreamRef *stream = NULL;

	if(!Test_assert(t, "create", CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)))
		return;

	CAHandle file = CAFile_addFile(&ca, CAHandle_Root, &good, 0, t->alloc, &t->err);

	if(!Test_assert(t, "add a.txt", file != CAHandle_Invalid))
		goto clean;

	if(!Test_assert(t, "write valid archive", Test_caWriteCopy(&ca, t->alloc, &before, &t->err)))
		goto clean;

	bad = CharString_createRefCStrConst("caf\xE9");

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
		Error err = Error_none();
		Test_assert(t, rows[i].name, Test_caRefuseName(&ca, file, &bad, rows[i].folder, t->alloc, &err) &&
			err.genericError == rows[i].g && err.paramId == rows[i].p && err.errorSubId == rows[i].s
		);
	}

	if(!Test_assert(t, "write after refusal", Test_caWriteCopy(&ca, t->alloc, &after, &t->err)))
		goto clean;

	if(!Test_assert(t, "refusal keeps written bytes", Buffer_eq(before, after)))
		goto clean;

	name = CAFile_getName(&ca, file);
	if(!Test_assert(t, "rename refusal keeps old name", CharString_equalsCStringSensitive(&name, "a.txt")))
		goto clean;

	if(!MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(before.ptr, Buffer_length(before)), 0, 0, EMemoryStreamFlags_None, &memType, &stream, &t->err
	))
		goto clean;

	if(!Test_assert(t, "valid archive reads back", CAFile_read(stream, NULL, 0, NULL, t->alloc, &read, &t->err)))
		goto clean;

	name = CAFile_getName(&read, CAFile_resolve(&read, CharString_createRefCStrConst("a.txt")));

	if(!Test_assert(t, "read back keeps name and counts",
		read.files.length == 1 && read.folders.length == 1 && CharString_equalsCStringSensitive(&name, "a.txt")
	))
		goto clean;

clean:
	CAFile_free(&ca, t->alloc);
	CAFile_free(&read, t->alloc);
	Buffer_free(&before, t->alloc);
	Buffer_free(&after, t->alloc);
	RefPtr_dec(&stream);
}
