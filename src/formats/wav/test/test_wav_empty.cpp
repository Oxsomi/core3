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

//formats/wav/test/test_wav_empty.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "test_wav_shared.h"
	#include "formats/wav/wav_file.h"
}}

using namespace oxc::c;

//input can be NULL, then only the headers are written and dataStart says where the data goes

static void writeEmptyChunk(Test *t, const C8 *name, const oxc::RefPtr<oxc::c::MemoryStream> *input, U64 inputOffset) {

	oxc::MemoryStreamType memTypes(t->alloc);
	oxc::RefPtr<oxc::c::MemoryStream> output;

	MemoryStreamRef *raw = NULL;

	if(!Test_assert(t, name, MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memTypes.type, &raw, &t->err)))
		return;

	output = oxc::RefPtr<oxc::c::MemoryStream>::adopt(raw);

	U64 dataStart = 0;
	const Bool written = WAV_write(
		output.handle(), input ? input->handle() : NULL, 0, inputOffset, 0, false, 44100, 16, true,
		input ? NULL : &dataStart, t->alloc, &t->err
	);

	Test_assert(t, name, written);

	WAVFile wav{};
	const Bool read = written && WAV_read(output.handle(), 0, 0, t->alloc, &wav, &t->err);
	Test_assert(t, name, read);
	Test_assert(t, name, !wav.dataLength);
	Test_assert(t, name, wav.fmt.frequency == 44100 && wav.fmt.stride == 16 && wav.fmt.channels == 1);

	if(!input)
		Test_assert(t, name, dataStart == 44 && RefPtr_data(output.handle(), OxStream)->size == 44);
}

extern "C" void Test_WAVWriteEmptyChunk(Test *t) {

	Test_setModule(t, "WAV write: empty data chunk");

	oxc::MemoryStreamType memTypes(t->alloc);
	oxc::RefPtr<oxc::c::MemoryStream> empty, filled;

	MemoryStreamRef *raw = NULL;

	if(Test_assert(t, "createEmpty", MemoryStream_create(0, EMemoryStreamFlags_IsWritable, &memTypes.type, &raw, &t->err))) {
		empty = oxc::RefPtr<oxc::c::MemoryStream>::adopt(raw);
		writeEmptyChunk(t, "emptyStream", &empty, 0);
	}

	raw = NULL;

	if(Test_assert(t, "createFilled", MemoryStream_create(16, EMemoryStreamFlags_IsWritable, &memTypes.type, &raw, &t->err))) {
		filled = oxc::RefPtr<oxc::c::MemoryStream>::adopt(raw);
		writeEmptyChunk(t, "streamEnd", &filled, 16);
	}

	writeEmptyChunk(t, "noStream", NULL, 0);
}

//A length near U64_MAX is refused by the input bounds check, not by the RIFF size limit

extern "C" void Test_WAVWriteHugeLength(Test *t) {

	Test_setModule(t, "WAV write: huge length refused");

	oxc::MemoryStreamType memTypes(t->alloc);
	oxc::RefPtr<oxc::c::MemoryStream> input, output;

	MemoryStreamRef *raw = NULL;

	if(!Test_assert(t, "createInput", MemoryStream_create(16, EMemoryStreamFlags_IsWritable, &memTypes.type, &raw, &t->err)))
		return;

	input = oxc::RefPtr<oxc::c::MemoryStream>::adopt(raw);
	raw = NULL;

	if(!Test_assert(t, "createOutput", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memTypes.type, &raw, &t->err)))
		return;

	output = oxc::RefPtr<oxc::c::MemoryStream>::adopt(raw);

	Error err = Error_none();
	const Bool written = WAV_write(
		output.handle(), input.handle(), 0, 4, U64_MAX, false, 44100, 16, true, NULL, t->alloc, &err
	);

	Test_assert(t, "hugeLengthRefused", !written && err.genericError == EGenericError_OutOfBounds && err.paramValue1 == 16 &&
		RefPtr_data(output.handle(), OxStream)->size == 0
	);
}
