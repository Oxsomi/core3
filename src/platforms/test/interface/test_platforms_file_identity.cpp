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

//platforms/test/interface/test_platforms_file_identity.cpp
//Runs the File/Identity rows: same path, another file, alias, handle stream, append, rewrite times,
// platform rows, refusals as one table.

#include "platforms/file.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_fileIdentityPlatformRows(Test *t);

struct Refusal {
	const C8 *name;
	const StreamRef *stream;
	FileIdentity *out;
	EGenericError genericError;
	U32 paramId;
	Bool setupOk;
};

extern "C" void Test_fileIdentity(Test *t) {

	Test_setModule(t, "File/Identity");

	CharString dir       = CharString_createRefCStrConst("platform_test_identity_tmp");
	CharString filePath  = CharString_createRefCStrConst("platform_test_identity_tmp/identity.bin");
	CharString otherPath = CharString_createRefCStrConst("platform_test_identity_tmp/other.bin");
	CharString aliasPath = CharString_createRefCStrConst("platform_test_identity_tmp/./identity.bin");

	StreamRef *stream = nullptr, *stream2 = nullptr, *streamOther = nullptr, *streamAlias = nullptr;
	StreamRef *streamFromHandle = nullptr, *streamClosed = nullptr;
	FileHandleRef *handle = nullptr, *handleClosed = nullptr;
	MemoryStreamRef *memStream = nullptr;
	Buffer writeBuf = Buffer_createNull();
	FileIdentity id = { 0 }, id2 = { 0 }, idOther = { 0 }, idAlias = { 0 }, idFromHandle = { 0 }, out = { 0 };
	FileIdentity idAppend = { 0 }, idRewrite = { 0 };
	Error err = Error_none();
	Bool openOk = false, memOk = false, openClosedOk = false, appendWrite = false, rewriteWrite = false;

	//Clean up from any previous failed run
	File_remove(&dir, 50 * MS, t->alloc, nullptr);
	if(!Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err)))
		goto clean;
	if(!Test_assert(t, "addFile", File_add(&filePath, EFileType_File, false, t->alloc, &t->err)))
		goto clean;
	writeBuf = Buffer_createRefConst((const U8*) "identity A!01234", 16);
	if(!Test_assert(t, "write", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, nullptr, &t->err)))
		goto clean;
	Buffer_free(&writeBuf, t->alloc);

	//The first identity call reports through an Error; a failed open already fails this row
	err = Error_none();

	if(!Test_assert(t, "identity", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	) && FileStream_identity(stream, &id, &err) && err.genericError == EGenericError_None))
		goto clean;

	Test_assert(t, "samePath", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream2, &t->err
	) && FileStream_identity(stream2, &id2, nullptr) && id2.device == id.device && id2.file == id.file);

	if(!Test_assert(t, "addOther", File_add(&otherPath, EFileType_File, false, t->alloc, &t->err)))
		goto clean;

	writeBuf = Buffer_createRefConst((const U8*) "other B!0123456789abcdef", 24);
	if(!Test_assert(t, "writeOther", File_write(&writeBuf, &otherPath, 0, 0, 50 * MS, false, nullptr, &t->err)))
		goto clean;
	Buffer_free(&writeBuf, t->alloc);

	Test_assert(t, "differentFiles", File_openStream(
		&otherPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &streamOther, &t->err
	) && FileStream_identity(streamOther, &idOther, nullptr) && idOther.device == id.device && idOther.file != id.file);

	Test_assert(t, "aliasSameFile", File_openStream(
		&aliasPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &streamAlias, &t->err
	) && FileStream_identity(streamAlias, &idAlias, nullptr) && idAlias.device == id.device && idAlias.file == id.file);

	openOk = File_open(&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, &handle, &t->err);

	Test_assert(t, "streamAndPathAgree", openOk && FileHandle_openStream(&handle, nullptr, &streamFromHandle, &t->err) &&
		FileStream_identity(streamFromHandle, &idFromHandle, nullptr) &&
		idFromHandle.device == id.device && idFromHandle.file == id.file
	);

	Test_fileIdentityPlatformRows(t);

	memOk = MemoryStream_create(
		0, EMemoryStreamFlags_None, &Platform_instance->types.memoryStream, &memStream, &t->err
	);

	//A handle that is not open (ext NULL) refuses too; the real ext goes back before the stream releases
	openClosedOk = File_open(&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, &handleClosed, &t->err);

	if(openClosedOk) {

		FileHandle *fhClosed = RefPtr_data(handleClosed, FileHandle);
		void *extSaved = fhClosed->ext;

		fhClosed->ext = nullptr;
		const Bool streamClosedOk = FileHandle_openStream(&handleClosed, nullptr, &streamClosed, &t->err);

		const Refusal refusals[] = {
			{ "refuseNullStream", nullptr, &out, EGenericError_NullPointer, 0, true },
			{ "refuseNullOutput", stream, nullptr, EGenericError_NullPointer, 1, true },
			{ "refuseMemoryStream", memStream, &out, EGenericError_InvalidParameter, 0, memOk },
			{ "refuseClosedStream", streamClosed, &out, EGenericError_InvalidOperation, 0, streamClosedOk },
		};

		for(U64 i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i) {

			const Refusal &row = refusals[i];
			const FileIdentity probe = { .bytes = 1, .device = 2, .file = 3,
				.modified = 4, .changed = 5, .strongChange = true };

			if(row.out != nullptr)
				*row.out = probe;

			Error e = Error_none();
			const Bool refused = !FileStream_identity(row.stream, row.out, &e);
			const Bool untouched = row.out == nullptr || (
				row.out->bytes == probe.bytes && row.out->device == probe.device && row.out->file == probe.file &&
				row.out->modified == probe.modified && row.out->changed == probe.changed &&
				row.out->strongChange == probe.strongChange
			);

			Test_assert(t, row.name, row.setupOk && refused && e.genericError == row.genericError &&
				e.paramId == row.paramId && untouched
			);
		}

		fhClosed->ext = extSaved;
	}

	//A failing platform query returns the platform's own error and leaves the identity untouched
	{
		FileStream *fileStream = RefPtr_data(stream, FileStream);
		FileHandle *bogusHandle = RefPtr_data(fileStream->handle, FileHandle);
		void *bogusExtSaved = bogusHandle->ext;

		bogusHandle->ext = (void *) (intptr_t) -1;

		out = { .bytes = 1, .device = 2, .file = 3, .modified = 4, .changed = 5, .strongChange = true };

		err = Error_none();

		const Bool platformRefused = !FileStream_identity(stream, &out, &err);
		const Bool platformUntouched = out.bytes == 1 && out.device == 2 && out.file == 3 &&
			out.modified == 4 && out.changed == 5 && out.strongChange == true;

		Test_assert(t, "refusePlatformError", platformRefused &&
			(err.genericError == EGenericError_Stderr || err.genericError == EGenericError_PlatformError) && platformUntouched
		);

		bogusHandle->ext = bogusExtSaved;
	}

	//Append past the end: the bytes grow by the appended count, the file stays the same
	RefPtr_dec(&stream);

	writeBuf = Buffer_createRefConst((const U8*) "tail!!XY", 8);
	appendWrite = File_write(&writeBuf, &filePath, 16, 0, 50 * MS, false, nullptr, &t->err);
	Buffer_free(&writeBuf, t->alloc);

	Test_assert(t, "appendBytes", appendWrite && File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	) && FileStream_identity(stream, &idAppend, nullptr) && idAppend.bytes == id.bytes + 8 &&
		idAppend.device == id.device && idAppend.file == id.file
	);

	RefPtr_dec(&stream);

	//Same-size rewrite: modified moves on, the file stays the same
	writeBuf = Buffer_createRefConst((const U8*) "identity B!54321tail!!XY", 24);
	rewriteWrite = File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, nullptr, &t->err);
	Buffer_free(&writeBuf, t->alloc);

	Test_assert(t, "modifiedNotEarlier", rewriteWrite && File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	) && FileStream_identity(stream, &idRewrite, nullptr) && idRewrite.modified != 0 &&
		idRewrite.modified >= id.modified && idRewrite.changed >= id.changed
	);

clean:

	RefPtr_dec(&memStream);
	RefPtr_dec(&streamClosed);
	RefPtr_dec(&streamFromHandle);
	RefPtr_dec(&streamAlias);
	RefPtr_dec(&streamOther);
	RefPtr_dec(&stream2);
	RefPtr_dec(&stream);

	Buffer_free(&writeBuf, t->alloc);

	File_remove(&dir, 50 * MS, t->alloc, nullptr);
}
