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

//formats/oiSB/test/test_oiSB_variable_reasons.cpp

#include "types/container/string.hpp"
#include <stdlib.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/oiSB/sb_file.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/test/basic_alloc.h"
}}

using namespace oxc::c;

typedef struct SBRefusalRow {
	const C8 *name;
	Bool (*call)(Test *t, SBFile *sb, Error *e);
	EGenericError kind;
	U32 paramId;
	U32 subId;
} SBRefusalRow;

//Each refusal site of SBFile_addVariableAsType and SBFile_addVariableAsStruct the other tests don't reach
static const SBRefusalRow refusals[] = {
	{ "asTypeOffsetNotSelfAligned",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			CharString name = CharString_createRefCStrConst("a");
			return SBFile_addVariableAsType(sb, &name, 2, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, e);
		},
		EGenericError_InvalidParameter, 5, 1
	},
	{ "asTypeOffsetSpans",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			CharString name = CharString_createRefCStrConst("a");
			return SBFile_addVariableAsType(sb, &name, 4, U16_MAX, ESBType_F32x4, ESBVarFlag_None, NULL, t->alloc, e);
		},
		EGenericError_InvalidParameter, 5, 2
	},
	{ "asStructFlagInvalid",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			CharString name = CharString_createRefCStrConst("a");
			return SBFile_addVariableAsStruct(sb, &name, 16, U16_MAX, 0, ESBVarFlag_Invalid, NULL, t->alloc, e);
		},
		EGenericError_InvalidParameter, 5, 3
	},

	{ "asStructNameTooLong",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			C8 longName[130];

			for(U32 i = 0; i < 129; ++i)
				longName[i] = 'a';

			longName[129] = '\0';
			CharString name = CharString_createRefCStrConst(longName);
			return SBFile_addVariableAsStruct(sb, &name, 16, U16_MAX, 0, ESBVarFlag_None, NULL, t->alloc, e);
		},
		EGenericError_InvalidParameter, 1, 2
	},

	{ "asStructZeroDimension",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			U32 zeroDim[1] = { 0 };
			ListU32 refArrays{};

			if(!ListU32_createRefConst(zeroDim, 1, &refArrays, &t->err))
				return true;

			CharString name = CharString_createRefCStrConst("a");
			return SBFile_addVariableAsStruct(sb, &name, 16, U16_MAX, 0, ESBVarFlag_None, &refArrays, t->alloc, e);
		},
		EGenericError_InvalidParameter, 0, 1
	},

	{ "asStructEmptyArrays",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			ListU32 emptyArrays{};
			CharString name = CharString_createRefCStrConst("a");
			return SBFile_addVariableAsStruct(sb, &name, 16, U16_MAX, 0, ESBVarFlag_None, &emptyArrays, t->alloc, e);
		},
		EGenericError_InvalidState, 0, 4
	},

	{ "asStructDuplicateName",
		[](Test *t, SBFile *sb, Error *e) -> Bool {
			CharString name = CharString_createRefCStrConst("v");

			if(!SBFile_addVariableAsStruct(sb, &name, 16, U16_MAX, 0, ESBVarFlag_None, NULL, t->alloc, NULL))
				return true;

			return SBFile_addVariableAsStruct(sb, &name, 32, U16_MAX, 0, ESBVarFlag_None, NULL, t->alloc, e);
		},
		EGenericError_InvalidState, 0, 5
	}
};

extern "C" void Test_SBFileVariableReasons(Test *t) {

	Test_setModule(t, "SBFile validation: refusals report their own errorSubId");

	for(U32 i = 0; i < (U32) (sizeof(refusals) / sizeof(refusals[0])); ++i) {

		const SBRefusalRow &row = refusals[i];

		SBFile sb{};
		SBStruct s = { .stride = 16 };
		CharString sName = CharString_createRefCStrConst("S");
		const Bool made = SBFile_create(ESBSettingsFlags_None, 64, t->alloc, &sb, &t->err) &&
			SBFile_addStruct(&sb, &sName, s, t->alloc, &t->err);

		Error err = Error_none();

		Test_assert(t, row.name, made && !row.call(t, &sb, &err) && err.genericError == row.kind &&
			err.paramId == row.paramId && err.errorSubId == row.subId
		);

		SBFile_free(&sb, t->alloc);
	}
}
