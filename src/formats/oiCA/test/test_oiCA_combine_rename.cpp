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

//formats/oiCA/test/test_oiCA_combine_rename.cpp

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

//Counts every allocation made through the inner allocator and keeps the live count

typedef struct LiveAllocCounter {
	const Allocator *inner;
	U64 live;
} LiveAllocCounter;

static Bool LiveAllocCounter_alloc(void *ptr, U64 length, Buffer *output, Error *e_rr) {

	LiveAllocCounter *counter = (LiveAllocCounter*) ptr;
	Bool ok = counter->inner->alloc(counter->inner->ptr, length, output, e_rr);

	if(ok)
		++counter->live;

	return ok;
}

static void LiveAllocCounter_free(void *ptr, Buffer buf) {
	LiveAllocCounter *counter = (LiveAllocCounter*) ptr;
	counter->inner->free(counter->inner->ptr, buf);
	--counter->live;
}

//Both archives hold the longest allowed name (96 chars, .bin) with unequal data, so the conflict is real;
//the generated name-1.bin exceeds the maximum, CAFile_add refuses it and the combine fails

extern "C" void Test_CACombineRenameRefusal(Test *t) {

	Test_setModule(t, "CAFile_combine refused rename");

	CAFile ca{};
	CAFile cb{};
	CAFile c{};
	CAHandle hA = CAHandle_Invalid;
	CAHandle hB = CAHandle_Invalid;
	LiveAllocCounter counter{};
	Allocator alloc{};
	oxc::String nameA(alloc);
	oxc::String nameB(alloc);
	oxc::Buffer dataA(alloc);
	oxc::Buffer dataB(alloc);
	C8 longName[CAFile_maxFileNameSize + 1];
	Error err = Error_none();

	counter.inner = t->alloc;
	alloc.ptr = &counter;
	alloc.alloc = LiveAllocCounter_alloc;
	alloc.free = LiveAllocCounter_free;

	for(U64 i = 0; i < CAFile_maxFileNameSize - 4; ++i)
		longName[i] = 'n';

	longName[CAFile_maxFileNameSize - 4] = '.';
	longName[CAFile_maxFileNameSize - 3] = 'b';
	longName[CAFile_maxFileNameSize - 2] = 'i';
	longName[CAFile_maxFileNameSize - 1] = 'n';
	longName[CAFile_maxFileNameSize] = '\0';

	if(!Test_assert(t, "create",
		CAFile_create(&kCASettings, 2, 2, &alloc, &ca, &t->err) &&
		CAFile_create(&kCASettings, 2, 2, &alloc, &cb, &t->err)
	))
		goto clean;

	if(!Test_assert(t, "names",
		nameA.createCopy(longName, &t->err) && nameB.createCopy(longName, &t->err)
	))
		goto clean;

	if(!Test_assert(t, "data",
		dataA.createEmptyBytes(64, &t->err) && dataB.createEmptyBytes(64, &t->err)
	))
		goto clean;

	for(U64 i = 0; i < 64; ++i) {
		dataA.handle().ptrNonConst[i] = (U8) i;
		dataB.handle().ptrNonConst[i] = (U8) i + 128;
	}

	hA = CAFile_addFile(&ca, CAHandle_Root, &nameA.handle(), 0, &alloc, &t->err);
	hB = CAFile_addFile(&cb, CAHandle_Root, &nameB.handle(), 0, &alloc, &t->err);

	if(!Test_assert(t, "add",
		hA != CAHandle_Invalid && hB != CAHandle_Invalid &&
		CAFile_setData(&ca, hA, &alloc, &dataA.handle(), &t->err) &&
		CAFile_setData(&cb, hB, &alloc, &dataB.handle(), &t->err)
	))
		goto clean;

	if(!Test_assert(t, "combine refused",
		!CAFile_combine(&ca, &cb, EArchiveCombineMode_Rename, EArchiveCombineFlags_None, &alloc, &c, &err)
	))
		goto clean;

	Test_assert(t, "source archives survive",
		CAFile_resolveFile(&ca, oxc::StringView(longName).handle()) != CAHandle_Invalid &&
		CAFile_resolveFile(&cb, oxc::StringView(longName).handle()) != CAHandle_Invalid
	);

	CAFile_free(&ca, &alloc);
	CAFile_free(&cb, &alloc);

	Test_assert(t, "live count is 0", counter.live == 0);

clean:
	CAFile_free(&ca, &alloc);
	CAFile_free(&cb, &alloc);
}
