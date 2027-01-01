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

//types/container/list.c

#include "types/container/list_impl.h"
#include "types/container/list_basic_types.h"
#include "types/base/constants.h"

TListNamedBaseImpl(ListU64);

Bool ListU64_sort(ListU64 l) {
	return GenericList_sortU64(ListU64_toList(l));
}

TListSortImpl(U8);    TListSortImpl(U16); TListSortImpl(U32);
TListSortImpl(I8);    TListSortImpl(I16); TListSortImpl(I32); TListSortImpl(I64);
TListSortImpl(F32); TListSortImpl(F64);

TListImpl(Buffer);

TListImpl(ListU8);
TListImpl(ListU16);
TListImpl(ListU32);
TListImpl(ListU64);

//TODO: Reduce boilerplate here

void ListBuffer_freeUnderlying(ListBuffer *list, const Allocator *alloc) {

	if(!list)
		return;

	for(U64 i = 0; i < list->length; ++i)
		Buffer_free(&list->ptrNonConst[i], alloc);

	ListBuffer_free(list, alloc);
}

void ListListU8_freeUnderlying(ListListU8 *list, const Allocator *alloc) {

	if(!list)
		return;

	for(U64 i = 0; i < list->length; ++i)
		ListU8_free(&list->ptrNonConst[i], alloc);

	ListListU8_free(list, alloc);
}

void ListListU16_freeUnderlying(ListListU16 *list, const Allocator *alloc) {

	if(!list)
		return;

	for(U64 i = 0; i < list->length; ++i)
		ListU16_free(&list->ptrNonConst[i], alloc);

	ListListU16_free(list, alloc);
}

void ListListU32_freeUnderlying(ListListU32 *list, const Allocator *alloc) {

	if(!list)
		return;

	for(U64 i = 0; i < list->length; ++i)
		ListU32_free(&list->ptrNonConst[i], alloc);

	ListListU32_free(list, alloc);
}

void ListListU64_freeUnderlying(ListListU64 *list, const Allocator *alloc) {

	if(!list)
		return;

	for(U64 i = 0; i < list->length; ++i)
		ListU64_free(&list->ptrNonConst[i], alloc);

	ListListU64_free(list, alloc);
}

//TODO: Reduce boilerplate here

Bool ListListU8_createCopyUnderlying(const ListListU8 *src, const Allocator *alloc, ListListU8 *dst, Error *e_rr) {

	Bool s_uccess = true;
	Bool allocated = false;

	if(!dst || !src)
		retError(clean, Error_nullPointer(!src ? 0 : 2, "ListListU8_createCopyUnderlying()::src and dst are required"));

	if(dst->ptr)
		retError(clean, Error_invalidParameter(2, 0, "ListListU8_createCopyUnderlying()::dst not empty, indicates memleak"));

	gotoIfError3(clean, ListListU8_resize(dst, src->length, alloc, e_rr));
	allocated = true;

	for(U64 i = 0; i < src->length; ++i)
		gotoIfError3(clean, ListU8_createCopy(src->ptr[i], alloc, &dst->ptrNonConst[i], e_rr));

clean:

	if(allocated && !s_uccess)
		ListListU8_freeUnderlying(dst, alloc);

	return s_uccess;
}

Bool ListListU16_createCopyUnderlying(const ListListU16 *src, const Allocator *alloc, ListListU16 *dst, Error *e_rr) {

	Bool s_uccess = true;
	Bool allocated = false;

	if (!dst || !src)
		retError(clean, Error_nullPointer(!src ? 0 : 2, "ListListU16_createCopyUnderlying()::src and dst are required"));

	if(dst->ptr)
		retError(clean, Error_invalidParameter(2, 0, "ListListU16_createCopyUnderlying()::dst not empty, indicates memleak"));

	gotoIfError3(clean, ListListU16_resize(dst, src->length, alloc, e_rr));
	allocated = true;

	for(U64 i = 0; i < src->length; ++i)
		gotoIfError3(clean, ListU16_createCopy(src->ptr[i], alloc, &dst->ptrNonConst[i], e_rr));

clean:

	if(allocated && !s_uccess)
		ListListU16_freeUnderlying(dst, alloc);

	return s_uccess;
}

Bool ListListU32_createCopyUnderlying(const ListListU32 *src, const Allocator *alloc, ListListU32 *dst, Error *e_rr) {

	Bool s_uccess = true;
	Bool allocated = false;

	if (!dst || !src)
		retError(clean, Error_nullPointer(!src ? 0 : 2, "ListListU32_createCopyUnderlying()::src and dst are required"));

	if(dst->ptr)
		retError(clean, Error_invalidParameter(2, 0, "ListListU32_createCopyUnderlying()::dst not empty, indicates memleak"));

	gotoIfError3(clean, ListListU32_resize(dst, src->length, alloc, e_rr));
	allocated = true;

	for(U64 i = 0; i < src->length; ++i)
		gotoIfError3(clean, ListU32_createCopy(src->ptr[i], alloc, &dst->ptrNonConst[i], e_rr));

clean:

	if(allocated && !s_uccess)
		ListListU32_freeUnderlying(dst, alloc);

	return s_uccess;
}

Bool ListListU64_createCopyUnderlying(const ListListU64 *src, const Allocator *alloc, ListListU64 *dst, Error *e_rr) {

	Bool s_uccess = true;
	Bool allocated = false;

	if (!dst || !src)
		retError(clean, Error_nullPointer(!src ? 0 : 2, "ListListU64_createCopyUnderlying()::src and dst are required"));

	if(dst->ptr)
		retError(clean, Error_invalidParameter(2, 0, "ListListU64_createCopyUnderlying()::dst not empty, indicates memleak"));

	gotoIfError3(clean, ListListU64_resize(dst, src->length, alloc, e_rr));
	allocated = true;

	for(U64 i = 0; i < src->length; ++i)
		gotoIfError3(clean, ListU64_createCopy(src->ptr[i], alloc, &dst->ptrNonConst[i], e_rr));

clean:

	if(allocated && !s_uccess)
		ListListU64_freeUnderlying(dst, alloc);

	return s_uccess;
}
