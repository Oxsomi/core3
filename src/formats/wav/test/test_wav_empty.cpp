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
//WAV_write with an exhausted input stream and with a zero length dataOutput

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "test_wav_shared.h"
	#include "formats/wav/wav_file.h"
}}

using namespace oxc::c;

//Writes from in at off with streamLength 0 and reads the file back; every row names its behavior
static void writeEmptyChunk(Test *t, StreamRef *in, U64 off, const C8 *writeName, const C8 *readName) {

	const RefPtrType memType = MemoryStream_makeType(t->alloc);

	StreamRef *out = NULL;
	WAVFile wf{};
	Error err = Error_none();

	if(!Test_assert(t, "create output", MemoryStream_create(
		0, EMemoryStreamFlags_WriteResize, &memType, &out, &t->err
	)))
		return;

	Bool ok = WAV_write(out, in, 0, off, 0, false, 44100, 16, true, NULL, t->alloc, &err);

	if(!ok)
		Test_printPlatformCreateFail(&err);

	Test_assert(t, writeName, ok);

	if(ok) {

		Error rerr = Error_none();

		Test_assert(
			t, readName, WAV_read(out, 0, 0, t->alloc, &wf, &rerr) && wf.dataLength == 0 &&
			wf.fmt.frequency == 44100 && wf.fmt.stride == 16 && wf.fmt.channels == 1 &&
			wf.fmt.format == ERIFFAudioFormat_PCM
		);
	}

	RefPtr_dec(&out);
}

extern "C" void Test_WAVWriteEmptyChunk(Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "WAV write: empty data chunk");

	const RefPtrType memType = MemoryStream_makeType(t->alloc);

	//An input stream whose offset equals its size: an empty stream and the end of a filled one

	StreamRef *empty = NULL;

	if(!Test_assert(t, "create empty input", MemoryStream_create(
		0, EMemoryStreamFlags_IsWritable, &memType, &empty, &t->err
	)))
		return;

	writeEmptyChunk(t, empty, 0, "empty stream write", "empty chunk reads back");

	RefPtr_dec(&empty);

	U8 samples[16] = { 0 };

	StreamRef *filled = NULL;

	if(!Test_assert(t, "create filled input", MemoryStream_create(
		sizeof(samples), EMemoryStreamFlags_IsWritable, &memType, &filled, &t->err
	)))
		return;

	OxStream *s = RefPtr_data(filled, OxStream);

	Test_assert(t, "fill input", s->write(
		s, 0, sizeof(samples), Buffer_createRefConst(samples, sizeof(samples)), t->alloc, &t->err
	));

	writeEmptyChunk(t, filled, sizeof(samples), "stream end write", "stream end chunk reads back");

	RefPtr_dec(&filled);

	//The dataOutput path with a zero length never consults an input stream

	StreamRef *out = NULL;

	if(!Test_assert(t, "create data output", MemoryStream_create(
		0, EMemoryStreamFlags_WriteResize, &memType, &out, &t->err
	)))
		return;

	U64 dataOff = 0;
	Error err = Error_none();

	Bool ok = WAV_write(out, NULL, 0, 0, 0, false, 44100, 16, true, &dataOff, t->alloc, &err);

	if(!ok)
		Test_printPlatformCreateFail(&err);

	Test_assert(t, "dataOutput zero length write", ok);

	if(ok) {

		Test_assert(t, "data output after the header", dataOff == 44);
		Test_assert(t, "zero length data chunk", RefPtr_data(out, OxStream)->size == 44);

		WAVFile wf{};

		Test_assert(
			t, "zero length reads back", WAV_read(out, 0, 0, t->alloc, &wf, &t->err) &&
			wf.dataLength == 0 && wf.dataStart == 44
		);
	}

	RefPtr_dec(&out);
}
