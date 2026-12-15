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

//platforms/test/interface/unix/test_platforms_file_unix.cpp
//The platform file rows for descriptor 0: a handle that receives descriptor 0 reads back and closes like any other.

#include "platforms/file.hpp"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_filePlatformRows(Test *t) {

	using namespace oxc;

	Test_setModule(t, "File/FdZero");

	const c::Allocator &alloc = *t->alloc;
	c::Error *e_rr = &t->err;

	const C8 payload[] = "abcd";
	const U64 length = sizeof(payload) - 1;
	const StringView loc("platform_test_fd0.bin");

	file::Types types(&alloc);
	oxc::Buffer out(alloc);
	oxc::FileHandle handle;

	if(!Test_assert(t, "writePayload", file::write(
		Buffer_createRefConst(payload, length), loc, types, 0, 0, 0, true, e_rr
	))) {
		(void) file::remove(loc, &alloc, nullptr);
		return;
	}

	const int saved = dup(STDIN_FILENO);
	const Bool wasClosed = saved < 0 && errno == EBADF;
	const int flags = saved >= 0 ? fcntl(STDIN_FILENO, F_GETFD) : -1;
	const Bool ready = wasClosed || (flags >= 0 && close(STDIN_FILENO) == 0);

	if(Test_assert(t, "freeStdin", ready)) {
		const Bool opened = oxc::FileHandle::open(loc, types, handle, c::EFileOpenType_Read, false, e_rr);
		const Bool onZero = opened && handle.data()->ext == (void*) (intptr_t) 1;
		Test_assert(t, "fdZeroRead", onZero && handle.read(out, 0, 0, e_rr) &&
			Buffer_eq(out.handle(), Buffer_createRefConst(payload, length))
		);

		handle.release();
		Test_assert(t, "fdZeroClosed", onZero && fcntl(STDIN_FILENO, F_GETFD) == -1 && errno == EBADF);
	}

	if(saved >= 0) {
		if(flags >= 0)
			Test_assert(t, "restoreStdin", dup2(saved, STDIN_FILENO) == STDIN_FILENO &&
				fcntl(STDIN_FILENO, F_SETFD, flags) == 0
			);

		close(saved);
	}

	Test_assert(t, "remove", file::remove(loc, &alloc, e_rr));
}
