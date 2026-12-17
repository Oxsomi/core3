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

//formats/oiCA/test/test_oiCA_add_rollback.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_file.h"
	#include "types/base/string_read_helper.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

namespace {

	struct FailingAlloc {
		const Allocator *base;
		U64 calls, failAt;
	};

	Bool failingAlloc(void *ptr, U64 length, Buffer *output, Error *e_rr) {

		FailingAlloc *state = (FailingAlloc*) ptr;

		if(++state->calls == state->failAt) {
			*e_rr = Error_outOfMemory(0, "failingAlloc() failed on purpose");
			return false;
		}

		return state->base->alloc(state->base->ptr, length, output, e_rr);
	}

	void failingFree(void *ptr, Buffer buf) {
		FailingAlloc *state = (FailingAlloc*) ptr;
		state->base->free(state->base->ptr, buf);
	}
}

//Fails every allocation of an add in turn, until it works.
//The lists grow at different sizes, so this is called for archives of different sizes.

static Bool Test_addRollback(Test *t, Bool isFile, U64 existing, U64 *failures) {

	for(U64 failAt = 1; failAt < 64; ++failAt) {

		CAFile ca{};
		Bool setup = CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err);

		for(U64 i = 0; i < existing && setup; ++i) {
			const C8 c = (C8) ('a' + i);
			CharString name = CharString_createRefSizedConst(&c, 1, false);
			CharString copy = CharString_createNull();
			setup =
				CharString_createCopy(name, t->alloc, &copy, &t->err) &&
				CAFile_add(&ca, CAHandle_Root, &copy, 0, i & 1, t->alloc, &t->err) != CAHandle_Invalid;
		}

		const U64 files = ca.files.length, folders = ca.folders.length;

		FailingAlloc state = { t->alloc, 0, failAt };
		const Allocator alloc = { .ptr = &state, .alloc = failingAlloc, .free = failingFree };
		CharString name = CharString_createRefCStrConst("new");
		Error err = Error_none();
		const Bool added = CAFile_add(&ca, CAHandle_Root, &name, 0, isFile, &alloc, &err) != CAHandle_Invalid;

		const Bool consistent =
			ca.files.length == files + (added && isFile) && ca.folders.length == folders + (added && !isFile) &&
			DLFile_entryCount(&ca.content) == ca.files.length &&
			DLFile_entryCount(&ca.names) == ca.files.length + ca.folders.length;

		CAFile_free(&ca, t->alloc);

		if(!setup || !consistent)
			return false;

		if(added)
			return true;

		++*failures;
	}

	return false;
}

extern "C" void Test_CAAddRollback(Test *t) {

	Test_setModule(t, "CAFile_add: failed allocations");

	U64 fileFailures = 0, folderFailures = 0;

	for(U64 existing = 0; existing < 26; ++existing) {

		const Bool file = Test_addRollback(t, true, existing, &fileFailures);
		const Bool folder = Test_addRollback(t, false, existing, &folderFailures);

		CharString name = CharString_createNull();

		if(Test_assert(t, "name", CharString_format(t->alloc, &name, &t->err, "%u existing", (U32) existing))) {
			Test_assert(t, name.ptr, file);
			Test_assert(t, name.ptr, folder);
		}

		CharString_free(&name, t->alloc);
	}

	Test_assert(t, "file add failed", fileFailures);
	Test_assert(t, "folder add failed", folderFailures);
}
