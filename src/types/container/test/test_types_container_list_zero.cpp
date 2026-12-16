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

//types/container/test/test_types_container_list_zero.cpp

#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/list_basic_types.h"
}}

using namespace oxc::c;

extern "C" void Test_listZero(Test *t) {

	Test_setModule(t, "List: empty ranges");

	const U32 srcValues[3] = { 7, 8, 9 };
	U32 dstValues[2] = { 1, 2 };

	ListU32 src{}, dst{}, constDst{};

	const Bool setup = ListU32_createRefConst(srcValues, 3, &src, &t->err) &&
		ListU32_createRef(dstValues, 2, &dst, &t->err) && ListU32_createRefConst(dstValues, 2, &constDst, &t->err);

	if(!Test_assert(t, "setup", setup))
		return;

	Error err = Error_none();

	const Bool copied = ListU32_copy(src, 0, dst, 0, 0, &err);
	Test_assert(t, "copy nothing", copied && dstValues[0] == 1 && dstValues[1] == 2);

	const Bool copiedEnd = ListU32_copy(src, 3, dst, 2, 0, &err);
	Test_assert(t, "copy nothing at the end", copiedEnd);

	const Bool srcPastEnd = ListU32_copy(src, 4, dst, 0, 0, &err);
	Test_assert(t, "src past the end refused",
		!srcPastEnd && err.genericError == EGenericError_OutOfBounds && err.paramId == 1
	);

	const Bool dstPastEnd = ListU32_copy(src, 0, dst, 3, 0, &err);
	Test_assert(t, "dst past the end refused",
		!dstPastEnd && err.genericError == EGenericError_OutOfBounds && err.paramId == 3
	);

	const Bool toConst = ListU32_copy(src, 0, constDst, 0, 0, &err);
	Test_assert(t, "const dst refused", !toConst && err.genericError == EGenericError_ConstData);

	ListU32 empty{}, reversed{};
	const Bool reversedEmpty = ListU32_createReverse(empty, t->alloc, &reversed, &t->err);
	Test_assert(t, "reverse an empty list", reversedEmpty && !reversed.length && !reversed.ptr);
}
