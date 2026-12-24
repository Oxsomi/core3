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

//formats/tags/test/test_tags_alloc.h

#pragma once

//An allocator that fails one chosen allocation and counts what is still live. Its callbacks are C
// (test_tags_main.c); a C++ translation unit includes this inside extern "C".
typedef struct FailingAllocator {
	Allocator alloc;
	const Allocator *inner;
	U64 calls;
	U64 failAt;    //1 based; 0 fails nothing
	U64 live;
} FailingAllocator;

void TestTags_failingInit(FailingAllocator *failing, const Allocator *inner);
