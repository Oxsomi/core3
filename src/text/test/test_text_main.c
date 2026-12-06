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

//text/test/test_text_main.c

#include "types/test/test.h"
#include "test_text_shared.h"
#include "types/container/test/basic_alloc.h"

OXC3_TEST_MAIN(text) {

	const Allocator alloc = BasicAllocator_instance;

	Test t = (Test) { 0 };
	t.alloc = &alloc;

	Test_rasterNullguards(&t);
	Test_rasterSquare(&t);
	Test_rasterTriangleSum(&t);
	Test_rasterHole(&t);
	Test_rasterQuadFlatten(&t);
	Test_rasterQuadSteps(&t);
	Test_rasterBounds(&t);
	Test_rasterGuard(&t);
	Test_rasterGolden(&t);
	Test_rasterLeftwardEdge(&t);

	Test_truetypeParse(&t);
	Test_truetypeParseAlternates(&t);
	Test_truetypeOutlines(&t);
	Test_truetypeHostile(&t);
	Test_truetypeHostile2(&t);
	Test_truetypeOffCurve(&t);
	Test_truetypeGlyphGolden(&t);
	Test_textHpp(&t);
	Test_atlasPacking(&t);
	Test_atlasPageReuse(&t);
	Test_atlasEntries(&t);
	Test_atlasWrite(&t);
	Test_atlasNullguards(&t);
	Test_atlasAllocationFailure(&t);

	BasicAllocator_checkLeakedMem(&t);

	return Test_end(&t);
}
