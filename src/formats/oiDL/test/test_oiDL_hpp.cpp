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

//Ownership in the C++ oiDL layer: what the wrapper takes over, it also gives back; the suite's leak check is the assertion.
//The second half walks the generated surface, one row per DLFile_* method no C++ test reached before.

#include "formats/oiDL.hpp"
#include "types/math/vec4i.hpp"

namespace oxc { namespace c {
	#include "formats/oiDL/dl_entry.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Fills a fresh MemoryStream so lazy entries have real bytes to load.
static Bool oiDLFillStream(MemoryStreamRef *stream, const void *bytes, U64 len, const Allocator *alloc, Error *e_rr) {

	StreamCursor cursor = {};

	if(!StreamCursor_create(stream, 0, true, alloc, &cursor, e_rr))
		return false;

	U64 off = 0;
	const Bool appended = StreamCursor_append(&cursor, &off, bytes, len, alloc, e_rr);
	StreamCursor_close(&cursor, alloc);
	return appended;
}

extern "C" void Test_DLHppWrapper(Test *t) {

	Test_setModule(t, "oxc::DLFile ownership");

	const DLSettings settings{};        //plain: no compression, no encryption, Data entries

	//One entry, written once; every read below reads the same bytes back.

	const U8 raw[] = { 0x11, 0x22, 0x33, 0x44, 0x55 };
	const U8 extra[] = { 0xDE, 0xAD, 0xBE, 0xEF };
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
		src.create(&settings, 0, &t->err) &&
		src.addEntry(&entry.handle(), &t->err) &&
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &streamType.type, &rawStream, &t->err);

	written = oxc::RefPtr<MemoryStream>::adopt(rawStream);

	setup = setup &&
		src.write(written.handle(), NULL, noIv, &off, &t->err) &&
		bytes.createUninitializedBytes(off, &t->err) &&
		Buffer_memcpy(bytes.handle(), Buffer_createRefConst(written.data()->data.ptr, off));

	oxc::MemoryStream stream;

	if(!Test_assert(t, "setup", setup && oxc::MemoryStream::fromBufferRegion(bytes, streamType, stream, 0, 0, &t->err)))
		return;

	//A file that still owns its cache at scope end has to leave nothing behind for the leak checker.

	{
		oxc::DLFile scoped(*t->alloc);
		Test_assert(t, "destructor frees: cache created", scoped.create(&settings, 1024, &t->err));
	}

	//A move hands the contents over and leaves the source zeroed.

	oxc::DLFile source(*t->alloc);
	off = 0;

	if(!Test_assert(t, "read", source.read(stream, &off, NULL, noIv, false, false, NULL)))
		return;

	Test_assert(t, "read: one entry", source.entryCount() == 1);

	oxc::DLFile moved(static_cast<oxc::DLFile&&>(source));

	Test_assert(t, "move: source empty", !source.isAllocated());
	Test_assert(t, "move: target holds the entry", moved.entryCount() == 1);

	//The second read onto the same file is the release-first check:
	// DLFile_read refuses an allocated target, so it only succeeds if read() freed the first one.

	off = 0;
	Test_assert(t, "read releases first", moved.read(stream, &off, NULL, noIv, false, false, NULL));
	Test_assert(t, "read releases first: one entry again", moved.entryCount() == 1);

	//From here every remaining DLFile_* gets exactly one row through the generated method.

	Test_assert(t, "entryCount", moved.entryCount() == 1);
	Test_assert(t, "isAllocated", moved.isAllocated());
	Test_assert(t, "isFullyLoaded", moved.isFullyLoaded(0));
	Test_assert(t, "entrySize", moved.entrySize(0) == sizeof(raw));
	Test_assert(t, "canReadFullyLoaded", moved.canReadFullyLoaded());
	Test_assert(t, "validateNames", moved.validateNames(&t->err));

	oxc::DLFile copy(*t->alloc);
	Test_assert(t, "createCopy", copy.createCopy(moved, &t->err) && copy.entryCount() == 1);

	Test_assert(t, "reserve", moved.reserve(8, &t->err));

	oxc::DLFile noCache(*t->alloc);
	Test_assert(t, "initCache", noCache.create(&settings, 0, &t->err) && noCache.initCache(1024, &t->err));

	Buffer borrowed = Buffer_createNull();
	Test_assert(t, "loadedBufferAtConst",
		moved.loadedBufferAtConst(0, &borrowed, &t->err) && Buffer_length(borrowed) == sizeof(raw)
	);

	oxc::MemoryStreamType writeType(t->alloc);
	MemoryStreamRef *rawOut = NULL;
	const Bool outCreated = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &writeType.type, &rawOut, &t->err);
	oxc::RefPtr<MemoryStream> outStream = oxc::RefPtr<MemoryStream>::adopt(rawOut);
	U64 writtenOff = 0;
	Test_assert(t, "write",
		outCreated && moved.write(outStream.handle(), NULL, noIv, &writtenOff, &t->err) && writtenOff > 0
	);

	oxc::Buffer second(*t->alloc);
	Test_assert(t, "addEntry", second.createUninitializedBytes(3, &t->err) &&
		Buffer_memcpy(second.handle(), Buffer_createRefConst(extra, 3)) &&
		moved.addEntry(&second.handle(), &t->err) && moved.entryCount() == 2
	);

	oxc::Buffer replacement(*t->alloc);
	Test_assert(t, "setEntry", replacement.createUninitializedBytes(sizeof(extra), &t->err) &&
		Buffer_memcpy(replacement.handle(), Buffer_createRefConst(extra, sizeof(extra))) &&
		moved.setEntry(1, &replacement.handle(), &t->err) && moved.entrySize(1) == sizeof(extra)
	);

	oxc::Buffer inserted(*t->alloc);
	Test_assert(t, "insertEntry", inserted.createUninitializedBytes(2, &t->err) &&
		Buffer_memcpy(inserted.handle(), Buffer_createRefConst(extra, 2)) &&
		moved.insertEntry(0, &inserted.handle(), &t->err) && moved.entryCount() == 3 && moved.entrySize(0) == 2
	);

	MemoryStreamRef *rawLazy = NULL;
	const Bool lazyCreated = MemoryStream_create(sizeof(raw), EMemoryStreamFlags_IsWritable, &writeType.type,
		&rawLazy, &t->err
	) && oiDLFillStream(rawLazy, raw, sizeof(raw), t->alloc, &t->err);
	Test_assert(t, "addEntryStream", lazyCreated && moved.addEntryStream(&rawLazy, 0, sizeof(raw), &t->err) &&
		moved.entryCount() == 4 && !moved.isFullyLoaded(3)
	);

	Test_assert(t, "loadEntry", moved.loadEntry(3, &t->err) && moved.isFullyLoaded(3));

	MemoryStreamRef *rawShift = NULL;
	const Bool shiftCreated = MemoryStream_create(sizeof(raw), EMemoryStreamFlags_IsWritable, &writeType.type,
		&rawShift, &t->err
	) && oiDLFillStream(rawShift, raw, sizeof(raw), t->alloc, &t->err);
	DLEntryStream shiftEntry = { rawShift, 0, sizeof(raw) };
	Test_assert(t, "insertStream", shiftCreated &&
		moved.insertStream(0, &shiftEntry, &t->err) && moved.entryCount() == 5 && !moved.isFullyLoaded(0)
	);

	MemoryStreamRef *rawReplaced = NULL;
	const Bool replacedCreated = MemoryStream_create(
		sizeof(raw), EMemoryStreamFlags_None, &writeType.type, &rawReplaced, &t->err
	);

	Test_assert(t, "setStream", replacedCreated &&
		moved.setStream(1, &rawReplaced, 0, sizeof(raw), &t->err) && !moved.isFullyLoaded(1)
	);

	MemoryStreamRef *rawSink = NULL;
	const Bool sinkCreated = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &writeType.type, &rawSink, &t->err);
	oxc::RefPtr<MemoryStream> sink = oxc::RefPtr<MemoryStream>::adopt(rawSink);
	StreamCursor sinkCursor = {};
	const Bool cursorOk = sinkCreated && StreamCursor_create(sink.handle(), 0, true, t->alloc, &sinkCursor, &t->err);
	Buffer noCacheBuf = Buffer_createNull();
	Test_assert(t, "loadStream", cursorOk && moved.loadStream(0, noCacheBuf, &sinkCursor, 0, &t->err));
	StreamCursor_close(&sinkCursor, t->alloc);

	oxc::Buffer taken(*t->alloc);
	DLEntryStream takenStream = {};
	Test_assert(t, "removeEntry",
		moved.removeEntry(2, &taken.handle(), &takenStream, &t->err) && moved.entryCount() == 4 &&
		Buffer_length(taken.handle()) == sizeof(raw)
	);

	Test_assert(t, "remove", moved.remove(3, &t->err) && moved.entryCount() == 3);

	oxc::DLFile other(*t->alloc);
	oxc::Buffer otherEntry(*t->alloc);
	oxc::DLFile combined(*t->alloc);
	const Bool otherOk = other.create(&settings, 0, &t->err) &&
		otherEntry.createUninitializedBytes(1, &t->err) &&
		Buffer_memcpy(otherEntry.handle(), Buffer_createRefConst(extra, 1)) &&
		other.addEntry(&otherEntry.handle(), &t->err);
	Test_assert(t, "combine", otherOk &&
		moved.combine(other, &combined.handle(), &t->err) && combined.entryCount() == 4
	);

	//The three list conversions each move a whole list into a fresh file.

	ListBuffer bufferList = {};
	Buffer one = Buffer_createNull();
	Bool listSetup = Buffer_createCopy(Buffer_createRefConst(extra, 1), t->alloc, &one, NULL) &&
		ListBuffer_pushBack(&bufferList, one, t->alloc, NULL);
	oxc::DLFile bufferFile(*t->alloc);
	Test_assert(t, "createBufferList", listSetup &&
		bufferFile.createBufferList(&settings, &bufferList, &t->err) && bufferFile.entryCount() == 1
	);

	DLSettings strSettings = settings;
	strSettings.dataType = EDLDataType_String;

	ListCharString stringList = {};
	CharString first = {};
	listSetup = CharString_createCopy(CharString_createRefCStrConst("s"), t->alloc, &first, NULL) &&
		ListCharString_pushBack(&stringList, first, t->alloc, NULL);
	oxc::DLFile stringFile(*t->alloc);
	Test_assert(t, "createStringList", listSetup &&
		stringFile.createStringList(&strSettings, &stringList, &t->err) && stringFile.entryCount() == 1
	);

	ListDLEntryStream streamList = {};
	MemoryStreamRef *rawListItem = NULL;
	listSetup = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &writeType.type, &rawListItem, &t->err);
	if(listSetup) {
		DLEntryStream item = { rawListItem, 0, 1 };
		listSetup = ListDLEntryStream_pushBack(&streamList, item, t->alloc, NULL);
	}

	oxc::DLFile streamFile(*t->alloc);
	Test_assert(t, "createStreamList", listSetup &&
		streamFile.createStreamList(&settings, &streamList, &t->err) && streamFile.entryCount() == 1
	);

	//String entries: the string file above is the only String-typed one here.

	CharString borrowedStr = {};
	Test_assert(t, "loadedStringAtConst", stringFile.loadedStringAtConst(0, &borrowedStr, &t->err) &&
		CharString_equalsCStringSensitive(&borrowedStr, "s")
	);

	const CharString needle = CharString_createRefCStrConst("s");
	Test_assert(t, "findLoadedString", stringFile.findLoadedString(0, stringFile.entryCount(), &needle) == 0);

	CharString addedStr = {};
	Test_assert(t, "addEntryString",
		CharString_createCopy(CharString_createRefCStrConst("t"), t->alloc, &addedStr, NULL) &&
		stringFile.addEntryString(&addedStr, &t->err) && stringFile.entryCount() == 2
	);

	CharString setStr = {};
	Test_assert(t, "setEntryString",
		CharString_createCopy(CharString_createRefCStrConst("u"), t->alloc, &setStr, NULL) &&
		stringFile.setEntryString(1, &setStr, &t->err) &&
		CharString_equalsCStringSensitive(&stringFile.handle().entryStrings.ptr[1], "u")
	);

	CharString insertStr = {};
	Test_assert(t, "insertEntryString",
		CharString_createCopy(CharString_createRefCStrConst("r"), t->alloc, &insertStr, NULL) &&
		stringFile.insertEntryString(0, &insertStr, &t->err) && stringFile.entryCount() == 3 &&
		CharString_equalsCStringSensitive(&stringFile.handle().entryStrings.ptr[0], "r")
	);

	CharString takenStr = {};
	DLEntryStream takenStrStream = {};
	const Bool takenOk = stringFile.removeEntryString(0, &takenStr, &takenStrStream, &t->err) &&
		CharString_equalsCStringSensitive(&takenStr, "r");
	CharString_free(&takenStr, t->alloc);
	Test_assert(t, "removeEntryString", takenOk && stringFile.entryCount() == 2);
}
