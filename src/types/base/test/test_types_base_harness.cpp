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

//types/base/test/test_types_base_harness.cpp
//Pins Test_assert2's return value, counters, and error lookup guards for each value and error state.

#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

namespace {
	struct HarnessRow {
		const C8 *name;
		Bool value;
		Bool setError;
		Bool expectReturn;
		U64 expectSucceeded;
	};
}

extern "C" void Test_testHarness(Test *test) {

	Test_setModule(test, "Test/harness");
	Test_print(test, "The harness failure lines logged next are expected");

	static const HarnessRow rows[] = {
		{ "true value, no error",   true,  false, true,  1 },
		{ "false value, no error",  false, false, false, 0 },
		{ "true value, error set",  true,  true,  false, 0 },
		{ "false value, error set", false, true,  false, 0 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {

		const HarnessRow *row = &rows[i];

		Test sub{};
		sub.currentModule = "Test/harness/sub";

		if(row->setError)
			sub.err = Error_invalidParameter(0, 0, "err");

		const Bool result = Test_assert2(&sub, row->name, row->value, __FILE__, __LINE__, row->name);

		Test_assert(test, row->name, result == row->expectReturn);
		Test_assert(
			test, "succeeded count",
			sub.succeeded == row->expectSucceeded && sub.totalSucceeded == row->expectSucceeded
		);

		Test_assert(test, "test count", sub.tests == 1 && sub.totalTests == 1);
		Test_assert(test, "error cleared", sub.err.genericError == EGenericError_None);
	}

	//Out-of-range genericError values must be guarded in both Test_assert2 and Test_printPlatformCreateFail.

	Error oob = Error_invalidParameter(0, 0, "oob");
	oob.genericError = (EGenericError) (EGenericError_Stderr + 1);

	Test subOob{};
	subOob.currentModule = "Test/harness/sub";
	subOob.err = oob;

	Test_assert(test, "oob error returns false", !Test_assert2(&subOob, "oob", true, __FILE__, __LINE__, "oob"));
	Test_assert(test, "oob error cleared", subOob.err.genericError == EGenericError_None);

	const Error noneErr = Error_none();
	Test_printPlatformCreateFail(nullptr);
	Test_printPlatformCreateFail(&noneErr);
	Test_printPlatformCreateFail(&oob);

	Test_assert(test, "null test", !Test_assert2(nullptr, "null test", true, __FILE__, __LINE__, "null test"));
}
