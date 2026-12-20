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

//formats/oiCA/test/test_oiCA_hpp.cpp

//Ownership in the C++ oiCA layer, same three things as the oiDL one.
//The leak check that runs after this module in the suite is the destructor's assertion.

#include "formats/oiCA.hpp"

namespace oxc { namespace c {
	#include "formats/oiCA/ca_edit.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

extern "C" void Test_CAHppWrapper(Test *t) {

	Test_setModule(t, "oxc::CAFile ownership");

	//One file in the root folder, written once; every read below reads the same bytes back.

	CharString name = CharString_createRefCStrConst("a");
	const oxc::MemoryStreamType streamType(t->alloc);

	oxc::CAFile src(*t->alloc);
	oxc::Buffer bytes(*t->alloc);
	oxc::RefPtr<MemoryStream> written;
	MemoryStreamRef *rawStream = NULL;
	U64 off = 0;

	Bool setup = src.create(kCASettings, 0, 0, &t->err) &&
		CAFile_addFile(&src.handle(), CAHandle_Root, &name, 0, t->alloc, &t->err) != CAHandle_Invalid &&
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &streamType.type, &rawStream, &t->err);

	written = oxc::RefPtr<MemoryStream>::adopt(rawStream);

	setup = setup &&
		CAFile_write(&src.handle(), NULL, written.handle(), &off, t->alloc, &t->err) &&
		bytes.createUninitializedBytes(off, &t->err) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(written.data()->data.ptr, off));

	oxc::MemoryStream stream;

	if(!Test_assert(t, "setup", setup && oxc::MemoryStream::fromBufferRegion(bytes, streamType, stream, 0, 0, &t->err)))
		return;

	//An archive that still owns its root folder at scope end has to leave nothing behind for the leak checker.

	{
		oxc::CAFile scoped(*t->alloc);
		Test_assert(t, "destructor frees: archive created", scoped.create(kCASettings, 8, 4, &t->err));
	}

	//A move hands the contents over and leaves the source zeroed.

	oxc::CAFile source(*t->alloc);

	if(!Test_assert(t, "read", source.read(stream, NULL, 0)))
		return;

	Test_assert(t, "read: one file", source.handle().files.length == 1);

	oxc::CAFile moved(static_cast<oxc::CAFile&&>(source));

	Test_assert(t, "move: source empty", !DLFile_isAllocated(&source.handle().names) && !source.handle().files.length);
	Test_assert(t, "move: target holds the file", moved.handle().files.length == 1);

	//The second read onto the same archive is the release-first check:
	// CAFile_read refuses an allocated target, so it only succeeds if read() freed the first one.

	Test_assert(t, "read releases first", moved.read(stream, NULL, 0));
	Test_assert(t, "read releases first: one file again", moved.handle().files.length == 1);
}
