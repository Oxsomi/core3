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

//tools/oxc3_cli/test/test_cli_format_scan.cpp
//CLI_execute's format scan: one format reaches the handler, repetitions are refused before dispatch.

#include "tools/oxc3_cli/cli.h"
#include "platforms/platform.h"
#include "types/test/test.h"

static U64 g_formatScanCalls;

static Bool Test_formatScanCount(const ParsedArgs *args) {
	(void) args;
	++g_formatScanCalls;
	return true;
}

//One row: one argument list through CLI_execute, one assertion on the outcome and the handler calls.

static Bool Test_formatScanRow(
	Test *t, const C8 *section, const CharString *argv, U64 length, Bool expectedResult, U64 expectedCalls
) {

	const U64 callsBefore = g_formatScanCalls;

	ListCharString argList;
	argList.ptr = argv;
	argList.length = length;
	argList.capacityAndRefInfo = 0;

	const Bool result = CLI_execute(argList);

	return Test_assert(t, section, result == expectedResult && g_formatScanCalls - callsBefore == expectedCalls);
}

extern "C" Bool Test_cliFormatScan(Test *t) {

	Test_setModule(t, "CLI/formatScan");

	//The operation table and the platform the CLI allocates through both have to exist before the first row.

	CLI_init();

	Error err = Error_none();

	if(!Platform_create(0, NULL, NULL, NULL, false, &err)) {
		Test_printPlatformCreateFail(&err);
		return false;
	}

	const Operation savedOperation = Operation_values[EOperation_CompileShader];
	Operation_values[EOperation_CompileShader].func = &Test_formatScanCount;

	const CharString single[] = {
		CharString_createRefCStrConst("compile"), CharString_createRefCStrConst("shaders"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL"),
		CharString_createRefCStrConst("-input"), CharString_createRefCStrConst("in.hlsl"),
		CharString_createRefCStrConst("-output"), CharString_createRefCStrConst("out.oiSH")
	};

	Test_formatScanRow(t, "singleFormatReachesHandler", single, 8, true, 1);

	const CharString identical[] = {
		CharString_createRefCStrConst("compile"), CharString_createRefCStrConst("shaders"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL"),
		CharString_createRefCStrConst("-input"), CharString_createRefCStrConst("in.hlsl"),
		CharString_createRefCStrConst("-output"), CharString_createRefCStrConst("out.oiSH"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL")
	};

	Test_formatScanRow(t, "identicalFormatRefusedBeforeDispatch", identical, 10, false, 0);

	const CharString different[] = {
		CharString_createRefCStrConst("compile"), CharString_createRefCStrConst("shaders"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL"),
		CharString_createRefCStrConst("-input"), CharString_createRefCStrConst("in.hlsl"),
		CharString_createRefCStrConst("-output"), CharString_createRefCStrConst("out.oiSH"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("oiCA")
	};

	Test_formatScanRow(t, "differentFormatRefusedBeforeDispatch", different, 10, false, 0);

	const CharString mixedCase[] = {
		CharString_createRefCStrConst("compile"), CharString_createRefCStrConst("shaders"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL"),
		CharString_createRefCStrConst("-input"), CharString_createRefCStrConst("in.hlsl"),
		CharString_createRefCStrConst("-output"), CharString_createRefCStrConst("out.oiSH"),
		CharString_createRefCStrConst("-FORMAT"), CharString_createRefCStrConst("oiCA")
	};

	Test_formatScanRow(t, "mixedCaseFormatRefusedBeforeDispatch", mixedCase, 10, false, 0);

	const CharString unknownThenValid[] = {
		CharString_createRefCStrConst("compile"), CharString_createRefCStrConst("shaders"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("nosuchformat"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL"),
		CharString_createRefCStrConst("-input"), CharString_createRefCStrConst("in.hlsl"),
		CharString_createRefCStrConst("-output"), CharString_createRefCStrConst("out.oiSH")
	};

	Test_formatScanRow(t, "unknownThenValidFormatRefusedBeforeDispatch", unknownThenValid, 10, false, 0);

	const CharString missingValue[] = {
		CharString_createRefCStrConst("compile"), CharString_createRefCStrConst("shaders"),
		CharString_createRefCStrConst("-format"), CharString_createRefCStrConst("HLSL"),
		CharString_createRefCStrConst("-format")
	};

	Test_formatScanRow(t, "repeatedFormatWithoutValueRefused", missingValue, 5, false, 0);

	Operation_values[EOperation_CompileShader] = savedOperation;

	Platform_cleanup();

	return true;
}
