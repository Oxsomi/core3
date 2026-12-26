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

//platforms/test/interface/test_platforms_file_hpp.cpp
//
//Runs platforms/file.hpp's FileHandle, where test_platforms_hpp.cpp only compiles it: a file written, then read back
// whole, from an offset to its end and as a range inside it, with a read past the end refused, then adopted into
// a FileStream that reads it back.

#include "platforms/platform.hpp"
#include "platforms/file.hpp"
#include "types/base/time.hpp"
#include <inttypes.h>

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in there (test_types_container_hpp.cpp does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_fileHandleHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "File/HandleHpp");

	const c::Allocator &alloc = *t->alloc;
	c::Error *e_rr = &t->err;

	const c::C8 payload[] = "0123456789abcdef";
	const c::U64 length = sizeof(payload) - 1;
	const StringView loc("platform_test_hpp_read.bin");

	file::Types types(&alloc);
	oxc::Buffer whole(alloc), tail(alloc), middle(alloc), past(alloc), viaStream(alloc);
	oxc::FileHandle handle;
	oxc::FileStream stream;

	Test_assert(t, "write", file::write(c::Buffer_createRefConst(payload, length), loc, types, 0, 0, 0, true, e_rr));

	if(Test_assert(t, "open", oxc::FileHandle::open(loc, types, handle, EFileOpenType_Read, false, e_rr))) {

		Test_assert(t, "readWhole", handle.read(whole, 0, 0, e_rr) && c::Buffer_eq(
			whole.handle(), c::Buffer_createRefConst(payload, length)
		));

		Test_assert(t, "readToEnd", handle.read(tail, 10, 0, e_rr) && c::Buffer_eq(
			tail.handle(), c::Buffer_createRefConst(payload + 10, length - 10)
		));

		Test_assert(t, "readRange", handle.read(middle, 4, 6, e_rr) && c::Buffer_eq(
			middle.handle(), c::Buffer_createRefConst(payload + 4, 6)
		));

		Test_assert(t, "readPastEndFails", !handle.read(past, length, 1));
		Test_assert(t, "refusedReadLeavesNothing", !c::Buffer_length(past.handle()));

		//Refused on the range rather than on allocating it.

		c::Error rangeErr = c::Error_none();

		Test_assert(
			t, "hugeRangeRefusedOnBounds",
			!handle.read(past, 0, c::U64_MAX / 2, &rangeErr) && rangeErr.genericError == c::EGenericError_OutOfBounds
		);

		handle.release();
	}

	c::Error refusedErr = c::Error_none();

	Test_assert(
		t, "refusedWriteKeepsFile",
		!file::write(Buffer_createRefConst(payload, 4), loc, types, 0, 8, 0, true, &refusedErr) &&
		refusedErr.genericError == EGenericError_OutOfBounds && refusedErr.paramId == 3 && refusedErr.errorSubId == 0 &&
		file::read(loc, types, whole, 0, 0, 0, e_rr) && Buffer_eq(whole.handle(), Buffer_createRefConst(payload, length))
	);

	refusedErr = c::Error_none();

	Test_assert(
		t, "refusedNullBuf",
		!File_write(nullptr, &loc.handle(), 0, 0, 0, true, &types.fileHandle, &refusedErr) &&
		refusedErr.genericError == EGenericError_NullPointer && refusedErr.paramId == 0 && refusedErr.errorSubId == 0 &&
		file::read(loc, types, whole, 0, 0, 0, e_rr) && Buffer_eq(whole.handle(), Buffer_createRefConst(payload, length))
	);

	const StringView refusedLoc("platform_test_hpp_refused.bin");

	Test_assert(
		t, "refusedWriteCreatesNothing",
		!file::write(Buffer_createRefConst(payload, 4), refusedLoc, types, 0, 8, 0, true, &refusedErr) &&
		!file::has(refusedLoc, &alloc)
	);

	if(Test_assert(t, "adoptOpen", oxc::FileHandle::open(loc, types, handle, EFileOpenType_Read, false, e_rr))) {

		if(Test_assert(t, "adopt", oxc::FileStream::adopt(handle, types, stream, e_rr))) {

			Test_assert(t, "adoptEmptiesHandle", !handle.valid());
			Test_assert(t, "adoptRefCount", AtomicI64_load(&stream.data()->handle->refCount) == 1);

			Test_assert(
				t, "adoptRead",
				viaStream.createUninitializedBytes(length, e_rr) &&
				Stream_read(&stream.data()->parent, 0, length, viaStream.handle(), &alloc, e_rr) &&
				Buffer_eq(viaStream.handle(), Buffer_createRefConst(payload, length))
			);
		}

		stream.release();
	}

	//Durability: handle and path flushes, and their refusals.
	const StringView folder("platform_test_hpp_flush_dir");
	const StringView virtualPath("//OxC3_plinttst/testdata/hello.txt");
	const StringView missing("platform_test_hpp_nofile.bin");
	const StringView bad("");
	Error flushErr = Error_none();

	Test_assert(t, "addFolder", file::add(folder, EFileType_Folder, &alloc, e_rr));

	if(Test_assert(t, "openWrite", oxc::FileHandle::open(loc, types, handle, EFileOpenType_ReadWrite, true, e_rr))) {

		Test_assert(t, "writeHandle", handle.write(Buffer_createRefConst(payload, length), 0, 0, e_rr));
		Test_assert(t, "flushHandle", handle.flush(e_rr));
		Test_assert(t, "flushHandleTwice", handle.flush(e_rr));
		handle.release();
	}

	if(Test_assert(t, "openRead", oxc::FileHandle::open(loc, types, handle, EFileOpenType_Read, false, e_rr))) {
		Test_assert(t, "flushReadHandle", handle.flush(e_rr));
		handle.release();
	}

	Test_assert(t, "flushFile", file::flush(loc, &alloc, e_rr));
	Test_assert(t, "flushFolder", file::flush(folder, &alloc, e_rr));

	Test_assert(t, "flushMissingRefused", !file::flush(missing, &alloc, &flushErr) &&
		flushErr.genericError == EGenericError_NotFound && flushErr.paramId == 0 && flushErr.errorSubId == 0
	);

	flushErr = Error_none();
	Test_assert(t, "flushVirtualRefused", !file::flush(virtualPath, &alloc, &flushErr) &&
		flushErr.genericError == EGenericError_InvalidOperation && flushErr.paramId == 0 && flushErr.errorSubId == 0
	);

	flushErr = Error_none();
	Test_assert(t, "flushInvalidPathRefused", !file::flush(bad, &alloc, &flushErr) &&
		flushErr.genericError == EGenericError_InvalidParameter && flushErr.paramId == 0 && flushErr.errorSubId == 0
	);

	Test_assert(t, "removeFolder", file::remove(folder, &alloc, e_rr));

	Test_assert(t, "remove", file::remove(loc, &alloc, e_rr));
}

extern "C" void Test_fileForeachBase(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "File/ForeachBase");

	const Allocator &alloc = *t->alloc;
	Error *e_rr = &t->err;

	const StringView root("platform_foreach_base");
	const StringView top("platform_foreach_base/top.bin");
	const StringView sub("platform_foreach_base/sub");
	const StringView leaf("platform_foreach_base/sub/leaf.bin");
	const StringView decoyName("platform_foreach_decoy/");

	(void) file::remove(root, &alloc, nullptr, 1 * SECOND);

	Test_assert(t, "setup: root folder", file::add(root, EFileType_Folder, &alloc, e_rr));
	Test_assert(t, "setup: top file", file::add(top, EFileType_File, &alloc, e_rr));
	Test_assert(t, "setup: sub folder", file::add(sub, EFileType_Folder, &alloc, e_rr));
	Test_assert(t, "setup: leaf file", file::add(leaf, EFileType_File, &alloc, e_rr));

	const CharString savedAppDir = Platform_instance->appDirectory;
	const CharString savedWorkDir = Platform_instance->workDirectory;
	const Bool savedUseWorkingDir = Platform_instance->useWorkingDir;

	String decoyWorkDir(alloc);

	const Bool decoyCopy = decoyWorkDir.createCopy(StringView(savedWorkDir.ptr));

	Test_assert(t, "setup: decoy path", decoyCopy);
	Test_assert(t, "setup: decoy name", decoyWorkDir.append(decoyName, e_rr));

	Platform_instance->appDirectory = savedWorkDir;
	Platform_instance->workDirectory = decoyWorkDir.handle();

	U64 countsByType[EFileType_Invalid] = {};

	const auto countFile = [&countsByType](const FileInfo &info) {
		++countsByType[info.type];
		return true;
	};

	const Bool foreachOk = file::foreach(root, countFile, true, &alloc, e_rr, true);

	Test_assert(t, "foreachRecursiveInAppDir: returns", foreachOk);
	Test_assert(t, "foreachRecursiveCounts: folders", countsByType[EFileType_Folder] == 1);
	Test_assert(t, "foreachRecursiveCounts: files", countsByType[EFileType_File] == 2);

	Platform_instance->useWorkingDir = false;

	U64 countAll = 0;

	const Bool countOk = file::countAll(root, true, countAll, &alloc, e_rr);

	Test_assert(t, "countAllInAppDir: returns", countOk);
	Test_assert(t, "countAllInAppDir: count", countAll == 3);

	Platform_instance->appDirectory = savedAppDir;
	Platform_instance->workDirectory = savedWorkDir;
	Platform_instance->useWorkingDir = savedUseWorkingDir;

	(void) file::remove(root, &alloc, nullptr, 1 * SECOND);
}

extern "C" void Test_fileCountBases(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "File/CountBases");

	const Allocator &alloc = *t->alloc;
	Error *e_rr = &t->err;
	Platform &platform = *Platform_instance;

	//Both bases live under a directory this test creates. The installation can be read-only.

	String root(alloc), work(alloc), app(alloc);

	if(!Test_assert(t, "countPaths",
		root.format(e_rr, "platform_count_%" PRIu64, Time::now()) &&
		work.createCopy(platform.workDirectory, e_rr) && work.append(root, e_rr) && work.append("/work/", e_rr) &&
		app.createCopy(platform.workDirectory, e_rr) && app.append(root, e_rr) && app.append("/app/", e_rr)
	))
		return;

	struct RestoreDirectories {

		Platform &target;
		CharString work, app, base;
		Bool useWork;

		~RestoreDirectories() {
			target.workDirectory = work;
			target.appDirectory = app;
			target.defaultDir = base;
			target.useWorkingDir = useWork;
		}

	} restore { platform, platform.workDirectory, platform.appDirectory, platform.defaultDir, platform.useWorkingDir };

	platform.defaultDir = StringView(restore.work).handle();
	platform.useWorkingDir = true;

	if(!Test_assert(t, "createCountRoot", file::add(root, EFileType_Folder, &alloc, e_rr)))
		return;

	const auto addFile = [&](StringView suffix) {
		String path(alloc);
		return path.createCopy(root, e_rr) && path.append(suffix, e_rr) && file::add(path, EFileType_File, &alloc, e_rr);
	};

	if (
		Test_assert(t, "addWorkFile", addFile("/work/files/one")) &&
		Test_assert(t, "addAppFiles", addFile("/app/files/one") && addFile("/app/files/two"))
	) {

		platform.workDirectory = work.view().handle();
		platform.appDirectory = app.view().handle();
		platform.defaultDir = platform.appDirectory;
		platform.useWorkingDir = false;

		U64 typed = 0, all = 0;

		Test_assert(t, "countMatchesAllAppDirBase",
			file::count("files", EFileType_File, false, typed, &alloc, e_rr) &&
			file::countAll("files", false, all, &alloc, e_rr) && typed == 2 && all == 2
		);

		platform.defaultDir = platform.workDirectory;
		platform.useWorkingDir = true;

		Test_assert(t, "countMatchesAllWorkDirBase",
			file::count("files", EFileType_File, false, typed, &alloc, e_rr) &&
			file::countAll("files", false, all, &alloc, e_rr) && typed == 1 && all == 1
		);
	}

	platform.defaultDir = StringView(restore.work).handle();
	platform.useWorkingDir = true;
	Test_assert(t, "removeCountRoot", file::remove(root, &alloc, e_rr));
}
