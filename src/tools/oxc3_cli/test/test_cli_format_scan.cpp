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

extern "C" Bool Test_cliFormatScan(Test *t) {

	Test_setModule(t, "CLI/formatScan");

	CLI_init();

	Error err = Error_none();

	if(!Platform_create(0, NULL, NULL, NULL, false, &err)) {
		Test_printPlatformCreateFail(&err);
		return false;
	}

	const Operation savedTo = Operation_values[EOperation_FileTo];
	const Operation savedList = Operation_values[EOperation_FileList];

	Operation_values[EOperation_FileTo].func = &Test_formatScanCount;
	Operation_values[EOperation_FileList].func = &Test_formatScanCount;

	const struct Row {
		const C8 *name;
		Bool dispatch;
		const C8 *args[10];
	} rows[] = {
		{ "single", true, { "file", "to", "-input", "i", "-output", "o", "-format", "oiCA" } },
		{ "identical", false, { "file", "to", "-input", "i", "-output", "o", "-format", "oiCA", "-format", "oiCA" } },
		{ "different", false, { "file", "to", "-input", "i", "-output", "o", "-format", "oiCA", "-format", "oiDL" } },
		{ "mixed case", false, { "file", "to", "-input", "i", "-output", "o", "-format", "oiCA", "-FORMAT", "oiDL" } },
		{ "missing value", false, { "file", "to", "-input", "i", "-output", "o", "-format", "oiCA", "-format" } },
		{ "optional format", true, { "file", "list", "-format", "oiCA" } },
		{ "unknown then valid", false, { "file", "list", "-format", "unknown", "-format", "oiCA" } }
	};

	for(const Row &row : rows) {

		CharString argv[sizeof(row.args) / sizeof(*row.args)];
		U64 count = 0;

		for(const C8 *arg : row.args) {
			if(!arg)
				break;
			argv[count++] = CharString_createRefCStrConst(arg);
		}

		ListCharString list = {};
		const U64 before = g_formatScanCalls;

		Test_assert(t, row.name,
			ListCharString_createRefConst(argv, count, &list, &t->err) &&
			CLI_execute(list) == row.dispatch && g_formatScanCalls - before == (U64) row.dispatch
		);
	}

	Operation_values[EOperation_FileTo] = savedTo;
	Operation_values[EOperation_FileList] = savedList;
	Platform_cleanup();
	return true;
}
