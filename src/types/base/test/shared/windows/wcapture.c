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

//types/base/test/shared/windows/wcapture.c

#include "types/test/test.h"
#include "types/base/log_write.h"
#include "types/base/constants.h"
#include <stdio.h>

#define UNICODE
#define WIN32_LEAN_AND_MEAN
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#define NOMINMAX
#include <Windows.h>

//Log writes to the process's stdout handle, so that is what the temp file replaces.

Bool Test_captureStdout(TestCaptureFunc fn, void *ctx, C8 *out, U64 outSize, U64 *length) {

	WCHAR dir[MAX_PATH + 1], path[MAX_PATH + 1];

	if(!fn || !out || !length || !GetTempPathW(MAX_PATH, dir) || !GetTempFileNameW(dir, L"oxc", 0, path))
		return false;

	const HANDLE file = CreateFileW(
		path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
		FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL
	);

	if(file == INVALID_HANDLE_VALUE) {
		DeleteFileW(path);
		return false;
	}

	const HANDLE previous = GetStdHandle(STD_OUTPUT_HANDLE);

	fflush(stdout);
	SetStdHandle(STD_OUTPUT_HANDLE, file);

	fn(ctx);
	Log_flush();

	SetStdHandle(STD_OUTPUT_HANDLE, previous);

	DWORD read = 0;
	const Bool success =
		SetFilePointer(file, 0, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
		ReadFile(file, out, (DWORD) (outSize < U32_MAX ? outSize : U32_MAX), &read, NULL);

	CloseHandle(file);

	if(success)
		*length = read;

	return success;
}
