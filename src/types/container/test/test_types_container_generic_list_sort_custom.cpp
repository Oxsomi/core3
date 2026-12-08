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

//types/container/test/test_types_container_generic_list_sort_custom.cpp
//GenericList_sortCustom: the descending, probe, record, stride and early-out rows.

#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/generic_list.h"
	#include "types/base/algorithm.h"
	#include "types/base/string_base.h"
	#include "types/base/string_read.h"
}}

//This TU drives the C GenericList API directly (the oxc::List RAII wrapper is deliberately not used), so the
// whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//A 24 byte record for the sortCustom stride row: the key field orders, the rest rides along.
typedef struct SortRec24 {
	U32 key;
	U32 rest[5];
} SortRec24;

//What the probe comparator saw during one sortCustom run.
typedef struct SortProbeState {
	U64 calls;
	const U8 *base;
	U64 bytes;
	const void *seenContext;
	Bool aInRange;
	Bool bValuesKnown;
} SortProbeState;

//Descending order, the shape a caller reaches for when sortCustom is not enough on its own.
static ECompareResult sortDescU32(const void *aRaw, const void *bRaw, void *context) {
	(void) context;

	const U32 a = *(const U32*) aRaw, b = *(const U32*) bRaw;
	return a < b ? ECompareResult_Gt : (a > b ? ECompareResult_Lt : ECompareResult_Eq);
}

static ECompareResult sortDescU64(const void *aRaw, const void *bRaw, void *context) {
	(void) context;

	const U64 a = *(const U64*) aRaw, b = *(const U64*) bRaw;
	return a < b ? ECompareResult_Gt : (a > b ? ECompareResult_Lt : ECompareResult_Eq);
}

//Orders 24 byte records by their key field.
static ECompareResult sortRec24Key(const void *aRaw, const void *bRaw, void *context) {
	(void) context;

	const U32 a = ((const SortRec24*) aRaw)->key, b = ((const SortRec24*) bRaw)->key;
	return a < b ? ECompareResult_Lt : (a > b ? ECompareResult_Gt : ECompareResult_Eq);
}

//Records what the probe comparator is handed during one sortCustom run: context, call count, element values.
static ECompareResult sortProbe(const void *aRaw, const void *bRaw, void *context) {
	SortProbeState *s = (SortProbeState*) context;
	const I64 aOff = (const U8*) aRaw - (const U8*) s->base;
	const U32 a = *(const U32*) aRaw, b = *(const U32*) bRaw;
	const U64 count = s->bytes / sizeof(U32);
	Bool known = false;

	s->calls++;
	s->seenContext = context;
	s->aInRange = aOff >= 0 && (U64) aOff + sizeof(U32) <= s->bytes;

	//The qsort path may hand b a stack copy, so only the value is checked here.
	for(U64 j = 0; j < count; ++j) {
		if(((const U32*) s->base)[j] == b) {
			known = true;
			break;
		}
	}

	s->bValuesKnown = known;

	return a < b ? ECompareResult_Lt : (a > b ? ECompareResult_Gt : ECompareResult_Eq);
}

extern "C" void Test_genericListSortCustom(Test *t) {
	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "GenericListSortCustom");

	//A descending comparator orders the list in reverse.
	{
		const U32 descIn[] = { 5, 1, 4, 2, 3 };
		const U32 descWant[] = { 5, 4, 3, 2, 1 };
		U32 v[5];
		GenericList list = { };
		Bool same = false;

		for(U64 i = 0; i < 5; ++i)
			v[i] = descIn[i];

		if(GenericList_createRef(v, 5, sizeof(v[0]), &list, e_rr)) {
			same = GenericList_sortCustom(list, sortDescU32, NULL);

			for(U64 i = 0; i < 5; ++i)
				same = same && v[i] == descWant[i];

			Test_assert(t, "GenericList_sortCustom descending", same);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortCustom descending create", false);
		}
	}

	//sortCustom hands the context straight to the comparator and calls it.
	{
		const U32 probeIn[] = { 5, 1, 4, 2, 3 };
		const U32 probeWant[] = { 1, 2, 3, 4, 5 };
		U32 v[5];
		SortProbeState state = { 0 };
		GenericList list = { };
		Bool same = false;

		for(U64 i = 0; i < 5; ++i)
			v[i] = probeIn[i];

		state.base = (const U8*) v;
		state.bytes = sizeof(v);

		if(GenericList_createRef(v, 5, sizeof(v[0]), &list, e_rr)) {
			same = GenericList_sortCustom(list, sortProbe, &state);
			same = same && state.calls > 0 && state.aInRange && state.bValuesKnown
				&& state.seenContext == &state;

			for(U64 i = 0; i < 5; ++i)
				same = same && v[i] == probeWant[i];

			Test_assert(t, "GenericList_sortCustom probe", same);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortCustom probe create", false);
		}
	}

	//24 byte records move as a whole and sort on the key field.
	{

		SortRec24 recs[4] = {
			{ 30, { 30, 31, 32, 33, 34 } },
			{ 10, { 10, 11, 12, 13, 14 } },
			{ 25, { 25, 26, 27, 28, 29 } },
			{ 20, { 20, 21, 22, 23, 24 } }
		};

		const SortRec24 recWant[4] = {
			{ 10, { 10, 11, 12, 13, 14 } },
			{ 20, { 20, 21, 22, 23, 24 } },
			{ 25, { 25, 26, 27, 28, 29 } },
			{ 30, { 30, 31, 32, 33, 34 } }
		};

		GenericList list = { };
		Bool same = false;

		if(GenericList_createRef(recs, 4, sizeof(SortRec24), &list, e_rr)) {
			same = GenericList_sortCustom(list, sortRec24Key, NULL);

			for(U64 i = 0; i < 4; ++i) {
				const Buffer got = Buffer_createRefConst(&recs[i], sizeof(SortRec24));
				const Buffer want = Buffer_createRefConst(&recWant[i], sizeof(SortRec24));

				same = same && Buffer_eq(got, want);
			}

			Test_assert(t, "GenericList_sortCustom 24-byte records", same);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortCustom 24-byte records create", false);
		}
	}

	//sortCustom accepts a stride of exactly 1024 bytes.
	{
		U8 base[2048] = { 0 };
		const U64 a = 3, b = 7;
		GenericList list = { };

		Buffer_memcpy(Buffer_createRef(base, sizeof(a)), Buffer_createRefConst(&a, sizeof(a)));
		Buffer_memcpy(Buffer_createRef(base + 1024, sizeof(b)), Buffer_createRefConst(&b, sizeof(b)));

		if(GenericList_createRef(base, 2, 1024, &list, e_rr)) {
			const Bool sorted = GenericList_sortCustom(list, sortDescU64, NULL);
			U64 c0 = 0, c1 = 0;

			Buffer_memcpy(Buffer_createRef(&c0, sizeof(c0)), Buffer_createRefConst(base, sizeof(c0)));
			Buffer_memcpy(Buffer_createRef(&c1, sizeof(c1)), Buffer_createRefConst(base + 1024, sizeof(c1)));

			Test_assert(t, "GenericList_sortCustom stride 1024", sorted && c0 == 7 && c1 == 3);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortCustom stride 1024 create", false);
		}
	}

	//sortCustom rejects a stride above 1024 bytes and leaves the list untouched.
	{
		U8 base[2050] = { 0 };
		const U64 a = 3, b = 7;
		GenericList list = { };

		Buffer_memcpy(Buffer_createRef(base, sizeof(a)), Buffer_createRefConst(&a, sizeof(a)));
		Buffer_memcpy(Buffer_createRef(base + 1025, sizeof(b)), Buffer_createRefConst(&b, sizeof(b)));

		if(GenericList_createRef(base, 2, 1025, &list, e_rr)) {
			const Bool sorted = GenericList_sortCustom(list, sortDescU64, NULL);
			U64 c0 = 0, c1 = 0;

			Buffer_memcpy(Buffer_createRef(&c0, sizeof(c0)), Buffer_createRefConst(base, sizeof(c0)));
			Buffer_memcpy(Buffer_createRef(&c1, sizeof(c1)), Buffer_createRefConst(base + 1025, sizeof(c1)));

			Test_assert(t, "GenericList_sortCustom stride 1025", !sorted && c0 == 3 && c1 == 7);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortCustom stride 1025 create", false);
		}
	}

	//sortCustom short-circuits on an empty list.
	{
		GenericList list = { };
		const Bool ok = GenericList_create(0, sizeof(U32), alloc, &list, e_rr);

		Test_assert(t, "GenericList_sortCustom empty",
			ok && GenericList_sortCustom(list, sortDescU32, NULL) && list.length == 0
		);

		GenericList_free(&list, alloc);
	}

	//sortCustom short-circuits on a single element list.
	{
		GenericList list = { };

		if(GenericList_create(1, sizeof(U32), alloc, &list, e_rr)) {
			((U32*) list.ptrNonConst)[0] = 42;

			const Bool sorted = GenericList_sortCustom(list, sortDescU32, NULL);

			Test_assert(t, "GenericList_sortCustom single", sorted && list.length == 1 && ((const U32*) list.ptr)[0] == 42);
			GenericList_free(&list, alloc);
		} else {
			Test_assert(t, "GenericList_sortCustom single create", false);
		}
	}

	Test_setModule(t, NULL);
}
