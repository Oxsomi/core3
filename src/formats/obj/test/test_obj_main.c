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

//formats/obj/test/test_obj_main.c

#include "test_obj_shared.h"
#include "types/container/test/basic_alloc.h"

Bool ObjFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	ObjFailAllocator *state = (ObjFailAllocator*) allocator;

	if(++state->calls == state->failAt)
		retError(clean, Error_outOfMemory(0, "ObjFail_alloc() injected allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

void ObjFail_free(void *allocator, Buffer buffer) {
	ObjFailAllocator *state = (ObjFailAllocator*) allocator;
	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

OXC3_TEST_MAIN(formats_obj) {

	const Allocator alloc = BasicAllocator_instance;
	Test t = (Test) { 0 };
	t.alloc = &alloc;

	Test_objCubeWithEverything(&t);
	Test_objDedup(&t);
	Test_objNegativeIndices(&t);
	Test_objCornerForms(&t);
	Test_objTextTolerance(&t);
	Test_objComputeNormals(&t);
	Test_objTriangleWords(&t);
	Test_objMaterials(&t);
	Test_objQuantizedPositions(&t);
	Test_objGeometryOnly(&t);
	Test_objValidation(&t);
	Test_objCoverageFlags(&t);
	Test_objUvPrecision(&t);
	Test_objDedupMany(&t);
	Test_objMaterialsMany(&t);
	Test_objMaterialLimit(&t);
	Test_objWriteRoundTrip(&t);
	Test_objWriteQuantized(&t);
	Test_objWriteGeometryOnly(&t);
	Test_objWriteLocale(&t);
	Test_objWriteNonFinite(&t);
	Test_mtlRead(&t);
	Test_mtlResolve(&t);
	Test_objReadEx(&t);

	BasicAllocator_checkLeakedMem(&t);
	return Test_end(&t);
}
