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

//formats/oiPL/test/test_oiPL_binding_refusals.cpp

//One table of PLDescriptorBinding_validate refusals; each row asserts genericError, paramId and errorSubId.

#include "types/math/vec4f.hpp"

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiPL/pl_file.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

struct PLBindingRefusalRow {
	const C8 *name;
	void (*edit)(PLDescriptorBinding &b);
	U64 nameCount;
	U64 samplerCount;
	U32 errorSubId;
};

static void assertRefusal(Test *t, const PLBindingRefusalRow &row, const PLDescriptorBinding &valid) {
	PLDescriptorBinding b = valid;
	row.edit(b);

	Error err = Error_none();
	Bool ok = PLDescriptorBinding_validate(&b, row.nameCount, row.samplerCount, false, &err);

	Test_assert(t, row.name,
		!ok && err.genericError == EGenericError_InvalidState &&
		err.paramId == 0 && err.errorSubId == row.errorSubId
	);
}

extern "C" void Test_PLBindingRefusals(Test *t) {

	Test_setModule(t, "PLFile: each binding refusal names its own sub id");

	PLDescriptorBinding valid{};
	valid.registerType = EGfxRegisterType_Texture2D;
	valid.count = 1;
	valid.bindings = GfxBindings_dummy();
	valid.visibility = 1;
	valid.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Supplied);
	valid.bindings.arr[EGfxBinaryType_SPIRV] = GfxBinding{ .space = 0, .binding = 0 };

	PLBindingRefusalRow rows[] = {

		{ "unknownBits", [](PLDescriptorBinding &b) { b.registerType = 0x80; }, U64_MAX, U64_MAX, 0 },

		{ "arrayFlagOnSampler",
			[](PLDescriptorBinding &b) { b.registerType = EGfxRegisterType_Sampler | EGfxRegisterType_IsArray; },
			U64_MAX, U64_MAX, 1
		},

		{ "sourceUnknown",
			[](PLDescriptorBinding &b) {
				b.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Count);
			},
			U64_MAX, U64_MAX, 2
		},

		{ "paddingSet", [](PLDescriptorBinding &b) { b.padding = 1; }, U64_MAX, U64_MAX, 3 },

		{ "nameOutOfBounds",
			[](PLDescriptorBinding &b) { b.name24_source8 = PLDescriptorBinding_pack(5, EPLSource_Supplied); },
			2, U64_MAX, 4
		},

		{ "halfPair",
			[](PLDescriptorBinding &b) { b.bindings.arr[EGfxBinaryType_SPIRV].binding = U32_MAX; },
			U64_MAX, U64_MAX, 5
		},

		{ "noPairAtAll", [](PLDescriptorBinding &b) { b.bindings = GfxBindings_dummy(); }, U64_MAX, U64_MAX, 7 },

		{ "cbSizeZero",
			[](PLDescriptorBinding &b) { b.registerType = EGfxRegisterType_ConstantBuffer; },
			U64_MAX, U64_MAX, 10
		},

		{ "cbSizeAboveLimit",
			[](PLDescriptorBinding &b) {
				b.registerType = EGfxRegisterType_ConstantBuffer;
				b.strideOrLength = (U32) (64 * KIBI + 1);
			},
			U64_MAX, U64_MAX, 10
		},

		{ "structuredStrideZero",
			[](PLDescriptorBinding &b) { b.registerType = EGfxRegisterType_StructuredBuffer; },
			U64_MAX, U64_MAX, 11
		},

		{ "samplerIdPastPool",
			[](PLDescriptorBinding &b) { b.registerType = EGfxRegisterType_Sampler; b.samplerId = 3; },
			U64_MAX, 2, 12
		}
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		assertRefusal(t, rows[i], valid);

	PLDescriptorBinding cb = valid;
	cb.registerType = EGfxRegisterType_ConstantBuffer;
	cb.strideOrLength = (U32) (64 * KIBI);
	Test_assert(t, "cbSizeExactFit", PLDescriptorBinding_validate(&cb, U64_MAX, U64_MAX, false, NULL));
}

//The writer refuses names its reader would refuse, before any byte is written.
//Names of 32768 encoded bytes or more, and name sets oiDL cannot fully load, are refused; 32767-byte names still round trip.

static Bool PLWriteName_addBinding(Test *t, PLFile *pl) {

	PLDescriptorBinding texture{};
	texture.registerType = EGfxRegisterType_Texture2D;
	texture.count = 1;
	texture.bindings = GfxBindings_dummy();
	texture.visibility = 1;
	texture.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Supplied);
	texture.bindings.arr[EGfxBinaryType_SPIRV] = GfxBinding{ .space = 0, .binding = 0 };

	return ListPLDescriptorBinding_pushBack(&pl->bindings, texture, t->alloc, &t->err);
}

//Build a PLFile holding the given names plus one valid binding, so a write refusal is not another error
static Bool PLWriteName_build(Test *t, PLFile *pl, CharString *names, U64 count) {

	if(!Test_assert(t, "create", PLFile_create(EPLSettingsFlags_None, t->alloc, pl, &t->err)))
		return false;

	U32 id = U32_MAX;

	for(U64 i = 0; i < count; ++i)
		if(!Test_assert(t, "addString", PLFile_addString(pl, &names[i], t->alloc, &id, &t->err)))
			return false;

	return PLWriteName_addBinding(t, pl);
}

static void PLWriteName_refuse(Test *t, const C8 *row, PLFile *pl, U32 paramId, U32 errorSubId) {

	U64 off = 16;
	Error err = Error_none();
	const Bool ok = PLFile_write(pl, t->alloc, NULL, &off, &err);

	Test_assert(t, row,
		!ok && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == paramId && err.errorSubId == errorSubId && off == 16
	);
}

static void PLWriteName_refuseStream(Test *t, const C8 *row, PLFile *pl, U32 paramId, U32 errorSubId) {

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *stream = NULL;

	if(!Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		return;

	U64 off = 16;
	Error err = Error_none();
	const Bool ok = PLFile_write(pl, t->alloc, stream, &off, &err);
	const U64 size = RefPtr_data(stream, OxStream)->size;

	RefPtr_dec(&stream);

	Test_assert(t, row,
		!ok && err.genericError == EGenericError_InvalidParameter &&
		err.paramId == paramId && err.errorSubId == errorSubId && off == 16 && size == 0
	);
}

extern "C" void Test_PLWriteNameLimits(Test *t) {

	Test_setModule(t, "PLFile: the writer refuses the names the reader refuses");

	//C++ refuses a goto that crosses a declaration, so every local is declared up front

	C8 longName[32768];
	C8 shortName[32767];
	C8 multiName[32768];
	C8 manyName[32767];
	CharString entry = CharString_createNull();
	PLFile pl{};
	PLFile readBack{};
	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *stream = NULL;
	U64 off = 0;
	U64 readOff = 0;
	Bool manyAdded = true;

	for(U64 i = 0; i < sizeof(longName); ++i)
		longName[i] = 'a';

	for(U64 i = 0; i < sizeof(shortName); ++i)
		shortName[i] = 'b';

	for(U64 i = 0; i < sizeof(multiName); i += 2) {
		multiName[i] = (C8) 0xC3;
		multiName[i + 1] = (C8) 0xA9;
	}

	//A name of 32768 encoded bytes is refused, size mode and into a stream, before any byte is written

	entry = CharString_createRefSizedConst(longName, sizeof(longName), false);

	if(!Test_assert(t, "build long", PLWriteName_build(t, &pl, &entry, 1)))
		goto clean;

	PLWriteName_refuse(t, "name32768RefusedSize", &pl, 1, 0);
	PLWriteName_refuseStream(t, "name32768RefusedStream", &pl, 1, 0);

	PLFile_free(&pl, t->alloc);

	//A name of 32767 encoded bytes is under the limit and has to round trip

	entry = CharString_createRefSizedConst(shortName, sizeof(shortName), false);

	if(!Test_assert(t, "build short", PLWriteName_build(t, &pl, &entry, 1)))
		goto clean;

	if(!Test_assert(t, "stream short", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err)))
		goto clean;

	off = 0;

	if(!Test_assert(t, "write short", PLFile_write(&pl, t->alloc, stream, &off, &t->err)))
		goto clean;

	PLFile_free(&pl, t->alloc);

	if(Test_assert(t, "read short", PLFile_read(stream, &readOff, false, t->alloc, &readBack, &t->err))) {

		Test_assert(t, "name32767WritesAndReadsBack",
			readBack.names.entryStrings.length == 1 &&
			CharString_length(readBack.names.entryStrings.ptr[0]) == 32767
		);

		PLFile_free(&readBack, t->alloc);
	}

	RefPtr_dec(&stream);

	//The cap counts encoded bytes: 16384 two-byte code points are 32768 bytes and refused

	entry = CharString_createRefSizedConst(multiName, sizeof(multiName), false);

	if(!Test_assert(t, "build multi", PLWriteName_build(t, &pl, &entry, 1)))
		goto clean;

	PLWriteName_refuse(t, "multiByteName32768BytesRefused", &pl, 1, 0);

	PLFile_free(&pl, t->alloc);

	//Many legal names that together exceed the small-entry cache are refused as a set

	if(!Test_assert(t, "create many", PLFile_create(EPLSettingsFlags_None, t->alloc, &pl, &t->err)))
		goto clean;

	for(U64 i = 0; i < 33 && manyAdded; ++i) {

		U32 id = U32_MAX;

		for(U64 j = 0; j < sizeof(manyName); ++j)
			manyName[j] = 'x';

		manyName[0] = (C8) ('A' + i % 26);
		manyName[1] = (C8) ('A' + i / 26);

		entry = CharString_createRefSizedConst(manyName, sizeof(manyName), false);

		manyAdded = PLFile_addString(&pl, &entry, t->alloc, &id, &t->err);
	}

	Test_assert(t, "addString many", manyAdded);

	if(!manyAdded)
		goto clean;

	if(!Test_assert(t, "binding many", PLWriteName_addBinding(t, &pl)))
		goto clean;

	Test_assert(t, "manyNamesPastCache", !DLFile_canReadFullyLoaded(&pl.names));

	PLWriteName_refuse(t, "manyNamesPastCacheRefused", &pl, 2, 0);

	PLFile_free(&pl, t->alloc);

clean:
	PLFile_free(&pl, t->alloc);
}
