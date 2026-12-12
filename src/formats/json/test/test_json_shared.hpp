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

//formats/json/test/test_json_shared.hpp
//The refusal asserts the two C++ test files share; included inside namespace oxc { namespace c { after the C headers.

#pragma once
#include "types/test/test.h"

//One row of a refusal table: the row's own name, the text, the family's own error id, and the byte the refusal
// stopped at; every refusal of this kind comes back as Error_invalidParameter on paramId 0

typedef struct RefusalRow {
	const C8 *name;
	const C8 *text;
	U32 subId;
	U64 offset;
} RefusalRow;

//One assert naming the row: the refusal happened and the error is the whole one the row expects

static void refused(Test *t, const C8 *name, Bool refused, const Error *err, EGenericError genericError,
	U32 paramId, U32 subId, U64 value0
) {

	Test_assert(t, name, refused && err->genericError == genericError && err->paramId == paramId &&
		err->errorSubId == subId && err->paramValue0 == value0
	);
}

//The same for the outOfBounds refusals, which also hand back what the value was compared to

static void refusedBounds(Test *t, const C8 *name, Bool refused, const Error *err, U32 paramId, U64 value0, U64 value1) {

	Test_assert(t, name, refused && err->genericError == EGenericError_OutOfBounds && err->paramId == paramId &&
		err->errorSubId == 0 && err->paramValue0 == value0 && err->paramValue1 == value1
	);
}
