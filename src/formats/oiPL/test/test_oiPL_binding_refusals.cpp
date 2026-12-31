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
#include "types/container/ref_ptr.hpp"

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

	PLFile pl = {};
	Error err = Error_none();
	U64 off = U64_MAX - 8;

	if(Test_assert(t, "plCreateForOverflow", PLFile_create(EPLSettingsFlags_None, t->alloc, &pl, &t->err))) {

		Test_assert(t, "plWriteOffsetOverflow",
			!PLFile_write(&pl, t->alloc, NULL, &off, &err) &&
			err.genericError == EGenericError_Overflow &&
			off == U64_MAX - 8
		);

		const RefPtrType badType = {
			.typeId = (TypeId) 0xBEEF,
			.lengthAndAlignment = RefPtrType_pack(1, 1),
			.alloc = t->alloc,
			.freeInvoke = [](void *, const void *) {}
		};

		RefPtr *badRef = NULL;
		off = 0;
		err = Error_none();

		if(Test_assert(t, "badRefCreate", RefPtr_create(&badType, &badRef, &t->err))) {

			Test_assert(t, "plWriteRejectsNonStreamRefPtr",
				!PLFile_write(&pl, t->alloc, badRef, &off, &err) &&
				err.genericError == EGenericError_InvalidParameter &&
				!off
			);

			RefPtr_dec(&badRef);
		}

		PLFile_free(&pl, t->alloc);
	}
}
