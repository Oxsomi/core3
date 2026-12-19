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

//platforms/test/interface/test_platforms_uri_list.cpp

#include "platforms/window.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/string_read.h"
	#include "platforms/generic/uri_list_internal.h"
} }

using namespace oxc;
using namespace oxc::c;

struct Accept {
	const C8 *name;
	const C8 *text;
	U64 count;
	const C8 *first;
	const C8 *second;
};

//Accepted drops and the paths each yields; every row passes a NULL e_rr
static const Accept accepts[] = {
	{ "one file", "file:///tmp/a.txt", 1, "/tmp/a.txt", NULL },
	{ "CRLF line endings", "file:///a\r\nfile:///b\r\n", 2, "/a", "/b" },
	{ "LF line endings", "file:///a\nfile:///b", 2, "/a", "/b" },
	{ "CR line endings", "file:///a\rfile:///b", 2, "/a", "/b" },
	{ "a path without a percent", "file:///a/b.txt", 1, "/a/b.txt", NULL },
	{ "comments and blank lines are skipped", "# a comment\n\nfile:///a\n\n# another\n", 1, "/a", NULL },
	{ "a percent space", "file:///a%20b", 1, "/a b", NULL },
	{ "a percent percent", "file:///a%25b", 1, "/a%b", NULL },
	{ "upper and lower hex digits", "file:///%41%42%61%62", 1, "/ABab", NULL },
	{ "a localhost host", "file://localhost/x", 1, "/x", NULL },
	{ "the host is case insensitive", "file://LOCALHOST/x", 1, "/x", NULL },
	{ "the scheme is case insensitive", "FILE:///x", 1, "/x", NULL },
	{ "percent encoded multi-byte UTF-8", "file:///%C3%A9", 1, "/\xC3\xA9", NULL },
	{ "a raw multi-byte UTF-8 path", "file:///caf\xC3\xA9", 1, "/caf\xC3\xA9", NULL },
	{ "other schemes are skipped", "https://x/y\nfile:///a\nftp://z", 1, "/a", NULL },
	{ "all other schemes succeed with zero paths", "https://x\nmailto:a@b", 0, NULL, NULL },
	{ "empty text succeeds with zero paths", "", 0, NULL, NULL }
};

struct Refusal {
	const C8 *name;
	const C8 *text;
	U32 nullArg;                        //0 passes everything, 1 NULLs the allocator, 2 NULLs the paths output
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
};

//Refused drops and the error each returns; the outputs stay untouched
static const Refusal refusals[] = {
	{ "a '%' at the end of the text", "file:///a%2", 0, EGenericError_InvalidParameter, 0, 3 },
	{ "non-hex digits after a '%'", "file:///a%G0", 0, EGenericError_InvalidParameter, 0, 3 },
	{ "a NUL decoded into the path", "file:///%00", 0, EGenericError_InvalidParameter, 0, 4 },
	{ "a host that is not localhost", "file://example.com/x", 0, EGenericError_InvalidParameter, 0, 9 },
	{ "a relative file: URI", "file:rel/x", 0, EGenericError_InvalidParameter, 0, 8 },
	{ "a path starting with '//' after decoding", "file:////x", 0, EGenericError_InvalidParameter, 0, 5 },
	{ "invalid UTF-8 in a decoded path", "file:///%FF", 0, EGenericError_InvalidParameter, 0, 6 },
	{ "no path after file://", "file://", 0, EGenericError_InvalidParameter, 0, 7 },
	{ "no path after the empty host", "file:///", 0, EGenericError_InvalidParameter, 0, 7 },
	{ "a host with no path", "file://localhost", 0, EGenericError_InvalidParameter, 0, 7 },
	{ "NULL text", NULL, 0, EGenericError_NullPointer, 0, 0 },
	{ "NULL alloc", "file:///a", 1, EGenericError_NullPointer, 1, 0 },
	{ "NULL paths out", "file:///a", 2, EGenericError_NullPointer, 2, 0 }
};

//One accepted path equals want and ends at its NUL
static Bool pathIs(const ListCharString &paths, U64 i, const C8 *want) {
	const CharString path = paths.ptr[i];
	return CharString_equalsCStringSensitive(&path, want) &&
		path.ptr[CharString_length(path)] == 0;
}

extern "C" void Test_platformsUriList(Test *t) {

	Test_setModule(t, "UriList/parse");

	for(U64 i = 0; i < sizeof(accepts) / sizeof(accepts[0]); ++i) {

		const Accept *row = &accepts[i];
		const CharString text = CharString_createRefCStrConst(row->text);
		ListCharString paths{};
		const Bool ok = UriList_parse(text, t->alloc, &paths, NULL) && paths.length == row->count;
		const Bool first = !ok || row->count == 0 || pathIs(paths, 0, row->first);
		const Bool second = !ok || row->count < 2 || pathIs(paths, 1, row->second);
		Test_assert(t, row->name, ok && first && second);
		ListCharString_freeUnderlying(&paths, t->alloc);
	}

	for(U64 i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i) {

		const Refusal *row = &refusals[i];
		const CharString text = row->text ? CharString_createRefCStrConst(row->text) : CharString_createNull();
		ListCharString paths{};
		Error err = Error_none();
		const Allocator *alloc = row->nullArg == 1 ? NULL : t->alloc;
		ListCharString *pathsOut = row->nullArg == 2 ? NULL : &paths;
		const Bool refused = !UriList_parse(text, alloc, pathsOut, &err);
		const Bool generic = err.genericError == row->genericError && err.paramId == row->paramId;
		const Bool sub = err.errorSubId == row->errorSubId && paths.length == 0;
		Test_assert(t, row->name, refused && generic && sub);
		ListCharString_freeUnderlying(&paths, t->alloc);
	}

	{
		//The entry cap accepts exactly uriListMaxEntries paths and refuses one more
		CharString big = CharString_createNull();
		const CharString entry = CharString_createRefCStrConst("file:///a\r\n");
		Error err = Error_none();
		Bool built = true;

		for(U64 i = 0; i < uriListMaxEntries; ++i)
			built = built && CharString_appendString(&big, &entry, t->alloc, &err);

		Test_assert(t, "the entry text is built", built);

		ListCharString paths{};
		const Bool fit = UriList_parse(big, t->alloc, &paths, &err) && paths.length == uriListMaxEntries;
		Test_assert(t, "the entry cap accepts an exact fit", fit);
		ListCharString_freeUnderlying(&paths, t->alloc);

		paths = {};
		err = Error_none();
		built = CharString_appendString(&big, &entry, t->alloc, &err);
		const Bool over = !UriList_parse(big, t->alloc, &paths, &err) &&
			err.genericError == EGenericError_InvalidParameter && err.paramId == 0 && err.errorSubId == 2;
		Test_assert(t, "one path over the cap is refused", built && over);

		CharString_free(&big, t->alloc);
	}

	{
		//The text cap refuses anything over uriListMaxTextBytes bytes
		CharString big = CharString_createNull();
		Error err = Error_none();

		Test_assert(t, "the over-cap text is created", CharString_create('#', uriListMaxTextBytes + 1, t->alloc, &big, &err));
		ListCharString paths{};
		const Bool over = !UriList_parse(big, t->alloc, &paths, &err) &&
			err.genericError == EGenericError_InvalidParameter && err.paramId == 0 && err.errorSubId == 1;
		Test_assert(t, "text over the size cap is refused", over);

		CharString_free(&big, t->alloc);
	}

	Test_setModule(t, NULL);
}
