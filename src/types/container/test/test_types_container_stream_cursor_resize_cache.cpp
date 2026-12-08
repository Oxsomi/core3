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

//types/container/test/test_types_container_stream_cursor_resize_cache.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_stream.h"
	#include "types/container/test/stream_pattern.h"
	#include "types/container/memory_stream.h"
	#include "types/container/buffer.h"
}}

//This TU drives the C MemoryStream / StreamCursor API directly (the oxc::MemoryStream wrapper is
// deliberately not used), so the whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

//Reads length bytes from the stream directly at offset into buf, bypassing any cursor

static Bool StreamCursorRC_readTo(Test *t, StreamRef *stream, U64 offset, U64 length, U8 *buf) {

	return Stream_read(RefPtr_data(stream, OxStream), offset, length, Buffer_createRef(buf, length), t->alloc, &t->err);
}

//Reads length bytes through the cursor starting at srcOff into buf

static Bool StreamCursorRC_cursorReadTo(Test *t, StreamCursor *cursor, U64 srcOff, U64 length, U8 *buf) {

	return StreamCursor_read(cursor, Buffer_createRef(buf, length), srcOff, 0, length, false, t->alloc, &t->err);
}

//Creates a 200 byte WriteResize stream filled with pattern P and a cursor over it. The caller owns
// type, which must outlive the stream. On failure both outputs are cleaned up and false is returned.

static Bool StreamCursorRC_setup(Test *t, const RefPtrType *type, Bool writeOnly, RefPtr **stream, StreamCursor *cursor) {

	const Bool created = MemoryStream_create(200, EMemoryStreamFlags_WriteResize, type, stream, &t->err);

	if (!created)
		return false;

	const Bool filled = Stream_write(
		RefPtr_data(*stream, OxStream), 0, 200,
		Buffer_createRefConst(StreamPattern_sourceP, 200), t->alloc, &t->err
	);

	if (!filled) {
		RefPtr_dec(stream);
		return false;
	}

	const Bool cursorCreated = StreamCursor_create(*stream, 0, writeOnly, t->alloc, cursor, &t->err);

	if (!cursorCreated) {
		StreamCursor_close(cursor, t->alloc);
		RefPtr_dec(stream);
		return false;
	}

	return true;
}

//Writes 100 bytes of pattern Q into the cursor's cache at offset 0 and asserts the write happened;
//returns false so the caller can clean up and bail

static Bool StreamCursorRC_writePending(Test *t, StreamCursor *cursor) {

	const Bool wrote = StreamCursor_write(
		cursor, Buffer_createRefConst(StreamPattern_sourceQ, 100), 0, 0, 100, false, t->alloc, &t->err
	);

	Test_assert(t, "Pending write", wrote);

	return wrote;
}

//Allocates the 32 KiB cache a createWithCache row needs; asserts on failure so the caller can bail

static Bool StreamCursorRC_allocCache(Test *t, const C8 *section, Buffer *cache) {

	if (Buffer_createUninitializedBytes(32 * KIBI, t->alloc, cache, &t->err))
		return true;

	Test_assert(t, section, false);

	return false;
}

//An allocator whose alloc always fails, used for the resize allocation failure row.

static Bool StreamCursorRC_refuseAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, Error_outOfMemory(0, "StreamCursorRC_refuseAlloc() simulated OOM"));

clean:
	return s_uccess;
}

static void StreamCursorRC_refuseFree(void *allocator, Buffer buf) {

	const Allocator *real = *(const Allocator **) allocator;

	if (real && real->free)
		real->free(real->ptr, buf);
}

//Invalid arguments: every row below is a rejection path; the last two rows pin that a rejected
// resize changed nothing

static void Test_streamCursorResizeInvalid(Test *t) {

	Test_setModule(t, "StreamCursor_resize invalid arguments");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	Error err;

	//A NULL cursor is rejected

	err = Error_none();
	const Bool nullCursor = !StreamCursor_resize(NULL, 32 * KIBI, false, t->alloc, &err);
	Test_assert(t, "NULL cursor rejected", nullCursor && err.genericError == EGenericError_NullPointer);

	//A cursor without a cache is rejected

	err = Error_none();
	const Bool noCache = !StreamCursor_resize(&cursor, 32 * KIBI, false, t->alloc, &err);
	Test_assert(t, "Cursor without cache rejected", noCache && err.genericError == EGenericError_NullPointer);

	if (!Test_assert(t, "Create stream", StreamCursorRC_setup(t, &type, true, &stream, &cursor)))
		return;

	//A size below the 32 KiB cache minimum is rejected with InvalidParameter

	err = Error_none();
	const Bool tooSmall = !StreamCursor_resize(&cursor, 32 * KIBI - 1, false, t->alloc, &err);
	Test_assert(t, "newSize 32KiB minus one rejected", tooSmall && err.genericError == EGenericError_InvalidParameter);

	//A rejected resize changed nothing

	Test_assert(t, "Rejected: cache length unchanged", Buffer_length(cursor.cacheData) == 128 * KIBI);
	Test_assert(t, "Rejected: window untouched", cursor.lastLocation == U64_MAX && cursor.lastWriteLocation == U64_MAX);

	StreamCursor_close(&cursor, t->alloc);
	RefPtr_dec(&stream);
}

//The shrink phase: shrink a 128KiB cache to the 32KiB minimum and check the window reset, the
// dropped write and the follow-up read.

static void StreamCursorRC_shrinkPhase(Test *t, Bool writeOnly) {

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	U8 check[200];
	Error err;

	if (!Test_assert(t, "Setup stream and cursor", StreamCursorRC_setup(t, &type, writeOnly, &stream, &cursor)))
		return;

	FailingStream_arm(stream, 0);

	if (writeOnly) {

		if (!StreamCursorRC_writePending(t, &cursor)) {
			StreamCursor_close(&cursor, t->alloc);
			RefPtr_dec(&stream);
			return;
		}

		Test_assert(t, "Pending write made no stream write", FailingStream_writes() == 0);
	}

	else {
		Bool firstRead = StreamCursorRC_cursorReadTo(t, &cursor, 0, 100, check);
		Test_assert(t, "First read", firstRead);
	}

	err = Error_none();
	const Bool shrunk = StreamCursor_resize(&cursor, 32 * KIBI, true, t->alloc, &err);
	Test_assert(t, "Shrink to 32KiB", shrunk);

	if (shrunk) {
		Test_assert(t, "Shrink resets the window", cursor.lastLocation == U64_MAX && cursor.lastWriteLocation == U64_MAX);
		Test_assert(t, "Shrink: cache at new size", Buffer_length(cursor.cacheData) == 32 * KIBI);
		Test_assert(t, "Shrink made no stream write", FailingStream_writes() == 0);
	}

	if (writeOnly) {
		Bool streamRead = StreamCursorRC_readTo(t, stream, 0, 200, check);
		Test_assert(t, "Stream read after shrink", streamRead);

		if (streamRead)
			StreamPattern_assertRange(t, "Stream intact after dropped write", check, false, 0, 200);

		const Bool roSet = StreamCursor_setReadOnly(&cursor, t->alloc, &err);
		Test_assert(t, "setReadOnly", roSet);
		Test_assert(t, "setReadOnly made no stream write", FailingStream_writes() == 0);
	}

	Bool followUp = StreamCursorRC_cursorReadTo(t, &cursor, 0, 100, check);
	Test_assert(t, "Follow up read", followUp);

	if (followUp)
		StreamPattern_assertRange(t, "Follow up read returns stream bytes", check, false, 0, 100);

	StreamCursor_close(&cursor, t->alloc);
	RefPtr_dec(&stream);
}

//Both shrink phases in one subtest: the writable cursor with a pending write and the read-only
// cursor with an established window

static void Test_streamCursorResizeShrink(Test *t) {

	Test_setModule(t, "StreamCursor_resize shrink");

	//A readonly cursor with an established window

	StreamCursorRC_shrinkPhase(t, false);

	//A writable cursor whose pending write the shrink drops

	StreamCursorRC_shrinkPhase(t, true);
}

//Grow with disableFlush false: the pending write is flushed on the grow and the window resets.
//The NULL e_rr is the success row for resize without an error buffer.

static void Test_streamCursorResizeGrow(Test *t) {

	Test_setModule(t, "StreamCursor_resize grow");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };

	if (!Test_assert(t, "Setup stream and cursor", StreamCursorRC_setup(t, &type, true, &stream, &cursor)))
		return;

	FailingStream_arm(stream, 0);

	if (!StreamCursorRC_writePending(t, &cursor)) {
		StreamCursor_close(&cursor, t->alloc);
		RefPtr_dec(&stream);
		return;
	}

	//Grow flushes the pending write first, then resets the window

	Bool grown = StreamCursor_resize(&cursor, 192 * KIBI, false, t->alloc, NULL);

	Test_assert(t, "Grow to 192KiB", grown);

	if (grown) {
		Test_assert(t, "Grow flushed the pending write", FailingStream_writes() == 1);
		Test_assert(t, "Grow resets the window", cursor.lastLocation == U64_MAX && cursor.lastWriteLocation == U64_MAX);
		Test_assert(t, "Grow: cache at new size", Buffer_length(cursor.cacheData) == 192 * KIBI);
	}

	StreamCursor_close(&cursor, t->alloc);
	RefPtr_dec(&stream);
}

//A same size resize is a no-op: it keeps the window and the pending write.

static void Test_streamCursorResizeSameSize(Test *t) {

	Test_setModule(t, "StreamCursor_resize same size");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	Error err;

	if (!Test_assert(t, "Setup stream and cursor", StreamCursorRC_setup(t, &type, true, &stream, &cursor)))
		return;

	FailingStream_arm(stream, 0);

	if (!StreamCursorRC_writePending(t, &cursor)) {
		StreamCursor_close(&cursor, t->alloc);
		RefPtr_dec(&stream);
		return;
	}

	err = Error_none();
	const Bool resized = StreamCursor_resize(&cursor, 128 * KIBI, false, t->alloc, &err);
	Test_assert(t, "Same size resize", resized);

	if (resized) {
		Test_assert(t, "Same size: window survives", cursor.lastLocation == 0 && cursor.lastWriteLocation == 100);
		Test_assert(t, "Same size: no flush ran", FailingStream_writes() == 0);
		Test_assert(t, "Same size: cache unchanged", Buffer_length(cursor.cacheData) == 128 * KIBI);
	}

	StreamCursor_close(&cursor, t->alloc);
	RefPtr_dec(&stream);
}

//createWithCache rows: argument rejection, the small cache and memleak guards, the wrong stream type,
// the DisableSeek stream check, cache ownership transfer, and the readonly defaults.

static void Test_streamCursorCreateWithCache(Test *t) {

	Test_setModule(t, "StreamCursor_createWithCache");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	Buffer cache = Buffer_createNull();
	Error err;

	//A NULL cache is rejected before the stream is even inspected

	err = Error_none();
	const Bool nullCacheRejected = !StreamCursor_createWithCache(NULL, NULL, false, &cursor, &err);
	Test_assert(t, "NULL cache rejected", nullCacheRejected && err.genericError == EGenericError_NullPointer);

	//A NULL cursor is rejected; a cache pointer is supplied so the paramId differs, and the cache
	// buffer stays owned by the caller

	err = Error_none();
	const Bool nullCursorRejected = !StreamCursor_createWithCache(NULL, &cache, false, NULL, &err);
	Test_assert(t, "NULL cursor rejected", nullCursorRejected && err.genericError == EGenericError_NullPointer);
	Test_assert(t, "NULL cursor: cache untouched", cache.ptr == NULL);

	const Bool streamCreated = MemoryStream_create(200, EMemoryStreamFlags_WriteResize, &type, &stream, &t->err);
	Test_assert(t, "Create stream", streamCreated);

	if (!streamCreated)
		return;

	const Bool streamFilled = Stream_write(
		RefPtr_data(stream, OxStream), 0, 200,
		Buffer_createRefConst(StreamPattern_sourceP, 200), t->alloc, &t->err
	);

	Test_assert(t, "Fill stream", streamFilled);

	if (!streamFilled) {
		RefPtr_dec(&stream);
		return;
	}

	//A cache below the 32KiB minimum is rejected and stays owned by the caller

	Buffer small = Buffer_createNull();

	if (!Buffer_createUninitializedBytes(32 * KIBI - 1, t->alloc, &small, &t->err)) {
		Test_assert(t, "Alloc small cache", false);
		RefPtr_dec(&stream);
		return;
	}

	err = Error_none();
	const Bool smallRejected = !StreamCursor_createWithCache(stream, &small, false, &cursor, &err);
	Test_assert(t, "Small cache rejected", smallRejected && err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "Small cache still owned", small.ptr != NULL);

	Buffer_free(&small, t->alloc);

	//An already initialized cursor is rejected as a potential memleak; the new cache stays owned

	Buffer first = Buffer_createNull();

	if (!StreamCursorRC_allocCache(t, "Alloc first cache", &first)) {
		RefPtr_dec(&stream);
		return;
	}

	err = Error_none();
	const Bool firstCreated = StreamCursor_createWithCache(stream, &first, true, &cursor, &err);
	Test_assert(t, "First cursor with cache", firstCreated);

	if (!firstCreated) {
		Buffer_free(&first, t->alloc);
		RefPtr_dec(&stream);
		return;
	}

	Buffer second = Buffer_createNull();

	if (!StreamCursorRC_allocCache(t, "Alloc second cache", &second)) {
		StreamCursor_close(&cursor, t->alloc);
		RefPtr_dec(&stream);
		return;
	}

	err = Error_none();
	const Bool dupRejected = !StreamCursor_createWithCache(stream, &second, true, &cursor, &err);
	Test_assert(t, "Initialized cursor rejected", dupRejected && err.genericError == EGenericError_InvalidParameter);
	Test_assert(t, "Second cache still owned", second.ptr != NULL);

	Buffer_free(&second, t->alloc);
	StreamCursor_close(&cursor, t->alloc);

	//A stream of the wrong type is rejected with NullPointer and the cursor is left zero

	const RefPtrType wrongType = {
		.typeId = 0xDEADBEEF,
		.lengthAndAlignment = RefPtrType_pack(64, 1),
		.alloc = NULL,
		.free = NULL,
		.freeInvoke = NULL
	};

	RefPtr wrongStream = { };
	wrongStream.refPtrType = &wrongType;

	err = Error_none();
	const Bool wrongTypeRejected = !StreamCursor_createWithCache(&wrongStream, &cache, false, &cursor, &err);
	Test_assert(t, "Wrong stream type rejected", wrongTypeRejected && err.genericError == EGenericError_NullPointer);
	Test_assert(t, "Wrong stream type: cursor untouched", !cursor.stream && !cursor.cacheData.ptr);

	//A DisableSeek stream is rejected with UnsupportedOperation; the cache stays owned by the
	// caller, because the check runs before the cache is touched

	RefPtr *dsStream = NULL;

	const Bool dsStreamCreated = MemoryStream_create(200, EMemoryStreamFlags_None, &type, &dsStream, &t->err);
	Test_assert(t, "Create seek-disabled stream", dsStreamCreated);

	if (dsStreamCreated) {
		RefPtr_data(dsStream, OxStream)->streamType |= EStreamType_DisableSeek;

		Buffer dsCache = Buffer_createNull();

		if (!StreamCursorRC_allocCache(t, "Alloc seek-disabled cache", &dsCache)) {
			RefPtr_dec(&dsStream);
			return;
		}

		err = Error_none();
		const Bool dsRejected = !StreamCursor_createWithCache(dsStream, &dsCache, true, &cursor, &err);
		Test_assert(t, "DisableSeek stream rejected", dsRejected && err.genericError == EGenericError_UnsupportedOperation);
		Test_assert(t, "DisableSeek: cache untouched", dsCache.ptr != NULL);

		Buffer_free(&dsCache, t->alloc);
		RefPtr_dec(&dsStream);
	}

	//Ownership: the cache moves into the cursor, the caller buffer is emptied, the window is reset

	Buffer ownCache = Buffer_createNull();

	if (!StreamCursorRC_allocCache(t, "Alloc ownership cache", &ownCache)) {
		RefPtr_dec(&stream);
		return;
	}

	const U8 *cachePtr = ownCache.ptr;

	err = Error_none();
	const Bool ownCreated = StreamCursor_createWithCache(stream, &ownCache, true, &cursor, &err);
	Test_assert(t, "Ownership: cursor created", ownCreated);

	if (ownCreated) {
		Test_assert(t, "Ownership: cache moved into cursor", cursor.cacheData.ptr == cachePtr);
		Test_assert(t, "Ownership: caller cache emptied", ownCache.ptr == NULL);
		Test_assert(t, "Ownership: window reset", cursor.lastLocation == U64_MAX && cursor.lastWriteLocation == U64_MAX);
	}

	StreamCursor_close(&cursor, t->alloc);

	//A readonly request makes the cursor readonly even though the stream is writable

	Buffer roCache = Buffer_createNull();

	if (!StreamCursorRC_allocCache(t, "Alloc readonly cache", &roCache)) {
		RefPtr_dec(&stream);
		return;
	}

	err = Error_none();
	const Bool roCreated = StreamCursor_createWithCache(stream, &roCache, false, &cursor, &err);
	Test_assert(t, "Readonly request: cursor created", roCreated);

	if (roCreated) {
		Test_assert(t, "Readonly request: cursor is readonly", cursor.readOnly);

		err = Error_none();
		const Bool writeRefused = !StreamCursor_write(
			&cursor, Buffer_createRefConst(StreamPattern_sourceQ, 100), 0, 0, 100, false, t->alloc, &err
		);

		Test_assert(t, "Readonly request: write refused", writeRefused && err.genericError == EGenericError_InvalidParameter);
	}

	StreamCursor_close(&cursor, t->alloc);

	//A readonly stream forces the cursor readonly even when writeOnly is requested

	RefPtr *roStream = NULL;

	const Bool roStreamCreated = MemoryStream_create(200, EMemoryStreamFlags_None, &type, &roStream, &t->err);
	Test_assert(t, "Create readonly stream", roStreamCreated);

	if (roStreamCreated) {
		Buffer rosCache = Buffer_createNull();

		if (StreamCursorRC_allocCache(t, "Alloc readonly stream cache", &rosCache)) {
			err = Error_none();
			const Bool rosCreated = StreamCursor_createWithCache(roStream, &rosCache, true, &cursor, &err);
			Test_assert(t, "Readonly stream: cursor created", rosCreated);

			if (rosCreated)
				Test_assert(t, "Readonly stream: cursor is readonly", cursor.readOnly);

			StreamCursor_close(&cursor, t->alloc);
		}

		RefPtr_dec(&roStream);
	}

	RefPtr_dec(&stream);
}

//closeAndKeepCache rows: argument rejection, the non empty output guard, the flush success path,
// the second call on the closed cursor, and a flush failure that leaves the cursor open.

static void Test_streamCursorCloseAndKeepCache(Test *t) {

	Test_setModule(t, "StreamCursor_closeAndKeepCache");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	Buffer cache = Buffer_createNull();
	U8 check[200];
	Error err;

	//A NULL output buffer is rejected

	err = Error_none();
	const Bool nullOutRejected = !StreamCursor_closeAndKeepCache(&cursor, t->alloc, NULL, &err);
	Test_assert(t, "NULL output rejected", nullOutRejected && err.genericError == EGenericError_NullPointer);

	if (!Test_assert(t, "Setup stream and cursor", StreamCursorRC_setup(t, &type, true, &stream, &cursor)))
		return;

	FailingStream_arm(stream, 0);

	//A non empty output buffer is rejected and the cursor is left untouched

	cache = Buffer_createRefConst(StreamPattern_sourceP, 100);

	err = Error_none();
	const Bool nonEmptyRejected = !StreamCursor_closeAndKeepCache(&cursor, t->alloc, &cache, &err);
	Test_assert(t, "Non empty output rejected", nonEmptyRejected && err.genericError == EGenericError_InvalidParameter);

	//The cursor is untouched by the rejection: still open, cache and window intact

	Test_assert(t, "Cursor still open", cursor.stream != NULL);
	Test_assert(t, "Cursor cache intact", Buffer_length(cursor.cacheData) == 128 * KIBI);
	Test_assert(t, "Cursor window intact", cursor.lastLocation == U64_MAX && cursor.lastWriteLocation == U64_MAX);

	cache = Buffer_createNull();

	//A NULL cursor is rejected after the output check; the output buffer stays owned by the caller

	err = Error_none();
	const Bool nullCursorRejected = !StreamCursor_closeAndKeepCache(NULL, t->alloc, &cache, &err);
	Test_assert(t, "NULL cursor rejected", nullCursorRejected && err.genericError == EGenericError_NullPointer);
	Test_assert(t, "NULL cursor: cache untouched", cache.ptr == NULL);

	//Success: the pending write is flushed and the cache is returned; the cursor is closed

	if (!StreamCursorRC_writePending(t, &cursor)) {
		StreamCursor_close(&cursor, t->alloc);
		RefPtr_dec(&stream);
		return;
	}

	Buffer kept = Buffer_createNull();

	err = Error_none();
	const Bool keptOk = StreamCursor_closeAndKeepCache(&cursor, t->alloc, &kept, &err);
	Test_assert(t, "closeAndKeepCache succeeds", keptOk);

	if (keptOk) {
		Test_assert(t, "Flush made one stream write", FailingStream_writes() == 1);
		Test_assert(t, "Kept cache is the cursor cache", Buffer_length(kept) == 128 * KIBI);
		Test_assert(t, "Cursor closed", !cursor.stream && !cursor.cacheData.ptr);

		Bool streamRead = StreamCursorRC_readTo(t, stream, 0, 200, check);
		Test_assert(t, "Stream read after close", streamRead);

		if (streamRead) {
			StreamPattern_assertRange(t, "Stream head is the flushed write", check, true, 0, 100);
			StreamPattern_assertRange(t, "Stream tail is the original", check + 100, false, 100, 100);
		}

		//A second call hits the cursor-gone path: flush rejects the NULL stream with NullPointer and
		// the fresh empty output buffer stays empty

		Buffer other = Buffer_createNull();

		err = Error_none();
		const Bool secondRejected = !StreamCursor_closeAndKeepCache(&cursor, t->alloc, &other, &err);
		const Bool secondGone = secondRejected && err.genericError == EGenericError_NullPointer && other.ptr == NULL;
		Test_assert(t, "Second call rejected", secondGone);

		Buffer_free(&kept, t->alloc);
	} else
		StreamCursor_close(&cursor, t->alloc);

	RefPtr_dec(&stream);
}

//A flush failure during closeAndKeepCache leaves the cursor open and the output empty; after the
// stream stops failing the retry succeeds.

static void Test_streamCursorCloseAndKeepCacheFlushFail(Test *t) {

	Test_setModule(t, "StreamCursor_closeAndKeepCache flush failure");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	Error err;

	if (!Test_assert(t, "Setup stream and cursor", StreamCursorRC_setup(t, &type, true, &stream, &cursor)))
		return;

	if (!StreamCursorRC_writePending(t, &cursor)) {
		StreamCursor_close(&cursor, t->alloc);
		RefPtr_dec(&stream);
		return;
	}

	//Arm the stream to fail the next (first) write

	FailingStream_arm(stream, 1);

	Buffer kept = Buffer_createNull();

	err = Error_none();
	const Bool keptOk = StreamCursor_closeAndKeepCache(&cursor, t->alloc, &kept, &err);
	Test_assert(t, "Flush failure propagates", !keptOk && err.genericError == EGenericError_InvalidState);
	Test_assert(t, "Armed write was reached", FailingStream_failed());
	Test_assert(t, "Output stays empty", kept.ptr == NULL);
	Test_assert(t, "Cursor stays open", cursor.stream != NULL);

	//Disarm and retry: the flush now succeeds and the cache is returned

	FailingStream_arm(stream, 0);

	err = Error_none();
	const Bool retryOk = StreamCursor_closeAndKeepCache(&cursor, t->alloc, &kept, &err);
	Test_assert(t, "Retry after disarm", retryOk);

	if (retryOk) {
		Test_assert(t, "Retry flushed one write", FailingStream_writes() == 1);
		Test_assert(t, "Retry kept the cache", Buffer_length(kept) == 128 * KIBI);
		Test_assert(t, "Retry closed the cursor", !cursor.stream);

		Buffer_free(&kept, t->alloc);
	} else
		StreamCursor_close(&cursor, t->alloc);

	RefPtr_dec(&stream);
}

//The resize allocation failure row: the failure propagates and the close afterwards stays safe.

static void Test_streamCursorResizeAllocFail(Test *t) {

	Test_setModule(t, "StreamCursor_resize alloc failure");

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	RefPtr *stream = NULL;
	StreamCursor cursor = { };
	Error err;

	const Allocator *realAlloc = t->alloc;

	const Allocator failing = {
		.ptr = (void*) &realAlloc,
		.alloc = StreamCursorRC_refuseAlloc,
		.free = StreamCursorRC_refuseFree
	};

	if (!Test_assert(t, "Setup stream and cursor", StreamCursorRC_setup(t, &type, false, &stream, &cursor)))
		return;

	err = Error_none();
	const Bool allocFailed = !StreamCursor_resize(&cursor, 192 * KIBI, true, &failing, &err);
	Test_assert(t, "Alloc failure propagates", allocFailed && err.genericError == EGenericError_OutOfMemory);

	StreamCursor_close(&cursor, t->alloc);
	RefPtr_dec(&stream);
}

extern "C" void Test_streamCursorResizeCache(Test *t) {

	StreamPattern_fill();

	Test_streamCursorResizeInvalid(t);
	Test_streamCursorResizeShrink(t);
	Test_streamCursorResizeGrow(t);
	Test_streamCursorResizeSameSize(t);
	Test_streamCursorCreateWithCache(t);
	Test_streamCursorCloseAndKeepCache(t);
	Test_streamCursorCloseAndKeepCacheFlushFail(t);
	Test_streamCursorResizeAllocFail(t);

	Test_setModule(t, NULL);
}
