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

//types/container/test/test_types_container_stream_write_dispatch.cpp
//Stream_write dispatch rows: NULL and readonly streams, delegation, grow-or-error, offset overflow, length zero, failing write.

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_stream.h"
	#include "types/container/test/stream_pattern.h"
	#include "types/container/memory_stream.h"
	#include "types/container/buffer.h"
}}

//This TU drives the C Stream API directly (the oxc::MemoryStream wrapper is deliberately not used), so the whole
// oxc::c namespace is brought in unqualified.
using namespace oxc::c;

extern "C" void Test_streamWriteDispatch(Test *t) {

	Test_setModule(t, "Stream_write dispatch");

	StreamPattern_fill();

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	U8 check[120];
	Error err;

	//A NULL stream is rejected

	err = Error_none();
	const Bool nullRejected = !Stream_write(NULL, 0, 10, Buffer_createRefConst(StreamPattern_sourceQ, 10), t->alloc, &err);
	Test_assert(t, "NULL stream rejected", nullRejected && err.genericError == EGenericError_NullPointer);

	//A stream without a write function is rejected

	RefPtr *roStream = NULL;

	const Bool roCreated = MemoryStream_create(64, EMemoryStreamFlags_None, &type, &roStream, &t->err);
	Test_assert(t, "Create readonly stream", roCreated);

	if (roCreated) {
		const Buffer roSrc = Buffer_createRefConst(StreamPattern_sourceQ, 10);

		err = Error_none();
		const Bool roRejected = !Stream_write(RefPtr_data(roStream, OxStream), 0, 10, roSrc, t->alloc, &err);
		Test_assert(t, "Readonly stream rejected", roRejected && err.genericError == EGenericError_NullPointer);

		RefPtr_dec(&roStream);
	}

	//Delegation: a write lands in the stream at the right offset

	RefPtr *stream = NULL;

	const Bool streamCreated = MemoryStream_create(100, EMemoryStreamFlags_WriteResize, &type, &stream, &t->err);
	Test_assert(t, "Create writable stream", streamCreated);

	if (streamCreated) {
		OxStream *s = RefPtr_data(stream, OxStream);
		const Buffer src = Buffer_createRefConst(StreamPattern_sourceQ, 50);

		err = Error_none();
		const Bool delegated = Stream_write(s, 10, 50, src, t->alloc, &err);
		Test_assert(t, "Delegated write", delegated);

		Bool readBack = Stream_read(s, 10, 50, Buffer_createRef(check, 50), t->alloc, &t->err);
		Test_assert(t, "Read back delegated write", readBack);

		if (readBack)
			StreamPattern_assertRange(t, "Delegated data", check, true, 0, 50);

		RefPtr_dec(&stream);
	}

	//A resizable stream grows to fit a write past its end

	RefPtr *growStream = NULL;

	const Bool growCreated = MemoryStream_create(100, EMemoryStreamFlags_WriteResize, &type, &growStream, &t->err);
	Test_assert(t, "Create grow stream", growCreated);

	if (growCreated) {
		OxStream *s = RefPtr_data(growStream, OxStream);
		const Buffer src = Buffer_createRefConst(StreamPattern_sourceQ, 20);

		err = Error_none();
		const Bool grew = Stream_write(s, 90, 20, src, t->alloc, &err);
		Test_assert(t, "Grow write", grew);
		Test_assert(t, "Grow write size", s->size == 110);

		Bool readBack = Stream_read(s, 90, 20, Buffer_createRef(check, 20), t->alloc, &t->err);
		Test_assert(t, "Read back grown write", readBack);

		if (readBack)
			StreamPattern_assertRange(t, "Grown data", check, true, 0, 20);

		RefPtr_dec(&growStream);
	}

	//An exact fit write at the end of a fixed stream succeeds; one byte past the end is refused and
	// the refused write carries different bytes, so the read back proves the output is untouched

	RefPtr *fixedStream = NULL;

	const Bool fixedCreated = MemoryStream_create(100, EMemoryStreamFlags_IsWritable, &type, &fixedStream, &t->err);
	Test_assert(t, "Create fixed stream", fixedCreated);

	if (fixedCreated) {
		OxStream *s = RefPtr_data(fixedStream, OxStream);
		const Buffer exactSrc = Buffer_createRefConst(StreamPattern_sourceQ, 20);
		const Buffer refuseSrc = Buffer_createRefConst(StreamPattern_sourceP, 20);

		err = Error_none();
		const Bool exact = Stream_write(s, 80, 20, exactSrc, t->alloc, &err);
		Test_assert(t, "Exact fit write", exact);

		err = Error_none();
		const Bool fixedRejected = !Stream_write(s, 90, 20, refuseSrc, t->alloc, &err);
		Test_assert(
			t, "Fixed write past end rejected",
			fixedRejected && err.genericError == EGenericError_UnsupportedOperation
		);

		Bool readBack = Stream_read(s, 80, 20, Buffer_createRef(check, 20), t->alloc, &t->err);
		Test_assert(t, "Read back exact fit write", readBack);

		if (readBack)
			StreamPattern_assertRange(t, "Exact fit data untouched after refusal", check, true, 0, 20);

		RefPtr_dec(&fixedStream);
	}

	//An offset beyond 48 bits is rejected before any bounds logic, and the last representable
	// offset is rejected by the bounds check itself

	RefPtr *bigStream = NULL;

	const Bool bigCreated = MemoryStream_create(64, EMemoryStreamFlags_WriteResize, &type, &bigStream, &t->err);
	Test_assert(t, "Create stream for overflow", bigCreated);

	if (bigCreated) {
		OxStream *s = RefPtr_data(bigStream, OxStream);
		const Buffer src = Buffer_createRefConst(StreamPattern_sourceQ, 10);

		err = Error_none();
		const Bool bigRejected = !Stream_write(RefPtr_data(bigStream, OxStream), (U64) 1 << 48, 10, src, t->alloc, &err);
		Test_assert(t, "48 bit overflow rejected", bigRejected && err.genericError == EGenericError_OutOfBounds);

		err = Error_none();
		const Bool edgeRejected = !Stream_write(s, U64_MAX >> 16, 10, src, t->alloc, &err);
		Test_assert(t, "Last representable offset rejected", edgeRejected && err.genericError == EGenericError_OutOfBounds);

		RefPtr_dec(&bigStream);
	}

	//A length of zero writes the whole source buffer

	RefPtr *zeroStream = NULL;

	const Bool zeroCreated = MemoryStream_create(64, EMemoryStreamFlags_WriteResize, &type, &zeroStream, &t->err);
	Test_assert(t, "Create stream for zero length", zeroCreated);

	if (zeroCreated) {
		OxStream *s = RefPtr_data(zeroStream, OxStream);
		const Buffer src = Buffer_createRefConst(StreamPattern_sourceQ, 50);

		err = Error_none();
		const Bool zeroWritten = Stream_write(s, 0, 0, src, t->alloc, &err);
		Test_assert(t, "Zero length write", zeroWritten);

		Bool readBack = Stream_read(s, 0, 50, Buffer_createRef(check, 50), t->alloc, &t->err);
		Test_assert(t, "Read back zero length write", readBack);

		if (readBack)
			StreamPattern_assertRange(t, "Zero length wrote whole buffer", check, true, 0, 50);

		RefPtr_dec(&zeroStream);
	}

	//A failing write propagates its error and sets e_rr

	RefPtr *failStream = NULL;

	const Bool failCreated = MemoryStream_create(64, EMemoryStreamFlags_WriteResize, &type, &failStream, &t->err);
	Test_assert(t, "Create failing stream", failCreated);

	if (failCreated) {
		FailingStream_arm(failStream, 1);

		const Buffer src = Buffer_createRefConst(StreamPattern_sourceQ, 20);

		err = Error_none();
		const Bool failed = !Stream_write(RefPtr_data(failStream, OxStream), 0, 20, src, t->alloc, &err);
		Test_assert(t, "Failing write rejected", failed && err.genericError == EGenericError_InvalidState);
		Test_assert(t, "Armed write was reached", FailingStream_failed());

		RefPtr_dec(&failStream);
	}
}
