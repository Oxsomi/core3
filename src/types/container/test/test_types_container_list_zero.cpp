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
//Covers zero length ListU32 ranges: GenericList_copy with count 0 and GenericList_createReverse of an empty list.

#include "types/container/list.hpp"

//test.h has an extern "C" guard, so it is included inside oxc::c, like in the other C++ suites here.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/container/list_basic_types.h"
}}

using namespace oxc::c;

extern "C" void Test_listZero(Test *t) {

	Test_setModule(t, "ListZero");

	const Allocator *alloc = t->alloc;
	Error e_rr = Error_none();

	//copy rows: two non empty lists, a const ref list and an empty list as fixtures.
	{
		ListU32 a = {}, b = {}, constList = {}, empty = {};
		const U32 values[2] = { 5, 6 };

		Bool setup = ListU32_create(3, alloc, &a, &e_rr) && ListU32_set(a, 0, 7, &e_rr) &&
			ListU32_set(a, 1, 8, &e_rr) && ListU32_set(a, 2, 9, &e_rr) &&
			ListU32_create(2, alloc, &b, &e_rr) && ListU32_set(b, 0, 1, &e_rr) &&
			ListU32_set(b, 1, 2, &e_rr) && ListU32_createRefConst(values, 2, &constList, &e_rr);
		Test_assert(t, "setup", setup);

		if(setup) {
			//A count 0 copy between two non empty lists succeeds and changes nothing.
			Test_assert(t, "copy zero count succeeds", ListU32_copy(a, 0, b, 0, 0, &e_rr));
			Test_assert(t, "copy zero count changes nothing", a.length == 3 && b.length == 2 && b.ptr[0] == 1 && b.ptr[1] == 2);

			//Offsets inside both lists succeed at count 0.
			Test_assert(t, "copy zero count inner offsets", ListU32_copy(a, 2, b, 1, 0, &e_rr));

			//The end offset of each list is allowed at count 0.
			Test_assert(t, "copy zero count end offsets", ListU32_copy(a, a.length, b, b.length, 0, &e_rr));

			//One past the src end is refused at count 0 and names the src offset.
			Bool refused = !ListU32_copy(a, a.length + 1, b, 0, 0, &e_rr);
			Test_assert(
				t, "copy zero count src past end",
				refused && e_rr.genericError == EGenericError_OutOfBounds && e_rr.paramId == 1
			);

			//One past the dst end is refused at count 0 and names the dst offset.
			refused = !ListU32_copy(a, 0, b, b.length + 1, 0, &e_rr);
			Test_assert(
				t, "copy zero count dst past end",
				refused && e_rr.genericError == EGenericError_OutOfBounds && e_rr.paramId == 3
			);

			//A const dst is refused at count 0, after the src offset check.
			refused = !ListU32_copy(a, 0, constList, 0, 0, &e_rr);
			Test_assert(t, "copy zero count const dst", refused && e_rr.genericError == EGenericError_ConstData);

			//A nonzero count into an empty list is refused by the subset bounds, not by an early exit.
			refused = !ListU32_copy(empty, 0, empty, 5, 3, &e_rr);
			Test_assert(
				t, "copy nonzero count both empty",
				refused && e_rr.genericError == EGenericError_OutOfBounds
			);
		}

		ListU32_free(&a, alloc);
		ListU32_free(&b, alloc);
		ListU32_free(&constList, alloc);
	}

	//createReverse of an empty list succeeds with an empty result and allocates nothing.
	{
		ListU32 empty = {}, rev = {}, occupied = {};

		Bool setup = ListU32_create(0, alloc, &empty, &e_rr) && ListU32_create(1, alloc, &occupied, &e_rr);
		Test_assert(t, "reverse setup", setup);

		if(setup) {
			Test_assert(t, "reverse empty succeeds", ListU32_createReverse(empty, alloc, &rev, &e_rr));
			Test_assert(t, "reverse empty result", rev.length == 0 && !rev.ptr);

			//Reverse still refuses a null result.
			Bool refused = !ListU32_createSubsetReverse(empty, 0, 0, alloc, NULL, &e_rr);
			Test_assert(t, "reverse null result refused", refused && e_rr.genericError == EGenericError_NullPointer);

			//Reverse still refuses an occupied result, before the new length 0 empty return.
			GenericList occupiedGl = ListU32_toList(occupied);
			refused = !GenericList_createSubsetReverse(occupiedGl, 0, 0, alloc, &occupiedGl, &e_rr);
			Test_assert(
				t, "reverse occupied result refused",
				refused && e_rr.genericError == EGenericError_InvalidOperation
			);
		}

		ListU32_free(&empty, alloc);
		ListU32_free(&occupied, alloc);
	}
}
