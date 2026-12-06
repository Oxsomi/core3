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
//
//Runs platforms/file.h's durability rows: FileHandleRef_flush on an open handle, File_flush by path for a
//file and a folder, the refusals (no handle, closed handle, wrong type, virtual path, missing path, invalid
//path), the read-handle sync that lets a reader flush a file another writer produced, and the content that
//reads back intact after a flush. The Windows-only rows (a read-only path refusal and the sharing violation
//against an open handle) live in the platform folder test/interface/windows/, which CMake picks; this file
//calls them through Test_fileFlushPlatformRows.

#include "platforms/file.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in there (test_platforms_file_hpp.cpp does the same).

namespace oxc { namespace c {
	#include "platforms/platforms_types.h"    //EPlatformsTypeId_Window: the flush type check compares typeId
	#include "types/test/test.h"
}}

//The read-only path row is a Windows behaviour (FlushFileBuffers needs write access), so it lives in the
//platform folder test/interface/windows/, picked by CMake the way the library sources are; the unix folder
//holds its stub. No platform #if in this shared file.
extern "C" void Test_fileFlushPlatformRows(oxc::c::Test *t);

extern "C" void Test_fileFlush(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "File/Flush");

	c::CharString dir = c::CharString_createRefCStrConst("platform_test_flush_tmp");
	c::CharString filePath = c::CharString_createRefCStrConst("platform_test_flush_tmp/flush.bin");

	//Declared before the first goto: clean releases both handles, so they may not be indeterminate.
	c::RefPtrType fhType = c::FileHandle_makeType(t->alloc);
	c::RefPtrType otherType = fhType;
	otherType.typeId = (c::TypeId) c::EPlatformsTypeId_Window;
	c::FileHandleRef *handle = nullptr;
	c::FileHandleRef *roHandle = nullptr;
	c::Buffer writeBuf = c::Buffer_createNull();
	c::Buffer readBack = c::Buffer_createNull();

	const c::C8 *payload = "flush me to disk";
	const c::U64 payloadLen = 16;

	c::CharString missing = c::CharString_createRefCStrConst("platform_test_flush_tmp/no_such_flush_file.bin");
	c::CharString empty = c::CharString_createNull();
	c::CharString virtualPath = c::CharString_createRefCStrConst("//OxC3_plinttst/testdata/hello.txt");
	c::CharString renamedTo = c::CharString_createRefCStrConst("flush2.bin");
	c::CharString renamedPath = c::CharString_createRefCStrConst("platform_test_flush_tmp/flush2.bin");
	c::Error err = c::Error_none();

	c::File_remove(&dir, 1 * c::SECOND, t->alloc, nullptr);

	if(!Test_assert(t, "addDir", c::File_add(&dir, c::EFileType_Folder, false, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "addFile", c::File_add(&filePath, c::EFileType_File, false, t->alloc, &t->err)))
		goto clean;

	if(!Test_assert(t, "open", c::File_open(&filePath, 50 * c::MS, c::EFileOpenType_Write, false, &fhType,
		&handle, &t->err
	)))
		goto clean;

	writeBuf = c::Buffer_createRefConst((const c::U8 *) payload, payloadLen);

	Test_assert(t, "write", c::FileHandleRef_write(handle, 0, payloadLen, &writeBuf, &t->err));

	//The positive rows check the call succeeds on that kind of target. A test cannot observe durability
	//(the drive cache is not readable from here), so a `return true` mutant passes every positive row and
	//fails only the refusal rows.
	Test_assert(t, "flushHandle", c::FileHandleRef_flush(handle, &t->err));
	Test_assert(t, "flushHandleTwice", c::FileHandleRef_flush(handle, &t->err));    //Repeating a flush is safe.

	//The type check compares typeId, not only nullness: the real handle wearing another platforms type
	//(Window, not FileHandle) is refused. The object behind the RefPtr stays the real one, so a mutant
	//that drops the typeId compare runs fsync on the live handle instead of refusing.
	{
		const c::RefPtrType *savedType = handle->refPtrType;

		handle->refPtrType = &otherType;

		err = c::Error_none();

		Test_assert(t, "flushOtherTypeRefused",
			!c::FileHandleRef_flush(handle, &err) && err.genericError == c::EGenericError_InvalidOperation
		);

		handle->refPtrType = savedType;
	}

	//A released handle: the type's free callback closes the fd and zeroes the FileHandle while the
	//RefPtr itself lives on. The flush refuses it as not open instead of syncing a dead fd.
	fhType.free(RefPtr_data(handle, c::FileHandle), t->alloc);

	err = c::Error_none();

	Test_assert(t, "flushClosedHandleRefused", !c::FileHandleRef_flush(handle, &err) &&
		err.genericError == c::EGenericError_InvalidOperation
	);

	c::RefPtr_dec(&handle);

	//The refusals, branch by branch: NULL, and a RefPtr without a type. The wrong-typeId branch above
	//refuses a real handle wearing another platforms type.
	Test_assert(t, "flushNullRefused", !c::FileHandleRef_flush(nullptr, nullptr));

	{
		c::FileHandleRef zeroRef = { { 0 }, nullptr };

		err = c::Error_none();

		Test_assert(t, "flushWrongTypeRefused",
			!c::FileHandleRef_flush(&zeroRef, &err) && err.genericError == c::EGenericError_InvalidOperation
		);
	}
	//A read handle may flush: the call succeeds on it, which is how a reader syncs a file another
	//writer produced.
	if(!Test_assert(t, "openRead", c::File_open(&filePath, 50 * c::MS, c::EFileOpenType_Read, false, &fhType,
		&roHandle, &t->err
	)))
		goto clean;

	Test_assert(t, "flushReadHandle", c::FileHandleRef_flush(roHandle, &t->err));

	//The bytes written through the handle read back intact through this freshly opened handle. The read
	//buffer is pre-sized like the direct-handle rows do, since FileHandleRef_read refuses an output too
	//small. This reads through the page cache: it proves the content is intact, not that it is durable.
	Test_assert(t, "createReadBuf", c::Buffer_createUninitializedBytes(payloadLen, t->alloc, &readBack, &t->err));

	Test_assert(t, "contentIntactAfterFlush",
		c::FileHandleRef_read(roHandle, 0, payloadLen, &readBack, &t->err) &&
		c::Buffer_eq(readBack, c::Buffer_createRefConst(payload, payloadLen))
	);

	c::Buffer_free(&readBack, t->alloc);
	c::RefPtr_dec(&roHandle);

	//The Windows rows live in the platform folder, which CMake picks: a read-only path refuses the write
	//open and the by-path flush fails with the platform error, and a by-path flush of a file an OxC3
	//handle holds open hits a sharing violation (File_openPhysical shares read-only or nothing).
	Test_fileFlushPlatformRows(t);

	//Positive by-path rows: the call succeeds on a file path and on a folder path; a missing or invalid
	//path is refused below.
	Test_assert(t, "flushFile", c::File_flush(&filePath, 50 * c::MS, t->alloc, &t->err));
	Test_assert(t, "flushFolder", c::File_flush(&dir, 50 * c::MS, t->alloc, &t->err));

	err = c::Error_none();
	Test_assert(t, "flushMissingRefused", !c::File_flush(&missing, 50 * c::MS, t->alloc, &err));

	err = c::Error_none();
	Test_assert(t, "flushEmptyRefused", !c::File_flush(&empty, 50 * c::MS, t->alloc, &err));

	//Virtual files have nothing to flush and are refused by their own branch: the error says InvalidOperation,
	//not the NotFound a physical stat of the same path would give.
	err = c::Error_none();
	Test_assert(t, "flushVirtualRefused", !c::File_flush(&virtualPath, 50 * c::MS, t->alloc, &err) &&
		err.genericError == c::EGenericError_InvalidOperation
	);

	//Positive row: the call succeeds on the renamed path, so the sync follows the resolved path, not a
	//cached type.
	Test_assert(t, "rename", c::File_rename(&filePath, &renamedTo, 50 * c::MS, t->alloc, &t->err));

	Test_assert(t, "flushRenamed", c::File_flush(&renamedPath, 50 * c::MS, t->alloc, &t->err));

clean:
	c::Buffer_free(&writeBuf, t->alloc);
	c::Buffer_free(&readBack, t->alloc);
	c::RefPtr_dec(&handle);
	c::RefPtr_dec(&roHandle);
	c::File_remove(&dir, 1 * c::SECOND, t->alloc, nullptr);
}
