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

//formats/store/test/test_text_index_main.cpp

#include <stdlib.h>

//The test framework's extern "C" guard: every C header is included inside oxc::c, so the
// declarations live with C linkage and share one oxc::c::Allocator / Error / Test with the index.

namespace oxc { namespace c {
	#include "types/base/allocator.h"
	#include "types/base/error.h"
	#include "types/base/string_base.h"
	#include "types/container/list.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/test/basic_alloc.h"
	#include "types/test/test.h"
	#include "formats/store/text_index.h"
}}

using namespace oxc::c;

//The suite bodies, defined in the files above.
void Test_textIndexSearch(Test *t);
void Test_textIndexBuild(Test *t);
void Test_textIndexHostile(Test *t);

OXC3_TEST_MAIN(formats_store) {

	const Allocator alloc = BasicAllocator_instance;

	Test t = {};
	t.alloc = &alloc;

	Test_textIndexSearch(&t);
	Test_textIndexBuild(&t);
	Test_textIndexHostile(&t);

	BasicAllocator_checkLeakedMem(&t);

	return Test_end(&t);
}
