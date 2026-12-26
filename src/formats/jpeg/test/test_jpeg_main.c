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

//formats/jpeg/test/test_jpeg_main.c

#include "test_jpeg_shared.h"
#include "types/container/test/basic_alloc.h"

Bool Test_jpegFailAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;
	retError(clean, Error_outOfMemory(0, "Test_jpegFailAlloc() simulated allocation failure"));

clean:
	return s_uccess;
}

OXC3_TEST_MAIN(formats_jpeg) {

	const Allocator alloc = BasicAllocator_instance;
	Test t = (Test){ 0 };
	t.alloc = &alloc;

	//Bit-exact against libjpeg-turbo at all four scales on every generated fixture
	Test_JpegBitExact(&t);

	//Hand-built streams with python-computed ground truth (predictor reset, clamping, kernels)
	Test_JpegHandBuilt(&t);

	//Malformed and unsupported stream rejection, bad arguments
	Test_JpegRejects(&t);
	Test_JpegMutationFuzz(&t);

	BasicAllocator_checkLeakedMem(&t);
	return Test_end(&t);
}
