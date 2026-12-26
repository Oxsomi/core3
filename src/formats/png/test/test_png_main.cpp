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

//formats/png/test/test_png_main.cpp

#include "test_png_shared.h"

#include "types/base/c8.hpp"

namespace oxc { namespace c {
	#include "types/container/test/basic_alloc.h"
}}

OXC3_TEST_MAIN(formats_png) {

	const Allocator alloc = BasicAllocator_instance;

	Test t = {};
	t.alloc = &alloc;

	//Pixel-exact decode against python-computed expectations, info-only pass, repeatability
	Test_PngBitExact(&t);
	Test_PngReadInfo(&t);
	Test_PngRepeatability(&t);

	//Corrupt input rejection, null-pointer safety, deterministic mutation fuzz
	Test_PngRejectsCorrupt(&t);
	Test_PngRejectsNull(&t);
	Test_PngMutationFuzz(&t);

	BasicAllocator_checkLeakedMem(&t);

	return Test_end(&t);
}
