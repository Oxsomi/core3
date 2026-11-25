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

//types/base/guard_alloc.c

#include "types/base/guard_alloc.h"
#include "types/base/buffer_base.h"

#if defined(NDEBUG) || _PLATFORM_TYPE == PLATFORM_WEB
	void *GuardAlloc_alloc(U64 length) { (void) length; return NULL; }
	void GuardAlloc_free(void *ptr, U64 length) { (void) ptr; (void) length; }

	Bool GuardAlloc_protect(void *allocator, Buffer buf, EGuardAccess access) {
		(void) allocator; (void) buf; (void) access;
		return false;
	}
#else

	#include "types/base/atomic.h"
	#include "types/base/lock.h"
	#include "types/base/log_write.h"
	#include "types/base/string_read.h"
	#include "types/base/string_read_helper.h"

	#include <inttypes.h>
	#include <stdlib.h>

	//Implemented per platform: a block's pages are reserved as a whole and only the middle is committed, so the rest faults.
	//Decommit keeps the reservation, so a freed block's address isn't handed out again.

	impl U64 GuardPages_size();
	impl void *GuardPages_reserve(U64 size);
	impl Bool GuardPages_commit(void *ptr, U64 size);
	impl void GuardPages_decommit(void *ptr, U64 size);
	impl void GuardPages_release(void *base, U64 size);
	impl Bool GuardPages_protect(void *ptr, U64 size, EGuardAccess access);        //Page aligned, committed pages

	//Sits at the start of the first committed page, with the block at the end of the last one.
	//The check covers the other fields and the block's address, so a damaged header and one copied from another block
	// both fail it. The reserved range follows from the block's address and length, so free derives it.

	typedef struct GuardHeader {
		U64 magic, length, check;
	} GuardHeader;

	#define GUARD_MAGIC 0x4F7843335F475244        //OxC3_GRD
	#define GUARD_ALIGN 16
	#define GUARD_FILL_HEAD 0xFD
	#define GUARD_FILL_TAIL 0xFB

	//-1 until the environment is read, then 0 for off and 1 for on

	static AtomicI64 GuardAlloc_state = { -1 };

	//Below the allocator, so no Platform_getEnv and no Error: a value that isn't a boolean leaves it off and says so.
	//An empty value counts as unset.

	static Bool GuardAlloc_readEnv() {

		const C8 *env = getenv("OXC3_GUARD_ALLOC");

		if(!env || !env[0])
			return false;

		Bool enabled = false;

		if(!CharString_parseBool(CharString_createRefCStrConst(env), &enabled))
			Log_writeFormat(
				ELogLevel_Warn, ELogOptions_Default | ELogOptions_NoBreak,
				"GuardAlloc: OXC3_GUARD_ALLOC is \"%s\", not 1, true, 0 or false, so it stays off", env
			);

		return enabled;
	}

	Bool GuardAlloc_enabled() {

		I64 state = AtomicI64_load(&GuardAlloc_state);

		if(state >= 0)
			return !!state;

		state = GuardAlloc_readEnv();
		AtomicI64_store(&GuardAlloc_state, state);
		return !!state;
	}

	//A page size that isn't a power of two is unavailable, so every page rounding below is a mask.

	static U64 GuardAlloc_pageSize() {
		const U64 page = GuardPages_size();
		return page && !(page & (page - 1)) ? page : 0;
	}

	//Fatal because a damaged block means everything after it is untrustworthy, and the stack names the free or protect.
	//Flushed first, since abort skips stdio's flush at exit and stdout is a pipe under a test runner.

	static void GuardAlloc_fail(const C8 *what, const void *ptr, U64 length) {
		Log_writeFormat(ELogLevel_Error, ELogOptions_Default, "GuardAlloc: %s (block %p, length %"PRIu64")", what, ptr, length);
		Log_flush();
		abort();
	}

	//Returns false when the length is too large to add up.

	static Bool GuardAlloc_size(U64 length, U64 page, U64 *rounded, U64 *dataSize) {

		if(length > U64_MAX - GUARD_ALIGN - sizeof(GuardHeader) - 3 * page)
			return false;

		*rounded = (length + GUARD_ALIGN - 1) &~ (U64) (GUARD_ALIGN - 1);
		*dataSize = (sizeof(GuardHeader) + *rounded + page - 1) &~ (page - 1);
		return true;
	}

	static U64 GuardAlloc_check(const void *ptr, U64 magic, U64 length) {
		return Buffer_fnv1a64Single(length, Buffer_fnv1a64Single(magic, Buffer_fnv1a64Offset ^ (U64) ptr));
	}

	void *GuardAlloc_alloc(U64 length) {

		const U64 page = GuardAlloc_pageSize();
		U64 rounded = 0, dataSize = 0;

		if(!page || !GuardAlloc_size(length, page, &rounded, &dataSize))
			return NULL;

		const U64 total = dataSize + 2 * page;
		U8 *base = (U8*) GuardPages_reserve(total);

		if(!base) {
			Log_writeFormat(
				ELogLevel_Error, ELogOptions_Default | ELogOptions_NoBreak,
				"GuardAlloc: reserving %"PRIu64" bytes failed", total
			);

			return NULL;
		}

		U8 *data = base + page;

		if(!GuardPages_commit(data, dataSize)) {
			Log_writeFormat(
				ELogLevel_Error, ELogOptions_Default | ELogOptions_NoBreak,
				"GuardAlloc: committing %"PRIu64" bytes failed", dataSize
			);

			GuardPages_release(base, total);
			return NULL;
		}

		U8 *ptr = data + dataSize - rounded;
		U8 *headEnd = data + sizeof(GuardHeader);

		Buffer_setAllToU8(Buffer_createRef(headEnd, (U64) (ptr - headEnd)), GUARD_FILL_HEAD, NULL);
		Buffer_setAllToU8(Buffer_createRef(ptr + length, rounded - length), GUARD_FILL_TAIL, NULL);

		//Last, so a header that is there is a header that is complete

		*(GuardHeader*) data = (GuardHeader) {
			.magic = GUARD_MAGIC, .length = length, .check = GuardAlloc_check(ptr, GUARD_MAGIC, length)
		};

		return ptr;
	}

	//Freed blocks wait here, oldest first, before their address space goes back.

	typedef struct GuardQuarantine {
		void *base;
		U64 total;
	} GuardQuarantine;

	static GuardQuarantine GuardAlloc_quarantine[GUARD_ALLOC_QUARANTINE_COUNT];
	static U64 GuardAlloc_quarantineNext = 0;
	static SpinLock GuardAlloc_lock = { 0 };

	//Blocks protected NoAccess, found by pointer, since their header can't be read until they are lifted.
	//A fixed table, since this sits below the allocator.
	//Every access to it holds GuardAlloc_lock, and never together with another lock.

	typedef struct GuardParked {
		const void *ptr;
		U64 length;
	} GuardParked;

	static GuardParked GuardAlloc_parked[GUARD_ALLOC_PARKED_COUNT];
	static U64 GuardAlloc_parkedCount = 0;

	//Returns the count if ptr isn't parked. The lock is held.

	static U64 GuardAlloc_parkedIndex(const void *ptr) {

		U64 i = 0;

		while(i < GuardAlloc_parkedCount && GuardAlloc_parked[i].ptr != ptr)
			++i;

		return i;
	}

	static Bool GuardAlloc_parkedLength(const void *ptr, U64 *length) {

		const ELockAcquire acq = SpinLock_lock(&GuardAlloc_lock, U64_MAX);
		const U64 i = GuardAlloc_parkedIndex(ptr);
		const Bool found = i < GuardAlloc_parkedCount;

		if(found)
			*length = GuardAlloc_parked[i].length;

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&GuardAlloc_lock);

		return found;
	}

	static Bool GuardAlloc_parkedAdd(const void *ptr, U64 length) {

		const ELockAcquire acq = SpinLock_lock(&GuardAlloc_lock, U64_MAX);
		const Bool room = GuardAlloc_parkedCount < GUARD_ALLOC_PARKED_COUNT;

		if(room)
			GuardAlloc_parked[GuardAlloc_parkedCount++] = (GuardParked) { .ptr = ptr, .length = length };

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&GuardAlloc_lock);

		return room;
	}

	static void GuardAlloc_parkedRemove(const void *ptr) {

		const ELockAcquire acq = SpinLock_lock(&GuardAlloc_lock, U64_MAX);
		const U64 i = GuardAlloc_parkedIndex(ptr);

		if(i < GuardAlloc_parkedCount)
			GuardAlloc_parked[i] = GuardAlloc_parked[--GuardAlloc_parkedCount];

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&GuardAlloc_lock);
	}

	//Free and protect both judge a pointer that isn't a block, a wrong length and a damaged header here.
	//A parked block is lifted to Read first, since the header is read below, and stays in the table for the caller to settle.

	static U8 *GuardAlloc_find(void *ptr, U64 length, U64 *page, U64 *rounded, U64 *dataSize, Bool *parked) {

		*page = GuardAlloc_pageSize();
		*rounded = *dataSize = 0;

		//A block ends on a page boundary, so anything else is a pointer from elsewhere or the wrong length

		if(!*page || !GuardAlloc_size(length, *page, rounded, dataSize) || ((U64) (const U8*) ptr + *rounded) & (*page - 1))
			GuardAlloc_fail("a pointer that is not a block, or with the wrong length", ptr, length);

		U8 *data = (U8*) ptr + *rounded - *dataSize;
		U64 parkedLength = 0;

		*parked = GuardAlloc_parkedLength(ptr, &parkedLength);

		if(*parked) {

			if(parkedLength != length)
				GuardAlloc_fail("a length other than the allocation's", ptr, parkedLength);

			if(!GuardPages_protect(data, *dataSize, EGuardAccess_Read))
				GuardAlloc_fail("lifting the protection of a parked block failed", ptr, length);
		}

		const GuardHeader header = *(const GuardHeader*) data;

		if(header.magic != GUARD_MAGIC)
			GuardAlloc_fail("a pointer that is not a block, or with the wrong length", ptr, length);

		//Nothing else in the header is used before this

		if(header.check != GuardAlloc_check(ptr, header.magic, header.length))
			GuardAlloc_fail("the header of the block was damaged, or is from another block", ptr, length);

		if(header.length != length)
			GuardAlloc_fail("a length other than the allocation's", ptr, header.length);

		return data;
	}

	//The header page is part of the range, so a stray write into the header or the fill faults too.
	//Free works from any protection, so a protected block frees as it is.
	//A block that can't be parked because the table is full keeps the access it had.

	Bool GuardAlloc_protect(void *allocator, Buffer buf, EGuardAccess access) {

		(void) allocator;

		void *ptr = (void*) buf.ptr;

		if(!ptr || (U32) access >= (U32) EGuardAccess_Count)
			return false;

		const U64 length = Buffer_length(buf);
		U64 page = 0, rounded = 0, dataSize = 0;
		Bool parked = false;
		U8 *data = GuardAlloc_find(ptr, length, &page, &rounded, &dataSize, &parked);

		//The entry follows the access: it is there while the block is NoAccess, so it is made before the pages change

		if(access == EGuardAccess_NoAccess && !parked && !GuardAlloc_parkedAdd(ptr, length)) {

			Log_writeFormat(
				ELogLevel_Error, ELogOptions_Default | ELogOptions_NoBreak,
				"GuardAlloc: protecting %"PRIu64" bytes failed, as %u blocks are parked already", dataSize,
				(U32) GUARD_ALLOC_PARKED_COUNT
			);

			return false;
		}

		if(access != EGuardAccess_NoAccess && parked)
			GuardAlloc_parkedRemove(ptr);

		if(GuardPages_protect(data, dataSize, access))
			return true;

		if(access == EGuardAccess_NoAccess)
			GuardAlloc_parkedRemove(ptr);

		Log_writeFormat(
			ELogLevel_Error, ELogOptions_Default | ELogOptions_NoBreak,
			"GuardAlloc: protecting %"PRIu64" bytes failed", dataSize
		);

		return false;
	}

	void GuardAlloc_free(void *ptr, U64 length) {

		if(!ptr)
			return;

		U64 page = 0, rounded = 0, dataSize = 0;
		Bool parked = false;
		U8 *data = GuardAlloc_find(ptr, length, &page, &rounded, &dataSize, &parked);
		const U8 *headEnd = data + sizeof(GuardHeader);

		if (
			!Buffer_isAllU8(Buffer_createRefConst(headEnd, (U64) ((const U8*) ptr - headEnd)), GUARD_FILL_HEAD) ||
			!Buffer_isAllU8(Buffer_createRefConst((const U8*) ptr + length, rounded - length), GUARD_FILL_TAIL)
		)
			GuardAlloc_fail("a write outside the block was found at free", ptr, length);

		if(parked)
			GuardAlloc_parkedRemove(ptr);

		GuardPages_decommit(data, dataSize);

		GuardQuarantine evicted = (GuardQuarantine) { 0 };
		const ELockAcquire acq = SpinLock_lock(&GuardAlloc_lock, U64_MAX);

		GuardQuarantine *slot = &GuardAlloc_quarantine[GuardAlloc_quarantineNext];
		evicted = *slot;
		*slot = (GuardQuarantine) { .base = data - page, .total = dataSize + 2 * page };
		GuardAlloc_quarantineNext = (GuardAlloc_quarantineNext + 1) % GUARD_ALLOC_QUARANTINE_COUNT;

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&GuardAlloc_lock);

		if(evicted.base)
			GuardPages_release(evicted.base, evicted.total);
	}

#endif
