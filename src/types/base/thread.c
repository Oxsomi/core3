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

//types/base/thread.c

#include "types/base/thread.h"
#include "types/base/error.h"
#include "types/base/allocator.h"
#include "types/base/buffer_base.h"
#include "types/base/string_base.h"
#include "types/base/unicode.h"
#include "types/container/buffer.h"

impl void Thread_freeExt(Thread *thread);
impl Bool Thread_setNameExt(const C8 *name, U64 length, Error *e_rr);
impl Bool Thread_getNameExt(C8 *buffer, U64 capacity, Error *e_rr);

Bool Thread_setName(const C8 *name, Error *e_rr) {

	Bool s_uccess = true;

	if(!name)
		retError(clean, Error_nullPointer(0, "Thread_setName()::name is required"));

	const U64 length = CharString_calcStrLen(name, Thread_nameMaxLength + 1);

	if(length > Thread_nameMaxLength)
		retError(clean, Error_outOfBounds(0, length, Thread_nameMaxLength, "Thread_setName()::name is longer than 255 bytes"));

	UnicodeCodePoint c = 0;

	for(U64 i = 0; i < length; ) {

		const U8 bytes = UnicodeCodePoint_fromUTF8(name + i, length - i, &c);

		if(!bytes)
			retError(clean, Error_invalidParameter(0, 0, "Thread_setName()::name isn't valid UTF-8"));

		i += bytes;
	}

	gotoIfError3(clean, Thread_setNameExt(name, length, e_rr));

clean:
	return s_uccess;
}

Bool Thread_getName(C8 *buffer, U64 capacity, Error *e_rr) {

	Bool s_uccess = true;

	if(!buffer)
		retError(clean, Error_nullPointer(0, "Thread_getName()::buffer is required"));

	C8 local[256] = { 0 };
	gotoIfError3(clean, Thread_getNameExt(local, sizeof(local), e_rr));

	const U64 length = CharString_calcStrLen(local, sizeof(local));

	if(length + 1 > capacity)
		retError(clean, Error_outOfBounds(1, length + 1, capacity, "Thread_getName()::capacity is too small for the name"));

	Buffer_memcpy(Buffer_createRef(buffer, length + 1), Buffer_createRefConst(local, length + 1));

clean:
	return s_uccess;
}

void Thread_free(const Allocator *alloc, Thread **thread) {

	if(!thread || !*thread)
		return;

	if(!alloc || !alloc->free || !Thread_wait(*thread, NULL))
		return;

	Thread_freeExt(*thread);
	alloc->free(alloc->ptr, Buffer_createManagedPtr(*thread, sizeof(Thread)));
	*thread = NULL;
}

Bool Thread_waitAndCleanup(const Allocator *alloc, Thread **thread, Error *e_rr) {

	Bool s_uccess = true;

	if(!thread || !*thread)
		retError(clean, Error_nullPointer(0, "Thread_waitAndCleanup()::thread and *thread are required"));

	if(!alloc || !alloc->free)
		retError(clean, Error_nullPointer(0, "Thread_waitAndCleanup()::alloc and alloc->free are required"));

	gotoIfError3(clean, Thread_wait(*thread, e_rr));
	Thread_free(alloc, thread);

clean:
	return s_uccess;
}
