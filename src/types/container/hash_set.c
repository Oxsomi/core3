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

//types/container/hash_set.c

#include "types/container/hash_set.h"
#include "types/base/error.h"

//An info without getKey reads keys at its own stride, which has to be the list's or keys straddle two entries.

static Bool HashSetVoid_layoutMatches(U64 stride, const HashIndexInfo *info) {
	return stride && (info->getKey || info->stride == stride);
}

//Field by field, since ListVoid_fromList refuses a result that still holds a pointer and this one can't fail.

static void HashSetVoid_storeList(ListVoid *list, const GenericList generic) {
	list->ptr = generic.ptr;
	list->length = generic.length;
	list->capacityAndRefInfo = generic.capacityAndRefInfo;
}

static Bool HashSetVoid_reserveList(ListVoid *list, U64 stride, U64 capacity, const Allocator *allocator, Error *e_rr) {

	Bool s_uccess = true;
	GenericList generic = ListVoid_toList(*list, stride);

	gotoIfError3(clean, GenericList_reserve(&generic, capacity, allocator, e_rr));
	HashSetVoid_storeList(list, generic);

clean:
	return s_uccess;
}

Bool HashSetVoid_reserve(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	U64 count,
	const Allocator *allocator,
	Error *e_rr
) {

	Bool s_uccess = true;
	U64 capacity = 0, grown = 0;

	if(!set || !info)
		retError(clean, Error_nullPointer(!set ? 0 : 2, "HashSetVoid_reserve()::set and info are required"));

	if(!HashSetVoid_layoutMatches(stride, info))
		retError(clean, Error_invalidParameter(1, 0, "HashSetVoid_reserve()::stride has to be the one info reads keys at"));

	gotoIfError3(clean, HashIndex_reserve(&set->index, info, set->list.ptr, count, allocator, e_rr));
	capacity = GenericList_capacity(ListVoid_toList(set->list, stride));
	grown = capacity * 3 / 2;

	if(count > capacity)
		gotoIfError3(clean, HashSetVoid_reserveList(&set->list, stride, count > grown ? count : grown, allocator, e_rr));

clean:
	return s_uccess;
}

Bool HashSetVoid_add(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	const void *entry,
	U64 *existing,
	const Allocator *allocator,
	Error *e_rr
) {

	Bool s_uccess = true;
	U64 found = U64_MAX;
	const void *key = NULL;

	if(existing)
		*existing = U64_MAX;

	if(!set || !info || !entry)
		retError(clean, Error_nullPointer(!set ? 0 : (!info ? 2 : 3), "HashSetVoid_add()::set, info and entry are required"));

	if(!HashSetVoid_layoutMatches(stride, info))
		retError(clean, Error_invalidParameter(1, 0, "HashSetVoid_add()::stride has to be the one info reads keys at"));

	key = HashIndex_keyOf(info, entry, 0);

	//Both halves reserve before either takes the entry, so the index never holds an entry the list lacks.

	gotoIfError3(clean, HashIndex_reserve(&set->index, info, set->list.ptr, set->list.length + 1, allocator, e_rr));

	if(set->list.length + 1 > GenericList_capacity(ListVoid_toList(set->list, stride)))
		gotoIfError3(clean, HashSetVoid_reserveList(
			&set->list, stride, (set->list.length + 1) * 3 / 2, allocator, e_rr
		));

	gotoIfError3(clean, HashIndex_insert(
		&set->index, info, set->list.ptr, key, set->list.length, &found, allocator, e_rr
	));

	if(existing)
		*existing = found;

	if(found != U64_MAX)
		goto clean;

	GenericList list = ListVoid_toList(set->list, stride);
	const Buffer entryBuffer = Buffer_createRefConst(entry, stride);

	gotoIfError3(clean, GenericList_pushBack(&list, &entryBuffer, allocator, e_rr));
	HashSetVoid_storeList(&set->list, list);

clean:
	return s_uccess;
}

Bool HashSetVoid_eraseSwap(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	U64 entryIndex,
	void *erased,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!set || !info)
		retError(clean, Error_nullPointer(!set ? 0 : 2, "HashSetVoid_eraseSwap()::set and info are required"));

	if(!HashSetVoid_layoutMatches(stride, info))
		retError(clean, Error_invalidParameter(1, 0, "HashSetVoid_eraseSwap()::stride has to be the one info reads keys at"));

	//The index reads the moved entry's key where it still is, so the list moves only after the index agreed.

	gotoIfError3(clean, HashIndex_eraseSwap(&set->index, info, set->list.ptr, entryIndex, e_rr));

	U8 *hole = (U8*) set->list.ptrNonConst + entryIndex * stride;
	const U8 *last = (const U8*) set->list.ptr + (set->list.length - 1) * stride;

	if(erased)
		Buffer_memcpy(Buffer_createRef(erased, stride), Buffer_createRefConst(hole, stride));

	if(hole != last)
		Buffer_memcpy(Buffer_createRef(hole, stride), Buffer_createRefConst(last, stride));

	--set->list.length;

clean:
	return s_uccess;
}

Bool HashSetVoid_clear(HashSetVoid *set, Error *e_rr) {

	Bool s_uccess = true;

	if(!set)
		retError(clean, Error_nullPointer(0, "HashSetVoid_clear()::set is required"));

	gotoIfError3(clean, HashIndex_clear(&set->index, e_rr));
	set->list.length = 0;

clean:
	return s_uccess;
}

void HashSetVoid_free(HashSetVoid *set, U64 stride, const Allocator *allocator) {

	if(!set)
		return;

	HashIndex_free(&set->index, allocator);

	GenericList list = ListVoid_toList(set->list, stride);
	GenericList_free(&list, allocator);
	set->list = (ListVoid) { { 0 } };
}
