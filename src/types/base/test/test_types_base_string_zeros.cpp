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

//types/base/test/test_types_base_string_zeros.cpp

#include "types/base/c8.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/string_read.h"
	#include "types/base/string_read_helper.h"
}}

using namespace oxc::c;

static Bool parseAs(C8 type, const CharString s, U64 *value) {
	switch(type) {
		case 'x':	return CharString_parseHex(s, value);
		case 'o':	return CharString_parseOct(s, value);
		case 'b':	return CharString_parseBin(s, value);
		case 'n':	return CharString_parseNyto(s, value);
		default:	return CharString_parseDec(s, value);
	}
}

extern "C" void Test_stringZeros(Test *t) {

	Test_setModule(t, "Number parsers: leading zeros");

	static const struct {
		const C8 *name, *str;
		C8 type;
		Bool valid;
		U64 value;
	} rows[] = {

		{ "dec padded", "000000000000000000001", 'd', true, 1 },
		{ "hex padded", "0x00000000000000001", 'x', true, 1 },
		{ "oct padded", "0o01777777777777777777777", 'o', true, U64_MAX },
		{ "nyto padded", "0n000000000001", 'n', true, 1 },
		{
			"bin padded", "0b00000000000000000000000000000000000000000000000000000000000000001",
			'b', true, 1
		},

		{ "dec only zeros", "000000000000000000000", 'd', true, 0 },
		{ "hex only zeros", "0x00000000000000000", 'x', true, 0 },

		{ "dec padded too large", "0999999999999999999999", 'd', false, 0 },
		{ "hex padded too large", "0x0fffffffffffffffff", 'x', false, 0 },
		{ "hex prefix only", "0x", 'x', false, 0 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
		U64 value = 0;
		const Bool parsed = parseAs(rows[i].type, CharString_createRefCStrConst(rows[i].str), &value);
		Test_assert(t, rows[i].name, parsed == rows[i].valid && value == rows[i].value);
	}
}
