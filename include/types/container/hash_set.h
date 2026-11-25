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

//types/container/hash_set.h

#pragma once
#include "types/container/hash_index.h"
#include "types/container/list.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A TList that owns a HashIndex over its entries, so the protocol in hash_index.h is written once.
//THashSetNamedImpl (hash_set_impl.h) goes in one .c, beside the list's TListNamedImpl.
//A zeroed set is a valid empty set.
//.list is public for iteration and in-place updates; never change a key in place, add or remove only through the set.
//_find takes a pointer to a key, not to an entry.
//_insert is get or add and all or nothing; a hit never allocates, and existing (optional) gets its index or U64_MAX.
//_reserve covers both halves and grows the list geometrically, like a push would.
//_eraseSwap moves the last entry into the hole and hands the removed one back in erased (optional), so whatever it
// owns is released after its key has left the index.
//_free frees both halves, not what the entries own.

#define THashSetNamed(ListName, Name)                                                                                       \
																															\
typedef struct Name {                                                                                                       \
	ListName list;                                                                                                          \
	HashIndex index;                                                                                                        \
} Name;                                                                                                                     \
																															\
U64 Name##_find(const Name *set, const void *key);                                                                          \
Bool Name##_reserve(Name *set, U64 count, const Allocator *allocator, Error *e_rr);                                         \
Bool Name##_insert(Name *set, ListName##_Type entry, U64 *existing, const Allocator *allocator, Error *e_rr);               \
Bool Name##_eraseSwap(Name *set, U64 entryIndex, ListName##_Type *erased, Error *e_rr);                                     \
Bool Name##_clear(Name *set, Error *e_rr);                                                                                  \
void Name##_free(Name *set, const Allocator *allocator)

#define THashSet(T) THashSetNamed(List##T, HashSet##T)

//A THashSet with its entry type erased, as ListVoid is a TList's: the generated functions forward here and behave as
// documented above.
//stride is passed because an info with getKey leaves its own unset; an info without getKey has to have the same one.

typedef struct HashSetVoid {
	ListVoid list;
	HashIndex index;
} HashSetVoid;

//Lookups are inline so a constant info folds into them; what mutates is out of line, like the HashIndex calls it makes.

__forceinline__ static U64 HashSetVoid_find(const HashSetVoid *set, const HashIndexInfo *info, const void *key) {
	return set ? HashIndex_find(&set->index, info, set->list.ptr, key) : U64_MAX;
}

Bool HashSetVoid_reserve(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	U64 count,
	const Allocator *allocator,
	Error *e_rr
);

//entry is stride bytes, read as entry 0 of a list for its key, and never a pointer into set->list, which can move.
//The add half of an insert.
//A key that is already present is reported in existing, but only after both halves made room, so only a lookup ahead of it
// keeps a hit free of allocations.

Bool HashSetVoid_add(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	const void *entry,
	U64 *existing,
	const Allocator *allocator,
	Error *e_rr
);

//Get or add, given found: what a lookup of entry's key returned on this set, which a hit reports without allocating.
//The generated _insert does that lookup itself, so the typed set is never read through a HashSetVoid in the caller.

__forceinline__ static Bool HashSetVoid_insertFound(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	const void *entry,
	U64 found,
	U64 *existing,
	const Allocator *allocator,
	Error *e_rr
) {

	if(found == U64_MAX)
		return HashSetVoid_add(set, stride, info, entry, existing, allocator, e_rr);

	if(existing)
		*existing = found;

	return true;
}

__forceinline__ static Bool HashSetVoid_insert(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	const void *entry,
	U64 *existing,
	const Allocator *allocator,
	Error *e_rr
) {
	const U64 found = info && entry ? HashSetVoid_find(set, info, HashIndex_keyOf(info, entry, 0)) : U64_MAX;
	return HashSetVoid_insertFound(set, stride, info, entry, found, existing, allocator, e_rr);
}

//erased (optional) receives stride bytes.

Bool HashSetVoid_eraseSwap(
	HashSetVoid *set,
	U64 stride,
	const HashIndexInfo *info,
	U64 entryIndex,
	void *erased,
	Error *e_rr
);

Bool HashSetVoid_clear(HashSetVoid *set, Error *e_rr);
void HashSetVoid_free(HashSetVoid *set, U64 stride, const Allocator *allocator);

#ifdef __cplusplus
	}
#endif
