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

//types/container/test/test_types_container_list_basic_sort.cpp
//ListU8/ListU64/ListI8/ListF32 sort on a scratch array: ascending order and the edge sizes.

#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/list_impl.h"
	#include "types/base/error.h"
}}

//This TU drives the C List API directly (the oxc::List RAII wrapper is deliberately not used), so the whole
// oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//Expected orders produced by a reference sort of each input; the inputs cover the type's extremes,
// negatives, duplicates and a repeated value.
static const U8 u8_in[] = {200, 3, 128, 0, 255, 42, 7, 99};
static const U8 u8_out[] = {0, 3, 7, 42, 99, 128, 200, 255};
static const U64 u64_in[] = {18446744073709551615ULL, 0ULL, 5ULL, 1000000ULL, 3ULL, 18446744073709551614ULL, 1ULL};
static const U64 u64_out[] = {0ULL, 1ULL, 3ULL, 5ULL, 1000000ULL, 18446744073709551614ULL, 18446744073709551615ULL};
static const I8 i8_in[] = {-128, 5, -3, 127, 0, -1, 42, -128};
static const I8 i8_out[] = {-128, -128, -3, -1, 0, 5, 42, 127};
static const F32 f32_in[] = {3.5f, -2.25f, 0.0f, 100.0f, -0.5f, 7.0f, 1.5f, -2.25f};
static const F32 f32_out[] = {-2.25f, -2.25f, -0.5f, 0.0f, 1.5f, 3.5f, 7.0f, 100.0f};

//Copies the oracle input into a scratch array, sorts it through the typed wrapper, compares against the oracle
// output and checks the list still refers to the array at the same length.
#define TEST_LIST_SORT(LISTTYPE, ELEMTYPE, IN, OUT)                                             \
	do {                                                                                        \
		const U64 n = sizeof(IN) / sizeof(IN[0]);                                               \
		ELEMTYPE arr[sizeof(IN) / sizeof(IN[0])];                                               \
		for(U64 i = 0; i < n; ++i)                                                              \
			arr[i] = IN[i];                                                                     \
		LISTTYPE l = { };                                                          \
		Test_assert(t, #LISTTYPE "_sort createRef", LISTTYPE##_createRef(arr, n, &l, e_rr));    \
		Test_assert(t, #LISTTYPE "_sort ascending", LISTTYPE##_sort(l));                        \
		Bool sorted = true;                                                                     \
		for(U64 i = 0; i < n; ++i)                                                              \
			sorted = (sorted && arr[i] == OUT[i]);                                              \
		Test_assert(t, #LISTTYPE "_sort matches oracle", sorted);                               \
		Test_assert(t, #LISTTYPE "_sort length and ptr intact", l.length == n && l.ptr == arr); \
	}                                                                                           \
	while(0)

extern "C" void Test_listBasicSort(Test *t) {

	Error *e_rr = &t->err;

	Test_setModule(t, "ListSort");

	//sort: ascending order on the oracle inputs, for each basic element type; the list keeps pointing at the
	// scratch array at the same length.
	TEST_LIST_SORT(ListU8, U8, u8_in, u8_out);
	TEST_LIST_SORT(ListU64, U64, u64_in, u64_out);
	TEST_LIST_SORT(ListI8, I8, i8_in, i8_out);
	TEST_LIST_SORT(ListF32, F32, f32_in, f32_out);

	//sort edge sizes: empty and single element. createRef rejects length 0, so the empty list is built directly.
	{
		ListU8 empty = { };
		Test_assert(t, "ListU8_sort empty", ListU8_sort(empty) && empty.length == 0 && !empty.ptr);
	}
	{
		U8 one[1] = { 42 };
		ListU8 l = { };
		Test_assert(t, "ListU8_sort single createRef", ListU8_createRef(one, 1, &l, e_rr));
		Test_assert(t, "ListU8_sort single", ListU8_sort(l) && one[0] == 42);
	}
}
