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

//types/container/test/test_types_container_hash_set.c
//
//Covers THashSet over a whole entry key, a key inside a struct and a key behind a callback: get or add, find,
// small mode, eraseSwap handing the entry back, clear, geometric reserve, an allocator that fails and a flood.
//The hand written infos cover the general form; the Key and KeyField macros cover the generated one.
//HashSetVoid, the type erased base every set forwards to, is driven directly too.

#include "test_types_container_shared.h"
#include "test_types_container_flood.h"
#include "types/container/hash_set_impl.h"
#include "types/container/list_impl.h"
#include "types/container/list_basic_types.h"
#include "types/base/allocator.h"
#include "types/base/mathi.h"

#include <stddef.h>

typedef struct KeyedEntry {
	U64 payload;
	U32 id;
	U32 value;
} KeyedEntry;

TList(KeyedEntry);
TListImpl(KeyedEntry);

//The key sits past the start of the entry, so a keyOffset that is dropped hashes the wrong field.

typedef struct FieldEntry {
	U32 value;
	U32 key;
	U64 payload;
} FieldEntry;

TList(FieldEntry);
TListImpl(FieldEntry);

THashSet(U64);
THashSet(KeyedEntry);
THashSet(FieldEntry);

THashSetNamed(ListKeyedEntry, HashSetKeyedGet);
THashSetNamed(ListU64, HashSetFlood);
THashSetNamed(ListU64, HashSetWord);

static const HashIndexInfo HashSetTest_u64Info = {
	.hash = U64_hash,
	.compare = U64_compare,
	.stride = sizeof(U64),
	.smallLimit = 4
};

static const HashIndexInfo HashSetTest_entryInfo = {
	.hash = U32_hash,
	.compare = U32_compare,
	.stride = sizeof(KeyedEntry),
	.keyOffset = offsetof(KeyedEntry, id),
	.smallLimit = 4
};

//The key is read through a callback, and keyOffset stays 0 where the payload is, so a read that skips the callback
// hashes the wrong field.

static const void *HashSetTest_getId(const void *entries, U64 index, void *context) {
	(void) context;
	return &((const KeyedEntry*) entries)[index].id;
}

static const HashIndexInfo HashSetTest_getKeyInfo = {
	.hash = U32_hash,
	.compare = U32_compare,
	.getKey = HashSetTest_getId,
	.smallLimit = 4
};

static const HashIndexInfo HashSetTest_floodInfo = {
	.hash = HashFlood_identityHash,
	.compare = U64_compare,
	.stride = sizeof(U64),
	.smallLimit = 4
};

THashSetImpl(U64, &HashSetTest_u64Info);
THashSetImpl(KeyedEntry, &HashSetTest_entryInfo);
THashSetNamedImpl(ListKeyedEntry, HashSetKeyedGet, &HashSetTest_getKeyInfo);
THashSetNamedImpl(ListU64, HashSetFlood, &HashSetTest_floodInfo);
THashSetImplKeyField(FieldEntry, U32, key);
THashSetNamedImplKey(ListU64, HashSetWord, U64);

//Statically zeroed, so it only works if a zeroed set needs no init call.

static HashSetU64 HashSetTest_global;

static KeyedEntry HashSetTest_entry(U32 id, U32 value) {
	KeyedEntry entry = (KeyedEntry) { 0 };
	entry.payload = (U64) id * 1000003 + value;
	entry.id = id;
	entry.value = value;
	return entry;
}

//Every entry is found at the index it sits at, and both halves agree on how many there are.

static Bool HashSetTest_u64Consistent(const HashSetU64 *set) {

	if(set->index.count != set->list.length)
		return false;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetU64_find(set, &set->list.ptr[i]) != i)
			return false;

	return true;
}

static Bool HashSetTest_entryConsistent(const HashSetKeyedEntry *set) {

	if(set->index.count != set->list.length)
		return false;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetKeyedEntry_find(set, &set->list.ptr[i].id) != i)
			return false;

	return true;
}

static Bool HashSetTest_getKeyConsistent(const HashSetKeyedGet *set) {

	if(set->index.count != set->list.length)
		return false;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetKeyedGet_find(set, &set->list.ptr[i].id) != i)
			return false;

	return true;
}

static Bool HashSetTest_floodConsistent(const HashSetFlood *set) {

	if(set->index.count != set->list.length)
		return false;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetFlood_find(set, &set->list.ptr[i]) != i)
			return false;

	return true;
}

static Bool HashSetTest_fieldConsistent(const HashSetFieldEntry *set) {

	if(set->index.count != set->list.length)
		return false;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetFieldEntry_find(set, &set->list.ptr[i].key) != i)
			return false;

	return true;
}

static Bool HashSetTest_wordConsistent(const HashSetWord *set) {

	if(set->index.count != set->list.length)
		return false;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetWord_find(set, &set->list.ptr[i]) != i)
			return false;

	return true;
}

//The type erased base over KeyedEntry, read the way the generated forwarders hand it over.

static Bool HashSetTest_voidConsistent(const HashSetVoid *set) {

	if(set->index.count != set->list.length)
		return false;

	const KeyedEntry *entries = (const KeyedEntry*) set->list.ptr;

	for (U64 i = 0; i < set->list.length; ++i)
		if(HashSetVoid_find(set, &HashSetTest_entryInfo, &entries[i].id) != i)
			return false;

	return true;
}

//Forwards to the test allocator until its budget of allocations is spent, then refuses.

typedef struct HashSetTest_Budget {
	const Allocator *inner;
	U64 remaining;
} HashSetTest_Budget;

static Bool HashSetTest_budgetAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	HashSetTest_Budget *budget = (HashSetTest_Budget*) allocator;

	if(!budget->remaining)
		retError(clean, Error_outOfMemory(0, "HashSetTest_budgetAlloc() budget is spent"));

	--budget->remaining;
	gotoIfError3(clean, budget->inner->alloc(budget->inner->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void HashSetTest_budgetFree(void *allocator, Buffer buf) {
	const HashSetTest_Budget *budget = (const HashSetTest_Budget*) allocator;
	budget->inner->free(budget->inner->ptr, buf);
}

static U64 HashSetTest_wordKey(U64 i) {
	return i * 0x9E3779B1 + 3;
}

static Bool HashSetTest_sameEntry(KeyedEntry a, KeyedEntry b) {
	return a.payload == b.payload && a.id == b.id && a.value == b.value;
}

void Test_hashSet(Test *t) {

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	Test_setModule(t, "HashSet");

	//========================= zeroed set =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		const U64 key = 42;

		Test_assert(t, "zeroed set is empty", !set.list.length && !set.index.count && HashIndex_isSmall(set.index));
		Test_assert(t, "zeroed set finds nothing", HashSetU64_find(&set, &key) == U64_MAX);
		Test_assert(t, "zeroed set clears", HashSetU64_clear(&set, e_rr));

		HashSetU64_free(&set, alloc);
		Test_assert(t, "freeing a zeroed set is a no-op", !set.list.ptr && !set.index.slots.ptr);
	}

	{
		const U64 key = 7;
		U64 existing = 0;

		Test_assert(t, "a static set takes an insert with no init call", (
			HashSetU64_insert(&HashSetTest_global, key, &existing, alloc, e_rr) &&
			existing == U64_MAX &&
			HashSetU64_find(&HashSetTest_global, &key) == 0
		));

		HashSetU64_free(&HashSetTest_global, alloc);
		Test_assert(t, "free zeroes both halves", (
			!HashSetTest_global.list.ptr &&
			!HashSetTest_global.list.length &&
			!HashSetTest_global.index.slots.ptr &&
			!HashSetTest_global.index.count
		));
	}

	//========================= get or add and find, in small mode =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		U64 existing = 0;
		Bool ok = true;

		for(U64 i = 0; i < 3; ++i)
			ok &= HashSetU64_insert(&set, i * 7, &existing, alloc, e_rr) && existing == U64_MAX;

		Test_assert(t, "3 distinct keys added in small mode", (
			ok && set.list.length == 3 && HashIndex_isSmall(set.index) && HashSetTest_u64Consistent(&set)
		));

		//Get or add reports the existing entry and changes nothing.

		Test_assert(t, "a duplicate reports the existing entry", (
			HashSetU64_insert(&set, 2 * 7, &existing, alloc, e_rr) &&
			existing == 2 &&
			set.list.length == 3 &&
			set.index.count == 3 &&
			HashIndex_isSmall(set.index)
		));

		Test_assert(t, "existing is optional", (
			HashSetU64_insert(&set, 1 * 7, NULL, alloc, e_rr) && set.list.length == 3 && HashIndex_isSmall(set.index)
		));

		const U64 present = 1 * 7, absent = 1;

		Test_assert(t, "find by key", HashSetU64_find(&set, &present) == 1 && HashIndex_isSmall(set.index));
		Test_assert(t, "an absent key is not found", (
			HashSetU64_find(&set, &absent) == U64_MAX && HashIndex_isSmall(set.index)
		));

		Test_assert(t, "the set is consistent after duplicates", (
			HashSetTest_u64Consistent(&set) && HashIndex_isSmall(set.index)
		));

		HashSetU64_free(&set, alloc);
	}

	//========================= a duplicate at the small limit =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		U64 existing = 0;
		Bool ok = true;

		for(U64 i = 0; i < 4; ++i)
			ok &= HashSetU64_insert(&set, i * 7, NULL, alloc, e_rr);

		const U64 capacity = set.list.capacityAndRefInfo;
		const U64 *ptr = set.list.ptr;

		Test_assert(t, "setup: exactly at the small limit", ok && set.list.length == 4 && HashIndex_isSmall(set.index));
		Test_assert(t, "a duplicate at the limit reports the entry", (
			HashSetU64_insert(&set, 3 * 7, &existing, alloc, e_rr) && existing == 3
		));

		Test_assert(t, "and neither leaves small mode nor grows the list", (
			HashIndex_isSmall(set.index) &&
			set.list.length == 4 &&
			set.list.capacityAndRefInfo == capacity &&
			set.list.ptr == ptr &&
			HashSetTest_u64Consistent(&set)
		));

		HashSetU64_free(&set, alloc);
	}

	//========================= leaving small mode =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		Bool ok = true;

		for(U64 i = 0; i < 4; ++i)
			ok &= HashSetU64_insert(&set, i, NULL, alloc, e_rr);

		Test_assert(t, "still small at the limit", ok && HashIndex_isSmall(set.index));

		ok &= HashSetU64_insert(&set, 4, NULL, alloc, e_rr);

		Test_assert(t, "one past the limit builds the slot array", ok && !HashIndex_isSmall(set.index));
		Test_assert(t, "every earlier key survived the transition", HashSetTest_u64Consistent(&set));

		for(U64 i = 5; i < 200; ++i)
			ok &= HashSetU64_insert(&set, i, NULL, alloc, e_rr);

		Test_assert(t, "growth kept every key", ok && set.list.length == 200 && HashSetTest_u64Consistent(&set));

		HashSetU64_free(&set, alloc);
	}

	//========================= a key inside a struct =========================

	{
		HashSetKeyedEntry set = (HashSetKeyedEntry) { 0 };
		U64 existing = 0;
		Bool ok = true;

		for(U32 i = 0; i < 10; ++i)
			ok &= (
				HashSetKeyedEntry_insert(&set, HashSetTest_entry(i * 3, i), &existing, alloc, e_rr) &&
				existing == U64_MAX
			);

		Test_assert(t, "10 entries keyed on id", ok && set.list.length == 10 && HashSetTest_entryConsistent(&set));

		//The offered entry is dropped on a hit, so the stored one keeps its value.

		Test_assert(t, "a duplicate id reports the stored entry and keeps it", (
			HashSetKeyedEntry_insert(&set, HashSetTest_entry(4 * 3, 999), &existing, alloc, e_rr) &&
			existing == 4 &&
			set.list.length == 10 &&
			set.list.ptr[4].value == 4
		));

		const U32 id = 7 * 3;
		const U64 found = HashSetKeyedEntry_find(&set, &id);

		Test_assert(t, "find takes the key, not an entry", found == 7 && set.list.ptr[found].value == 7);

		//An entry updates in place as long as its key stays.

		set.list.ptrNonConst[found].value = 70;

		Test_assert(t, "an in place update keeps the entry findable", (
			HashSetKeyedEntry_find(&set, &id) == 7 && set.list.ptr[7].value == 70
		));

		HashSetKeyedEntry_free(&set, alloc);
	}

	//========================= eraseSwap =========================

	{
		HashSetKeyedEntry set = (HashSetKeyedEntry) { 0 };
		KeyedEntry removed = (KeyedEntry) { 0 };
		Bool ok = true;

		for(U32 i = 0; i < 10; ++i)
			ok &= HashSetKeyedEntry_insert(&set, HashSetTest_entry(i * 3, i), NULL, alloc, e_rr);

		const KeyedEntry second = set.list.ptr[2];
		const KeyedEntry last = set.list.ptr[9];

		Test_assert(t, "eraseSwap", ok && HashSetKeyedEntry_eraseSwap(&set, 2, &removed, e_rr));
		Test_assert(t, "the removed entry is handed back whole", HashSetTest_sameEntry(removed, second));
		Test_assert(t, "the last entry took the hole whole", (
			set.list.length == 9 && HashSetTest_sameEntry(set.list.ptr[2], last)
		));

		const U32 erasedId = 2 * 3;
		Test_assert(t, "the erased key is gone", HashSetKeyedEntry_find(&set, &erasedId) == U64_MAX);
		Test_assert(t, "the moved entry is found where it landed", HashSetKeyedEntry_find(&set, &last.id) == 2);
		Test_assert(t, "both halves agree after the swap", HashSetTest_entryConsistent(&set));

		const KeyedEntry tail = set.list.ptr[8];

		Test_assert(t, "erasing the last entry", (
			HashSetKeyedEntry_eraseSwap(&set, 8, &removed, e_rr) && set.list.length == 8
		));

		Test_assert(t, "the last entry is handed back and gone", (
			HashSetTest_sameEntry(removed, tail) &&
			HashSetKeyedEntry_find(&set, &tail.id) == U64_MAX &&
			HashSetTest_entryConsistent(&set)
		));

		removed = HashSetTest_entry(777, 777);

		Test_assert(t, "an index past the end is refused", (
			!HashSetKeyedEntry_eraseSwap(&set, 8, &removed, NULL) && set.list.length == 8 && set.index.count == 8
		));

		Test_assert(t, "and leaves erased untouched", HashSetTest_sameEntry(removed, HashSetTest_entry(777, 777)));

		HashSetKeyedEntry_free(&set, alloc);
	}

	//========================= eraseSwap in small mode =========================

	{
		HashSetKeyedEntry set = (HashSetKeyedEntry) { 0 };
		KeyedEntry removed = (KeyedEntry) { 0 };
		Bool ok = true;

		for(U32 i = 0; i < 4; ++i)
			ok &= HashSetKeyedEntry_insert(&set, HashSetTest_entry(i * 3, i), NULL, alloc, e_rr);

		const KeyedEntry e0 = set.list.ptr[0], e1 = set.list.ptr[1], e2 = set.list.ptr[2], e3 = set.list.ptr[3];

		Test_assert(t, "setup: 4 entries in small mode", ok && HashIndex_isSmall(set.index));

		//First, which pulls the last entry into the front.

		Test_assert(t, "small mode erase of the first entry", (
			HashSetKeyedEntry_eraseSwap(&set, 0, &removed, e_rr) &&
			HashSetTest_sameEntry(removed, e0) &&
			set.list.length == 3 &&
			HashSetTest_sameEntry(set.list.ptr[0], e3) &&
			HashIndex_isSmall(set.index) &&
			HashSetTest_entryConsistent(&set)
		));

		//Middle, with the list now e3, e1, e2.

		Test_assert(t, "small mode erase of a middle entry", (
			HashSetKeyedEntry_eraseSwap(&set, 1, &removed, e_rr) &&
			HashSetTest_sameEntry(removed, e1) &&
			set.list.length == 2 &&
			HashSetTest_sameEntry(set.list.ptr[1], e2) &&
			HashIndex_isSmall(set.index) &&
			HashSetTest_entryConsistent(&set)
		));

		//Last, with the list now e3, e2.

		Test_assert(t, "small mode erase of the last entry", (
			HashSetKeyedEntry_eraseSwap(&set, 1, &removed, e_rr) &&
			HashSetTest_sameEntry(removed, e2) &&
			set.list.length == 1 &&
			HashSetTest_sameEntry(set.list.ptr[0], e3) &&
			HashIndex_isSmall(set.index) &&
			HashSetTest_entryConsistent(&set)
		));

		Test_assert(t, "erased is optional", (
			HashSetKeyedEntry_eraseSwap(&set, 0, NULL, e_rr) && !set.list.length && !set.index.count
		));

		removed = HashSetTest_entry(555, 555);

		Test_assert(t, "an empty small set refuses an erase", !HashSetKeyedEntry_eraseSwap(&set, 0, &removed, NULL));
		Test_assert(t, "and leaves erased untouched", HashSetTest_sameEntry(removed, HashSetTest_entry(555, 555)));

		HashSetKeyedEntry_free(&set, alloc);
	}

	//========================= a key behind a callback =========================

	{
		HashSetKeyedGet set = (HashSetKeyedGet) { 0 };
		KeyedEntry removed = (KeyedEntry) { 0 };
		U64 existing = 0;
		Bool ok = true;

		for(U32 i = 0; i < 3; ++i)
			ok &= (
				HashSetKeyedGet_insert(&set, HashSetTest_entry(i * 3, i), &existing, alloc, e_rr) &&
				existing == U64_MAX
			);

		Test_assert(t, "3 entries keyed through the callback, in small mode", (
			ok && set.list.length == 3 && HashIndex_isSmall(set.index) && HashSetTest_getKeyConsistent(&set)
		));

		for(U32 i = 3; i < 10; ++i)
			ok &= (
				HashSetKeyedGet_insert(&set, HashSetTest_entry(i * 3, i), &existing, alloc, e_rr) &&
				existing == U64_MAX
			);

		Test_assert(t, "10 entries keyed through the callback", (
			ok && set.list.length == 10 && !HashIndex_isSmall(set.index) && HashSetTest_getKeyConsistent(&set)
		));

		Test_assert(t, "a duplicate id reports the stored entry and keeps it", (
			HashSetKeyedGet_insert(&set, HashSetTest_entry(4 * 3, 999), &existing, alloc, e_rr) &&
			existing == 4 &&
			set.list.length == 10 &&
			set.list.ptr[4].value == 4
		));

		const U32 id = 7 * 3, absent = 1;
		Test_assert(t, "find takes the key", HashSetKeyedGet_find(&set, &id) == 7);
		Test_assert(t, "an absent id is not found", HashSetKeyedGet_find(&set, &absent) == U64_MAX);

		const KeyedEntry last = set.list.ptr[9], third = set.list.ptr[3];

		Test_assert(t, "eraseSwap through the callback", (
			HashSetKeyedGet_eraseSwap(&set, 3, &removed, e_rr) &&
			HashSetTest_sameEntry(removed, third) &&
			HashSetTest_sameEntry(set.list.ptr[3], last) &&
			set.list.length == 9 &&
			HashSetKeyedGet_find(&set, &third.id) == U64_MAX &&
			HashSetKeyedGet_find(&set, &last.id) == 3 &&
			HashSetTest_getKeyConsistent(&set)
		));

		HashSetKeyedGet_free(&set, alloc);
	}

	//========================= erasing in scattered order =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		Bool ok = true;

		for(U64 i = 0; i < 300; ++i)
			ok &= HashSetU64_insert(&set, i * 0x9E3779B1, NULL, alloc, e_rr);

		for(U64 i = 0; i < 200 && ok; ++i)
			ok &= HashSetU64_eraseSwap(&set, (i * 7919) % set.list.length, NULL, e_rr);

		Test_assert(t, "200 scattered erases left 100", ok && set.list.length == 100);
		Test_assert(t, "the set is consistent after scattered erases", HashSetTest_u64Consistent(&set));

		for(U64 i = 0; i < 100 && ok; ++i)
			ok &= HashSetU64_eraseSwap(&set, 0, NULL, e_rr);

		Test_assert(t, "erased everything", ok && !set.list.length && !set.index.count);

		const U64 key = 5;
		Test_assert(t, "the emptied set takes inserts again", (
			HashSetU64_insert(&set, key, NULL, alloc, e_rr) && HashSetU64_find(&set, &key) == 0
		));

		HashSetU64_free(&set, alloc);
	}

	//========================= clear =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		Bool ok = true;

		for(U64 i = 0; i < 100; ++i)
			ok &= HashSetU64_insert(&set, i, NULL, alloc, e_rr);

		const U64 indexCapacity = set.index.slots.length;
		const U64 listCapacity = set.list.capacityAndRefInfo;

		Test_assert(t, "clear empties both halves", (
			ok && HashSetU64_clear(&set, e_rr) && !set.list.length && !set.index.count
		));

		Test_assert(t, "clear keeps the capacity of both", (
			indexCapacity && set.index.slots.length == indexCapacity && set.list.capacityAndRefInfo == listCapacity
		));

		const U64 gone = 5;
		Test_assert(t, "a cleared set finds nothing", HashSetU64_find(&set, &gone) == U64_MAX);
		Test_assert(t, "refill after clear", (
			HashSetU64_insert(&set, gone, NULL, alloc, e_rr) && set.list.length == 1 && HashSetTest_u64Consistent(&set)
		));

		HashSetU64_free(&set, alloc);
	}

	//========================= reserve makes the hot path allocation free =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		Bool ok = HashSetU64_reserve(&set, 300, alloc, e_rr);

		const U64 indexCapacity = set.index.slots.length;
		const U64 listCapacity = set.list.capacityAndRefInfo;

		Test_assert(t, "reserve sized both halves", ok && indexCapacity == 512 && listCapacity == 300);

		for(U64 i = 0; i < 300; ++i)
			ok &= HashSetU64_insert(&set, i * 0x9E3779B1, NULL, alloc, e_rr);

		Test_assert(t, "300 inserts grew neither half", (
			ok && set.index.slots.length == indexCapacity && set.list.capacityAndRefInfo == listCapacity
		));

		Test_assert(t, "the reserved set is consistent", HashSetTest_u64Consistent(&set));

		HashSetU64_free(&set, alloc);
	}

	//========================= out of memory =========================

	{
		const Allocator failing = (Allocator) { 0 };
		const U64 key = 9;
		U64 existing = 0;

		//Neither half has room, so the list is the one that refuses.

		HashSetU64 empty = (HashSetU64) { 0 };

		Test_assert(t, "insert reports a failing allocator", !HashSetU64_insert(&empty, key, &existing, &failing, NULL));
		Test_assert(t, "existing is U64_MAX on failure", existing == U64_MAX);
		Test_assert(t, "a failed insert changed nothing", (
			!empty.list.ptr && !empty.list.length && !empty.index.count && HashSetU64_find(&empty, &key) == U64_MAX
		));

		//The list has room but the index has to leave small mode, so the index is the one that refuses.

		HashSetU64 full = (HashSetU64) { 0 };
		Bool ok = ListU64_reserve(&full.list, 16, alloc, e_rr);

		for(U64 i = 0; i < 4; ++i)
			ok &= HashSetU64_insert(&full, i, NULL, alloc, e_rr);

		Test_assert(t, "setup: a full small index beside a roomy list", ok && HashIndex_isSmall(full.index));
		Test_assert(t, "the index refusing fails the insert", !HashSetU64_insert(&full, key, &existing, &failing, NULL));
		Test_assert(t, "and leaves both halves as they were", (
			full.list.length == 4 &&
			full.index.count == 4 &&
			HashIndex_isSmall(full.index) &&
			HashSetU64_find(&full, &key) == U64_MAX &&
			HashSetTest_u64Consistent(&full)
		));

		//The index has room but the list is empty, so the list refuses and the index must not have taken the key.

		HashSetU64 roomy = (HashSetU64) { 0 };

		ok = HashIndex_reserve(&roomy.index, &HashSetTest_u64Info, roomy.list.ptr, 100, alloc, e_rr);

		Test_assert(t, "setup: a roomy index beside an empty list", ok && !HashIndex_isSmall(roomy.index));
		Test_assert(t, "the list refusing fails the insert", !HashSetU64_insert(&roomy, key, &existing, &failing, NULL));
		Test_assert(t, "and the index did not take the key", (
			!roomy.list.length && !roomy.index.count && HashSetU64_find(&roomy, &key) == U64_MAX
		));

		//Nothing was left half done, so the same sets take the insert once the allocator works.

		Test_assert(t, "the sets work after a failed insert", (
			HashSetU64_insert(&empty, key, &existing, alloc, e_rr) &&
			HashSetU64_insert(&full, key, NULL, alloc, e_rr) &&
			HashSetU64_insert(&roomy, key, NULL, alloc, e_rr) &&
			existing == U64_MAX &&
			HashSetTest_u64Consistent(&empty) &&
			HashSetTest_u64Consistent(&full) &&
			HashSetTest_u64Consistent(&roomy)
		));

		HashSetU64_free(&empty, alloc);
		HashSetU64_free(&full, alloc);
		HashSetU64_free(&roomy, alloc);
	}

	//========================= a duplicate never needs the allocator =========================

	{
		const Allocator failing = (Allocator) { 0 };
		U64 existing = 0;

		//Small mode with the list exactly full, so a reserve for one more would have to grow both.

		HashSetU64 small = (HashSetU64) { 0 };
		Bool ok = ListU64_reserve(&small.list, 4, alloc, e_rr);

		for(U64 i = 0; i < 4; ++i)
			ok &= HashSetU64_insert(&small, i * 7, NULL, alloc, e_rr);

		const U64 smallCapacity = small.list.capacityAndRefInfo;
		const U64 *smallPtr = small.list.ptr;

		Test_assert(t, "setup: a small set whose list is exactly full", (
			ok && HashIndex_isSmall(small.index) && small.list.length == 4 && smallCapacity == 4
		));

		Test_assert(t, "a duplicate succeeds with a failing allocator in small mode", (
			HashSetU64_insert(&small, 2 * 7, &existing, &failing, NULL) && existing == 2
		));

		Test_assert(t, "and changed nothing", (
			HashIndex_isSmall(small.index) &&
			small.list.length == 4 &&
			small.index.count == 4 &&
			small.list.capacityAndRefInfo == smallCapacity &&
			small.list.ptr == smallPtr &&
			HashSetTest_u64Consistent(&small)
		));

		//Slot array mode with the list exactly full.

		HashSetU64 big = (HashSetU64) { 0 };
		ok = HashSetU64_reserve(&big, 96, alloc, e_rr);

		for(U64 i = 0; i < 96; ++i)
			ok &= HashSetU64_insert(&big, i * 0x9E3779B1, NULL, alloc, e_rr);

		const U64 bigCapacity = big.list.capacityAndRefInfo;
		const U64 indexCapacity = big.index.slots.length;
		const U64 *bigPtr = big.list.ptr;
		const HashSlot *slots = big.index.slots.ptr;

		Test_assert(t, "setup: a slot array set whose list is exactly full", (
			ok && !HashIndex_isSmall(big.index) && big.list.length == bigCapacity
		));

		existing = 0;

		Test_assert(t, "a duplicate succeeds with a failing allocator past small mode", (
			HashSetU64_insert(&big, (U64) 40 * 0x9E3779B1, &existing, &failing, NULL) && existing == 40
		));

		Test_assert(t, "and changed nothing there either", (
			big.list.length == 96 &&
			big.index.count == 96 &&
			big.list.capacityAndRefInfo == bigCapacity &&
			big.index.slots.length == indexCapacity &&
			big.list.ptr == bigPtr &&
			big.index.slots.ptr == slots &&
			HashSetTest_u64Consistent(&big)
		));

		HashSetU64_free(&small, alloc);
		HashSetU64_free(&big, alloc);
	}

	//========================= a missing set =========================

	{
		const U64 key = 1;
		U64 existing = 0;
		KeyedEntry removed = HashSetTest_entry(5, 5);

		Test_assert(t, "find on NULL is a miss", HashSetU64_find(NULL, &key) == U64_MAX);
		Test_assert(t, "insert on NULL fails", !HashSetU64_insert(NULL, key, &existing, alloc, NULL));
		Test_assert(t, "and reports U64_MAX", existing == U64_MAX);
		Test_assert(t, "reserve on NULL fails", !HashSetU64_reserve(NULL, 8, alloc, NULL));
		Test_assert(t, "eraseSwap on NULL fails", !HashSetKeyedEntry_eraseSwap(NULL, 0, &removed, NULL));
		Test_assert(t, "and leaves erased untouched", HashSetTest_sameEntry(removed, HashSetTest_entry(5, 5)));
		Test_assert(t, "clear on NULL fails", !HashSetU64_clear(NULL, NULL));

		HashSetU64_free(NULL, alloc);
	}

	//========================= reserve and a failing allocator =========================

	{
		const Allocator failing = (Allocator) { 0 };
		HashSetU64 set = (HashSetU64) { 0 };
		Bool ok = true;

		for(U64 i = 0; i < 10; ++i)
			ok &= HashSetU64_insert(&set, i * 0x9E3779B1, NULL, alloc, e_rr);

		const U64 *ptr = set.list.ptr;
		const HashSlot *slots = set.index.slots.ptr;
		const U64 listCapacity = set.list.capacityAndRefInfo;
		const U64 indexCapacity = set.index.slots.length;

		Test_assert(t, "setup: 10 keys past small mode", ok && !HashIndex_isSmall(set.index));
		Test_assert(t, "reserve fails with a failing allocator", !HashSetU64_reserve(&set, 5000, &failing, NULL));
		Test_assert(t, "and leaves both halves and every key as they were", (
			set.list.length == 10 &&
			set.index.count == 10 &&
			set.list.ptr == ptr &&
			set.index.slots.ptr == slots &&
			set.list.capacityAndRefInfo == listCapacity &&
			set.index.slots.length == indexCapacity &&
			HashSetTest_u64Consistent(&set)
		));

		HashSetU64_free(&set, alloc);

		//The index already has room, so only the list refuses.

		HashSetU64 roomy = (HashSetU64) { 0 };
		ok = HashIndex_reserve(&roomy.index, &HashSetTest_u64Info, roomy.list.ptr, 100, alloc, e_rr);

		Test_assert(t, "setup: a roomy index beside an empty list", ok && !HashIndex_isSmall(roomy.index));
		Test_assert(t, "reserve fails when only the list refuses", !HashSetU64_reserve(&roomy, 50, &failing, NULL));
		Test_assert(t, "and the set is still empty", !roomy.list.ptr && !roomy.list.length && !roomy.index.count);

		HashSetU64_free(&roomy, alloc);

		//Up to the small limit neither half needs a slot array.

		HashSetU64 fresh = (HashSetU64) { 0 };

		Test_assert(t, "reserve up to the small limit", HashSetU64_reserve(&fresh, 4, alloc, e_rr));
		Test_assert(t, "keeps the index small", HashIndex_isSmall(fresh.index) && fresh.list.capacityAndRefInfo == 4);

		HashSetU64_free(&fresh, alloc);
	}

	//========================= reserving one more grows geometrically =========================

	{
		HashSetU64 set = (HashSetU64) { 0 };
		Bool ok = true;
		U64 changes = 0;

		const U64 *ptr = set.list.ptr;
		U64 capacity = set.list.capacityAndRefInfo;

		for(U64 i = 0; i < 1000; ++i) {

			ok &= HashSetU64_reserve(&set, set.list.length + 1, alloc, e_rr);
			ok &= HashSetU64_insert(&set, i * 0x9E3779B1, NULL, alloc, e_rr);

			if(set.list.ptr != ptr || set.list.capacityAndRefInfo != capacity)
				++changes;

			ptr = set.list.ptr;
			capacity = set.list.capacityAndRefInfo;
		}

		Test_assert(t, "1000 reserve and insert rounds", ok && set.list.length == 1000 && HashSetTest_u64Consistent(&set));
		Test_assert(t, "reserving one more does not reallocate the list every time", changes < 40);

		HashSetU64_free(&set, alloc);
	}

	//========================= a flood is refused and the set stays whole =========================

	{
		HashSetFlood set = (HashSetFlood) { 0 };
		U64 added = 0, refusedKey = 0, existing = 0;
		Bool refused = false;

		//Distinct keys that all finalize to one 32 bit hash, so no capacity can separate them.

		for (U64 i = 0; i < 1024 && !refused; ++i) {

			const U64 key = HashFlood_unfinalize((i << 32) | 0xABCD1234);
			existing = 0;

			if(!HashSetFlood_insert(&set, key, &existing, alloc, NULL)) {
				refused = true;
				refusedKey = key;
				break;
			}

			++added;
		}

		Test_assert(t, "the flood is refused through the set", refused && added > 1);
		Test_assert(t, "a refused insert reports U64_MAX", existing == U64_MAX);
		Test_assert(t, "both halves still agree", set.list.length == set.index.count && set.list.length == added);
		Test_assert(t, "the refused key is not findable", HashSetFlood_find(&set, &refusedKey) == U64_MAX);

		Bool inList = false;

		for (U64 i = 0; i < set.list.length; ++i)
			inList |= set.list.ptr[i] == refusedKey;

		Test_assert(t, "and not in the list", !inList);
		Test_assert(t, "what did get in is still findable", HashSetTest_floodConsistent(&set));

		//A key that finalizes to the far side of the table from the colliding run.

		const U64 other = HashFlood_unfinalize(((U64) 5000 << 32) | (0xABCD1234 + set.index.slots.length / 2));

		Test_assert(t, "a key that does not collide still inserts", (
			HashSetFlood_insert(&set, other, &existing, alloc, e_rr) &&
			existing == U64_MAX &&
			HashSetFlood_find(&set, &other) == added &&
			HashSetTest_floodConsistent(&set)
		));

		HashSetFlood_free(&set, alloc);
	}

	//========================= generated key sets =========================

	{
		HashSetFieldEntry set = (HashSetFieldEntry) { 0 };
		FieldEntry removed = (FieldEntry) { 0 };
		U64 existing = 0;
		Bool ok = true;

		Test_assert(t, "KeyField reads the key where the field sits", (
			HashSetFieldEntry_indexInfo.keyOffset == offsetof(FieldEntry, key) &&
			HashSetFieldEntry_indexInfo.stride == sizeof(FieldEntry) &&
			HashSetFieldEntry_indexInfo.hash == U32_hash &&
			HashSetFieldEntry_indexInfo.compare == U32_compare &&
			HashSetFieldEntry_indexInfo.smallLimit == HASHINDEX_SMALL_LIMIT_WORD
		));

		for(U32 i = 0; i < HASHINDEX_SMALL_LIMIT_WORD; ++i)
			ok &= HashSetFieldEntry_insert(&set, (FieldEntry) { .value = i, .key = i * 5 + 1 }, &existing, alloc, e_rr) &&
				existing == U64_MAX;

		Test_assert(t, "KeyField set stays in small mode at the limit", (
			ok && HashIndex_isSmall(set.index) && HashSetTest_fieldConsistent(&set)
		));

		for(U32 i = HASHINDEX_SMALL_LIMIT_WORD; i < 100; ++i)
			ok &= HashSetFieldEntry_insert(&set, (FieldEntry) { .value = i, .key = i * 5 + 1 }, &existing, alloc, e_rr) &&
				existing == U64_MAX;

		Test_assert(t, "KeyField set leaves small mode past the limit", (
			ok && set.list.length == 100 && !HashIndex_isSmall(set.index) && HashSetTest_fieldConsistent(&set)
		));

		//A hit reports the entry that holds the key and keeps what that entry already stored.

		Test_assert(t, "KeyField hit reports the existing entry and keeps its value", (
			HashSetFieldEntry_insert(&set, (FieldEntry) { .value = 9999, .key = 41 * 5 + 1 }, &existing, alloc, e_rr) &&
			existing == 41 &&
			set.list.length == 100 &&
			set.list.ptr[41].value == 41
		));

		const U32 present = 77 * 5 + 1, absent = 2;

		Test_assert(t, "KeyField find hits by key", HashSetFieldEntry_find(&set, &present) == 77);
		Test_assert(t, "KeyField find misses an absent key", HashSetFieldEntry_find(&set, &absent) == U64_MAX);

		const FieldEntry second = set.list.ptr[2], last = set.list.ptr[99];

		Test_assert(t, "KeyField eraseSwap hands the entry back", (
			HashSetFieldEntry_eraseSwap(&set, 2, &removed, e_rr) &&
			removed.key == second.key &&
			removed.value == second.value &&
			set.list.length == 99 &&
			set.list.ptr[2].key == last.key
		));

		Test_assert(t, "KeyField erased key is gone and the moved key is found", (
			HashSetFieldEntry_find(&set, &second.key) == U64_MAX && HashSetFieldEntry_find(&set, &last.key) == 2
		));

		Test_assert(t, "KeyField set is consistent after the swap", HashSetTest_fieldConsistent(&set));

		HashSetFieldEntry_free(&set, alloc);
	}

	{
		HashSetWord set = (HashSetWord) { 0 };
		U64 removed = 0, existing = 0;
		Bool ok = true;

		Test_assert(t, "Key reads the whole entry", (
			HashSetWord_indexInfo.keyOffset == 0 &&
			HashSetWord_indexInfo.stride == sizeof(U64) &&
			HashSetWord_indexInfo.hash == U64_hash &&
			HashSetWord_indexInfo.compare == U64_compare &&
			HashSetWord_indexInfo.smallLimit == HASHINDEX_SMALL_LIMIT_WORD
		));

		for(U64 i = 0; i < HASHINDEX_SMALL_LIMIT_WORD; ++i)
			ok &= HashSetWord_insert(&set, HashSetTest_wordKey(i), &existing, alloc, e_rr) && existing == U64_MAX;

		Test_assert(t, "Key set stays small up to the limit", (
			ok && HashIndex_isSmall(set.index) && HashSetTest_wordConsistent(&set)
		));

		for(U64 i = HASHINDEX_SMALL_LIMIT_WORD; i < 100; ++i)
			ok &= HashSetWord_insert(&set, HashSetTest_wordKey(i), &existing, alloc, e_rr) && existing == U64_MAX;

		Test_assert(t, "Key set holds 100 entries in hashed mode", (
			ok && set.list.length == 100 && !HashIndex_isSmall(set.index) && HashSetTest_wordConsistent(&set)
		));

		Test_assert(t, "Key hit reports the existing entry", (
			HashSetWord_insert(&set, HashSetTest_wordKey(41), &existing, alloc, e_rr) &&
			existing == 41 &&
			set.list.length == 100
		));

		const U64 present = HashSetTest_wordKey(63), absent = 4;

		Test_assert(t, "Key find hits by key", HashSetWord_find(&set, &present) == 63);
		Test_assert(t, "Key find misses an absent key", HashSetWord_find(&set, &absent) == U64_MAX);

		const U64 first = set.list.ptr[0], last = set.list.ptr[99];

		Test_assert(t, "Key eraseSwap hands the entry back", (
			HashSetWord_eraseSwap(&set, 0, &removed, e_rr) &&
			removed == first &&
			set.list.length == 99 &&
			set.list.ptr[0] == last
		));

		Test_assert(t, "Key erased key is gone and the moved key is found", (
			HashSetWord_find(&set, &first) == U64_MAX && HashSetWord_find(&set, &last) == 0
		));

		Test_assert(t, "Key set is consistent after the swap", HashSetTest_wordConsistent(&set));

		HashSetWord_free(&set, alloc);
	}

	//========================= the type erased base =========================

	//Growth: small mode up to the limit of 4, then 64 slots until the load passes 3/4 at 49 entries, 128 until 97,
	// with every key findable after every insert and every entry keeping its bytes and its place.

	{
		HashSetVoid set = (HashSetVoid) { 0 };
		const U64 stride = sizeof(KeyedEntry);
		Bool ok = true, consistent = true, thresholds = true, sameBytes = true;

		for (U32 i = 0; i < 200; ++i) {

			const KeyedEntry entry = HashSetTest_entry(i, i * 3);
			U64 existing = 0;

			ok &= HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, &existing, alloc, e_rr);
			ok &= existing == U64_MAX;
			consistent &= HashSetTest_voidConsistent(&set);

			const U64 length = set.list.length, slots = set.index.slots.length;

			if(length == 4)
				thresholds &= HashIndex_isSmall(set.index);

			else if(length == 5 || length == 48)
				thresholds &= slots == 64;

			else if(length == 49 || length == 96)
				thresholds &= slots == 128;

			else if(length == 97)
				thresholds &= slots == 256;
		}

		const KeyedEntry *entries = (const KeyedEntry*) set.list.ptr;

		for(U32 i = 0; i < set.list.length; ++i)
			sameBytes &= HashSetTest_sameEntry(entries[i], HashSetTest_entry(i, i * 3));

		Test_assert(t, "200 inserts through the base", ok && set.list.length == 200 && set.index.count == 200);
		Test_assert(t, "the base grows the index at each load threshold", thresholds);
		Test_assert(t, "every key stays findable across each rehash", consistent);
		Test_assert(t, "the base keeps every entry's bytes in insertion order", sameBytes);

		HashSetVoid_free(&set, stride, alloc);

		Test_assert(t, "the base frees both halves", (
			!set.list.ptr && !set.list.length && !set.index.slots.ptr && !set.index.count
		));
	}

	//Erase by swap in scattered order: the last entry moves into the hole and every remaining key stays findable.

	{
		HashSetVoid set = (HashSetVoid) { 0 };
		const U64 stride = sizeof(KeyedEntry);
		Bool ok = HashSetVoid_reserve(&set, stride, &HashSetTest_entryInfo, 100, alloc, e_rr);

		for (U32 i = 0; i < 100; ++i) {
			const KeyedEntry entry = HashSetTest_entry(i, i);
			ok &= HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, NULL, alloc, e_rr);
		}

		Test_assert(t, "setup: 100 entries in the base", ok && set.list.length == 100 && !HashIndex_isSmall(set.index));

		Bool handedBack = true, moved = true, gone = true, consistent = true;
		U64 step = 0;

		while (set.list.length) {

			const KeyedEntry *entries = (const KeyedEntry*) set.list.ptr;
			const U64 i = (step++ * 37) % set.list.length;
			const KeyedEntry target = entries[i], last = entries[set.list.length - 1];
			KeyedEntry erased = (KeyedEntry) { 0 };

			ok &= HashSetVoid_eraseSwap(&set, stride, &HashSetTest_entryInfo, i, &erased, e_rr);

			handedBack &= HashSetTest_sameEntry(erased, target);
			moved &= i == set.list.length || HashSetTest_sameEntry(((const KeyedEntry*) set.list.ptr)[i], last);
			gone &= HashSetVoid_find(&set, &HashSetTest_entryInfo, &target.id) == U64_MAX;
			consistent &= HashSetTest_voidConsistent(&set);
		}

		Test_assert(t, "100 erases through the base", ok && !set.list.length && !set.index.count);
		Test_assert(t, "each erase hands back the entry it removed", handedBack);
		Test_assert(t, "each erase moves the last entry into the hole", moved);
		Test_assert(t, "an erased key is gone", gone);
		Test_assert(t, "every remaining key stays findable after each swap", consistent);

		HashSetVoid_free(&set, stride, alloc);
	}

	//A failure leaves the base as it was. The set is reserved for exactly 48 entries, so the list is full and the index
	// sits at its load threshold. A budget of one allocation lets the index grow and then refuses the list.

	{
		const Allocator failing = (Allocator) { 0 };
		HashSetVoid set = (HashSetVoid) { 0 };
		const U64 stride = sizeof(KeyedEntry);
		Bool ok = HashSetVoid_reserve(&set, stride, &HashSetTest_entryInfo, 48, alloc, e_rr);

		for (U32 i = 0; i < 48; ++i) {
			const KeyedEntry entry = HashSetTest_entry(i, i);
			ok &= HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, NULL, alloc, e_rr);
		}

		const void *ptr = set.list.ptr;
		const HashSlot *slots = set.index.slots.ptr;
		const U64 listCapacity = set.list.capacityAndRefInfo;
		const KeyedEntry entry = HashSetTest_entry(48, 48);
		U64 existing = 0;

		Test_assert(t, "setup: a full list beside an index at its threshold", (
			ok && set.list.length == 48 && listCapacity == 48 && set.index.slots.length == 64
		));

		Test_assert(t, "the base refuses a reserve with a failing allocator", (
			!HashSetVoid_reserve(&set, stride, &HashSetTest_entryInfo, 5000, &failing, NULL)
		));

		Test_assert(t, "the base refuses an insert with a failing allocator", (
			!HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, &existing, &failing, NULL) &&
			existing == U64_MAX
		));

		Test_assert(t, "and both failures left every part of the base as it was", (
			set.list.ptr == ptr &&
			set.list.length == 48 &&
			set.list.capacityAndRefInfo == listCapacity &&
			set.index.slots.ptr == slots &&
			set.index.slots.length == 64 &&
			HashSetVoid_find(&set, &HashSetTest_entryInfo, &entry.id) == U64_MAX &&
			HashSetTest_voidConsistent(&set)
		));

		HashSetTest_Budget budget = (HashSetTest_Budget) { .inner = alloc, .remaining = 1 };

		const Allocator oneMore = (Allocator) {
			.ptr = &budget, .alloc = HashSetTest_budgetAlloc, .free = HashSetTest_budgetFree
		};

		Test_assert(t, "the base reports the list refusing after the index grew in a reserve", (
			!HashSetVoid_reserve(&set, stride, &HashSetTest_entryInfo, 49, &oneMore, NULL) &&
			!budget.remaining &&
			set.index.slots.length == 128
		));

		Test_assert(t, "and the list and every key are as they were", (
			set.list.ptr == ptr &&
			set.list.length == 48 &&
			set.list.capacityAndRefInfo == listCapacity &&
			HashSetTest_voidConsistent(&set)
		));

		//The reserve left the index room for a 49th entry, so the insert starts from the same full set again.

		HashSetVoid_free(&set, stride, alloc);
		ok = HashSetVoid_reserve(&set, stride, &HashSetTest_entryInfo, 48, alloc, e_rr);

		for (U32 i = 0; i < 48; ++i) {
			const KeyedEntry kept = HashSetTest_entry(i, i);
			ok &= HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &kept, NULL, alloc, e_rr);
		}

		ptr = set.list.ptr;
		budget.remaining = 1;
		existing = 0;

		Test_assert(t, "setup: the same full set again", ok && set.list.length == 48 && set.index.slots.length == 64);

		Test_assert(t, "the base reports the list refusing after the index grew in an insert", (
			!HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, &existing, &oneMore, NULL) &&
			existing == U64_MAX &&
			!budget.remaining &&
			set.index.slots.length == 128
		));

		Test_assert(t, "and the index did not take the key the list refused", (
			set.index.count == 48 &&
			set.list.length == 48 &&
			set.list.ptr == ptr &&
			HashSetVoid_find(&set, &HashSetTest_entryInfo, &entry.id) == U64_MAX &&
			HashSetTest_voidConsistent(&set)
		));

		Test_assert(t, "the base takes the insert once the allocator works", (
			HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, &existing, alloc, e_rr) &&
			existing == U64_MAX &&
			HashSetVoid_find(&set, &HashSetTest_entryInfo, &entry.id) == 48 &&
			HashSetTest_voidConsistent(&set)
		));

		HashSetVoid_free(&set, stride, alloc);
	}

	//An info without getKey reads keys at its own stride, so the base refuses any other and changes nothing.

	{
		HashSetVoid set = (HashSetVoid) { 0 };
		const U64 stride = sizeof(KeyedEntry);
		const KeyedEntry entry = HashSetTest_entry(1, 1), other = HashSetTest_entry(2, 2);
		KeyedEntry erased = HashSetTest_entry(7, 7);
		U64 existing = 0;

		const Bool ok = HashSetVoid_insert(&set, stride, &HashSetTest_entryInfo, &entry, NULL, alloc, e_rr);
		const U64 capacity = set.list.capacityAndRefInfo;

		Test_assert(t, "setup: one entry in the base", ok && set.list.length == 1);

		Test_assert(t, "a stride the info does not read keys at is refused", (
			!HashSetVoid_reserve(&set, stride / 2, &HashSetTest_entryInfo, 64, alloc, NULL) &&
			!HashSetVoid_insert(&set, stride / 2, &HashSetTest_entryInfo, &other, &existing, alloc, NULL) &&
			!HashSetVoid_eraseSwap(&set, stride / 2, &HashSetTest_entryInfo, 0, &erased, NULL)
		));

		Test_assert(t, "and so is a missing info", (
			!HashSetVoid_reserve(&set, stride, NULL, 64, alloc, NULL) &&
			!HashSetVoid_insert(&set, stride, NULL, &other, &existing, alloc, NULL) &&
			!HashSetVoid_eraseSwap(&set, stride, NULL, 0, &erased, NULL)
		));

		Test_assert(t, "and neither changed the base", (
			set.list.length == 1 &&
			set.list.capacityAndRefInfo == capacity &&
			HashIndex_isSmall(set.index) &&
			existing == U64_MAX &&
			HashSetTest_sameEntry(erased, HashSetTest_entry(7, 7)) &&
			HashSetTest_voidConsistent(&set)
		));

		HashSetVoid_free(&set, stride, alloc);
	}
}
