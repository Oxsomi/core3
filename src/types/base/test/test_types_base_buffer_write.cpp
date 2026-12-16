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

//types/base/test/test_types_base_buffer_write.cpp

#include "types/base/bool_arg.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/buffer_base.h"
}}

using namespace oxc::c;

extern "C" void Test_bufferWrite(Test *t) {

	Test_setModule(t, "Buffer write");

	const U32 data[2] = { 0, 0 };
	const Buffer constBuf = Buffer_createRefConst(data, sizeof(data));

	Error err = Error_none();
	const Bool wroteConst = Buffer_writeU32(constBuf, 4, 1, &err);
	Test_assert(t, "const buffer refuses", !wroteConst && err.genericError == EGenericError_ConstData);

	const Bool wroteConstNoError = Buffer_writeU32(constBuf, 4, 1, NULL);
	Test_assert(t, "const buffer refuses without error output", !wroteConstNoError);

	U32 writable[2] = { 0, 0 };
	const Bool wrote = Buffer_writeU32(Buffer_createRef(writable, sizeof(writable)), 4, 1, &err);
	Test_assert(t, "writable buffer is written", wrote && !writable[0] && writable[1] == 1);
}
