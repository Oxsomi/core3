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

//formats/oiDL/test/test_oiDL_cache_stream.cpp

//memory_stream.hpp leads so the wrapper discipline holds; <stdlib.h> must first appear at global
// scope, since the vec4.h chain would otherwise pull it into the namespace block below
#include "types/container/memory_stream.hpp"
#include <stdlib.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/buffer_base.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "formats/oiDL/dl_file.h"
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiDL/dl_list.h"
	#include "formats/oiDL/dl_load.h"
}}

using namespace oxc::c;

extern "C" const DLSettings kSettingsData;
extern "C" const DLSettings kSettingsStr;

//Every byte pattern below is laid by hand from the oiDL API docs, including the documented
// zero-fill gap rule; nothing is derived by calling the functions under test

static const U8 kEntry0Bytes[4] = { 0x11, 0x22, 0x33, 0x44 };
static const U8 kEntry1Bytes[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
static const U8 kEntry2Bytes[1] = { 0x01 };
static const U8 kSrc10Bytes[10] = { 0xA5, 0xB6, 0xC7, 0xD8, 0xE9, 0xF0, 0x01, 0x23, 0x45, 0x67 };
static const U8 kGapExpectedBytes[104] = {
	0x11, 0x22, 0x33, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0xDE, 0xAD, 0xBE, 0xEF
};
static const U8 kTruncTailBytes[4] = { 0x01, 0x23, 0x45, 0x67 };
static const U8 kHelloBytes[11] = { 0x68, 0x65, 0x6C, 0x6C, 0x6F, 0x20, 0x77, 0x6F, 0x72, 0x6C, 0x64 };

//An allocator that always fails, simulating the process being out of memory
// (the pattern from test_types_container_log_oom.c)

//The callbacks are stored in the C Allocator struct, so they carry C language linkage

extern "C" {

static Bool failingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {
	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, Error_outOfMemory(0, "failingAlloc() simulated OOM"));

clean:
	return s_uccess;
}

static void failingFree(void *allocator, Buffer buf) {
	(void) allocator;
	(void) buf;
}

}

//A read-only MemoryStream holding the given hand laid bytes, like buildMemoryStream in
// test_oiDL_streams.c but with distinct content per entry instead of one fill byte

static Bool buildByteStream(
	Test *t,
	const U8 *bytes,
	const U64 len,
	const RefPtrType *type,
	MemoryStreamRef **stream
) {
	Error err = Error_none();
	*stream = NULL;

	Buffer buf = Buffer_createNull();

	if (!Buffer_createEmptyBytes(len, t->alloc, &buf, &err))
		return false;

	if (len)
		Buffer_memcpy(buf, Buffer_createRefConst(bytes, len));

	if (!MemoryStream_createFromBuffer(&buf, EMemoryStreamFlags_None, type, stream, &err)) {
		Buffer_free(&buf, t->alloc);
		return false;
	}

	return true;
}

//A list of count entries with no streams, for rows that must fail before the list is moved into a file

static Bool buildNullStreamList(Test *t, ListDLEntryStream *list, U64 count) {
	Error err = Error_none();
	*list = ListDLEntryStream{ };

	for (U64 i = 0; i < count; ++i) {

		DLEntryStream entry = { };

		if (!ListDLEntryStream_pushBack(list, entry, t->alloc, &err))
			return false;
	}

	return true;
}

//A write cursor over a fresh empty writable+resizable stream, the destination loadStream writes into

static Bool buildWriteCursor(Test *t, const RefPtrType *type, MemoryStreamRef **stream, StreamCursor *cursor) {
	Error err = Error_none();

	*stream = NULL;
	*cursor = StreamCursor{ };

	if (!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, type, stream, &err))
		return false;

	if (!StreamCursor_create(*stream, 0, true, t->alloc, cursor, &err)) {
		RefPtr_dec(stream);
		*stream = NULL;
		return false;
	}

	return true;
}

//Read size bytes from a stream into a fresh buffer with a read cursor, for comparing against the
// hand laid expectations. Takes no ownership of the stream.

static Bool readStreamBytes(Test *t, StreamRef *stream, U64 size, Buffer *output) {
	Error err = Error_none();
	StreamCursor rc = { };
	Bool ok = false;

	*output = Buffer_createNull();

	if (!StreamCursor_create(stream, 0, false, t->alloc, &rc, &err))
		return false;

	if (!Buffer_createUninitializedBytes(size, t->alloc, output, &err)) {
		StreamCursor_close(&rc, t->alloc);
		return false;
	}

	ok = StreamCursor_read(&rc, *output, 0, 0, size, false, t->alloc, &err);

	StreamCursor_close(&rc, t->alloc);

	return ok;
}

//A file with three stream entries for the load rows; streams[] aliases the file's streams on
// success and is NULL on failure, and a fourth shrunk entry sits at the exact-limit index

static Bool buildThreeEntryFile(Test *t, const RefPtrType *type, DLFile *f, MemoryStreamRef **streams) {
	Error err = Error_none();
	ListDLEntryStream list = { };
	DLEntryStream entry = { };

	*f = DLFile{ };
	streams[0] = streams[1] = streams[2] = NULL;

	if (!buildByteStream(t, kEntry0Bytes, 4, type, &streams[0]))
		goto fail;

	if (!buildByteStream(t, kEntry1Bytes, 4, type, &streams[1]))
		goto fail;

	if (!buildByteStream(t, kEntry2Bytes, 1, type, &streams[2]))
		goto fail;

	entry.stream = streams[0];
	entry.len = 4;

	if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err))
		goto fail;

	entry.stream = streams[1];

	if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err))
		goto fail;

	entry.stream = streams[2];
	entry.len = 1;

	if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err))
		goto fail;

	//Fourth entry aliases entry 0, then shrink to three; a shrink never clears the dropped slots.
	entry.stream = streams[0];
	entry.len = 4;

	if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err))
		goto fail;

	if (!ListDLEntryStream_resize(&list, 3, t->alloc, &err))
		goto fail;

	if (!DLFile_createStreamList(&kSettingsData, &list, t->alloc, f, &err))
		goto fail;

	return true;

fail:
	RefPtr_dec(&streams[0]);
	RefPtr_dec(&streams[1]);
	RefPtr_dec(&streams[2]);
	ListDLEntryStream_free(&list, t->alloc);
	DLFile_free(f, t->alloc);
	return false;
}

//Load entry i of a file with no cache at offset 0 into a fresh write stream and read the bytes
// back, so a row can compare the result against a hand laid table in one assert

static Bool loadStreamToBytes(Test *t, const DLFile *f, U64 i, Buffer *output) {
	Error err = Error_none();
	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *ws = NULL;
	StreamCursor wc = { };
	Bool ok = false;

	*output = Buffer_createNull();

	if (!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &ws, &err))
		return false;

	if (!StreamCursor_create(ws, 0, true, t->alloc, &wc, &err)) {
		RefPtr_dec(&ws);
		return false;
	}

	ok = DLFile_loadStream(f, i, Buffer_createNull(), &wc, 0, t->alloc, &err);

	StreamCursor_close(&wc, t->alloc);

	if (ok)
		ok = readStreamBytes(t, ws, RefPtr_data(ws, MemoryStream)->parent.size, output);

	RefPtr_dec(&ws);

	return ok;
}

void Test_DLCacheStreamInitCache(Test *t) {
	Error err = Error_none();

	Test_setModule(t, "DLFile_initCache");

	{                                        //size 0 reserves the documented default of 1MiB
		DLFile f = { };

		if (!DLFile_initCache(&f, 0, t->alloc, &err)) {
			Test_assert(t, "initCache(0) ok", false);
			goto cleanDefault;
		}

		Test_assert(t, "default cache is 1MiB", Buffer_length(f.cache) == 1 * MIBI);
		Test_assert(t, "cache is allocated", f.cache.ptr != NULL);

	cleanDefault:
		DLFile_free(&f, t->alloc);
	}

	{                                        //a normal size allocates exactly that many bytes
		DLFile f = { };

		if (!DLFile_initCache(&f, 4096, t->alloc, &err)) {
			Test_assert(t, "initCache(4096) ok", false);
			goto cleanExact;
		}

		Test_assert(t, "cache length 4096", Buffer_length(f.cache) == 4096);

	cleanExact:
		DLFile_free(&f, t->alloc);
	}

	{                                        //edge size 1
		DLFile f = { };

		if (!DLFile_initCache(&f, 1, t->alloc, &err)) {
			Test_assert(t, "initCache(1) ok", false);
			goto cleanOne;
		}

		Test_assert(t, "cache length 1", Buffer_length(f.cache) == 1);

	cleanOne:
		DLFile_free(&f, t->alloc);
	}

	{                                        //U64_MAX fails InvalidParameter and allocates nothing
		DLFile f = { };

		Test_assert(t, "initCache(U64_MAX) fails", !DLFile_initCache(&f, U64_MAX, t->alloc, &err));
		Test_assert(t, "U64_MAX error is InvalidParameter", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "U64_MAX allocates nothing", f.cache.ptr == NULL && DLFile_entryCount(&f) == 0);

		Test_assert(t, "initCache(U64_MAX) with e_rr NULL fails", !DLFile_initCache(&f, U64_MAX, t->alloc, NULL));

		DLFile_free(&f, t->alloc);
	}

	{                                        //a second call fails invalidState and keeps the first cache
		DLFile f = { };
		const U8 *firstCache = NULL;

		if (!DLFile_initCache(&f, 64, t->alloc, &err)) {
			Test_assert(t, "initCache(64) ok", false);
			goto cleanTwice;
		}

		firstCache = f.cache.ptr;

		Test_assert(t, "second initCache fails", !DLFile_initCache(&f, 128, t->alloc, &err));
		Test_assert(t, "second error is invalidState", err.genericError == EGenericError_InvalidState);
		Test_assert(t, "cache pointer unchanged", f.cache.ptr == firstCache);
		Test_assert(t, "cache length unchanged", Buffer_length(f.cache) == 64);

		Test_assert(t, "second initCache with e_rr NULL fails", !DLFile_initCache(&f, 128, t->alloc, NULL));

	cleanTwice:
		DLFile_free(&f, t->alloc);
	}

	{                                        //NULL dlFile fails NullPointer
		Test_assert(t, "initCache(NULL) fails", !DLFile_initCache(NULL, 64, t->alloc, &err));
		Test_assert(t, "NULL error is NullPointer", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "initCache(NULL) with e_rr NULL fails", !DLFile_initCache(NULL, 64, t->alloc, NULL));
	}

	{                                        //a failing allocator fails OutOfMemory and allocates nothing
		const Allocator oom = { .ptr = NULL, .alloc = failingAlloc, .free = failingFree };
		DLFile f = { };

		Test_assert(t, "initCache with failing allocator fails", !DLFile_initCache(&f, 4096, &oom, &err));
		Test_assert(t, "oom error is OutOfMemory", err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "oom allocates nothing", f.cache.ptr == NULL);

		Test_assert(t, "initCache oom with e_rr NULL fails", !DLFile_initCache(&f, 4096, &oom, NULL));

		DLFile_free(&f, t->alloc);
	}
}

void Test_DLCacheStreamCreateList(Test *t) {
	Error err = Error_none();

	Test_setModule(t, "DLFile_createStreamList");

	{                                        //one entry is moved into the file and its metadata copied
		const RefPtrType memType = MemoryStream_makeType(t->alloc);
		DLFile f = { };
		ListDLEntryStream list = { };
		MemoryStreamRef *ms = NULL;
		DLEntryStream entry = { };

		if (!buildByteStream(t, kEntry0Bytes, 4, &memType, &ms)) {
			Test_assert(t, "build byte stream", false);
			goto cleanOne;
		}

		entry.stream = ms;
		entry.len = 4;

		if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err)) {
			Test_assert(t, "pushBack entry", false);
			RefPtr_dec(&ms);
			goto cleanOne;
		}

		if (!DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, &err)) {
			Test_assert(t, "createStreamList ok", false);
			RefPtr_dec(&ms);
			goto cleanOne;
		}

		Test_assert(t, "input list cleared", list.ptr == NULL && list.length == 0);
		Test_assert(t, "entry count 1", DLFile_entryCount(&f) == 1);
		Test_assert(t, "stream moved into file", f.entryStreams.ptr[0].stream == ms);
		Test_assert(t, "dataOff copied", f.entryStreams.ptr[0].dataOff == 0);
		Test_assert(t, "len copied", f.entryStreams.ptr[0].len == 4);
		Test_assert(t, "refcount is 1, file owns it", AtomicI64_load(&ms->refCount) == 1);
		Test_assert(t, "not fully loaded", !DLFile_isFullyLoaded(&f, 0));
		Test_assert(t, "entrySize is 4", DLFile_entrySize(&f, 0) == 4);
		Test_assert(t, "settings copied", f.settings.dataType == EDLDataType_Data);

		//The file owns the only ref here; DLFile_free decs it, so nothing to dec in this row.

	cleanOne:
		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //three entries keep their order
		const RefPtrType memType = MemoryStream_makeType(t->alloc);
		DLFile f = { };
		ListDLEntryStream list = { };
		MemoryStreamRef *ms[3] = { NULL, NULL, NULL };
		DLEntryStream entry = { };
		const U64 lens[3] = { 4, 4, 1 };
		const U8 *srcs[3] = { kEntry0Bytes, kEntry1Bytes, kEntry2Bytes };
		Bool built = true;
		Bool created = false;

		for (U64 i = 0; i < 3 && built; ++i) {

			built = buildByteStream(t, srcs[i], lens[i], &memType, &ms[i]);

			if (built) {
				entry.stream = ms[i];
				entry.len = lens[i];
				built = ListDLEntryStream_pushBack(&list, entry, t->alloc, &err);
			}
		}

		if (built)
			created = DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, &err);

		Test_assert(t, "createStreamList three ok", created);

		if (created) {
			Test_assert(t, "entry count 3", DLFile_entryCount(&f) == 3);
			Test_assert(t, "input list cleared", list.ptr == NULL && list.length == 0);

			for (U64 i = 0; i < 3; ++i) {
				Test_assert(t, "order preserved", f.entryStreams.ptr[i].stream == ms[i]);
				Test_assert(t, "len preserved", f.entryStreams.ptr[i].len == lens[i]);
			}
		}

		//On success the file owns the three refs and DLFile_free decs them; on failure the list
		// still holds them, so dec each before freeing the list.

		if (!created)
			for (U64 i = 0; i < 3; ++i)
				RefPtr_dec(&ms[i]);

		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //an entry with no stream is accepted and reads as fully loaded
		DLFile f = { };
		ListDLEntryStream list = { };

		if (!buildNullStreamList(t, &list, 1)) {
			Test_assert(t, "build null stream list", false);
			goto cleanNull;
		}

		if (!DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, &err)) {
			Test_assert(t, "createStreamList null stream ok", false);
			goto cleanNull;
		}

		Test_assert(t, "entry count 1", DLFile_entryCount(&f) == 1);
		Test_assert(t, "null stream entry is fully loaded", DLFile_isFullyLoaded(&f, 0));
		Test_assert(t, "entrySize 0", DLFile_entrySize(&f, 0) == 0);

	cleanNull:
		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //an empty list fails NullPointer and leaves everything alone
		DLFile f = { };
		ListDLEntryStream list = { };

		Test_assert(t, "empty list fails", !DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, &err));
		Test_assert(t, "empty list error is NullPointer", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "file untouched", DLFile_entryCount(&f) == 0 && f.cache.ptr == NULL);
		Test_assert(t, "list untouched", list.ptr == NULL && list.length == 0);

		Test_assert(t, "empty list with e_rr NULL fails",
			!DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, NULL)
		);

		DLFile_free(&f, t->alloc);
	}

	{                                        //a NULL dlFile fails NullPointer and leaves the list intact
		ListDLEntryStream list = { };

		if (!buildNullStreamList(t, &list, 1)) {
			Test_assert(t, "build null stream list", false);
			goto cleanNullFile;
		}

		Test_assert(t, "NULL dlFile fails", !DLFile_createStreamList(&kSettingsData, &list, t->alloc, NULL, &err));
		Test_assert(t, "NULL dlFile error is NullPointer", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "list intact", list.length == 1 && list.ptr != NULL);

		Test_assert(t, "NULL dlFile with e_rr NULL fails",
			!DLFile_createStreamList(&kSettingsData, &list, t->alloc, NULL, NULL)
		);

	cleanNullFile:
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //an invalid dataType fails invalidParameter before the list is moved
		const DLSettings bad = {
			.compressionType = EXXCompressionType_None,
			.encryptionType  = EXXEncryptionType_None,
			.dataType        = EDLDataType_Count,
			.flags           = EDLSettingsFlags_None
		};
		DLFile f = { };
		ListDLEntryStream list = { };

		if (!buildNullStreamList(t, &list, 1)) {
			Test_assert(t, "build null stream list", false);
			goto cleanBadType;
		}

		Test_assert(t, "invalid dataType fails", !DLFile_createStreamList(&bad, &list, t->alloc, &f, &err));
		Test_assert(t, "invalid dataType error is invalidParameter", err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "file stays zero", DLFile_entryCount(&f) == 0 && f.cache.ptr == NULL && f.settings.dataType == 0);
		Test_assert(t, "list intact", list.length == 1 && list.ptr != NULL);

		Test_assert(t, "invalid dataType with e_rr NULL fails", !DLFile_createStreamList(&bad, &list, t->alloc, &f, NULL));

	cleanBadType:
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //a String dataType resizes the entry strings
		const RefPtrType memType = MemoryStream_makeType(t->alloc);
		DLFile f = { };
		ListDLEntryStream list = { };
		MemoryStreamRef *ms = NULL;
		DLEntryStream entry = { };

		if (!buildByteStream(t, kEntry0Bytes, 4, &memType, &ms)) {
			Test_assert(t, "build byte stream", false);
			goto cleanString;
		}

		entry.stream = ms;
		entry.len = 4;

		if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err)) {
			Test_assert(t, "pushBack entry", false);
			RefPtr_dec(&ms);
			goto cleanString;
		}

		if (!DLFile_createStreamList(&kSettingsStr, &list, t->alloc, &f, &err)) {
			Test_assert(t, "createStreamList String ok", false);
			RefPtr_dec(&ms);
			goto cleanString;
		}

		Test_assert(t, "entry count 1", DLFile_entryCount(&f) == 1);
		Test_assert(t, "settings dataType String", f.settings.dataType == EDLDataType_String);
		Test_assert(t, "entrySize is 4", DLFile_entrySize(&f, 0) == 4);

		//The file owns the ref; DLFile_free decs it.

	cleanString:
		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //a failing allocator fails OutOfMemory and leaves the list intact
		const Allocator oom = { .ptr = NULL, .alloc = failingAlloc, .free = failingFree };
		const RefPtrType memType = MemoryStream_makeType(t->alloc);
		DLFile f = { };
		ListDLEntryStream list = { };
		MemoryStreamRef *ms = NULL;
		DLEntryStream entry = { };

		if (!buildByteStream(t, kEntry0Bytes, 4, &memType, &ms)) {
			Test_assert(t, "build byte stream", false);
			goto cleanOom;
		}

		entry.stream = ms;
		entry.len = 4;

		if (!ListDLEntryStream_pushBack(&list, entry, t->alloc, &err)) {
			Test_assert(t, "pushBack entry", false);
			goto cleanOom;
		}

		Test_assert(t, "createStreamList oom fails", !DLFile_createStreamList(&kSettingsData, &list, &oom, &f, &err));
		Test_assert(t, "oom error is OutOfMemory", err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "file has no entries", DLFile_entryCount(&f) == 0);
		Test_assert(t, "list intact", list.length == 1 && list.ptr != NULL);

		Test_assert(t, "createStreamList oom with e_rr NULL fails",
			!DLFile_createStreamList(&kSettingsData, &list, &oom, &f, NULL)
		);

	cleanOom:
		//createStreamList failed, so the list still holds the stream ref (if any); dec it once
		// (NULL-safe) before freeing the list.

		RefPtr_dec(&ms);
		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}
}

void Test_DLCacheStreamLoadStream(Test *t) {
	Error err = Error_none();
	const RefPtrType memType = MemoryStream_makeType(t->alloc);

	Test_setModule(t, "DLFile_loadStream");

	{                                        //a NULL dlFile, NULL writeCursor or both fail NullPointer
		DLFile f = { };
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };

		if (!DLFile_create(&kSettingsData, 0, t->alloc, &f, &err)) {
			Test_assert(t, "DLFile_create ok", false);
			goto cleanNullParams;
		}

		if (!buildWriteCursor(t, &memType, &ws, &wc)) {
			Test_assert(t, "build write cursor", false);
			goto cleanNullParams;
		}

		Test_assert(t, "NULL dlFile fails", !DLFile_loadStream(NULL, 0, Buffer_createNull(), &wc, 0, t->alloc, &err));
		Test_assert(t, "NULL dlFile error is NullPointer", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "NULL dlFile paramId is 0", err.paramId == 0);

		Test_assert(t, "NULL writeCursor fails", !DLFile_loadStream(&f, 0, Buffer_createNull(), NULL, 0, t->alloc, &err));
		Test_assert(t, "NULL writeCursor error is NullPointer", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "NULL writeCursor paramId is 3", err.paramId == 3);

		Test_assert(t, "NULL dlFile with e_rr NULL fails",
			!DLFile_loadStream(NULL, 0, Buffer_createNull(), &wc, 0, t->alloc, NULL)
		);

		Test_assert(t, "NULL writeCursor with e_rr NULL fails",
			!DLFile_loadStream(&f, 0, Buffer_createNull(), NULL, 0, t->alloc, NULL)
		);

		StreamCursor_close(&wc, t->alloc);
		RefPtr_dec(&ws);

	cleanNullParams:
		DLFile_free(&f, t->alloc);
	}

	{                                        //an out of range index fails OutOfBounds (the mutant row)
		DLFile f = { };
		MemoryStreamRef *streams[3] = { NULL, NULL, NULL };
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };

		if (!buildThreeEntryFile(t, &memType, &f, streams)) {
			Test_assert(t, "build three entry file", false);
			goto cleanOOB;
		}

		if (!buildWriteCursor(t, &memType, &ws, &wc)) {
			Test_assert(t, "build write cursor", false);
			goto cleanOOB;
		}

		Test_assert(t, "i == length fails", !DLFile_loadStream(&f, 3, Buffer_createNull(), &wc, 0, t->alloc, &err));
		Test_assert(t, "i == length error is OutOfBounds", err.genericError == EGenericError_OutOfBounds);
		Test_assert(t, "i == length paramId is 0", err.paramId == 0);
		Test_assert(t, "i == length paramValue0 is i", err.paramValue0 == 3);
		Test_assert(t, "i == length paramValue1 is length", err.paramValue1 == 3);

		Test_assert(t, "i == U64_MAX fails",
			!DLFile_loadStream(&f, U64_MAX, Buffer_createNull(), &wc, 0, t->alloc, &err)
		);

		Test_assert(t, "i == U64_MAX paramValue0 is U64_MAX", err.paramValue0 == U64_MAX);

		Test_assert(t, "last valid index succeeds",
			DLFile_loadStream(&f, 2, Buffer_createNull(), &wc, 0, t->alloc, &err)
		);

		Test_assert(t, "i == length with e_rr NULL fails",
			!DLFile_loadStream(&f, 3, Buffer_createNull(), &wc, 0, t->alloc, NULL)
		);

		StreamCursor_close(&wc, t->alloc);
		RefPtr_dec(&ws);

	cleanOOB:
		DLFile_free(&f, t->alloc);
	}

	{                                        //each entry's bytes match the hand laid tables
		DLFile f = { };
		MemoryStreamRef *streams[3] = { NULL, NULL, NULL };
		Buffer out = Buffer_createNull();

		if (!buildThreeEntryFile(t, &memType, &f, streams)) {
			Test_assert(t, "build three entry file", false);
			goto cleanBytes;
		}

		Test_assert(t, "entry 0 bytes",
			loadStreamToBytes(t, &f, 0, &out) && Buffer_eq(out, Buffer_createRefConst(kEntry0Bytes, 4))
		);

		Buffer_free(&out, t->alloc);

		Test_assert(t, "entry 1 bytes",
			loadStreamToBytes(t, &f, 1, &out) && Buffer_eq(out, Buffer_createRefConst(kEntry1Bytes, 4))
		);

		Buffer_free(&out, t->alloc);

		Test_assert(t, "entry 2 bytes",
			loadStreamToBytes(t, &f, 2, &out) && Buffer_eq(out, Buffer_createRefConst(kEntry2Bytes, 1))
		);

		Buffer_free(&out, t->alloc);

	cleanBytes:
		DLFile_free(&f, t->alloc);
	}

	{                                        //entries at offsets 0 and 100 zero fill the gap between them
		DLFile f = { };
		MemoryStreamRef *streams[3] = { NULL, NULL, NULL };
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };
		Buffer out = Buffer_createNull();

		if (!buildThreeEntryFile(t, &memType, &f, streams)) {
			Test_assert(t, "build three entry file", false);
			goto cleanGap;
		}

		if (!buildWriteCursor(t, &memType, &ws, &wc)) {
			Test_assert(t, "build write cursor", false);
			goto cleanGap;
		}

		Test_assert(t, "load entry 0 at offset 0", DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, t->alloc, &err));
		Test_assert(t, "load entry 1 at offset 100",
			DLFile_loadStream(&f, 1, Buffer_createNull(), &wc, 100, t->alloc, &err)
		);

		StreamCursor_close(&wc, t->alloc);

		Test_assert(t, "gap result is 104 bytes",
			readStreamBytes(t, ws, RefPtr_data(ws, MemoryStream)->parent.size, &out) && Buffer_length(out) == 104
		);

		Test_assert(t, "gap bytes match hand laid table", Buffer_eq(out, Buffer_createRefConst(kGapExpectedBytes, 104)));

		Buffer_free(&out, t->alloc);
		RefPtr_dec(&ws);

	cleanGap:
		DLFile_free(&f, t->alloc);
	}

	{                                        //an entry running past its stream end fails OutOfBounds
		DLFile f = { };
		ListDLEntryStream list = { };
		MemoryStreamRef *ms = NULL;
		DLEntryStream entry = { };
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };
		Buffer out = Buffer_createNull();
		Bool built = true;
		Bool created = false;

		built = buildByteStream(t, kSrc10Bytes, 10, &memType, &ms);

		if (built) {
			entry.stream = ms;
			entry.len = 10;
			built = ListDLEntryStream_pushBack(&list, entry, t->alloc, &err);
		}

		if (built)
			created = DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, &err);

		Test_assert(t, "createStreamList trunc setup ok", created);

		if (created && buildWriteCursor(t, &memType, &ws, &wc)) {

			DLEntryStream *entry0 = ListDLEntryStream_ptr(f.entryStreams, 0);

			entry0->dataOff = 4;
			entry0->len = 100;

			Test_assert(t, "entry past end fails",
				!DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, t->alloc, &err)
			);

			Test_assert(t, "past end error is OutOfBounds", err.genericError == EGenericError_OutOfBounds);
			Test_assert(t, "past end paramId is 2", err.paramId == 2);
			Test_assert(t, "past end paramValue0 is dataOff", err.paramValue0 == 4);
			Test_assert(t, "past end paramValue1 is size", err.paramValue1 == 10);

			entry0->dataOff = 100;
			entry0->len = 4;

			Test_assert(t, "entry entirely past end fails",
				!DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, t->alloc, &err)
			);

			Test_assert(t, "entirely past end paramValue0 is 100", err.paramValue0 == 100);
			Test_assert(t, "entirely past end paramValue1 is 10", err.paramValue1 == 10);

			entry0->dataOff = 6;
			entry0->len = 4;

			Test_assert(t, "exact fit load succeeds",
				DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, t->alloc, &err)
			);

			StreamCursor_close(&wc, t->alloc);

			Test_assert(t, "exact fit bytes match",
				readStreamBytes(t, ws, RefPtr_data(ws, MemoryStream)->parent.size, &out) &&
				Buffer_eq(out, Buffer_createRefConst(kTruncTailBytes, 4))
			);

			RefPtr_dec(&ws);
		}

		Buffer_free(&out, t->alloc);

		if (!created)
			RefPtr_dec(&ms);

		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //a zero length entry loads as zero bytes
		DLFile f = { };
		ListDLEntryStream list = { };
		MemoryStreamRef *ms = NULL;
		DLEntryStream entry = { };
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };
		Bool built = true;
		Bool created = false;

		built = buildByteStream(t, kEntry0Bytes, 4, &memType, &ms);

		if (built) {
			entry.stream = ms;
			entry.len = 0;
			built = ListDLEntryStream_pushBack(&list, entry, t->alloc, &err);
		}

		if (built)
			created = DLFile_createStreamList(&kSettingsData, &list, t->alloc, &f, &err);

		Test_assert(t, "createStreamList zero length setup ok", created);

		if (created && buildWriteCursor(t, &memType, &ws, &wc)) {

			Test_assert(t, "zero length entry loads",
				DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, t->alloc, &err)
			);

			StreamCursor_close(&wc, t->alloc);

			Test_assert(t, "zero length is 0 bytes", RefPtr_data(ws, MemoryStream)->parent.size == 0);

			RefPtr_dec(&ws);
		}

		if (!created)
			RefPtr_dec(&ms);

		DLFile_free(&f, t->alloc);
		ListDLEntryStream_free(&list, t->alloc);
	}

	{                                        //a loaded buffer entry loads its bytes
		DLFile f = { };
		Buffer buf = Buffer_createNull();
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };
		Buffer out = Buffer_createNull();
		Bool created = false;

		if (DLFile_create(&kSettingsData, 0, t->alloc, &f, &err))
			created = Buffer_createCopy(Buffer_createRefConst(kHelloBytes, 11), t->alloc, &buf, &err) &&
				DLFile_addEntry(&f, &buf, t->alloc, &err);

		Test_assert(t, "loaded entry setup ok", created);

		if (created && buildWriteCursor(t, &memType, &ws, &wc)) {

			Test_assert(t, "loaded entry loads", DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, t->alloc, &err));

			StreamCursor_close(&wc, t->alloc);

			Test_assert(t, "loaded entry is 11 bytes",
				readStreamBytes(t, ws, RefPtr_data(ws, MemoryStream)->parent.size, &out) && Buffer_length(out) == 11
			);

			Test_assert(t, "loaded entry bytes match", Buffer_eq(out, Buffer_createRefConst(kHelloBytes, 11)));

			RefPtr_dec(&ws);
		}

		Buffer_free(&out, t->alloc);

		//addEntry takes ownership of buf on success (it nulls the caller's Buffer), so only free
		// it here if the entry was never added.

		if (!created)
			Buffer_free(&buf, t->alloc);

		DLFile_free(&f, t->alloc);
	}

	{                                        //a caller supplied cache is used, and an undersized one is rejected
		DLFile f = { };
		MemoryStreamRef *streams[3] = { NULL, NULL, NULL };

		if (!buildThreeEntryFile(t, &memType, &f, streams)) {
			Test_assert(t, "build three entry file", false);
			goto cleanCache;
		}

		{                                    //a 64 KiB cache is big enough and the bytes come back correct
			Buffer cache = Buffer_createNull();
			MemoryStreamRef *ws = NULL;
			StreamCursor wc = { };
			Buffer out = Buffer_createNull();

			if (Buffer_createEmptyBytes(64 * KIBI, t->alloc, &cache, &err) && buildWriteCursor(t, &memType, &ws, &wc)) {

				Test_assert(t, "64 KiB cache load ok", DLFile_loadStream(&f, 0, cache, &wc, 0, t->alloc, &err));

				StreamCursor_close(&wc, t->alloc);

				Test_assert(t, "64 KiB cache bytes correct",
					readStreamBytes(t, ws, RefPtr_data(ws, MemoryStream)->parent.size, &out) &&
					Buffer_eq(out, Buffer_createRefConst(kEntry0Bytes, 4))
				);
			}

			Buffer_free(&out, t->alloc);

			if (ws)
				RefPtr_dec(&ws);

			//the caller owns the cache buffer, so free it here.

			Buffer_free(&cache, t->alloc);
		}

		{                                    //exactly 32 KiB is the smallest accepted cache
			Buffer cache = Buffer_createNull();
			MemoryStreamRef *ws = NULL;
			StreamCursor wc = { };

			if (Buffer_createEmptyBytes(32 * KIBI, t->alloc, &cache, &err) && buildWriteCursor(t, &memType, &ws, &wc)) {

				Test_assert(t, "32 KiB cache load ok", DLFile_loadStream(&f, 0, cache, &wc, 0, t->alloc, &err));

				StreamCursor_close(&wc, t->alloc);
			}

			if (ws)
				RefPtr_dec(&ws);

			Buffer_free(&cache, t->alloc);
		}

		{                                    //32 KiB - 1 is rejected as invalidParameter
			Buffer cache = Buffer_createNull();
			MemoryStreamRef *ws = NULL;
			StreamCursor wc = { };

			if (
				Buffer_createEmptyBytes(32 * KIBI - 1, t->alloc, &cache, &err) &&
				buildWriteCursor(t, &memType, &ws, &wc)
			) {

				Test_assert(t, "undersized cache fails", !DLFile_loadStream(&f, 0, cache, &wc, 0, t->alloc, &err));
				Test_assert(t, "undersized cache error is invalidParameter",
					err.genericError == EGenericError_InvalidParameter
				);

				StreamCursor_close(&wc, t->alloc);
			}

			if (ws)
				RefPtr_dec(&ws);

			//createWithCache rejected the cache before stealing it, so it is still ours to free

			Buffer_free(&cache, t->alloc);
		}

	cleanCache:
		DLFile_free(&f, t->alloc);
	}

	{                                        //running out of memory building the read cache writes nothing
		const Allocator oom = { .ptr = NULL, .alloc = failingAlloc, .free = failingFree };
		DLFile f = { };
		MemoryStreamRef *streams[3] = { NULL, NULL, NULL };
		MemoryStreamRef *ws = NULL;
		StreamCursor wc = { };

		if (!buildThreeEntryFile(t, &memType, &f, streams)) {
			Test_assert(t, "build three entry file", false);
			goto cleanOomLoad;
		}

		if (!buildWriteCursor(t, &memType, &ws, &wc)) {
			Test_assert(t, "build write cursor", false);
			goto cleanOomLoad;
		}

		Test_assert(t, "oom read cache fails", !DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, &oom, &err));
		Test_assert(t, "oom error is OutOfMemory", err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "write stream untouched", RefPtr_data(ws, MemoryStream)->parent.size == 0);

		Test_assert(t, "oom with e_rr NULL fails", !DLFile_loadStream(&f, 0, Buffer_createNull(), &wc, 0, &oom, NULL));

		StreamCursor_close(&wc, t->alloc);
		RefPtr_dec(&ws);

	cleanOomLoad:
		DLFile_free(&f, t->alloc);
	}
}

extern "C" void Test_DLCacheStream(Test *t) {

	Test_DLCacheStreamInitCache(t);
	Test_DLCacheStreamCreateList(t);
	Test_DLCacheStreamLoadStream(t);
}
