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

//platforms/test/interface/test_platforms_virtual_stream.cpp
//Read only streams over virtual (//) files opened through File_openStream: size, ranges, concurrent reads, refusals, close.

#include "platforms/file.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/buffer.h"
	#include "types/container/memory_stream.h"
	#include "types/container/job_queue.h"
}}

using namespace oxc::c;

#ifndef _OXC3_TEST_VFS_TARGET
	#define _OXC3_TEST_VFS_TARGET "OxC3_plinttst"
#endif

static const char *vSection = "//" _OXC3_TEST_VFS_TARGET "/testdata";
static const char *vFileHello = "//" _OXC3_TEST_VFS_TARGET "/testdata/hello.txt";
static const char *vLargeSection = "//" _OXC3_TEST_VFS_TARGET "/largedata";
static const char *vFileLarge = "//" _OXC3_TEST_VFS_TARGET "/largedata/large.txt";

typedef struct VsReadRefusal {

	const char *name;
	U64 offset;
	U64 length;
	U64 bufLen;
	Bool constBuf;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;

} VsReadRefusal;

typedef struct VsConcurrentJob {
	OxStream *stream;
	const U8 *expected;
	U64 offset;
	Buffer buf;
	Bool ok;
} VsConcurrentJob;

typedef struct VsOpenRefusal {

	const char *name;
	const CharString *loc;
	EFileOpenType type;
	Bool create;
	Bool nullOutput;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;

} VsOpenRefusal;

typedef struct VsEqualityCtx {
	U64 files;
	Bool allEq;
} VsEqualityCtx;

extern "C" {
	static Bool Test_vsStreamConcurrentJob(void *data, U64 threadId, JobQueue *queue) {
		(void) threadId; (void) queue;
		VsConcurrentJob *job = (VsConcurrentJob*) data;
		const U64 length = Buffer_length(job->buf);

		job->ok = Stream_read(job->stream, job->offset, length, job->buf, Platform_instance->alloc, NULL) &&
			Buffer_eq(job->buf, Buffer_createRefConst(job->expected + job->offset, length));

		return job->ok;
	}

	static Bool Test_vsEqualityCallback(const FileInfo *info, void *userData, const Allocator *alloc, Error *e_rr) {
		(void) e_rr;
		VsEqualityCtx *ctx = (VsEqualityCtx*) userData;

		if(info->type == EFileType_Folder)
			return true;

		++ctx->files;

		StreamRef *stream = NULL;
		Buffer streamBuf = Buffer_createNull();
		Buffer fileBuf = Buffer_createNull();
		RefPtrType fhType = FileHandle_makeType(alloc);
		const Bool opened = File_openStream(&info->path, 0, EFileOpenType_Read, false, NULL, NULL, &stream, NULL);
		oxc::RefPtr<OxStream> owner = oxc::RefPtr<OxStream>::adopt(stream);
		OxStream *data = opened ? owner.data() : NULL;

		ctx->allEq = ctx->allEq && opened && Buffer_createEmptyBytes(data->size, alloc, &streamBuf, NULL) &&
			Stream_read(data, 0, data->size, streamBuf, alloc, NULL) &&
			File_read(&info->path, 50 * MS, 0, 0, &fhType, &fileBuf, NULL) &&
			Buffer_eq(streamBuf, fileBuf);

		Buffer_free(&streamBuf, alloc);
		Buffer_free(&fileBuf, alloc);
		return true;
	}
}

static void Test_vsReadRefusalRow(Test *t, OxStream *data, const Buffer &hello, const VsReadRefusal &row) {

	Error err = Error_none();
	C8 bytes[10];
	const Buffer buf = row.constBuf ? Buffer_createRefConst(hello.ptr, Buffer_length(hello)) :
		Buffer_createRef(bytes, row.bufLen);
	const Bool refused = !Stream_read(data, row.offset, row.length, buf, Platform_instance->alloc, &err);
	Test_assert(t, row.name, refused && err.genericError == row.genericError &&
		err.paramId == row.paramId && err.errorSubId == row.errorSubId
	);
}

static void Test_vsStreamHello(Test *t, const CharString &helloPath, const Buffer &hello) {

	StreamRef *stream = NULL;
	const Bool opened = File_openStream(&helloPath, 0, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err);
	oxc::RefPtr<OxStream> owner = oxc::RefPtr<OxStream>::adopt(stream);

	if(!Test_assert(t, "helloOpen", opened) || !stream)
		return;

	OxStream *data = owner.data();
	const U64 len = Buffer_length(hello);
	Test_assert(t, "helloSize", data->size == len);
	Test_assert(t, "helloConcurrentRead", (data->streamType & EStreamType_ConcurrentRead) != 0);

	C8 midBytes[10];
	Buffer mid = Buffer_createRef(midBytes, 10);
	Test_assert(t, "midRead", Stream_read(data, 10, 10, mid, Platform_instance->alloc, &t->err));
	Test_assert(t, "midEq", Buffer_eq(mid, Buffer_createRefConst(hello.ptr + 10, 10)));
	Test_assert(t, "endRead", Stream_read(data, len, 0, mid, Platform_instance->alloc, &t->err));

	const VsReadRefusal table[] = {
		{ "pastEndRefused",  len, 1,   1,  false, EGenericError_OutOfBounds, 1, 0 },
		{ "smallBufRefused", 0,   len, 10, false, EGenericError_OutOfBounds, 3, 0 },
		{ "constBufRefused", 0,   len, 0,  true,  EGenericError_ConstData,   3, 0 }
	};

	for(U64 i = 0; i < sizeof(table) / sizeof(table[0]); ++i)
		Test_vsReadRefusalRow(t, data, hello, table[i]);
}

static void Test_vsStreamConcurrent(Test *t, const CharString &helloPath, const Buffer &hello) {

	StreamRef *stream = NULL;
	const Bool opened = File_openStream(&helloPath, 0, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err);
	oxc::RefPtr<OxStream> owner = oxc::RefPtr<OxStream>::adopt(stream);

	if(!Test_assert(t, "concurrentOpen", opened) || !stream)
		return;

	C8 bytes[35];

	VsConcurrentJob jobs[2] = {
		{ owner.data(), hello.ptr, 0, Buffer_createRef(bytes, 17), false },
		{ owner.data(), hello.ptr, 17, Buffer_createRef(bytes + 17, 18), false }
	};

	JobQueue queue{};
	const Bool created = Test_assert(t, "concurrentCreate", JobQueue_create(
		Platform_getThreads() > 1 ? 2 : 1, Platform_instance->alloc, &queue, &t->err
	));

	const Bool pushed = created && JobQueue_push(&queue, Test_vsStreamConcurrentJob, &jobs[0], &t->err) &&
		JobQueue_push(&queue, Test_vsStreamConcurrentJob, &jobs[1], &t->err);

	const Bool waited = pushed && JobQueue_wait(&queue, &t->err);
	Test_assert(t, "concurrentRead0", waited && jobs[0].ok);
	Test_assert(t, "concurrentRead1", waited && jobs[1].ok);

	if(created)
		JobQueue_free(&queue);
}

static void Test_vsOpenRefusalRow(Test *t, const VsOpenRefusal &row) {

	Error err = Error_none();
	StreamRef *stream = NULL;
	StreamRef **output = row.nullOutput ? NULL : &stream;
	const Bool refused = !File_openStream(row.loc, 0, row.type, row.create, NULL, NULL, output, &err);
	oxc::RefPtr<OxStream> owner = oxc::RefPtr<OxStream>::adopt(stream);
	Test_assert(t, row.name, refused && err.genericError == row.genericError &&
		err.paramId == row.paramId && err.errorSubId == row.errorSubId
	);
}

static void Test_vsOpenRefusals(Test *t, const CharString &helloPath) {

	CharString folder      = CharString_createRefCStrConst("//" _OXC3_TEST_VFS_TARGET "/testdata/sub");
	CharString missing     = CharString_createRefCStrConst("//" _OXC3_TEST_VFS_TARGET "/testdata/no_such_file.txt");
	CharString sectionRoot = CharString_createRefCStrConst(vSection);

	const VsOpenRefusal table[] = {
		{ "unknownTypeRefused", &helloPath, (EFileOpenType) 3, false, false, EGenericError_InvalidEnum, 2, 0 },
		{ "writeRefused",   &helloPath,   EFileOpenType_Write, false, false, EGenericError_InvalidOperation, 0, 1 },
		{ "createRefused",  &helloPath,   EFileOpenType_Read,  true,  false, EGenericError_InvalidOperation, 0, 2 },
		{ "nullOutRefused", &helloPath,   EFileOpenType_Read,  false, true,  EGenericError_NullPointer,      2, 0 },
		{ "nullLocRefused", NULL,         EFileOpenType_Read,  false, false, EGenericError_NullPointer,      0, 0 },
		{ "folderRefused",  &folder,      EFileOpenType_Read,  false, false, EGenericError_InvalidOperation, 0, 3 },
		{ "missingRefused", &missing,     EFileOpenType_Read,  false, false, EGenericError_NotFound,         0, 0 },
		{ "rootRefused",    &sectionRoot, EFileOpenType_Read,  false, false, EGenericError_InvalidOperation, 0, 1 }
	};

	for(U64 i = 0; i < sizeof(table) / sizeof(table[0]); ++i)
		Test_vsOpenRefusalRow(t, table[i]);
}

static void Test_vsEquality(Test *t, const CharString &secPath) {

	//Every entry of the section reads the same bytes through its stream as through a plain File_read
	const Allocator *alloc = Platform_instance->alloc;
	VsEqualityCtx ctx{ 0, true };

	Test_assert(t, "equalityForeach", File_foreach(
		&secPath, !Platform_instance->useWorkingDir, Test_vsEqualityCallback, &ctx, true, alloc, &t->err
	));

	Test_assert(t, "equalitySawFiles", ctx.files >= 2);
	Test_assert(t, "equalityAllEq", ctx.allEq);
}

static void Test_vsStreamLarge(Test *t) {

	const Allocator *alloc = Platform_instance->alloc;
	CharString largeSec  = CharString_createRefCStrConst(vLargeSection);
	CharString largePath = CharString_createRefCStrConst(vFileLarge);
	Buffer fileBuf = Buffer_createNull();
	StreamRef *stream = NULL;

	if(!Test_assert(t, "largeLoad", File_loadVirtual(&largeSec, NULL, NULL, NULL, alloc, &t->err)))
		return;

	const Bool opened = File_openStream(&largePath, 0, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err);
	oxc::RefPtr<OxStream> owner = oxc::RefPtr<OxStream>::adopt(stream);

	if(!Test_assert(t, "largeOpen", opened) || !stream) {
		File_unloadVirtual(&largeSec, alloc, NULL);
		return;
	}

	OxStream *data = owner.data();
	C8 midBytes[1000];
	Buffer mid = Buffer_createRef(midBytes, sizeof(midBytes));
	const U64 midOff = data->size / 3;
	const Bool readOk = Stream_read(data, midOff, sizeof(midBytes), mid, alloc, &t->err);
	RefPtrType fhType = FileHandle_makeType(alloc);
	const Bool fileOk = File_read(&largePath, 50 * MS, 0, 0, &fhType, &fileBuf, &t->err);

	//large.txt is too big to load with the section, so its bytes stay behind the entry's own data stream
	Test_assert(t, "largeMidEq", readOk && fileOk && Buffer_length(fileBuf) == data->size &&
		Buffer_eq(mid, Buffer_createRefConst(fileBuf.ptr + midOff, sizeof(midBytes)))
	);

	Buffer_free(&fileBuf, alloc);
	owner.release();
	File_unloadVirtual(&largeSec, alloc, NULL);
}

static void Test_vsStreamSectionAlive(Test *t, const CharString &helloPath, const CharString &secPath) {

	const Allocator *alloc = Platform_instance->alloc;
	StreamRef *stream = NULL;

	if(!Test_assert(t, "aliveOpen", File_openStream(&helloPath, 0, EFileOpenType_Read, false, NULL, NULL, &stream, &t->err)))
		return;

	oxc::RefPtr<OxStream> owner = oxc::RefPtr<OxStream>::adopt(stream);

	//An open stream keeps its section loaded, so the unload is refused until the stream closes
	Error err = Error_none();
	const Bool refused = !File_unloadVirtual(&secPath, alloc, &err);
	Test_assert(t, "aliveUnloadRefused", refused && err.genericError == EGenericError_InvalidState && err.errorSubId == 1);

	owner.release();
	Test_assert(t, "aliveUnloadOk", File_unloadVirtual(&secPath, alloc, NULL));

	const VsOpenRefusal goneRow = { "goneOpenRefused", &helloPath, EFileOpenType_Read, false, false,
		EGenericError_InvalidOperation, 0, 2 };

	Test_vsOpenRefusalRow(t, goneRow);
}

extern "C" void Test_platformsVirtualStream(Test *t) {

	Test_setModule(t, "File/VirtualStream");
	const Allocator *alloc = Platform_instance->alloc;
	const RefPtrType memStreamType = MemoryStream_makeType(alloc);
	CharString secPath = CharString_createRefCStrConst(vSection);
	CharString helloPath = CharString_createRefCStrConst(vFileHello);

	File_unloadVirtual(&secPath, alloc, NULL);

	if(!Test_assert(t, "vfsLoadVirtual", File_loadVirtual(&secPath, &memStreamType, NULL, NULL, alloc, &t->err)))
		return;

	Test_vsStreamSectionAlive(t, helloPath, secPath);
	File_loadVirtual(&secPath, &memStreamType, NULL, NULL, alloc, NULL);

	RefPtrType fhType = FileHandle_makeType(alloc);
	Buffer hello = Buffer_createNull();

	const Bool helloRead = File_read(&helloPath, 50 * MS, 0, 0, &fhType, &hello, &t->err);

	if(Test_assert(t, "helloRead", helloRead && Buffer_length(hello) >= 35)) {
		Test_vsStreamHello(t, helloPath, hello);
		Test_vsStreamConcurrent(t, helloPath, hello);
	}

	Buffer_free(&hello, alloc);
	Test_vsOpenRefusals(t, helloPath);
	Test_vsEquality(t, secPath);
	Test_vsStreamLarge(t);
	File_unloadVirtual(&secPath, alloc, NULL);
}
