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

//formats/oiCA/test/test_oiCA_add_names.cpp

#include "types/container/memory_stream.hpp"
#include "formats/oiCA.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_file.h"
	#include "formats/oiCA/ca_lookup.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

extern "C" void Test_CAAddNames(Test *t) {

	Test_setModule(t, "CAFile: names that aren't valid UTF-8");

	oxc::CAFile archive(*t->alloc);

	if(!Test_assert(t, "create", archive.create(&kCASettings, 0, 0, &t->err)))
		return;

	CAFile &ca = archive.handle();

	CharString good = CharString_createRefCStrConst("a.txt");
	CharString bad = CharString_createRefCStrConst("caf\xE9");

	const CAHandle file = CAFile_addFile(&ca, CAHandle_Root, &good, 0, t->alloc, &t->err);
	Test_assert(t, "add valid name", file != CAHandle_Invalid);

	Error err = Error_none();
	const CAHandle folder = CAFile_addFolder(&ca, CAHandle_Root, &bad, t->alloc, &err);
	Test_assert(t, "add refused", folder == CAHandle_Invalid && err.paramId == 2 && err.errorSubId == 1);

	err = Error_none();
	const Bool renamed = CAFile_rename(&ca, file, t->alloc, &bad, &err);
	Test_assert(t, "rename refused", !renamed && err.paramId == 3 && err.errorSubId == 1);

	const CharString name = CAFile_getName(&ca, file);
	const Bool kept = CharString_equalsCStringSensitive(&name, "a.txt");
	Test_assert(t, "archive unchanged", kept && ca.files.length == 1 && ca.folders.length == 1);
}
