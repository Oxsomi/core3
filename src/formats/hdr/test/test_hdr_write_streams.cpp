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

//formats/hdr/test/test_hdr_write_streams.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/hdr/hdr_file.h"
	#include "types/container/memory_stream.h"
	#include "types/container/container_types.h"
}}

using namespace oxc::c;

//A stream over caller bytes has no write callback unless IsWritable is set, which is the state the
// writer must refuse instead of dereferencing the NULL.

static void fillPattern(U8 *dst, U64 len) {
	for(U64 i = 0; i < len; ++i)
		dst[i] = (U8) (i + 1);
}

static Bool untouched(U64 len, const U8 *pattern, const Buffer &buf) {
	return Buffer_eq(Buffer_createRefConst(pattern, len), buf);
}

//One refusal of HDR_write or HDR_writeExposed. Every refusal in this file is an invalid parameter.

static void expectRefused(
	Test *t,
	const C8 *name,
	StreamRef *output,
	StreamRef *input,
	Bool exposed,
	U32 paramId,
	U32 subId
) {

	Error e = Error_none();
	U64 off = 0;

	const Bool ok = exposed ?
		HDR_writeExposed(output, &off, EHDRWriteFlags_None, 2, 2, 1, t->alloc, input, 0, &e) :
		HDR_write(output, &off, EHDRWriteFlags_None, 2, 2, t->alloc, input, 0, &e);

	const Bool refused = !ok && e.genericError == EGenericError_InvalidParameter &&
		e.paramId == paramId && e.errorSubId == subId;

	Test_assert(t, name, refused);
}

extern "C" void Test_HDRWriteStreams(Test *t) {

	Test_setModule(t, "HDR write: stream refusals");

	oxc::MemoryStreamType types(t->alloc);

	U8 outPattern[64];
	fillPattern(outPattern, sizeof(outPattern));

	//The output the writer refuses: a stream over caller bytes without IsWritable.
	oxc::Buffer unwritableOutBytes(*t->alloc);
	oxc::MemoryStream unwritableOut;

	//The input rows need a writable output, so the refusal lands on the input and not on the output.
	U8 writableOutBuf[sizeof(outPattern)];
	fillPattern(writableOutBuf, sizeof(writableOutBuf));
	Buffer writableOutSrc = Buffer_createRef(writableOutBuf, sizeof(writableOutBuf));
	const Buffer writableOutView = Buffer_createRef(writableOutBuf, sizeof(writableOutBuf));
	oxc::RefPtr<MemoryStream> writableOut;

	//A RefPtr of a type that is not a stream: the writer must refuse it before it reads any data.
	oxc::RefPtr<MemoryStream> notStream;

	//The inputs: readable bytes, and one stream whose read callback the test removes.
	oxc::Buffer inBytes(*t->alloc);
	oxc::MemoryStream goodIn, unreadableIn;

	Error e = Error_none();
	RefPtr *rawWritable = NULL, *rawFake = NULL;

	//The stream type carries the stream's size and free; only the type id says it is not a stream.
	oxc::MemoryStreamType notStreamType(t->alloc);
	notStreamType.type.typeId = (TypeId) 0xDEAD;

	if (
		!unwritableOutBytes.createEmptyBytes(sizeof(outPattern), &e) ||
		!Buffer_memcpy(unwritableOutBytes.handle(), Buffer_createRefConst(outPattern, sizeof(outPattern))) ||
		!oxc::MemoryStream::fromBufferRegion(unwritableOutBytes, types, unwritableOut, 0, 0, &e) ||
		!MemoryStream_createFromBuffer(
			&writableOutSrc, EMemoryStreamFlags_IsWritable,
			&types.type, (MemoryStreamRef**) &rawWritable, &e
		) ||
		!RefPtr_create(&notStreamType.type, &rawFake, &e) ||
		!inBytes.createEmptyBytes(sizeof(outPattern), &e) ||
		!Buffer_memcpy(inBytes.handle(), Buffer_createRefConst(outPattern, sizeof(outPattern))) ||
		!oxc::MemoryStream::fromBufferRegion(inBytes, types, goodIn, 0, 0, &e) ||
		!oxc::MemoryStream::fromBufferRegion(inBytes, types, unreadableIn, 0, 0, &e)
	) {
		Test_assert(t, "setup", false);
		goto clean;
	}

	writableOut = oxc::RefPtr<MemoryStream>::adopt(rawWritable);
	notStream = oxc::RefPtr<MemoryStream>::adopt(rawFake);

	//MemoryStream always sets read, so the test takes it out to reach the writer's readable check.

	unreadableIn.data()->parent.read = NULL;

	expectRefused(t, "unwritable output refused", unwritableOut.handle(), goodIn.handle(), false, 0, 2);
	expectRefused(t, "unwritable output exposed refused", unwritableOut.handle(), goodIn.handle(), true, 0, 2);
	expectRefused(t, "non-stream output refused", notStream.handle(), goodIn.handle(), false, 0, 1);
	expectRefused(t, "non-stream input refused", writableOut.handle(), notStream.handle(), false, 7, 0);
	expectRefused(t, "unreadable input refused", writableOut.handle(), unreadableIn.handle(), false, 7, 1);

	Test_assert(t, "unwritable output untouched", untouched(sizeof(outPattern), outPattern, unwritableOutBytes.handle()));
	Test_assert(t, "writable output untouched", untouched(sizeof(writableOutBuf), writableOutBuf, writableOutView));

clean:
	;
}
