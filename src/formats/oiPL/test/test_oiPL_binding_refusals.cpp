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
//Plus the PLFile_read refusal into a file made by PLFile_create, with a counting allocator.

#include <inttypes.h>
#include "types/math/vec4f.hpp"
#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiPL/pl_file.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/container/test/basic_alloc.h"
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

//A file made by PLFile_create owns its names storage, so a read into it has to be refused
// before it can overwrite the struct and leak that storage. The created file has to stay usable and freeable.
struct PLReadCreatedCount {
	I64 live;
};

static Bool plReadCreatedAlloc(void *ctx, U64 length, Buffer *output, Error *e_rr) {
	PLReadCreatedCount *count = static_cast<PLReadCreatedCount*>(ctx);
	const Bool ok = BasicAllocator_instance.alloc(BasicAllocator_instance.ptr, length, output, e_rr);

	if(ok)
		++count->live;
	return ok;
}

static void plReadCreatedFree(void *ctx, Buffer buf) {
	BasicAllocator_instance.free(BasicAllocator_instance.ptr, buf);
	--static_cast<PLReadCreatedCount*>(ctx)->live;
}

extern "C" void Test_PLReadIntoCreated(Test *t) {
	Test_setModule(t, "PLFile: a read into a created file is refused and leaves it usable");
	PLReadCreatedCount count{};
	const Allocator counted = { .ptr = &count, .alloc = plReadCreatedAlloc, .free = plReadCreatedFree };
	PLFile src{};
	StreamRef *stream = NULL;
	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	U64 writeOff = 0;
	PLFile created{};
	const DLEntryStream *streamsBefore = NULL;
	const CharString *stringsBefore = NULL;
	const U8 *cacheBefore = NULL;
	U64 readOff = 0;
	Error err = Error_none();
	Bool refused = false;
	Bool setup = true;

	setup &= Test_assert(t, "createSource", PLFile_create(EPLSettingsFlags_None, t->alloc, &src, &t->err));
	setup &= Test_assert(t, "finalizeSource", PLFile_finalize(&src, t->alloc, &t->err));
	setup &= Test_assert(t, "sourceStream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &stream, &t->err));
	setup &= Test_assert(t, "writeSource", PLFile_write(&src, t->alloc, stream, &writeOff, &t->err));

	if(!setup)
		goto clean;

	//The created output and the read into it

	if(!Test_assert(t, "createOutput", PLFile_create(EPLSettingsFlags_None, &counted, &created, &t->err)))
		goto clean;

	streamsBefore = created.names.entryStreams.ptr;
	stringsBefore = created.names.entryStrings.ptr;
	cacheBefore = created.names.cache.ptr;
	refused =
		!PLFile_read(stream, &readOff, false, &counted, &created, &err) &&
		err.genericError == EGenericError_InvalidOperation && err.paramId == 0 && err.errorSubId == 1;

	if(!Test_assert(t, "readRefused", refused)) {
		//The red run saves the leak: how many allocations the accepted read left standing
		CharString report = CharString_createNull();

		if(CharString_format(&counted, &report, NULL, "live allocations standing after the read: %" PRIi64, count.live)) {
			Test_print(t, report.ptr);
			CharString_free(&report, &counted);
		}
	}

	Test_assert(t, "createdUntouched",
		created.names.entryStreams.ptr == streamsBefore &&
		created.names.entryStrings.ptr == stringsBefore &&
		created.names.cache.ptr == cacheBefore
	);

	//The caller frees the created file; every allocation it made has to be back
	PLFile_free(&created, &counted);
	Test_assert(t, "liveZeroAfterFree", count.live == 0);

clean:
	PLFile_free(&src, t->alloc);
	RefPtr_dec(&stream);
}
