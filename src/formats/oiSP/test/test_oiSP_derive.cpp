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

//formats/oiSP/test/test_oiSP_derive.cpp

//SPFile_derivePipeline refuses a null file, file list or stages and leaves the file untouched.

#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "formats/oiSP/sp_file.h"
	#include "formats/oiSH/sh_file.h"
	#include "types/base/error.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_SPDeriveNullInputs(Test *t) {

	Test_setModule(t, "SPFile: deriving refuses null inputs before reading them");

	//The refused rows pass valid neighbours for the other arguments.

	SHEntry entry{};
	entry.name = CharString_createRefCStrConst("mainCS");
	entry.stage = (SHPipelineStage) EGfxPipelineStage_Compute;

	SHFile sh{};
	ListSHEntry_createRefConst(&entry, 1, &sh.entries, NULL);

	ListSHFile files{};
	ListSHFile_createRefConst(&sh, 1, &files, NULL);

	SPFile sp{};
	const SPStageRef stages[1] = { { 0, 0 } };
	CharString none = CharString_createNull();
	Error err = Error_none();

	if(!Test_assert(t, "create", SPFile_create(ESPSettingsFlags_None, t->alloc, &sp, &t->err)))
		goto clean;

	err = Error_none();
	Test_assert(t, "nullFileRefused",
		!SPFile_derivePipeline(NULL, &files, NULL, none, stages, 1, NULL, t->alloc, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "nullFilesRefused",
		!SPFile_derivePipeline(&sp, NULL, NULL, none, stages, 1, NULL, t->alloc, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

	err = Error_none();
	Test_assert(t, "nullStagesRefused",
		!SPFile_derivePipeline(&sp, &files, NULL, none, NULL, 1, NULL, t->alloc, NULL, &err) &&
		err.genericError == EGenericError_NullPointer && err.paramId == 0 && err.errorSubId == 0
	);

clean:
	SPFile_free(&sp, t->alloc);
	ListSHFile_free(&files, t->alloc);
	ListSHEntry_free(&sh.entries, t->alloc);
}
