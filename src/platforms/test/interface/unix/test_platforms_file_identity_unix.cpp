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

//platforms/test/interface/unix/test_platforms_file_identity_unix.cpp
//Unix File/Identity rows: rename-while-open keeps the same file; /proc pins strongChange false, recognized filesystems true.

#include "platforms/file.hpp"

#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#if _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS
	#include <sys/param.h>
	#include <sys/mount.h>
#elif _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID
	#include <sys/vfs.h>
#endif

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the wrapper, which already
// pulled its C header dependencies in at global scope (system headers must not be first seen inside a namespace).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_fileIdentityPlatformRows(Test *t) {

	//The rows run on the shared fixture folder (platform_test_identity_tmp, created by the shared
	// test before this call) and clean up after themselves.

	//rename while open: unix renames an open file; the open stream keeps seeing the same file
	{
		CharString ownPath = CharString_createRefCStrConst("platform_test_identity_tmp/unix_own.bin");
		CharString movedPath = CharString_createRefCStrConst("platform_test_identity_tmp/unix_moved.bin");
		CharString movedName = CharString_createRefCStrConst("unix_moved.bin");

		Buffer writeBuf = Buffer_createNull();
		StreamRef *stream = nullptr;
		FileIdentity moved = { 0 };

		Bool ok = File_add(&ownPath, EFileType_File, false, t->alloc, &t->err);

		Test_assert(t, "unixAddOwn", ok);

		if(ok) {
			writeBuf = Buffer_createRefConst((const U8*) "unix A", 6);
			ok = File_write(&writeBuf, &ownPath, 0, 0, 50 * MS, false, nullptr, &t->err);
			Test_assert(t, "unixWriteOwn", ok);
			Buffer_free(&writeBuf, t->alloc);
		}

		if(ok) {
			ok = File_openStream(
				&ownPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
			);

			Test_assert(t, "unixOpenOwn", ok);
		}

		if(ok) {
			ok = File_rename(&ownPath, &movedName, 50 * MS, t->alloc, &t->err);
			Test_assert(t, "unixRenameOwn", ok);
		}

		if(ok)
			Test_assert(t, "unixRenameKeepsFile",
				FileStream_identity(stream, &moved, &t->err) && moved.file != 0 && moved.bytes == 6
			);

		RefPtr_dec(&stream);

		File_remove(&ownPath, 50 * MS, t->alloc, nullptr);
		File_remove(&movedPath, 50 * MS, t->alloc, nullptr);
	}

	//replace keeps the open stream unaffected: on unix the old file lives on through the open
	// descriptor after the path points at the new one
	{
		CharString oldPath = CharString_createRefCStrConst("platform_test_identity_tmp/unix_old.bin");
		CharString newPath = CharString_createRefCStrConst("platform_test_identity_tmp/unix_new.bin");
		CharString oldName = CharString_createRefCStrConst("unix_old.bin");

		Buffer writeBuf = Buffer_createNull();
		StreamRef *stream = nullptr;

		Bool ok = File_add(&oldPath, EFileType_File, false, t->alloc, &t->err);

		Test_assert(t, "unixAddOld", ok);

		if(ok) {
			writeBuf = Buffer_createRefConst((const U8*) "old!!", 5);
			ok = File_write(&writeBuf, &oldPath, 0, 0, 50 * MS, false, nullptr, &t->err);
			Test_assert(t, "unixWriteOld", ok);
			Buffer_free(&writeBuf, t->alloc);
		}

		if(ok) {
			ok = File_openStream(
				&oldPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
			);

			Test_assert(t, "unixOpenOld", ok);
		}

		if(ok) {
			ok = File_add(&newPath, EFileType_File, false, t->alloc, &t->err);
			Test_assert(t, "unixAddNew", ok);
		}

		if(ok) {
			writeBuf = Buffer_createRefConst((const U8*) "new!!XY", 8);
			ok = File_write(&writeBuf, &newPath, 0, 0, 50 * MS, false, nullptr, &t->err);
			Test_assert(t, "unixWriteNew", ok);
			Buffer_free(&writeBuf, t->alloc);
		}

		if(ok) {
			ok = File_rename(&newPath, &oldName, 50 * MS, t->alloc, &t->err);
			Test_assert(t, "unixRenameOver", ok);
		}

		if(ok) {
			FileIdentity oldId = { 0 }, newId = { 0 };

			Test_assert(t, "unixOpenStreamUnaffected",
				FileStream_identity(stream, &oldId, &t->err) && oldId.bytes == 5
			);

			//Reopening by path sees the new file at the old path

			StreamRef *stream2 = nullptr;

			if(Test_assert(t, "unixReopenPath", File_openStream(
				&oldPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream2, &t->err
			))) {
				Test_assert(t, "unixReopenSeesNew",
					FileStream_identity(stream2, &newId, &t->err) && newId.bytes == 8 && newId.file != oldId.file
				);
			}

			RefPtr_dec(&stream2);
		}

		RefPtr_dec(&stream);

		File_remove(&oldPath, 50 * MS, t->alloc, nullptr);
		File_remove(&newPath, 50 * MS, t->alloc, nullptr);
	}

	//strongChange is false on a filesystem the engine does not recognize (/proc reports magic 0x9fa0).
	//A symlink in the fixture folder reaches it: File_open refuses paths outside the working directory.
	{
		//A platform without /proc skips, and so does a folder that refuses symlinks (Android's shared storage)
		CharString linkPath = CharString_createRefCStrConst("platform_test_identity_tmp/procstatus");

		//Symlink and unlink need the full path: the current directory isn't the working directory on Android

		CharString linkAbsolute = CharString_createNull();
		Bool isVirtual = false;

		const Bool linkResolved = File_resolve(
			&linkPath, &isVirtual, 0, &Platform_instance->defaultDir, t->alloc, &linkAbsolute, &t->err
		);

		Test_assert(t, "procResolve", linkResolved);

		const Bool hasProc = access("/proc/self/status", F_OK) == 0;
		const Bool linked = hasProc && linkResolved && symlink("/proc/self/status", linkAbsolute.ptr) == 0;
		const Bool refused = hasProc && linkResolved && !linked && (errno == EPERM || errno == EACCES || errno == ENOSYS);

		if(!hasProc)
			Test_print(t, "/proc row skipped (no /proc on this platform)");

		else if(refused)
			Test_print(t, "/proc row skipped (the folder refuses symlinks)");

		else {
			Test_assert(t, "procSymlink", linked);

			FileHandleRef *procHandle = nullptr;

			if(Test_assert(t, "procOpen",
				File_open(&linkPath, 50 * MS, EFileOpenType_Read, false, nullptr, &procHandle, &t->err)
			)) {
				StreamRef *procStream = nullptr;

				if(Test_assert(t, "procOpenStream",
					FileHandle_openStream(&procHandle, nullptr, &procStream, &t->err)
				)) {
					FileIdentity procId = { 0 };

					Test_assert(t, "procStrongChangeFalse",
						FileStream_identity(procStream, &procId, &t->err) && procId.strongChange == false
					);

					RefPtr_dec(&procStream);
				}

				RefPtr_dec(&procHandle);        //NULL after the stream took the handle over
			}

			if(linked)
				unlink(linkAbsolute.ptr);
		}

		CharString_free(&linkAbsolute, t->alloc);
	}

	//strongChange is true on the filesystems the engine recognizes; the row reads the fixture filesystem
	// itself and skips, naming it, on every other filesystem
	{
		CharString fsPath = CharString_createRefCStrConst("platform_test_identity_tmp/fs_strong.bin");

		StreamRef *stream = nullptr;
		FileIdentity fsId = { 0 };

		Bool ok = File_add(&fsPath, EFileType_File, false, t->alloc, &t->err);

		Test_assert(t, "fsStrongAdd", ok);

		if(ok) {
			ok = File_openStream(
				&fsPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream, &t->err
			);

			Test_assert(t, "fsStrongOpen", ok);
		}

		if(ok)
			Test_assert(t, "fsStrongIdentity", FileStream_identity(stream, &fsId, &t->err));

		RefPtr_dec(&stream);

		if(ok) {
			CharString fsAbsolute = CharString_createNull();
			Bool isVirtual = false;

			const Bool fsResolved = File_resolve(
				&fsPath, &isVirtual, 0, &Platform_instance->defaultDir, t->alloc, &fsAbsolute, &t->err
			);

			Test_assert(t, "fsStrongResolve", fsResolved);

			#if _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS
				struct statfs volume = { 0 };
				Bool volumeRead = fsResolved && statfs(fsAbsolute.ptr, &volume) == 0;

				Test_assert(t, "fsStrongVolume", volumeRead);

				if(volumeRead) {
					CharString fs = CharString_createRefCStrConst(volume.f_fstypename);
					CharString apfs = CharString_createRefCStrConst("apfs");

					if(CharString_equalsStringSensitive(&fs, &apfs))
						Test_assert(t, "fsStrongChangeTrue", fsId.strongChange == true);
					else {
						CharString skipMsg = CharString_createNull();

						Bool formatted = CharString_format(
							t->alloc, &skipMsg, nullptr, "strongChange row skipped (filesystem %s)",
							volume.f_fstypename
						);

						if(formatted)
							Test_print(t, skipMsg.ptr);

						CharString_free(&skipMsg, t->alloc);
					}
				}
			#elif _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID
				struct statfs volume = { 0 };
				int fd = fsResolved ? open(fsAbsolute.ptr, O_RDONLY) : -1;
				Bool volumeRead = fd >= 0;

				if(volumeRead)
					volumeRead = fstatfs(fd, &volume) == 0;

				if(fd >= 0)
					close(fd);

				Test_assert(t, "fsStrongVolume", volumeRead);

				if(volumeRead) {
					U32 magic = (U32) volume.f_type;

					if(magic == 0x01021994u || magic == 0x58465342u || magic == 0x9123683Eu)    //tmpfs, XFS, Btrfs
						Test_assert(t, "fsStrongChangeTrue", fsId.strongChange == true);
					else if(magic == 0xEF53u)
						Test_print(t, "strongChange row skipped (ext family: the fractional ctime decides)");
					else {
						CharString skipMsg = CharString_createNull();

						Bool formatted = CharString_format(
							t->alloc, &skipMsg, nullptr, "strongChange row skipped (filesystem magic %X)", magic
						);

						if(formatted)
							Test_print(t, skipMsg.ptr);

						CharString_free(&skipMsg, t->alloc);
					}
				}
			#endif

			CharString_free(&fsAbsolute, t->alloc);
		}

		File_remove(&fsPath, 50 * MS, t->alloc, nullptr);
	}
}
