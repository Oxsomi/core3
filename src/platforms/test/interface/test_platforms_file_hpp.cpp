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

	Test_assert(t, "remove", file::remove(loc, &alloc, e_rr));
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
