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

//tools/oxc3_cli/test/profile_openssl/test_profile_openssl.c
//
//The table `openssl speed` prints: each row's rate at every block size its header names, in bytes a second, and what a text
// without a table is refused as. A row shorter than the header reports only the columns it has.

#include "tools/oxc3_cli/profile_openssl.h"
#include "types/container/test/basic_alloc.h"
#include "types/base/string_read_helper.h"
#include "types/base/mathf.h"
#include "types/test/test.h"

//Captured from `openssl speed -seconds 1 -evp sha256 aes-256-gcm`, the two algorithms the record compares
static const C8 Test_table[] =
	"version: 3.5.5\n"
	"built on: Tue Jan 27 19:01:17 2026 UTC\n"
	"The 'numbers' are in 1000s of bytes per second processed.\n"
	"type             16 bytes     64 bytes    256 bytes   1024 bytes   8192 bytes  16384 bytes\n"
	"sha256          150311.75k   485954.38k  1217357.21k  1993490.16k  2380851.00k  2541585.51k\n"
	"AES-256-GCM     159975.55k   554265.96k  1515673.60k  3610953.50k  6339518.75k  6512545.58k\n";

#define Test_maxRows 16

typedef struct Test_rows {
	CharString names[Test_maxRows];
	U64 blocks[Test_maxRows];
	F64 values[Test_maxRows];
	U64 count;
} Test_rows;

static Bool Test_collect(const CharString *name, U64 blockBytes, F64 bytesPerSecond, void *user, Error *e_rr) {

	(void) e_rr;

	Test_rows *rows = (Test_rows*) user;

	if(rows->count >= Test_maxRows)
		return false;

	rows->names[rows->count] = *name;
	rows->blocks[rows->count] = blockBytes;
	rows->values[rows->count] = bytesPerSecond;
	++rows->count;
	return true;
}

static Bool Test_nearly(F64 a, F64 b) {
	return F64_abs(a - b) <= F64_abs(a) * 1e-9;
}

OXC3_TEST_MAIN(tools_cli_profile_openssl) {

	const Allocator alloc = BasicAllocator_instance;

	Test t = (Test) { 0 };
	t.alloc = &alloc;

	Test_setModule(&t, "CLI/profileOpenSSL");

	//Six block sizes a row, so sha256 is entries 0 to 5 and AES-256-GCM 6 to 11, each in bytes a second

	Test_rows rows = (Test_rows) { 0 };
	Error err = Error_none();

	const Bool parsed = ProfileOpenSSL_parse(CharString_createRefCStrConst(Test_table), Test_collect, &rows, &err);

	const CharString sha = CharString_createRefCStrConst("sha256"), aes = CharString_createRefCStrConst("AES-256-GCM");

	Test_assert(&t, "parsed", parsed);
	Test_assert(&t, "rowCount", rows.count == 12);
	Test_assert(&t, "sha256Name", rows.count > 5 && CharString_equalsStringSensitive(&rows.names[0], &sha));
	Test_assert(&t, "aesName", rows.count > 11 && CharString_equalsStringSensitive(&rows.names[6], &aes));
	Test_assert(&t, "firstBlock", rows.count > 5 && rows.blocks[0] == 16 && rows.blocks[5] == 16384);
	Test_assert(&t, "sha256At16", rows.count > 0 && Test_nearly(rows.values[0], 150311.75 * 1000));
	Test_assert(&t, "sha256At16KiB", rows.count > 5 && Test_nearly(rows.values[5], 2541585.51 * 1000));
	Test_assert(&t, "aesAt16KiB", rows.count > 11 && Test_nearly(rows.values[11], 6512545.58 * 1000));

	//A table without the 16 KiB column still reads the columns it has, in the order its header names them

	Test_rows partial = (Test_rows) { 0 };
	Error partialErr = Error_none();
	const C8 noLargest[] = "type 16 bytes 64 bytes\nsha256 150311.75k 485954.38k\n";

	Test_assert(&t, "noLargestParsed", ProfileOpenSSL_parse(
		CharString_createRefCStrConst(noLargest), Test_collect, &partial, &partialErr
	));

	Test_assert(&t, "noLargestCount", partial.count == 2 && partial.blocks[0] == 16 && partial.blocks[1] == 64);

	//A row with fewer rates than the header has reports the ones it has

	Test_rows shortRows = (Test_rows) { 0 };
	Error shortErr = Error_none();
	const C8 shortRow[] = "type 16 bytes 64 bytes\nsha256 150311.75k\n";

	Test_assert(&t, "shortRowParsed", ProfileOpenSSL_parse(
		CharString_createRefCStrConst(shortRow), Test_collect, &shortRows, &shortErr
	));

	Test_assert(&t, "shortRowCount", shortRows.count == 1);

	//Text with no table is refused

	Error none = Error_none();

	Test_assert(&t, "noTableRefused", !ProfileOpenSSL_parse(
		CharString_createRefCStrConst("OpenSSL 3.5.5\n"), Test_collect, &rows, &none
	));

	Test_assert(&t, "noTableNotFound", none.genericError == EGenericError_NotFound);

	BasicAllocator_checkLeakedMem(&t);

	return Test_end(&t);
}
