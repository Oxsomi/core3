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

//types/container/hash_set_impl.h

#pragma once
#include "types/container/hash_set.h"
#include "types/base/error.h"
#include "types/base/mathi.h"
#include "types/container/buffer.h"
#include <stddef.h>

//info is an expression for the set's const HashIndexInfo *, whose stride is sizeof(entry) unless it has a getKey.
//_insert hands a getKey callback the new entry as entries[0], so it has to read entries as the list's element type.
//Every function forwards to its HashSetVoid twin, which holds the logic and checks info against the
// entry size. The lookups stay on the typed set, so a constant info folds into them.

#define THashSetNamedImpl(ListName, Name, info)                                                                             \
																															\
static_assert(                                                                                                              \
	sizeof(Name) == sizeof(HashSetVoid) && offsetof(Name, index) == offsetof(HashSetVoid, index),                           \
	#Name " has to share the layout of HashSetVoid, which its functions forward to"                                         \
);                                                                                                                          \
																															\
U64 Name##_find(const Name *set, const void *key) {                                                                         \
	return set ? HashIndex_find(&set->index, (info), set->list.ptr, key) : U64_MAX;                                         \
}                                                                                                                           \
																															\
Bool Name##_reserve(Name *set, U64 count, const Allocator *allocator, Error *e_rr) {                                        \
	return HashSetVoid_reserve((HashSetVoid*) set, sizeof(ListName##_Type), (info), count, allocator, e_rr);                \
}                                                                                                                           \
																															\
Bool Name##_insert(Name *set, ListName##_Type entry, U64 *existing, const Allocator *allocator, Error *e_rr) {              \
	const U64 found = Name##_find(set, HashIndex_keyOf((info), &entry, 0));                                                 \
	return HashSetVoid_insertFound(                                                                                         \
		(HashSetVoid*) set, sizeof(ListName##_Type), (info), &entry, found, existing, allocator, e_rr                       \
	);                                                                                                                      \
}                                                                                                                           \
																															\
Bool Name##_eraseSwap(Name *set, U64 entryIndex, ListName##_Type *erased, Error *e_rr) {                                    \
	return HashSetVoid_eraseSwap((HashSetVoid*) set, sizeof(ListName##_Type), (info), entryIndex, erased, e_rr);            \
}                                                                                                                           \
																															\
Bool Name##_clear(Name *set, Error *e_rr) {                                                                                 \
	return HashSetVoid_clear((HashSetVoid*) set, e_rr);                                                                     \
}                                                                                                                           \
																															\
void Name##_free(Name *set, const Allocator *allocator) {                                                                   \
	HashSetVoid_free((HashSetVoid*) set, sizeof(ListName##_Type), allocator);                                               \
}

#define THashSetImpl(T, info) THashSetNamedImpl(List##T, HashSet##T, info)

//The Key variants build the info for a key type with KeyT##_hash and KeyT##_compare (U32, U64) at
// HASHINDEX_SMALL_LIMIT_WORD, and check the key is sizeof(KeyT) bytes.
//Key: the entry is the key, like a list of pointers or ids. KeyField: the key is entry.field.

#define THashSetNamedImplKeyAt(ListName, Name, KeyT, keyOffsetValue)                                                        \
																															\
static const HashIndexInfo Name##_indexInfo = {                                                                             \
	.hash = KeyT##_hash,                                                                                                    \
	.compare = KeyT##_compare,                                                                                              \
	.stride = sizeof(ListName##_Type),                                                                                      \
	.keyOffset = (keyOffsetValue),                                                                                          \
	.smallLimit = HASHINDEX_SMALL_LIMIT_WORD                                                                                \
};                                                                                                                          \
																															\
THashSetNamedImpl(ListName, Name, &Name##_indexInfo)

#define THashSetNamedImplKey(ListName, Name, KeyT)                                                                          \
																															\
static_assert(sizeof(KeyT) == sizeof(ListName##_Type), #Name " entry has to be sizeof(" #KeyT ") bytes");                   \
																															\
THashSetNamedImplKeyAt(ListName, Name, KeyT, 0)

#define THashSetNamedImplKeyField(ListName, Name, KeyT, field)                                                              \
																															\
static_assert(sizeof(((ListName##_Type*) 0)->field) == sizeof(KeyT), #field " has to be sizeof(" #KeyT ") bytes");          \
																															\
THashSetNamedImplKeyAt(ListName, Name, KeyT, offsetof(ListName##_Type, field))

#define THashSetImplKey(T, KeyT) THashSetNamedImplKey(List##T, HashSet##T, KeyT)
#define THashSetImplKeyField(T, KeyT, field) THashSetNamedImplKeyField(List##T, HashSet##T, KeyT, field)
