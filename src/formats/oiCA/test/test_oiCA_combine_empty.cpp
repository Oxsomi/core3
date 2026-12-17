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

//formats/oiCA/test/test_oiCA_combine_empty.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_combine.h"
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_file.h"
	#include "formats/oiCA/ca_lookup.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

//Builds a and b each holding x.bin, a with 64 bytes at 1000 ms and b empty at 2000 ms,
// combines them and returns the combined archive

static Bool Test_combineEmptyB(Test *t, EArchiveCombineMode mode, EArchiveCombineFlags flags, CAFile *out) {

	CAFile ca{};
	CAFile cb{};
	CAFile c{};
	oxc::String nameA(*t->alloc);
	oxc::String nameB(*t->alloc);
	oxc::Buffer data(*t->alloc);
	oxc::Buffer empty(*t->alloc);
	CAHandle hA = CAHandle_Invalid;
	CAHandle hB = CAHandle_Invalid;

	if(!Test_assert(t, "create a", CAFile_create(&kCASettings, 2, 2, t->alloc, &ca, &t->err)))
		goto clean;

	if(!Test_assert(t, "create b", CAFile_create(&kCASettings, 2, 2, t->alloc, &cb, &t->err)))
		goto clean;

	if(!Test_assert(t, "copy names", nameA.createCopy("x.bin", &t->err) && nameB.createCopy("x.bin", &t->err)))
		goto clean;

	hA = CAFile_addFile(&ca, CAHandle_Root, &nameA.handle(), 1000 * MS, t->alloc, &t->err);
	hB = CAFile_addFile(&cb, CAHandle_Root, &nameB.handle(), 2000 * MS, t->alloc, &t->err);

	if(!Test_assert(t, "add files", hA != CAHandle_Invalid && hB != CAHandle_Invalid))
		goto clean;

	if(!Test_assert(t, "create a data", data.createEmptyBytes(64, &t->err)))
		goto clean;

	if(!Test_assert(t, "set a data", CAFile_setData(&ca, hA, t->alloc, &data.handle(), &t->err)))
		goto clean;

	if(!Test_assert(t, "set b empty", CAFile_setData(&cb, hB, t->alloc, &empty.handle(), &t->err)))
		goto clean;

	if(!Test_assert(t, "combine", CAFile_combine(&ca, &cb, mode, flags, t->alloc, &c, &t->err)))
		goto clean;

	CAFile_free(&ca, t->alloc);
	CAFile_free(&cb, t->alloc);
	*out = c;
	return true;

clean:
	CAFile_free(&ca, t->alloc);
	CAFile_free(&cb, t->alloc);
	return false;
}

extern "C" void Test_CACombineEmpty(Test *t) {

	Test_setModule(t, "CAFile_combine empty b file");

	CAFile c{};

	if(Test_combineEmptyB(t, EArchiveCombineMode_AcceptB, EArchiveCombineFlags_None, &c)) {

		CAHandle h = CAFile_resolve(&c, oxc::StringView("x.bin").handle());
		Test_assert(t, "AcceptB: file present", h != CAHandle_Invalid);

		if(h != CAHandle_Invalid) {
			Test_assert(t, "AcceptB: size is 0", CAFile_fileSize(&c, h) == 0);
			Test_assert(t, "AcceptB: timestamp is b", CAFile_fileTime(&c, h) == 2000 * MS);
		}

		CAFile_free(&c, t->alloc);
	}

	if(Test_combineEmptyB(t, EArchiveCombineMode_AcceptA, EArchiveCombineFlags_ResolveAcceptLatest, &c)) {

		CAHandle h = CAFile_resolve(&c, oxc::StringView("x.bin").handle());
		Test_assert(t, "ResolveAcceptLatest: file present", h != CAHandle_Invalid);

		if(h != CAHandle_Invalid) {
			Test_assert(t, "ResolveAcceptLatest: size is 0", CAFile_fileSize(&c, h) == 0);
			Test_assert(t, "ResolveAcceptLatest: timestamp is b", CAFile_fileTime(&c, h) == 2000 * MS);
		}

		CAFile_free(&c, t->alloc);
	}
}
