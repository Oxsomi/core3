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

//types/container/test/refusal.h

#pragma once
#include "types/test/test.h"
#include "types/container/test/failing_allocator.h"

//Refused call, one row per call: not ok, this genericError, paramId and errorSubId.
static inline void Test_assertRefused(
	Test *t,
	const C8 *name,
	Bool ok,
	Error err,
	EGenericError kind,
	U64 paramId,
	U64 subId
) {
	Test_assert(t, name, !ok && err.genericError == kind && err.paramId == paramId && err.errorSubId == subId);
}

//Failing-allocator refusal, one row per call: out of memory at the expected allocation count, resultOk (the
// caller's check of the outputs) holds and nothing is left live.
static inline void Test_assertOomRefused(
	Test *t,
	const C8 *name,
	Bool ok,
	Error err,
	const FailingAllocator *state,
	U64 calls,
	Bool resultOk
) {
	Test_assert(
		t, name, !ok && err.genericError == EGenericError_OutOfMemory && !err.paramId && !err.errorSubId &&
		state->calls == calls && resultOk && !state->live
	);
}
