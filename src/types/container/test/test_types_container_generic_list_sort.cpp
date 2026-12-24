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

//types/container/test/test_types_container_generic_list_sort.cpp
//GenericList_sort for the ten typed entries.

#include "types/container/list.hpp"

#include <string.h>
#include <math.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/generic_list.h"
	#include "types/base/algorithm.h"
	#include "types/base/string_base.h"
	#include "types/base/string_read.h"
}}

using namespace oxc::c;

//The LCG and FNV-1a constants used to generate and checksum the inputs.
static const U64 sortLcgSeed = 20261205ULL;
static const U64 sortLcgMul = 6364136223846793005ULL;
static const U64 sortLcgInc = 1442695040888963407ULL;
static const U64 sortFnvOffset = 14695981039346656037ULL;
static const U64 sortFnvPrime = 1099511628211ULL;

//Maps a raw LCG draw to a float element.
#define sortFloatDerive ((I64) (x % 400001) - 200000) / 8.0

//Handcrafted boundary-value cases, pasted as constants.
static const U16 sortInU16bound[] = {
	0xffff, 0x8000, 0x7fff, 0x0, 0x8001
};

static const U16 sortWantU16bound[] = {
	0x0, 0x7fff, 0x8000, 0x8001, 0xffff
};

static const I32 sortInI32bound[] = {
	-1, 0, 2147483647, -2147483648, 5, -5
};

static const I32 sortWantI32bound[] = {
	-2147483648, -5, -1, 0, 5, 2147483647
};

static const I8 sortInI8bound[] = {
	-128, 127, -1, 0, 64, -64
};

static const I8 sortWantI8bound[] = {
	-128, -64, -1, 0, 64, 127
};

static const U8 sortInU8bound[] = {
	0x0, 0xff, 0x80, 0x1, 0x7f
};

static const U8 sortWantU8bound[] = {
	0x0, 0x1, 0x7f, 0x80, 0xff
};

static const U64 sortInU64bound[] = {
	0x0, 0xffffffffffffffffU, 0x100000000U, 0x8000000000000000U, 0x1
};

static const U64 sortWantU64bound[] = {
	0x0, 0x1, 0x100000000U, 0x8000000000000000U, 0xffffffffffffffffU
};

static const I64 sortInI64bound[] = {
	I64_MIN, 9223372036854775807, -1, 0, 1
};

static const I64 sortWantI64bound[] = {
	I64_MIN, -1, 0, 1, 9223372036854775807
};

static const U32 sortInU32bound[] = {
	0x0, 0xffffffff, 0x80000000, 0x1, 0x7fffffff
};

static const U32 sortWantU32bound[] = {
	0x0, 0x1, 0x7fffffff, 0x80000000, 0xffffffff
};

static const I16 sortInI16bound[] = {
	-32768, 32767, -1, 0, 256
};

static const I16 sortWantI16bound[] = {
	-32768, -1, 0, 256, 32767
};

//1000 value LCG rows, pasted as constants. The insertion path.
static const U8 sortWantU8LcgFirst8[] = {
	0x0, 0x0, 0x0, 0x0, 0x1, 0x1, 0x1, 0x2
};

static const U8 sortWantU8LcgLast8[] = {
	0xfe, 0xfe, 0xfe, 0xfe, 0xff, 0xff, 0xff, 0xff
};

static const U64 sortWantU8LcgSum = 0x4D6349AB9B17F40DULL;

static const U16 sortWantU16LcgFirst8[] = {
	0x54, 0x59, 0x102, 0x106, 0x133, 0x15b, 0x1b2, 0x1b9
};

static const U16 sortWantU16LcgLast8[] = {
	0xfd67, 0xfdc3, 0xfe72, 0xff40, 0xff6e, 0xff73, 0xff76, 0xff8d
};

static const U64 sortWantU16LcgSum = 0x5942B6CCE79F9964ULL;

static const U32 sortWantU32LcgFirst8[] = {
	0x13e2a2, 0x59077a, 0x8edb7e, 0xe5f337, 0xefc9a1, 0x10fa37d, 0x1b49728, 0x2043482
};

static const U32 sortWantU32LcgLast8[] = {
	0xfd3a9900, 0xfda7e34e, 0xfdbbe142, 0xfdd71b99, 0xfe94e472, 0xfebfd94d, 0xfeda9a20, 0xfee0b389
};

static const U64 sortWantU32LcgSum = 0xA28E861390C74E1BULL;

static const U64 sortWantU64LcgFirst8[] = {
	0x31a7322a9c1838U, 0x71b5f9364615f3U, 0xc330845e11a96fU, 0xd4023ce44edf8bU, 0x150e761c50ca3ffU,
	0x284bae1d42c0106U, 0x30714fc5cf484a1U, 0x3cf51611c08ef81U
};

static const U64 sortWantU64LcgLast8[] = {
	0xfd8be1ee849a2f05U, 0xfd9258879dfa6ad0U, 0xfdd1710881157c47U, 0xfe0a211ba5823c22U, 0xfe0c3fbb00efc9a1U,
	0xfec5806562de0054U, 0xff4b09efe0ad7b67U, 0xffda9f9a3f771183U
};

static const U64 sortWantU64LcgSum = 0x0E8291488AF19555ULL;

static const I8 sortWantI8LcgFirst8[] = {
	-128, -128, -128, -128, -127, -127, -127, -127
};

static const I8 sortWantI8LcgLast8[] = {
	125, 126, 126, 126, 126, 127, 127, 127
};

static const U64 sortWantI8LcgSum = 0x18A6B2AFEC36966DULL;

static const I16 sortWantI16LcgFirst8[] = {
	-32748, -32743, -32530, -32503, -32483, -32455, -32415, -32358
};

static const I16 sortWantI16LcgLast8[] = {
	32427, 32469, 32493, 32504, 32596, 32698, 32714, 32723
};

static const U64 sortWantI16LcgSum = 0xD77A73AAF689DB54ULL;

static const I32 sortWantI32LcgFirst8[] = {
	-2143953735, -2141336056, -2141049660, -2140136694, -2132106034, -2129298361, -2116940732, -2114086815
};

static const I32 sortWantI32LcgLast8[] = {
	2121629651, 2122451591, 2123451245, 2123653536, 2123791552, 2131119140, 2132872484, 2136613326
};

static const U64 sortWantI32LcgSum = 0xB3961EB581BFE873ULL;

static const I64 sortWantI64LcgFirst8[] = {
	-9211460740100203813, -9201055630914908423, -9172319745216654326, -9119890361695071868,
	-9096847255527944250, -9088434125963624000, -9045381161481326363, -9030251413866170262
};

static const I64 sortWantI64LcgLast8[] = {
	9103299913322016586, 9105633255096326570, 9117515473749657067, 9181734702327479090, 9187370649469113528,
	9189551956363950968, 9199968158566750348, 9209924249650325003
};

static const U64 sortWantI64LcgSum = 0xDD8B9BF266737775ULL;

static const F32 sortWantF32LcgFirst8[] = {
	-24983.5f, -24953.25f, -24923.875f, -24836.0f, -24795.625f, -24732.0f, -24694.5f, -24624.25f
};

static const F32 sortWantF32LcgLast8[] = {
	24827.75f, 24924.375f, 24930.875f, 24953.375f, 24958.0f, 24963.0f, 24985.25f, 24988.375f
};

static const U64 sortWantF32LcgSum = 0xD1FAF2360FA231CFULL;

static const F64 sortWantF64LcgFirst8[] = {
	-24983.5, -24953.25, -24923.875, -24836.0, -24795.625, -24732.0, -24694.5, -24624.25
};

static const F64 sortWantF64LcgLast8[] = {
	24827.75, 24924.375, 24930.875, 24953.375, 24958.0, 24963.0, 24985.25, 24988.375
};

static const U64 sortWantF64LcgSum = 0x4479B07425CC6FBBULL;

//5000 value LCG rows, pasted as constants. The qsort path.
static const U64 sortWantU64QsortFirst8[] = {
	0xbd7b0694ce16dU, 0x23025927da2749U, 0x31a7322a9c1838U, 0x34202eb273dcc3U, 0x3bf1350d26119fU,
	0x557714558b28ddU, 0x5e2670540d1f79U, 0x71b5f9364615f3U
};

static const U64 sortWantU64QsortLast8[] = {
	0xff9e8be0a81cb31eU, 0xff9f2eb9bc1d4664U, 0xffa2156b0af490ecU, 0xffa4d18a6a3e5f74U, 0xffba26f2a1275862U,
	0xffc1ebf02e29a59cU, 0xffc64c0b8d2f4d47U, 0xffda9f9a3f771183U
};

static const U64 sortWantU64QsortSum = 0xBA31D8426278501DULL;

static const F64 sortWantF64QsortFirst8[] = {
	-24998.875, -24983.5, -24975.625, -24969.75, -24967.5, -24953.25, -24940.375, -24923.875
};

static const F64 sortWantF64QsortLast8[] = {
	24958.0, 24963.0, 24974.5, 24985.25, 24986.25, 24988.375, 24997.875, 24998.375
};

static const U64 sortWantF64QsortSum = 0xD6B0ADB5CBD2363EULL;

//The path boundary rows: 8192 U8 takes the insertion path and 8193 U8 the qsort path, and the 10000 U8
// row is the duplicate heavy shape.
static const U8 sortWantU8Bound8192First8[] = {
	0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0
};

static const U8 sortWantU8Bound8192Last8[] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

static const U64 sortWantU8Bound8192Sum = 0x473C632882277B25ULL;

static const U8 sortWantU8Bound8193First8[] = {
	0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0
};

static const U8 sortWantU8Bound8193Last8[] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

static const U64 sortWantU8Bound8193Sum = 0xE630F297EA418B9FULL;

static const U8 sortWantU8QsortDupsFirst8[] = {
	0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0
};

static const U8 sortWantU8QsortDupsLast8[] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

static const U64 sortWantU8QsortDupsSum = 0x986F39BC37224DF9ULL;

//Fills a list from the input table, sorts it with the typed entry and compares element by element.
#define Test_sortRow(T, section, in, want, count) \
	{ \
		GenericList list = { }; \
		if(GenericList_create((count), sizeof(T), alloc, &list, e_rr)) { \
			T *v = (T*) list.ptrNonConst; \
			Bool same = false; \
			for(U64 i = 0; i < (count); ++i) \
				v[i] = (in)[i]; \
			same = GenericList_sort##T(list); \
			for(U64 i = 0; i < (count); ++i) \
				same = same && v[i] == (want)[i]; \
			Test_assert(t, "GenericList_sort" #T " " section, same); \
			GenericList_free(&list, alloc); \
		} else { \
			Test_assert(t, "GenericList_sort" #T " " section " create", false); \
		} \
	}

//The edge battery every typed entry shares: two reversed, all equal and already sorted, the rows where
// the comparator runs. Empty and single return before it, so Test_typeEmptySingle checks those once instead.
#define Test_typeEdges(T) \
	{ \
		GenericList list = { }; \
		if(GenericList_create(2, sizeof(T), alloc, &list, e_rr)) { \
			T *v = (T*) list.ptrNonConst; \
			Bool same = false; \
			v[0] = (T) 2; \
			v[1] = (T) 1; \
			same = GenericList_sort##T(list); \
			same = same && v[0] == (T) 1 && v[1] == (T) 2; \
			Test_assert(t, "GenericList_sort" #T " two reversed", same); \
			GenericList_free(&list, alloc); \
		} else { \
			Test_assert(t, "GenericList_sort" #T " two reversed create", false); \
		} \
	} \
	{ \
		GenericList list = { }; \
		if(GenericList_create(5, sizeof(T), alloc, &list, e_rr)) { \
			T *v = (T*) list.ptrNonConst; \
			Bool same = true; \
			for(U64 i = 0; i < 5; ++i) \
				v[i] = (T) 9; \
			same = GenericList_sort##T(list); \
			for(U64 i = 0; i < 5; ++i) \
				same = same && v[i] == (T) 9; \
			Test_assert(t, "GenericList_sort" #T " all equal", same); \
			GenericList_free(&list, alloc); \
		} else { \
			Test_assert(t, "GenericList_sort" #T " all equal create", false); \
		} \
	} \
	{ \
		GenericList list = { }; \
		if(GenericList_create(5, sizeof(T), alloc, &list, e_rr)) { \
			T *v = (T*) list.ptrNonConst; \
			Bool same = true; \
			for(U64 i = 0; i < 5; ++i) \
				v[i] = (T) i; \
			same = GenericList_sort##T(list); \
			for(U64 i = 0; i < 5; ++i) \
				same = same && v[i] == (T) i; \
			Test_assert(t, "GenericList_sort" #T " already sorted", same); \
			GenericList_free(&list, alloc); \
		} else { \
			Test_assert(t, "GenericList_sort" #T " already sorted create", false); \
		} \
	}

//Empty and single lists return before the comparator runs, so one type covers the shared
// early-out path.
#define Test_typeEmptySingle(T) \
	{ \
		GenericList list = { }; \
		const Bool ok = GenericList_create(0, sizeof(T), alloc, &list, e_rr); \
		Test_assert(t, "GenericList_sort" #T " empty", ok && GenericList_sort##T(list) && list.length == 0); \
		GenericList_free(&list, alloc); \
	} \
	{ \
		GenericList list = { }; \
		if(GenericList_create(1, sizeof(T), alloc, &list, e_rr)) { \
			T *v = (T*) list.ptrNonConst; \
			Bool same = false; \
			v[0] = (T) 42; \
			same = GenericList_sort##T(list); \
			same = same && list.length == 1 && v[0] == (T) 42; \
			Test_assert(t, "GenericList_sort" #T " single", same); \
			GenericList_free(&list, alloc); \
		} else { \
			Test_assert(t, "GenericList_sort" #T " single create", false); \
		} \
	}

//Fills a list from the LCG, sorts it and checks the expected checksum plus the first and last eight.
//The derive expression maps the raw LCG draw to the element type.
#define Test_lcgRow(T, count, derive, wantFirst, wantLast, wantSum) \
	{ \
		GenericList list = { }; \
		if(GenericList_create((count), sizeof(T), alloc, &list, e_rr)) { \
			T *v = (T*) list.ptrNonConst; \
			const U8 *bytes = (const U8*) list.ptr; \
			U64 x = sortLcgSeed; \
			U64 h = sortFnvOffset; \
			Bool same = false; \
			for(U64 i = 0; i < (count); ++i) { \
				x = x * sortLcgMul + sortLcgInc; \
				v[i] = (T) (derive); \
			} \
			same = GenericList_sort##T(list); \
			same = same && list.length == (count); \
			for(U64 i = 0; i < 8; ++i) \
				same = same && v[i] == (wantFirst)[i] && v[(count) - 8 + i] == (wantLast)[i]; \
			for(U64 i = 0; i < (count) * sizeof(T); ++i) { \
				h ^= bytes[i]; \
				h *= sortFnvPrime; \
			} \
			same = same && h == (wantSum); \
			Test_assert(t, "GenericList_sort" #T " lcg " #count, same); \
			GenericList_free(&list, alloc); \
		} else { \
			Test_assert(t, "GenericList_sort" #T " lcg " #count " create", false); \
		} \
	}

extern "C" void Test_genericListSort(Test *t) {
	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "GenericListSort");

	//The shared edge battery, plus the expected value rows for every typed entry. Empty and single are checked
	// once, on U8, since they return before the comparator runs.
	Test_typeEmptySingle(U8);
	Test_typeEdges(U8);
	Test_sortRow(U8, "bound", sortInU8bound, sortWantU8bound, 5);
	Test_typeEdges(U16);
	Test_sortRow(U16, "bound", sortInU16bound, sortWantU16bound, 5);
	Test_typeEdges(U32);
	Test_sortRow(U32, "bound", sortInU32bound, sortWantU32bound, 5);
	Test_typeEdges(U64);
	Test_sortRow(U64, "bound", sortInU64bound, sortWantU64bound, 5);
	Test_typeEdges(I8);
	Test_sortRow(I8, "bound", sortInI8bound, sortWantI8bound, 6);
	Test_typeEdges(I16);
	Test_sortRow(I16, "bound", sortInI16bound, sortWantI16bound, 5);
	Test_typeEdges(I32);
	Test_sortRow(I32, "bound", sortInI32bound, sortWantI32bound, 6);
	Test_typeEdges(I64);
	Test_sortRow(I64, "bound", sortInI64bound, sortWantI64bound, 5);
	Test_typeEdges(F32);
	Test_typeEdges(F64);

	//The typed entries reject a const-ref list and leave it untouched.
	{
		const U32 refIn[] = { 3, 1, 2 };
		GenericList list = { };

		if(GenericList_createRefConst(refIn, 3, sizeof(U32), &list, e_rr)) {
			const Bool sorted = GenericList_sortU32(list);
			const U32 *v = (const U32*) list.ptr;
			Test_assert(t, "GenericList_sortU32 const ref rejected", !sorted && v[0] == 3 && v[1] == 1 && v[2] == 2);
		} else {
			Test_assert(t, "GenericList_sortU32 const ref rejected create", false);
		}
	}

	//Negative zero keeps its sign bit and sorts together with the other zero, so the two zeros
	// are compared by bits rather than by ==, which calls them equal either way.
	{
		const F32 negZero = -0.0f;
		const F32 in[] = { negZero, 0.0f, 1.0f, -1.0f };
		F32 *v;
		GenericList list = { };

		if(GenericList_create(4, sizeof(F32), alloc, &list, e_rr)) {
			v = (F32*) list.ptrNonConst;
			for(U64 i = 0; i < 4; ++i)
				v[i] = in[i];

			const Bool sorted = GenericList_sortF32(list);
			const Bool z0 = Buffer_eq(Buffer_createRefConst(&v[1], sizeof(F32)), Buffer_createRefConst(&negZero, sizeof(F32)));
			const Bool z1 = Buffer_eq(Buffer_createRefConst(&v[2], sizeof(F32)), Buffer_createRefConst(&negZero, sizeof(F32)));

			Test_assert(t, "GenericList_sortF32 negative zero", sorted && v[0] == -1.0f && v[3] == 1.0f && z0 != z1);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortF32 negative zero create", false);
		}
	}

	{
		const F64 negZero = -0.0;
		const F64 in[] = { negZero, 0.0, 1.0, -1.0 };
		F64 *v;
		GenericList list = { };

		if(GenericList_create(4, sizeof(F64), alloc, &list, e_rr)) {
			v = (F64*) list.ptrNonConst;
			for(U64 i = 0; i < 4; ++i)
				v[i] = in[i];

			const Bool sorted = GenericList_sortF64(list);
			const Bool z0 = Buffer_eq(Buffer_createRefConst(&v[1], sizeof(F64)), Buffer_createRefConst(&negZero, sizeof(F64)));
			const Bool z1 = Buffer_eq(Buffer_createRefConst(&v[2], sizeof(F64)), Buffer_createRefConst(&negZero, sizeof(F64)));

			Test_assert(t, "GenericList_sortF64 negative zero", sorted && v[0] == -1.0 && v[3] == 1.0 && z0 != z1);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortF64 negative zero create", false);
		}
	}

	//Infinities land on the ends and the comparisons stay exact.
	{
		const F32 in[] = { INFINITY, -INFINITY, 0.0f, 1.0f };
		F32 *v;
		GenericList list = { };

		if(GenericList_create(4, sizeof(F32), alloc, &list, e_rr)) {
			v = (F32*) list.ptrNonConst;
			for(U64 i = 0; i < 4; ++i)
				v[i] = in[i];

			const Bool sorted = GenericList_sortF32(list);

			Test_assert(t, "GenericList_sortF32 infinity",
				sorted && v[0] == -INFINITY && v[1] == 0.0f && v[2] == 1.0f && v[3] == INFINITY
			);

			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortF32 infinity create", false);
		}
	}

	{
		const F64 in[] = { INFINITY, -INFINITY, 0.0, 1.0 };
		F64 *v;
		GenericList list = { };

		if(GenericList_create(4, sizeof(F64), alloc, &list, e_rr)) {
			v = (F64*) list.ptrNonConst;
			for(U64 i = 0; i < 4; ++i)
				v[i] = in[i];

			const Bool sorted = GenericList_sortF64(list);

			Test_assert(t, "GenericList_sortF64 infinity",
				sorted && v[0] == -INFINITY && v[1] == 0.0 && v[2] == 1.0 && v[3] == INFINITY
			);

			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortF64 infinity create", false);
		}
	}

	//The 1000 value rows run the insertion path, the 5000 value rows the qsort path.
	Test_lcgRow(U8, 1000, x & 0xFF, sortWantU8LcgFirst8, sortWantU8LcgLast8, sortWantU8LcgSum);
	Test_lcgRow(U16, 1000, x & 0xFFFF, sortWantU16LcgFirst8, sortWantU16LcgLast8, sortWantU16LcgSum);
	Test_lcgRow(U32, 1000, x & 0xFFFFFFFF, sortWantU32LcgFirst8, sortWantU32LcgLast8, sortWantU32LcgSum);
	Test_lcgRow(U64, 1000, x, sortWantU64LcgFirst8, sortWantU64LcgLast8, sortWantU64LcgSum);
	Test_lcgRow(I8, 1000, x & 0xFF, sortWantI8LcgFirst8, sortWantI8LcgLast8, sortWantI8LcgSum);
	Test_lcgRow(I16, 1000, x & 0xFFFF, sortWantI16LcgFirst8, sortWantI16LcgLast8, sortWantI16LcgSum);
	Test_lcgRow(I32, 1000, x & 0xFFFFFFFF, sortWantI32LcgFirst8, sortWantI32LcgLast8, sortWantI32LcgSum);
	Test_lcgRow(I64, 1000, x, sortWantI64LcgFirst8, sortWantI64LcgLast8, sortWantI64LcgSum);
	Test_lcgRow(F32, 1000, sortFloatDerive, sortWantF32LcgFirst8, sortWantF32LcgLast8, sortWantF32LcgSum);
	Test_lcgRow(F64, 1000, sortFloatDerive, sortWantF64LcgFirst8, sortWantF64LcgLast8, sortWantF64LcgSum);
	Test_lcgRow(U64, 5000, x, sortWantU64QsortFirst8, sortWantU64QsortLast8, sortWantU64QsortSum);
	Test_lcgRow(F64, 5000, sortFloatDerive, sortWantF64QsortFirst8, sortWantF64QsortLast8, sortWantF64QsortSum);

	//The boundary rows: a list of exactly 8192 bytes takes the insertion path, one byte more takes
	// qsort, and the 10000 U8 row gives qsort the duplicate heavy shape.
	Test_lcgRow(U8, 8192, x & 0xFF, sortWantU8Bound8192First8, sortWantU8Bound8192Last8, sortWantU8Bound8192Sum);
	Test_lcgRow(U8, 8193, x & 0xFF, sortWantU8Bound8193First8, sortWantU8Bound8193Last8, sortWantU8Bound8193Sum);
	Test_lcgRow(U8, 10000, x & 0xFF, sortWantU8QsortDupsFirst8, sortWantU8QsortDupsLast8, sortWantU8QsortDupsSum);

	Test_setModule(t, NULL);
}
