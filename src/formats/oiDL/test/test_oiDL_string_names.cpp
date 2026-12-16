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

namespace oxc { namespace c {
	#include "formats/oiDL/dl_entry.h"
	#include "formats/oiDL/dl_file.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const DLSettings kSettingsStr;

//Names that are not valid UTF-8 are refused and the refusal leaves the caller's string alone

static const struct { const C8 *name; Bool insert; EGenericError g; U32 p, s; } rows[] = {
	{ "insertEntryString refuses invalid utf8", true, EGenericError_InvalidParameter, 2, 0 },
	{ "setEntryString refuses invalid utf8", false, EGenericError_InvalidParameter, 2, 0 },
};

static Bool Test_dlRefuseString(DLFile *f, CharString *bad, Bool insert, const Allocator *alloc, Error *err) {
	if(insert)
		return !DLFile_insertEntryString(f, 0, bad, alloc, err);
	return !DLFile_setEntryString(f, 0, bad, alloc, err);
}

extern "C" void Test_DLStringNames(Test *t) {

	Test_setModule(t, "DLFile string entry refusals");

	DLFile f{};
	CharString bad = CharString_createNull(), good = CharString_createRefCStrConst("a");

	if(!Test_assert(t, "create", DLFile_create(&kSettingsStr, 0, t->alloc, &f, &t->err)))
		return;

	if(!Test_assert(t, "add entry a", DLFile_addEntryString(&f, &good, t->alloc, &t->err)))
		goto clean;

	bad = CharString_createRefCStrConst("caf\xE9");

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
		Error err = Error_none();
		Test_assert(t, rows[i].name, Test_dlRefuseString(&f, &bad, rows[i].insert, t->alloc, &err) &&
			err.genericError == rows[i].g && err.paramId == rows[i].p && err.errorSubId == rows[i].s &&
			bad.ptr && CharString_length(bad) == 4
		);
	}

	if(!Test_assert(t, "refusals keep entry", CharString_equalsCStringSensitive(&f.entryStrings.ptr[0], "a")))
		goto clean;

clean:
	DLFile_free(&f, t->alloc);
}
