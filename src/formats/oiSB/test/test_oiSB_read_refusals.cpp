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

//formats/oiSB/test/test_oiSB_read_refusals.cpp

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiSB/sb_file.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Copies the file, patches one byte or appends trailing zero bytes, reads it back and returns the read result

static Bool Test_sbReadPatched(Test *t, const Buffer file, U64 off, U8 value, U64 extra, Error *err) {

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	const U64 size = Buffer_length(file);
	U64 ro = 0;
	Buffer copy = Buffer_createNull();
	StreamRef *stream = NULL;
	SBFile result{};
	Bool ok = false;

	if(!Test_assert(t, "copy", Buffer_createEmptyBytes(size + extra, t->alloc, &copy, &t->err)))
		return false;

	Buffer_memcpy(Buffer_createRef(copy.ptrNonConst, size), Buffer_createRefConst(file.ptr, size));

	if(off != U64_MAX)
		copy.ptrNonConst[off] = value;

	if(!Test_assert(t, "stream", MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(copy.ptr, size + extra), 0, 0, EMemoryStreamFlags_None, &memType, &stream, &t->err
	)))
		goto clean;

	ok = SBFile_read(stream, &ro, false, t->alloc, &result, err);

clean:
	RefPtr_dec(&stream);
	Buffer_free(&copy, t->alloc);
	SBFile_free(&result, t->alloc);

	return ok;
}

//Header: magic 0, version 4, arrays 6, vars 10; the SBVar at 16: structId 16, offset 20, type 24; names oiDL flags 33

static const struct {
	const C8 *name;
	U64 off;
	U8 value;
	U64 extra;
	EGenericError g;
	U32 p, s;
} rows[] = {
	{ "bad magic", 0, 0, 0, EGenericError_InvalidState, 0, 0 },
	{ "bad version", 4, 0, 0, EGenericError_InvalidState, 0, 1 },
	{ "arrays bound", 7, 0x80, 0, EGenericError_InvalidState, 0, 2 },
	{ "type and structId", 16, 0, 0, EGenericError_InvalidState, 0, 3 },
	{ "neither type nor structId", 24, 0, 0, EGenericError_InvalidState, 0, 4 },
	{ "names DL type", 33, 0, 0, EGenericError_InvalidParameter, 0, 1 },
	{ "extra data", U64_MAX, 0, 16, EGenericError_InvalidState, 0, 5 },
};

extern "C" void Test_SBFileReadRefusals(Test *t) {

	Test_setModule(t, "SBFile_read refusal ids");

	const RefPtrType memType = MemoryStream_makeType(t->alloc);
	SBFile src{};
	StreamRef *stream = NULL;
	Buffer file = Buffer_createNull();
	U64 off = 0;
	const MemoryStream *ms = NULL;
	U64 size = 0;

	if(!Test_assert(t, "create", SBFile_create(ESBSettingsFlags_None, 32, t->alloc, &src, &t->err)))
		return;

	CharString name = CharString_createRefCStrConst("a");

	if(!Test_assert(t, "add", SBFile_addVariableAsType(
		&src, &name, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err
	)))
		goto clean;

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &stream, &t->err)))
		goto clean;

	if(!Test_assert(t, "write", SBFile_write(&src, t->alloc, stream, &off, &t->err)))
		goto clean;

	ms = RefPtr_data(stream, MemoryStream);
	size = ms->parent.size;
	if(!Test_assert(t, "copy", Buffer_createEmptyBytes(size, t->alloc, &file, &t->err)))
		goto clean;

	Buffer_memcpy(Buffer_createRef(file.ptrNonConst, size), Buffer_createRefConst(ms->data.ptr, size));

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
		Error err = Error_none();
		Test_assert(t, rows[i].name, !Test_sbReadPatched(t, file, rows[i].off, rows[i].value, rows[i].extra, &err) &&
			err.genericError == rows[i].g && err.paramId == rows[i].p && err.errorSubId == rows[i].s
		);
	}

	//ESBType_name must safely return "" for out-of-range enum values

	{
		const C8 *hi = ESBType_name((ESBType) 256);
		const C8 *neg = ESBType_name((ESBType) -1);
		Test_assert(t, "ESBType_name OOB returns empty", hi && !hi[0] && neg && !neg[0]);
	}

	//SBFile_combine must deduplicate unflattened ND arrays and validate malformed indices

	{
		SBFile flat{}, nd{}, ab{}, ba{}, roundTrip{}, bad{};
		StreamRef *rtStream = NULL;
		const U32 d1[1] = { 9 }, d2[2] = { 3, 3 };
		ListU32 flatArr0{}, flatArr1{}, ndArr0{}, ndArr1{};
		U64 rtOff = 0, rtReadOff = 0;

		if (
			ListU32_createRefConst(d1, 1, &flatArr0, &t->err) &&
			ListU32_createRefConst(d1, 1, &flatArr1, &t->err) &&
			ListU32_createRefConst(d2, 2, &ndArr0, &t->err) &&
			ListU32_createRefConst(d2, 2, &ndArr1, &t->err) &&
			SBFile_create(ESBSettingsFlags_None, 512, t->alloc, &flat, &t->err) &&
			SBFile_create(ESBSettingsFlags_None, 512, t->alloc, &nd, &t->err)
		) {
			CharString m0a = CharString_createRefCStrConst("m0"), m1a = CharString_createRefCStrConst("m1");
			CharString m0b = CharString_createRefCStrConst("m0"), m1b = CharString_createRefCStrConst("m1");

			const Bool built =
				SBFile_addVariableAsType(
					&flat, &m0a, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, &flatArr0, t->alloc, &t->err
				) &&
				SBFile_addVariableAsType(
					&flat, &m1a, 160, U16_MAX, ESBType_F32, ESBVarFlag_None, &flatArr1, t->alloc, &t->err
				) &&
				SBFile_addVariableAsType(
					&nd, &m0b, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, &ndArr0, t->alloc, &t->err
				) &&
				SBFile_addVariableAsType(
					&nd, &m1b, 160, U16_MAX, ESBType_F32, ESBVarFlag_None, &ndArr1, t->alloc, &t->err
				);

			if(Test_assert(t, "build flat and nd", built)) {
				Test_assert(t, "combine flat+nd", SBFile_combine(&flat, &nd, t->alloc, &ab, &t->err));
				Test_assert(t, "combine nd+flat", SBFile_combine(&nd, &flat, t->alloc, &ba, &t->err));
				Test_assert(t, "dedup unflattened arrays", ab.arrays.length == 1 && SBFile_equals(&ab, &ba));

				if (
					MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &memType, &rtStream, &t->err) &&
					SBFile_write(&ab, t->alloc, rtStream, &rtOff, &t->err) &&
					SBFile_read(rtStream, &rtReadOff, false, t->alloc, &roundTrip, &t->err)
				)
					Test_assert(t, "combine roundtrip hash matches",
						SBFile_equals(&ab, &roundTrip) && ab.hash == roundTrip.hash
					);

				else Test_assert(t, "combine roundtrip", false);

				//Malformed parentId / arrayId / truncated names must be refused cleanly
				nd.vars.ptrNonConst[0].parentId = 0;
				Test_assert(t, "combine rejects OOB parentId", !SBFile_combine(&flat, &nd, t->alloc, &bad, NULL));
				nd.vars.ptrNonConst[0].parentId = U16_MAX;

				nd.vars.ptrNonConst[0].arrayDimOrArrayId = (U16) (0x8000 | 99);
				Test_assert(t, "combine rejects OOB arrayId", !SBFile_combine(&flat, &nd, t->alloc, &bad, NULL));
				nd.vars.ptrNonConst[0].arrayDimOrArrayId = (U16) 0x8000;

				const U64 savedNames = nd.names.entryStrings.length;
				nd.names.entryStrings.length = 0;
				Test_assert(t, "combine rejects truncated names", !SBFile_combine(&flat, &nd, t->alloc, &bad, NULL));
				nd.names.entryStrings.length = savedNames;
			}
		}

		RefPtr_dec(&rtStream);
		SBFile_free(&bad, t->alloc);
		SBFile_free(&roundTrip, t->alloc);
		SBFile_free(&ba, t->alloc);
		SBFile_free(&ab, t->alloc);
		SBFile_free(&nd, t->alloc);
		SBFile_free(&flat, t->alloc);
	}

clean:
	SBFile_free(&src, t->alloc);
	RefPtr_dec(&stream);
	Buffer_free(&file, t->alloc);
}
