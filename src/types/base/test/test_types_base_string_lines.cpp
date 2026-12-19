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

//types/base/test/test_types_base_string_lines.cpp
//Pins the line walk of CharString_nextLine.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
} }

using namespace oxc;
using namespace oxc::c;

struct LineRow {
	const C8 *name;
	const C8 *text;
	const C8 *expected[3];
	U64 count;
};

//The three line endings; empty lines come back and there is no line after the last ending
static const LineRow lineRows[] = {
	{ "lfLines", "a\nb", { "a", "b" }, 2 },
	{ "crlfLines", "a\r\nb\r\n", { "a", "b" }, 2 },
	{ "loneCrLines", "a\rb", { "a", "b" }, 2 },
	{ "emptyLineBetween", "a\n\nb", { "a", "", "b" }, 3 },
	{ "onlyEndings", "\n\n", { "", "" }, 2 },
	{ "noEnding", "a", { "a" }, 1 },
	{ "emptyText", "", {}, 0 }
};

extern "C" void Test_stringNextLine(Test *test) {

	Test_setModule(test, "String nextLine");

	for(U64 i = 0; i < sizeof(lineRows) / sizeof(lineRows[0]); ++i) {

		const LineRow *row = &lineRows[i];
		const CharString text = CharString_createRefCStrConst(row->text);
		U64 pos = 0;
		CharString line = CharString_createNull();
		U64 walked = 0;
		Bool ok = true;

		while(walked < row->count && CharString_nextLine(text, &pos, &line)) {
			ok = ok && CharString_equalsCStringSensitive(&line, row->expected[walked]);
			++walked;
		}

		Test_assert(test, row->name, ok && walked == row->count && !CharString_nextLine(text, &pos, &line));
	}

	//A null text, a missing output or a position past the end hands nothing back

	const CharString text = CharString_createRefCStrConst("a\nb");
	U64 pos = 0;
	CharString line = CharString_createNull();

	Test_assert(test, "nullText", !CharString_nextLine(CharString_createNull(), &pos, &line));
	Test_assert(test, "nullPos", !CharString_nextLine(text, NULL, &line));
	Test_assert(test, "nullLine", !CharString_nextLine(text, &pos, NULL));

	pos = CharString_length(text) + 1;
	Test_assert(test, "posPastEnd", !CharString_nextLine(text, &pos, &line));
}
