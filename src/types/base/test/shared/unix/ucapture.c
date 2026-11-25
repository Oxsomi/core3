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

//types/base/test/shared/unix/ucapture.c

#include "types/test/test.h"
#include "types/base/log_write.h"
#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_OSX

	#include <stdio.h>
	#include <stdlib.h>
	#include <unistd.h>

	//Log writes to descriptor 1, so that is what the temp file replaces.
	//What a failed flush leaves in stdout's buffer is written before the descriptor is put back.

	Bool Test_captureStdout(TestCaptureFunc fn, void *ctx, C8 *out, U64 outSize, U64 *length) {

		if(!fn || !out || !length)
			return false;

		C8 path[] = "/tmp/oxc3_capture_XXXXXX";
		const int file = mkstemp(path);

		if(file < 0)
			return false;

		unlink(path);

		fflush(stdout);
		const int previous = dup(STDOUT_FILENO);

		if(previous < 0 || dup2(file, STDOUT_FILENO) < 0) {

			if(previous >= 0)
				close(previous);

			close(file);
			return false;
		}

		fn(ctx);
		Log_flush();

		U64 total = 0;
		Bool success = true;

		while(success && total < outSize) {

			const ssize_t read = pread(file, out + total, outSize - total, (off_t) total);

			if(read < 0)
				success = false;

			if(read <= 0)
				break;

			total += (U64) read;
		}

		fflush(stdout);
		dup2(previous, STDOUT_FILENO);
		close(previous);
		close(file);

		if(success)
			*length = total;

		return success;
	}

#else

	Bool Test_captureStdout(TestCaptureFunc fn, void *ctx, C8 *out, U64 outSize, U64 *length) {
		(void) fn; (void) ctx; (void) out; (void) outSize; (void) length;
		return false;
	}

#endif
