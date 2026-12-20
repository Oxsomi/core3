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

//formats/oiDL/test/test_oiDL_hpp.cpp

//Ownership in the C++ oiDL layer: what the wrapper takes over, it also gives back.
//The leak check that runs after this module in the suite is the destructor's assertion.

#include "formats/oiDL.hpp"
#include "types/math/vec4i.hpp"

namespace oxc { namespace c {
	#include "formats/oiDL/dl_entry.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_DLHppWrapper(Test *t) {

	Test_setModule(t, "oxc::DLFile ownership");

	const DLSettings settings{};        //plain: no compression, no encryption, Data entries

	//One entry, written once; every read below reads the same bytes back.

	const U8 raw[] = { 0x11, 0x22, 0x33, 0x44, 0x55 };
	const oxc::MemoryStreamType streamType(t->alloc);
	const I32x4 noIv = oxc::I32x4::zero().handle();        //an unencrypted list needs no IV

	oxc::DLFile src(*t->alloc);
	oxc::Buffer entry(*t->alloc);
	oxc::Buffer bytes(*t->alloc);
	oxc::RefPtr<MemoryStream> written;
	MemoryStreamRef *rawStream = NULL;
	U64 off = 0;

	Bool setup = entry.createUninitializedBytes(sizeof(raw), &t->err) &&
		Buffer_memcpy(entry.handle(), Buffer_createRefConst(raw, sizeof(raw))) &&
		src.create(settings, 0, &t->err) &&
		DLFile_addEntry(&src.handle(), &entry.handle(), t->alloc, &t->err) &&
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &streamType.type, &rawStream, &t->err);

	written = oxc::RefPtr<MemoryStream>::adopt(rawStream);

	setup = setup &&
		DLFile_write(&src.handle(), t->alloc, written.handle(), NULL, noIv, &off, &t->err) &&
		bytes.createUninitializedBytes(off, &t->err) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(written.data()->data.ptr, off));

	oxc::MemoryStream stream;

	if(!Test_assert(t, "setup", setup && oxc::MemoryStream::fromBufferRegion(bytes, streamType, stream, 0, 0, &t->err)))
		return;

	//A file that still owns its cache at scope end has to leave nothing behind for the leak checker.

	{
		oxc::DLFile scoped(*t->alloc);
		Test_assert(t, "destructor frees: cache created", scoped.create(settings, 1024, &t->err));
	}

	//A move hands the contents over and leaves the source zeroed.

	oxc::DLFile source(*t->alloc);
	off = 0;

	if(!Test_assert(t, "read", source.read(stream, &off)))
		return;

	Test_assert(t, "read: one entry", DLFile_entryCount(&source.handle()) == 1);

	oxc::DLFile moved(static_cast<oxc::DLFile&&>(source));

	Test_assert(t, "move: source empty", !DLFile_isAllocated(&source.handle()));
	Test_assert(t, "move: target holds the entry", DLFile_entryCount(&moved.handle()) == 1);

	//The second read onto the same file is the release-first check:
	// DLFile_read refuses an allocated target, so it only succeeds if read() freed the first one.

	off = 0;
	Test_assert(t, "read releases first", moved.read(stream, &off));
	Test_assert(t, "read releases first: one entry again", DLFile_entryCount(&moved.handle()) == 1);
}
