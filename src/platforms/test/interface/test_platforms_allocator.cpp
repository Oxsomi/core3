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

//platforms/test/interface/test_platforms_allocator.cpp
//A rejected record must leave both allocation counters unchanged.

#include "types/math/vec4f.hpp"
#include "platforms/platform.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "../../generic/platform_internal.h"
}}

using namespace oxc::c;

#ifndef NDEBUG

	static Bool Test_rejectAllocation(void *allocator, U64 length, Buffer *output, Error *e_rr) {

		(void) allocator;
		(void) length;
		(void) output;

		if(e_rr)
			*e_rr = Error_outOfMemory(0, "Test_rejectAllocation() refuses the allocation");

		return false;
	}

#endif

extern "C" void Test_platformsAllocatorAccounting(Test *t) {

	Test_setModule(t, "Platform/Allocator/Accounting");

	U8 block[64] = {};
	AtomicI64 count = { 3 }, size = { 128 };
	HashSetDebugAllocation set = {};
	DebugAllocation record = {};
	record.location = (U64) (uintptr_t) block;
	record.length = 48;

	const I64 countBefore = AtomicI64_load(&count);
	const I64 sizeBefore = AtomicI64_load(&size);

	#ifndef NDEBUG

		Allocator fail = *t->alloc;
		fail.alloc = Test_rejectAllocation;
		Error err = Error_none();

		const Bool accepted = Platform_accountAllocation(&record, &set, &fail, &count, &size, &err);

		Test_assert(t, "failedRegistrationRefused", !accepted &&
			err.genericError == EGenericError_OutOfMemory && err.paramId == 0 && err.errorSubId == 0
		);

		Test_assert(t, "failedRegistrationRollsBack",
			AtomicI64_load(&count) == countBefore && AtomicI64_load(&size) == sizeBefore && !set.list.length
		);

	#endif

	if(!Test_assert(t, "register", Platform_accountAllocation(&record, &set, t->alloc, &count, &size, &t->err))) {
		HashSetDebugAllocation_free(&set, t->alloc);
		return;
	}

	Test_assert(t, "acceptedRegistrationCounts",
		AtomicI64_load(&count) == countBefore + 1 && AtomicI64_load(&size) == sizeBefore + (I64) record.length
	);

	#ifndef NDEBUG

		Test_print(t, "The allocation error logged next is expected");
		record.length = 16;
		const Bool replaced = Platform_accountAllocation(&record, &set, t->alloc, &count, &size, &t->err);

		Test_assert(t, "staleReplacementGivesBack", replaced &&
			AtomicI64_load(&count) == countBefore + 1 && AtomicI64_load(&size) == sizeBefore + (I64) record.length &&
			set.list.length == 1 && set.list.ptr[0].length == record.length
		);

	#endif

	HashSetDebugAllocation_free(&set, t->alloc);
}
