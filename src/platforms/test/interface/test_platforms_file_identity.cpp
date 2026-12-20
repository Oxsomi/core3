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
//Runs the File/Identity rows: FileStream_identity on an open file, across rewrites, and its refusals.

#include "platforms/file.hpp"

//The C++ wrapper pulled the platform types in (the memory stream's type); the C test framework carries an extern "C"
// guard, so it is included inside oxc::c after the wrapper, which already pulled its C headers in.

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_fileIdentityPlatformRows(Test *t);

extern "C" void Test_fileIdentity(Test *t) {

	Test_setModule(t, "File/Identity");

	CharString dir        = CharString_createRefCStrConst("platform_test_identity_tmp");
	CharString filePath   = CharString_createRefCStrConst("platform_test_identity_tmp/identity.bin");
	CharString otherPath  = CharString_createRefCStrConst("platform_test_identity_tmp/other.bin");
	CharString targetName = CharString_createRefCStrConst("identity.bin");        //File_rename takes a base name

	StreamRef *stream = nullptr;
	StreamRef *stream2 = nullptr;
	StreamRef *streamNoHandle = nullptr;
	StreamRef *streamNullExt = nullptr;
	FileHandleRef *handleNoHandle = nullptr;
	FileHandleRef *handleNullExt = nullptr;
	MemoryStreamRef *memStream = nullptr;
	Buffer writeBuf = Buffer_createNull();

	FileIdentity id = { 0 }, id2 = { 0 }, id3 = { 0 }, id4 = { 0 }, id5 = { 0 }, idAppend = { 0 };

	Error err = Error_none();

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

	if(!Test_assert(t, "openStream", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	)))
		goto clean;

	//The first call reports through an Error, the second through NULL: both shapes the header
	// documents. Two calls without a change in between return the same identity.

	err = Error_none();

	Test_assert(t, "identity", FileStream_identity(stream, &id, &err) && err.genericError == EGenericError_None);
	Test_assert(t, "bytes16", id.bytes == 16);
	Test_assert(t, "deviceAndFileSet", id.device != 0 && id.file != 0);        //Real volume and file numbers are never 0
	Test_assert(t, "equalWithoutChange",
		FileStream_identity(stream, &id2, nullptr) &&
		id.bytes == id2.bytes && id.device == id2.device && id.file == id2.file &&
		id.modified == id2.modified && id.changed == id2.changed && id.strongChange == id2.strongChange
	);

	//Same-size rewrite: close first (a read handle on Windows shares read only, so the rewrite
	// reopens everywhere, not only there), write the same byte count, reopen

	RefPtr_dec(&stream);

	writeBuf = Buffer_createRefConst((const U8*) "identity B!54321", 16);

	if(!Test_assert(t, "rewriteSameSize", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, nullptr, &t->err)))
		goto clean;

	Buffer_free(&writeBuf, t->alloc);

	if(!Test_assert(t, "reopenSameSize", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	)))
		goto clean;

	Test_assert(t, "identitySameSize", FileStream_identity(stream, &id3, &t->err));
	Test_assert(t, "sameSizeBytes", id3.bytes == 16);
	Test_assert(t, "sameSizeFile", id3.file == id.file && id3.device == id.device);        //The rewrite keeps the file
	Test_assert(t, "sameSizeTimesNotEarlier", id3.modified >= id.modified && id3.changed >= id.changed);

	//Different-size rewrite (File_write's open truncates): the size moves, the file stays

	RefPtr_dec(&stream);

	writeBuf = Buffer_createRefConst((const U8*) "ident C", 7);

	if(!Test_assert(t, "rewriteDiffSize", File_write(&writeBuf, &filePath, 0, 0, 50 * MS, false, nullptr, &t->err)))
		goto clean;

	Buffer_free(&writeBuf, t->alloc);

	if(!Test_assert(t, "reopenDiffSize", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	)))
		goto clean;

	Test_assert(t, "identityDiffSize", FileStream_identity(stream, &id4, &t->err));
	Test_assert(t, "diffSizeBytes", id4.bytes == 7 && id4.bytes != id3.bytes);
	Test_assert(t, "diffSizeFile", id4.file == id.file && id4.device == id.device);

	//Append through a write handle: the open truncates, so the bytes below the offset are zero-filled
	// up to it; the size and the file index are what the row reads

	RefPtr_dec(&stream);

	writeBuf = Buffer_createRefConst((const U8*) "tail!!XY", 8);

	if(!Test_assert(t, "append", File_write(&writeBuf, &filePath, 7, 0, 50 * MS, false, nullptr, &t->err)))
		goto clean;

	Buffer_free(&writeBuf, t->alloc);

	if(!Test_assert(t, "reopenAfterAppend", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
	)))
		goto clean;

	Test_assert(t, "identityAfterAppend", FileStream_identity(stream, &idAppend, &t->err));
	Test_assert(t, "appendBytes", idAppend.bytes == 15);
	Test_assert(t, "appendSameFile", idAppend.file == id.file && idAppend.device == id.device);

	//Replacement by rename: the path now points at another file. The stream is closed first, Windows
	// refuses to replace a file that is open (share mode) and the rewrite pattern above covers both

	if(!Test_assert(t, "addOther", File_add(&otherPath, EFileType_File, false, t->alloc, &t->err)))
		goto clean;

	writeBuf = Buffer_createRefConst((const U8*) "other D!0123456789abcdef", 24);

	if(!Test_assert(t, "writeOther", File_write(&writeBuf, &otherPath, 0, 0, 50 * MS, false, nullptr, &t->err)))
		goto clean;

	Buffer_free(&writeBuf, t->alloc);

	RefPtr_dec(&stream);

	if(!Test_assert(t, "renameOver", File_rename(&otherPath, &targetName, 50 * MS, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "openStream2", File_openStream(
		&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream2, &t->err
	)))
		goto clean;

	Test_assert(t, "identityAfterReplace", FileStream_identity(stream2, &id5, &t->err));
	Test_assert(t, "replaceNewFileIndex", id5.file != idAppend.file);        //The rename installed another file
	Test_assert(t, "replaceBytes", id5.bytes == 24);
	Test_assert(t, "replaceDevice", id5.device == id.device);

	//The platform rows run on the shared fixture folder; each platform defines Test_fileIdentityPlatformRows

	Test_fileIdentityPlatformRows(t);

	{
		//Refusals: each reaches its own check and leaves the probe identity untouched. The probe holds
		// values no call would write (bytes 1, file 3), so any write shows up as a changed field
	
		FileIdentity probe = { .bytes = 1, .device = 2, .file = 3, .modified = 4, .changed = 5, .strongChange = true };
	
		err = Error_none();
	
		Test_assert(t, "refuseNullStream",
			!FileStream_identity(nullptr, &probe, &err) && err.genericError == EGenericError_NullPointer
		);
	
		Test_assert(t, "probeUntouchedNullStream",
			probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
			probe.modified == 4 && probe.changed == 5 && probe.strongChange == true
		);
	
		err = Error_none();
	
		Test_assert(t, "refuseNullIdentity",
			!FileStream_identity(stream2, nullptr, &err) && err.genericError == EGenericError_NullPointer
		);
	
		Test_assert(t, "createMemStream", MemoryStream_create(
			0, EMemoryStreamFlags_None, &Platform_instance->types.memoryStream, &memStream, &t->err
		));
	
		err = Error_none();
	
		Test_assert(t, "refuseMemoryStream",
			!FileStream_identity(memStream, &probe, &err) && err.genericError == EGenericError_InvalidParameter
		);
	
		Test_assert(t, "probeUntouchedMemoryStream",
			probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
			probe.modified == 4 && probe.changed == 5 && probe.strongChange == true
		);
	
		//A file stream whose handle was never assigned refuses: releasing the stream's only handle ref
		// takes it to zero, which closes the fd and clears the pointer (no leak)
	
		if(Test_assert(t, "openForNoHandle",
			File_open(&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, &handleNoHandle, &t->err)
		)) {
	
			if(Test_assert(t, "streamForNoHandle",
				FileHandle_openStream(&handleNoHandle, nullptr, &streamNoHandle, &t->err)
			)) {
	
				FileStream *fsNoHandle = RefPtr_data(streamNoHandle, FileStream);
	
				RefPtr_dec(&fsNoHandle->handle);        //The only ref: the fd closes and the pointer clears
	
				err = Error_none();
	
				Test_assert(t, "refuseNullHandle",
					!FileStream_identity(streamNoHandle, &probe, &err) &&
					err.genericError == EGenericError_InvalidOperation
				);
	
				Test_assert(t, "probeUntouchedNullHandle",
					probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
					probe.modified == 4 && probe.changed == 5 && probe.strongChange == true
				);
	
				RefPtr_dec(&streamNoHandle);
			}
		}
	
		//A handle that is not open (ext NULL) refuses too; the real ext goes back before the stream releases
	
		if(Test_assert(t, "openForNullExt",
			File_open(&filePath, 50 * MS, EFileOpenType_Read, false, nullptr, &handleNullExt, &t->err)
		)) {
	
			FileHandle *nullExtHandle = RefPtr_data(handleNullExt, FileHandle);
			void *nullExtSaved = nullExtHandle->ext;
	
			nullExtHandle->ext = nullptr;
	
			if(Test_assert(t, "streamForNullExt",
				FileHandle_openStream(&handleNullExt, nullptr, &streamNullExt, &t->err)
			)) {
	
				err = Error_none();
	
				Test_assert(t, "refuseNullExt",
					!FileStream_identity(streamNullExt, &probe, &err) &&
					err.genericError == EGenericError_InvalidOperation
				);
	
				Test_assert(t, "probeUntouchedNullExt",
					probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
					probe.modified == 4 && probe.changed == 5 && probe.strongChange == true
				);
	
				RefPtr_dec(&streamNullExt);
			}
	
			nullExtHandle->ext = nullExtSaved;
		}
	
		//A platform failure returns the platform error: errno (Stderr) on unix, GetLastError (PlatformError) on Windows
	
		FileStream *fs2 = RefPtr_data(stream2, FileStream);
		FileHandle *bogusExtHandle = RefPtr_data(fs2->handle, FileHandle);
		void *bogusExtSaved = bogusExtHandle->ext;
	
		bogusExtHandle->ext = (void *) (intptr_t) -1;
	
		err = Error_none();
	
		Test_assert(t, "refuseBogusExt",
			!FileStream_identity(stream2, &probe, &err) &&
			(err.genericError == EGenericError_Stderr || err.genericError == EGenericError_PlatformError)
		);
	
		Test_assert(t, "probeUntouchedBogusExt",
			probe.bytes == 1 && probe.device == 2 && probe.file == 3 &&
			probe.modified == 4 && probe.changed == 5 && probe.strongChange == true
		);
	
		bogusExtHandle->ext = bogusExtSaved;
	}

clean:

	RefPtr_dec(&memStream);
	RefPtr_dec(&streamNullExt);
	RefPtr_dec(&streamNoHandle);
	RefPtr_dec(&handleNullExt);
	RefPtr_dec(&handleNoHandle);
	RefPtr_dec(&stream2);
	RefPtr_dec(&stream);

	Buffer_free(&writeBuf, t->alloc);

	File_remove(&dir, 50 * MS, t->alloc, nullptr);
	}
