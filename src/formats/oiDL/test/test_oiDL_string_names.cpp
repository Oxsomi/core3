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

//formats/oiDL/test/test_oiDL_string_names.cpp

#include "types/math/vec4f.hpp"
#include "formats/oiDL.hpp"

namespace oxc { namespace c {
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiDL/dl_file.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const DLSettings kSettingsStr;

extern "C" void Test_DLStringNames(Test *t) {

	Test_setModule(t, "DLFile: strings that aren't valid UTF-8");

	oxc::DLFile dl(*t->alloc);

	if(!Test_assert(t, "create", dl.create(&kSettingsStr, 0, &t->err)))
		return;

	DLFile &f = dl.handle();

	CharString good = CharString_createRefCStrConst("a");
	CharString bad = CharString_createRefCStrConst("caf\xE9");

	Test_assert(t, "add valid string", DLFile_addEntryString(&f, &good, t->alloc, &t->err));

	Error err = Error_none();
	const Bool inserted = DLFile_insertEntryString(&f, 0, &bad, t->alloc, &err);
	Test_assert(t, "insert refused", !inserted && err.genericError == EGenericError_InvalidParameter && err.paramId == 2);

	err = Error_none();
	const Bool set = DLFile_setEntryString(&f, 0, &bad, t->alloc, &err);
	Test_assert(t, "set refused", !set && err.genericError == EGenericError_InvalidParameter && err.paramId == 2);

	const Bool kept = f.entryStrings.length == 1 && CharString_equalsCStringSensitive(&f.entryStrings.ptr[0], "a");
	Test_assert(t, "file unchanged", kept);
}
