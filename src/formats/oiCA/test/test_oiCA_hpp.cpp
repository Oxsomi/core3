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

//formats/oiCA/test/test_oiCA_hpp.cpp

//Ownership in the C++ oiCA layer: the wrapper frees what it takes; the suite's leak check is the assertion.
//The second half walks the generated surface, one row per CAFile_* method no C++ test reached before.

#include "formats/oiCA.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_edit.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

//foreach visits every child; this callback only counts them.
static Bool caCountEntry(const FileInfo *info, void *object, const Allocator *alloc, Error *e_rr) {
	(void) info; (void) alloc; (void) e_rr;
	*static_cast<U64 *>(object) += 1;
	return true;
}

extern "C" void Test_CAHppWrapper(Test *t) {

	Test_setModule(t, "oxc::CAFile ownership");

	//One file in the root folder, written once; every read below reads the same bytes back.

	CharString name = CharString_createRefCStrConst("a");
	const oxc::MemoryStreamType streamType(t->alloc);

	oxc::CAFile src(*t->alloc);
	oxc::Buffer bytes(*t->alloc);
	oxc::RefPtr<MemoryStream> written;
	MemoryStreamRef *rawStream = NULL;
	U64 off = 0;

	Bool setup = src.create(&kCASettings, 0, 0, &t->err) &&
		src.addFile(CAHandle_Root, &name, 0, &t->err) != CAHandle_Invalid &&
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &streamType.type, &rawStream, &t->err);

	written = oxc::RefPtr<MemoryStream>::adopt(rawStream);

	setup = setup &&
		src.write(NULL, written.handle(), &off, &t->err) &&
		bytes.createUninitializedBytes(off, &t->err) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(written.data()->data.ptr, off));

	oxc::MemoryStream stream;

	if(!Test_assert(t, "setup", setup && oxc::MemoryStream::fromBufferRegion(bytes, streamType, stream, 0, 0, &t->err)))
		return;

	//An archive that still owns its root folder at scope end has to leave nothing behind for the leak checker.

	{
		oxc::CAFile scoped(*t->alloc);
		Test_assert(t, "destructor frees: archive created", scoped.create(&kCASettings, 8, 4, &t->err));
	}

	//A move hands the contents over and leaves the source zeroed.

	oxc::CAFile source(*t->alloc);

	if(!Test_assert(t, "read", source.read(stream, NULL, 0, NULL)))
		return;

	Test_assert(t, "read: one file", source.handle().files.length == 1);

	oxc::CAFile moved(static_cast<oxc::CAFile&&>(source));

	Test_assert(t, "move: source empty", !DLFile_isAllocated(&source.handle().names) && !source.handle().files.length);
	Test_assert(t, "move: target holds the file", moved.handle().files.length == 1);

	//The second read onto the same archive is the release-first check:
	// CAFile_read refuses an allocated target, so it only succeeds if read() freed the first one.

	Test_assert(t, "read releases first", moved.read(stream, NULL, 0, NULL));
	Test_assert(t, "read releases first: one file again", moved.handle().files.length == 1);

	//From here every remaining CAFile_* gets exactly one row through the generated method.
	//Shape: root holds the loaded file "a" and folder "d"; "d" holds file "b".

	CharString folderName = CharString_createRefCStrConst("d");
	CharString fileName = CharString_createRefCStrConst("b");

	const CAHandle dir = moved.addFolder(CAHandle_Root, &folderName, &t->err);
	Test_assert(t, "addFolder", dir != CAHandle_Invalid);

	const CAHandle sub = moved.add(dir, &fileName, 0, true, &t->err);
	Test_assert(t, "add", sub != CAHandle_Invalid);

	Test_assert(t, "version", moved.version() != 0);        //add bumps the debug generation counter

	const CAHandle fileA = moved.fileAt(CAHandle_Root, 0);

	Test_assert(t, "fileAt", fileA != CAHandle_Invalid && moved.fileAt(CAHandle_Root, 1) == CAHandle_Invalid);
	Test_assert(t, "dirAt", moved.dirAt(CAHandle_Root, 0) == dir);
	Test_assert(t, "fileObjectAt", moved.fileObjectAt(CAHandle_Root, 0) == dir &&
		moved.fileObjectAt(CAHandle_Root, 1) == fileA
	);

	Test_assert(t, "fileCount", moved.fileCount(CAHandle_Root, false) == 1 && moved.fileCount(CAHandle_Root, true) == 2);
	Test_assert(t, "dirCount", moved.dirCount(CAHandle_Root, false) == 1 && moved.dirCount(fileA, false) == 0);
	Test_assert(t, "fileObjectCount", moved.fileObjectCount(CAHandle_Root, true) == 3);
	Test_assert(t, "getFolderInfoPtr", moved.getFolderInfoPtr(dir) == moved.handle().folders.ptr + CAHandle_getId(dir));
	Test_assert(t, "getFileInfoPtr", moved.getFileInfoPtr(fileA) == moved.handle().files.ptr + CAHandle_getId(fileA));
	Test_assert(t, "resolveSubFile", moved.resolveSubFile(CAHandle_Root, CharString_createRefCStrConst("a")) == fileA);
	Test_assert(t, "resolveSubFolder", moved.resolveSubFolder(CAHandle_Root, CharString_createRefCStrConst("d")) == dir);
	Test_assert(t, "resolveSubObject", moved.resolveSubObject(dir, CharString_createRefCStrConst("b")) == sub);
	Test_assert(t, "resolveFile", moved.resolveFile(CharString_createRefCStrConst("a")) == fileA);
	Test_assert(t, "resolveFolder", moved.resolveFolder(CharString_createRefCStrConst("d")) == dir);
	Test_assert(t, "resolve", moved.resolve(CharString_createRefCStrConst("d/b")) == sub);
	Test_assert(t, "hasSubFile", moved.hasSubFile(CAHandle_Root, CharString_createRefCStrConst("a")));
	Test_assert(t, "hasSubFolder", moved.hasSubFolder(CAHandle_Root, CharString_createRefCStrConst("d")));
	Test_assert(t, "hasSubObject", moved.hasSubObject(dir, CharString_createRefCStrConst("b")));

	const CharString shortName = moved.getName(fileA);
	Test_assert(t, "getName", CharString_equalsCStringSensitive(&shortName, "a"));

	oxc::String fullName(*t->alloc);
	Test_assert(t, "getFullName",
		moved.getFullName(sub, &fullName.handle(), &t->err) && CharString_equalsCStringSensitive(&fullName.handle(), "d/b")
	);

	FileInfo info = {};
	const Bool infoOk = moved.getInfo(fileA, &info, &t->err);
	const Bool infoShape = infoOk && info.type == EFileType_File && info.fileSize == 0;
	FileInfo_free(&info, t->alloc);
	Test_assert(t, "getInfo", infoShape);

	U64 visited = 0;
	Test_assert(t, "foreach", moved.foreach(CAHandle_Root, caCountEntry, &visited, false, &t->err) && visited == 2);

	Test_assert(t, "fileSize", moved.fileSize(fileA) == 0);
	Test_assert(t, "fileParent", moved.fileParent(sub) == CAHandle_getId(dir));
	Test_assert(t, "isLoaded", moved.isLoaded(fileA));

	const Ns stamp = 1700000000ULL * 1000000000ULL;        //ms-aligned, the stored precision
	Test_assert(t, "setTime", moved.setTime(fileA, stamp, &t->err));
	Test_assert(t, "fileTime", moved.fileTime(fileA) == stamp);

	Bool valid = false;
	const Buffer data = moved.getData(fileA, &valid);
	Test_assert(t, "getData", valid && Buffer_length(data) == 0);

	valid = false;
	const Buffer dataConst = moved.getDataConst(fileA, &valid);
	Test_assert(t, "getDataConst", valid && Buffer_length(dataConst) == 0);

	U64 streamOff = 0;
	Test_assert(t, "getDataStream", moved.getDataStream(fileA, &streamOff) == NULL &&
		streamOff == U64_MAX        //fully loaded
	);

	oxc::MemoryStreamType writeType(t->alloc);
	MemoryStreamRef *rawOut = NULL;
	const Bool outCreated = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &writeType.type, &rawOut, &t->err);
	oxc::RefPtr<MemoryStream> outStream = oxc::RefPtr<MemoryStream>::adopt(rawOut);
	U64 writtenOff = 0;
	Test_assert(t, "write", outCreated && moved.write(NULL, outStream.handle(), &writtenOff, &t->err) && writtenOff > 0);

	ECompareResult cmp = ECompareResult_Unordered;
	Test_assert(t, "dataEqual",
		moved.dataEqual(fileA, moved, fileA, &cmp, &t->err) && cmp == ECompareResult_Eq
	);

	oxc::CAFile other(*t->alloc);
	CharString zName = CharString_createRefCStrConst("z");
	oxc::CAFile combined(*t->alloc);
	const Bool otherOk = other.create(&kCASettings, 0, 0, &t->err) &&
		other.addFile(CAHandle_Root, &zName, 0, &t->err) != CAHandle_Invalid;
	Test_assert(t, "combine", otherOk &&
		moved.combine(other, EArchiveCombineMode_AcceptA, EArchiveCombineFlags_None, &combined.handle(), &t->err) &&
		combined.handle().files.length == 3        //copy of a (a, d/b) plus z
	);

	oxc::CAFile copy(*t->alloc);
	Test_assert(t, "createCopy",
		copy.createCopy(moved, &t->err) && copy.handle().files.length == 2
	);

	oxc::Buffer fresh(*t->alloc);
	const U8 extra[] = { 0xAA, 0xBB, 0xCC };
	Test_assert(t, "setData", fresh.createUninitializedBytes(sizeof(extra), &t->err) &&
		Buffer_memcpy(fresh.handle(), Buffer_createRefConst(extra, sizeof(extra))) &&
		moved.setData(sub, &fresh.handle(), &t->err) && moved.isLoaded(sub)
	);

	MemoryStreamRef *rawData = NULL;
	const Bool dataCreated = MemoryStream_create(sizeof(extra), EMemoryStreamFlags_None, &writeType.type, &rawData, &t->err);
	Test_assert(t, "setDataStream", dataCreated &&
		moved.setDataStream(sub, &rawData, 0, sizeof(extra), &t->err) && !moved.isLoaded(sub)
	);

	CharString renamed = CharString_createRefCStrConst("a2");
	const Bool renamedOk = moved.rename(fileA, &renamed, &t->err);
	const CharString afterRename = moved.getName(fileA);
	Test_assert(t, "rename", renamedOk && CharString_equalsCStringSensitive(&afterRename, "a2"));

	Test_assert(t, "move", moved.move(fileA, dir, &t->err) && moved.fileParent(fileA) == CAHandle_getId(dir));

	CharString cName = CharString_createRefCStrConst("c");
	Test_assert(t, "addFile", moved.addFile(CAHandle_Root, &cName, 0, &t->err) != CAHandle_Invalid);

	Test_assert(t, "removeFile", moved.removeFile(fileA, &t->err));
	Test_assert(t, "remove", moved.remove(sub, &t->err));
	Test_assert(t, "removeFolder", moved.removeFolder(dir, &t->err) && moved.dirCount(CAHandle_Root, false) == 0);
}
