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

//formats/oiSR/test/test_oiSR_write_offset.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiSR/sr_file.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//A NULL startOffset is refused as parameter 3 whether or not a stream is given.
//A NULL stream with a valid offset still answers the size.

extern "C" void Test_SRWriteOffsetRefusals(Test *t) {

	Test_setModule(t, "SRFile_write: null offset parameter");

	SRFile sr{};
	U64 sizeOnly = 0;

	if(!Test_assert(t, "create", SRFile_create(ESRSettingsFlags_None, ESRFeature_All, t->alloc, &sr, &t->err)))
		return;

	if(!Test_assert(t, "finalize", SRFile_finalize(&sr, t->alloc, &t->err)))
		goto clean;

	{
		Error err = Error_none();
		Test_assert(t, "null offset refuses param 3",
			!SRFile_write(&sr, t->alloc, NULL, NULL, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 3
		);
	}

	Test_assert(t, "size query", SRFile_write(&sr, t->alloc, NULL, &sizeOnly, &t->err));

clean:
	SRFile_free(&sr, t->alloc);
}
