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

//platforms/test/interface/test_platforms_file_flush.cpp
//The durability rows of platforms/file.h: handle and by-path flushes, their refusals and the content read back.

#include "platforms/file.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in there (test_platforms_file_hpp.cpp does the same).

namespace oxc { namespace c {
	#include "platforms/platforms_types.h"    //EPlatformsTypeId_Window: the flush type check compares typeId
	#include "types/test/test.h"
}}

//Test_fileFlushPlatformRows holds the platform-specific flush rows (a read-only path, a sharing violation).
extern "C" void Test_fileFlushPlatformRows(oxc::c::Test *t);

extern "C" void Test_fileFlush(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "File/Flush");

	CharString dir = CharString_createRefCStrConst("platform_test_flush_tmp");
	CharString filePath = CharString_createRefCStrConst("platform_test_flush_tmp/flush.bin");

	//Declared before the first goto: clean releases both handles, so they may not be indeterminate.
	RefPtrType fhType = FileHandle_makeType(t->alloc);
	RefPtrType otherType = fhType;
	otherType.typeId = (TypeId) EPlatformsTypeId_Window;
	FileHandleRef *handle = nullptr;
	FileHandleRef *roHandle = nullptr;
	Buffer writeBuf = Buffer_createNull();
	Buffer readBack = Buffer_createNull();

	const C8 *payload = "flush me to disk";
	const U64 payloadLen = 16;

	CharString missing = CharString_createRefCStrConst("platform_test_flush_tmp/no_such_flush_file.bin");
	CharString empty = CharString_createNull();
	CharString virtualPath = CharString_createRefCStrConst("//OxC3_plinttst/testdata/hello.txt");
	CharString renamedTo = CharString_createRefCStrConst("flush2.bin");
	CharString renamedPath = CharString_createRefCStrConst("platform_test_flush_tmp/flush2.bin");
	Error err = Error_none();

	File_remove(&dir, 1 * SECOND, t->alloc, nullptr);

	if(!Test_assert(t, "addDir", File_add(&dir, EFileType_Folder, false, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "addFile", File_add(&filePath, EFileType_File, false, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "open", File_open(&filePath, 50 * MS, EFileOpenType_Write, false, &fhType,
		&handle, &t->err
	)))
		goto clean;

	writeBuf = Buffer_createRefConst((const U8 *) payload, payloadLen);

	Test_assert(t, "write", FileHandleRef_write(handle, 0, payloadLen, &writeBuf, &t->err));

	//A test cannot observe durability, so the positive rows check the call succeeds.
	Test_assert(t, "flushHandle", FileHandleRef_flush(handle, &t->err));
	Test_assert(t, "flushHandleTwice", FileHandleRef_flush(handle, &t->err));    //Repeating a flush is safe.

	//The type check compares typeId, not only nullness: a real handle wearing another platforms type is refused.
	{
		const RefPtrType *savedType = handle->refPtrType;

		handle->refPtrType = &otherType;

		err = Error_none();

		Test_assert(t, "flushOtherTypeRefused",
			!FileHandleRef_flush(handle, &err) && err.genericError == EGenericError_InvalidOperation
		);

		handle->refPtrType = savedType;
	}

	//A released handle: the type's free callback closes the fd and zeroes the FileHandle while the
	// RefPtr itself lives on. The flush refuses it as not open instead of syncing a dead fd.
	fhType.free(RefPtr_data(handle, FileHandle), t->alloc);

	err = Error_none();

	Test_assert(t, "flushClosedHandleRefused", !FileHandleRef_flush(handle, &err) &&
		err.genericError == EGenericError_InvalidOperation
	);

	RefPtr_dec(&handle);

	//The refusals, branch by branch: NULL, and a RefPtr without a type. The wrong-typeId branch above
	// refuses a real handle wearing another platforms type.
	Test_assert(t, "flushNullRefused", !FileHandleRef_flush(nullptr, nullptr));

	{
		FileHandleRef zeroRef = { { 0 }, nullptr };

		err = Error_none();

		Test_assert(t, "flushWrongTypeRefused",
			!FileHandleRef_flush(&zeroRef, &err) && err.genericError == EGenericError_InvalidOperation
		);
	}
	//A read handle may flush: the call succeeds on it, which is how a reader syncs a file another
	// writer produced.
	if(!Test_assert(t, "openRead", File_open(&filePath, 50 * MS, EFileOpenType_Read, false, &fhType,
		&roHandle, &t->err
	)))
		goto clean;

	Test_assert(t, "flushReadHandle", FileHandleRef_flush(roHandle, &t->err));

	//The bytes written through the handle read back intact through this freshly opened handle.
	//The read goes through the page cache: it proves the content is intact, not that it is durable.
	Test_assert(t, "createReadBuf", Buffer_createUninitializedBytes(payloadLen, t->alloc, &readBack, &t->err));

	Test_assert(t, "contentIntactAfterFlush",
		FileHandleRef_read(roHandle, 0, payloadLen, &readBack, &t->err) &&
		Buffer_eq(readBack, Buffer_createRefConst(payload, payloadLen))
	);

	Buffer_free(&readBack, t->alloc);
	RefPtr_dec(&roHandle);

	//The platform rows: a read-only path refuses the by-path flush and an open handle causes a sharing violation.
	Test_fileFlushPlatformRows(t);

	//Positive by-path rows: the call succeeds on a file path and on a folder path; a missing or invalid
	// path is refused below.
	Test_assert(t, "flushFile", File_flush(&filePath, 50 * MS, t->alloc, &t->err));
	Test_assert(t, "flushFolder", File_flush(&dir, 50 * MS, t->alloc, &t->err));

	err = Error_none();
	Test_assert(t, "flushMissingRefused", !File_flush(&missing, 50 * MS, t->alloc, &err));

	err = Error_none();
	Test_assert(t, "flushEmptyRefused", !File_flush(&empty, 50 * MS, t->alloc, &err));

	//Virtual files have nothing to flush and are refused by their own branch: the error says InvalidOperation,
	// not the NotFound a physical stat of the same path would give.
	err = Error_none();
	Test_assert(t, "flushVirtualRefused", !File_flush(&virtualPath, 50 * MS, t->alloc, &err) &&
		err.genericError == EGenericError_InvalidOperation
	);

	//Positive row: the call succeeds on the renamed path, so the sync follows the resolved path, not a
	// cached type.
	Test_assert(t, "rename", File_rename(&filePath, &renamedTo, 50 * MS, t->alloc, &t->err));

	Test_assert(t, "flushRenamed", File_flush(&renamedPath, 50 * MS, t->alloc, &t->err));

clean:
	Buffer_free(&writeBuf, t->alloc);
	Buffer_free(&readBack, t->alloc);
	RefPtr_dec(&handle);
	RefPtr_dec(&roHandle);
	File_remove(&dir, 1 * SECOND, t->alloc, nullptr);
}
