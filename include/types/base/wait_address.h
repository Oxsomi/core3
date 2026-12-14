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

//types/base/wait_address.h

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Block until the 32-bit word 'word' (which must live at a stable address) holds something other than 'expected',
// or 'timeout' ran out. Spurious wakeups are allowed: callers re-read the value they care about and loop.
//Returns true when the word changed, false on timeout or when the word never held 'expected'.
//bump atomically increments the word and is a full barrier, as is the start of waitWhileEquals: a caller that counts
// its sleepers before waiting and reads that count after bumping can't miss one (job_queue.c does).
//wakeOne wakes one waiter, wakeAll all of them; both are safe to call with no waiter.

impl U32 WaitAddress_load(volatile U32 *word);
impl void WaitAddress_bump(volatile U32 *word);
impl Bool WaitAddress_waitWhileEquals(volatile U32 *word, U32 expected, Ns timeout);
impl void WaitAddress_wakeOne(volatile U32 *word);
impl void WaitAddress_wakeAll(volatile U32 *word);

#ifdef __cplusplus
	}
#endif
