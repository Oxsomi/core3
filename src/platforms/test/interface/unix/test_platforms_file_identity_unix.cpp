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
//Unix File/Identity rows: rename-while-open keeps the same file; /proc pins strongChange false, recognized filesystems
// true; a device file is refused.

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

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Adds a file under the fixture folder, writes the bytes (NULL for none) and opens a read stream (NULL to skip);
// the steps fold into the calling row, so a failure fails that row with its error in t->err

static Bool unixIdentityFile(Test *t, const CharString *path, const U8 *bytes, U64 size, StreamRef **stream) {

	Bool ok = File_add(path, EFileType_File, false, t->alloc, &t->err);

	if(ok && bytes != nullptr) {
		Buffer writeBuf = Buffer_createRefConst(bytes, size);
		ok = File_write(&writeBuf, path, 0, 0, 50 * MS, false, nullptr, &t->err);
		Buffer_free(&writeBuf, t->alloc);
	}

	if(ok && stream != nullptr)
		ok = File_openStream(path, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, stream, &t->err);

	return ok;
}

extern "C" void Test_fileIdentityPlatformRows(Test *t) {

	//The rows run on the shared fixture folder (platform_test_identity_tmp, created by the shared
	// test before this call) and clean up after themselves.

	//rename while open: unix renames an open file; the open stream keeps seeing the same file
	{
		CharString ownPath = CharString_createRefCStrConst("platform_test_identity_tmp/unix_own.bin");
		CharString movedPath = CharString_createRefCStrConst("platform_test_identity_tmp/unix_moved.bin");
		CharString movedName = CharString_createRefCStrConst("unix_moved.bin");

		StreamRef *stream = nullptr;
		FileIdentity idBefore = { 0 }, idAfter = { 0 };

		Bool ok = unixIdentityFile(t, &ownPath, (const U8*) "unix A", 6, &stream);

		if(ok)
			ok = FileStream_identity(stream, &idBefore, &t->err);

		if(ok)
			ok = File_rename(&ownPath, &movedName, 50 * MS, t->alloc, &t->err);

		Test_assert(t, "unixRenameKeepsFile",
			ok && FileStream_identity(stream, &idAfter, &t->err) &&
			idAfter.device == idBefore.device && idAfter.file == idBefore.file && idAfter.bytes == idBefore.bytes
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

		StreamRef *stream = nullptr, *stream2 = nullptr;
		FileIdentity oldBefore = { 0 }, oldId = { 0 }, newId = { 0 };

		Bool ok = unixIdentityFile(t, &oldPath, (const U8*) "old!!", 5, &stream);

		if(ok)
			ok = unixIdentityFile(t, &newPath, (const U8*) "new!!XYZ", 8, nullptr);

		if(ok)
			ok = FileStream_identity(stream, &oldBefore, &t->err);

		if(ok)
			ok = File_rename(&newPath, &oldName, 50 * MS, t->alloc, &t->err);

		Test_assert(t, "unixOpenStreamUnaffected",
			ok && FileStream_identity(stream, &oldId, &t->err) &&
			oldId.device == oldBefore.device && oldId.file == oldBefore.file && oldId.bytes == oldBefore.bytes
		);

		//Reopening by path sees the new file at the old path

		const Bool reopened = File_openStream(
			&oldPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &stream2, &t->err
		);

		Test_assert(t, "unixReopenSeesNew",
			reopened && FileStream_identity(stream2, &newId, &t->err) && newId.bytes == 8 && newId.file != oldId.file
		);

		RefPtr_dec(&stream2);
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

		const Bool hasProc = access("/proc/self/status", F_OK) == 0;
		const Bool linked = hasProc && linkResolved && symlink("/proc/self/status", linkAbsolute.ptr) == 0;
		const Bool refused = hasProc && linkResolved && !linked && (errno == EPERM || errno == EACCES || errno == ENOSYS);

		if(!hasProc)
			Test_print(t, "/proc row skipped (no /proc on this platform)");

		else if(refused)
			Test_print(t, "/proc row skipped (the folder refuses symlinks)");

		else {
			StreamRef *procStream = nullptr;
			FileIdentity procId = { 0 };
			const Bool opened = linked && File_openStream(
				&linkPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &procStream, &t->err
			);

			Test_assert(t, "procStrongChangeFalse",
				linkResolved && linked && opened && FileStream_identity(procStream, &procId, &t->err) &&
				procId.strongChange == false
			);

			RefPtr_dec(&procStream);

			if(linked)
				unlink(linkAbsolute.ptr);
		}

		CharString_free(&linkAbsolute, t->alloc);
	}

	//A file that is not a regular file (the /dev/null device) is refused with InvalidOperation and the identity
	// stays untouched. It is reached the same way, through a symlink in the fixture folder
	{
		CharString linkPath = CharString_createRefCStrConst("platform_test_identity_tmp/devnull");
		CharString linkAbsolute = CharString_createNull();
		Bool isVirtual = false;

		const Bool linkResolved = File_resolve(
			&linkPath, &isVirtual, 0, &Platform_instance->defaultDir, t->alloc, &linkAbsolute, &t->err
		);

		const Bool hasDevice = access("/dev/null", F_OK) == 0;
		const Bool linked = hasDevice && linkResolved && symlink("/dev/null", linkAbsolute.ptr) == 0;
		const Bool refused = hasDevice && linkResolved && !linked && (errno == EPERM || errno == EACCES || errno == ENOSYS);

		if(!hasDevice)
			Test_print(t, "Device row skipped (no /dev/null on this platform)");

		else if(refused)
			Test_print(t, "Device row skipped (the folder refuses symlinks)");

		else {
			StreamRef *deviceStream = nullptr;
			FileIdentity probe = { .bytes = 1, .device = 2, .file = 3, .modified = 4, .changed = 5, .strongChange = true };
			Error e = Error_none();

			const Bool opened = linked && File_openStream(
				&linkPath, 50 * MS, EFileOpenType_Read, false, nullptr, nullptr, &deviceStream, &t->err
			);

			Test_assert(t, "refuseNotRegular",
				linkResolved && opened && !FileStream_identity(deviceStream, &probe, &e) &&
				e.genericError == EGenericError_InvalidOperation && probe.bytes == 1 && probe.device == 2 &&
				probe.file == 3 && probe.modified == 4 && probe.changed == 5 && probe.strongChange == true
			);

			RefPtr_dec(&deviceStream);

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

		//The setup is part of the row: a failed add or open fails it instead of skipping the row
		const Bool ok = Test_assert(t, "fsStrongIdentity",
			unixIdentityFile(t, &fsPath, nullptr, 0, &stream) && FileStream_identity(stream, &fsId, &t->err)
		);

		RefPtr_dec(&stream);

		if(ok) {
			CharString fsAbsolute = CharString_createNull();
			Bool isVirtual = false;

			const Bool fsResolved = File_resolve(
				&fsPath, &isVirtual, 0, &Platform_instance->defaultDir, t->alloc, &fsAbsolute, &t->err
			);

			Test_assert(t, "fsStrongResolve", fsResolved);

			Bool recognized = false, extFamily = false, volumeRead = false, volumeQueried = false;
			CharString fsName = CharString_createNull();

			#if _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS
				struct statfs volume = { 0 };

				volumeQueried = true;
				volumeRead = fsResolved && statfs(fsAbsolute.ptr, &volume) == 0;

				if(volumeRead) {
					fsName = CharString_createRefCStrConst(volume.f_fstypename);
					CharString apfs = CharString_createRefCStrConst("apfs");
					recognized = CharString_equalsStringSensitive(&fsName, &apfs);
				}
			#elif _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID
				struct statfs volume = { 0 };
				int fd = fsResolved ? open(fsAbsolute.ptr, O_RDONLY) : -1;

				volumeQueried = true;
				volumeRead = fd >= 0 && fstatfs(fd, &volume) == 0;

				if(fd >= 0)
					close(fd);

				if(volumeRead) {
					const U32 magic = (U32) volume.f_type;

					recognized = magic == 0x01021994u || magic == 0x58465342u || magic == 0x9123683Eu;    //tmpfs, XFS, Btrfs
					extFamily = magic == 0xEF53u;
					CharString_format(t->alloc, &fsName, nullptr, "%X", magic);
				}
			#endif

			//Platforms without a filesystem query here (Web) skip the row; the others must read the volume

			if(!volumeQueried)
				Test_print(t, "strongChange row skipped (no filesystem query on this platform)");

			else if(Test_assert(t, "fsStrongVolume", volumeRead)) {

				if(recognized)
					Test_assert(t, "fsStrongChangeTrue", fsId.strongChange == true);

				else if(extFamily)
					Test_print(t, "strongChange row skipped (ext family: the fractional ctime decides)");

				else {
					CharString skipMsg = CharString_createNull();

					const Bool formatted = CharString_format(
						t->alloc, &skipMsg, nullptr, "strongChange row skipped (filesystem %s)",
						fsName.ptr ? fsName.ptr : "unknown"
					);

					if(formatted)
						Test_print(t, skipMsg.ptr);

					CharString_free(&skipMsg, t->alloc);
				}
			}

			CharString_free(&fsName, t->alloc);
			CharString_free(&fsAbsolute, t->alloc);
		}

		File_remove(&fsPath, 50 * MS, t->alloc, nullptr);
	}
}
