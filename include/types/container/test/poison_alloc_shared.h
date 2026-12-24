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

//types/container/test/poison_alloc_shared.h

#pragma once
#include "types/base/allocator.h"

#ifdef __cplusplus
	extern "C" {
#endif

//A quarantine allocator for test rows: Poison_free() fills freed blocks with 0xDD and keeps
// them in the state instead of handing them back, so a read after free sees 0xDD.
//While refuse is set, Poison_alloc() fails.
typedef struct PoisonAlloc {
	void *blocks[16];
	U64 count;
	Bool refuse;
} PoisonAlloc;

//The two Allocator contract functions; the allocator pointer is the PoisonAlloc state.
Bool Poison_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr);
void Poison_free(void *allocator, Buffer buf);

//Frees the blocks that were kept, call it after everything that used the allocator is gone.
void Poison_release(PoisonAlloc *allocator);

#ifdef __cplusplus
	}
#endif
