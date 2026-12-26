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

//formats/oiDL/test/test_oiDL_validate_names.cpp

#include "types/math/vec4f.hpp"
#include "types/container/string.hpp"
#include "formats/oiDL.hpp"

namespace oxc { namespace c {
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiDL/dl_file.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const DLSettings kSettingsStr;

extern "C" void Test_DLValidateNames(Test *t) {

	Test_setModule(t, "DLFile_validateNames");

	static const struct {
		const C8 *name;
		U64 count, length;
		EGenericError error;
	} rows[] = {
		{ "no names", 0, 0, EGenericError_None },
		{ "longest name", 1, DLFile_smallLen - 1, EGenericError_None },
		{ "name too long", 1, DLFile_smallLen, EGenericError_OutOfBounds },
		{ "too many long names", 33, DLFile_smallLen - 1, EGenericError_InvalidParameter }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		oxc::DLFile dl(*t->alloc);
		DLFile &f = dl.handle();
		Bool setup = dl.create(&kSettingsStr, 0, &t->err);

		for(U64 j = 0; j < rows[i].count && setup; ++j) {

			oxc::String str(*t->alloc);

			setup =
				str.createRepeated('a', rows[i].length, &t->err) &&
				DLFile_addEntryString(&f, &str.handle(), t->alloc, &t->err);
		}

		Error err = Error_none();
		const Bool valid = DLFile_validateNames(&f, &err);

		Test_assert(t, "setup", setup);
		Test_assert(t, rows[i].name, valid == !rows[i].error && err.genericError == rows[i].error);
	}
}
