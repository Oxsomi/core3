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

//platforms/generic/uri_list.c
//
//The text/uri-list parser behind the window file drop: each line holds one URI, and the absolute file:
//entries become decoded paths.

#include "platforms/generic/uri_list_internal.h"

#include "types/base/c8.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"
#include "types/container/string.h"

//Decodes the percent escapes of one path into a fresh managed string.
static Bool UriList_decodePath(CharString path, const Allocator *alloc, CharString *decoded, Error *e_rr) {

	Bool s_uccess = true;
	const U64 pathLength = CharString_length(path);
	U64 decodedLength = 0;

	for(U64 i = 0; i < pathLength;) {

		if(path.ptr[i] != '%') {
			++decodedLength;
			++i;
			continue;
		}

		if(i + 2 >= pathLength || !C8_isHex(path.ptr[i + 1]) || !C8_isHex(path.ptr[i + 2]))
			retError(clean, Error_invalidParameter(0, 3, "UriList_decodePath()::path has a '%' without two hex digits"));

		++decodedLength;
		i += 3;
	}

	gotoIfError3(clean, CharString_create((C8) 0, decodedLength, alloc, decoded, e_rr));

	U64 out = 0;

	for(U64 i = 0; i < pathLength;) {

		if(path.ptr[i] != '%') {
			decoded->ptrNonConst[out++] = path.ptr[i];
			++i;
			continue;
		}

		decoded->ptrNonConst[out++] = (C8) ((C8_hex(path.ptr[i + 1]) << 4) | C8_hex(path.ptr[i + 2]));
		i += 3;
	}

clean:

	return s_uccess;
}

Bool UriList_parse(CharString text, const Allocator *alloc, ListCharString *paths, Error *e_rr) {

	Bool s_uccess = true;
	ListCharString lines = (ListCharString) { 0 };
	ListCharString made = (ListCharString) { 0 };
	CharString decoded = CharString_createNull();

	if(!text.ptr)
		retError(clean, Error_nullPointer(0, "UriList_parse()::text is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(1, "UriList_parse()::alloc is required"));

	if(!paths)
		retError(clean, Error_nullPointer(2, "UriList_parse()::paths is required"));

	if(CharString_length(text) > uriListMaxTextBytes)
		retError(clean, Error_invalidParameter(0, 1, "UriList_parse()::text is over the drop size cap"));

	gotoIfError3(clean, CharString_splitLine(text, alloc, &lines, e_rr));

	for(U64 i = 0; i < lines.length; ++i) {

		const CharString line = lines.ptr[i];

		if(!CharString_length(line) || line.ptr[0] == '#')
			continue;

		//Only file: entries are paths; every other scheme is skipped

		if(!CharString_startsWithCStringInsensitiveAscii(&line, "file:", 0))
			continue;

		//An absolute path needs the empty host form "//" behind the scheme

		if(!CharString_startsWithCStringSensitive(&line, "//", 5))
			retError(clean, Error_invalidParameter(0, 8, "UriList_parse()::file URI has no absolute path"));

		const U64 lineLength = CharString_length(line);
		const U64 slash = CharString_findFirstSensitive(&line, '/', 7, 0);
		const U64 hostEnd = slash == U64_MAX ? lineLength : slash;

		const CharString host = CharString_createRefSizedConst(line.ptr + 7, hostEnd - 7, false);

		if(hostEnd != 7 && !CharString_equalsCString(&host, "localhost", EStringCase_InsensitiveAscii))
			retError(clean, Error_invalidParameter(0, 9, "UriList_parse()::file URI host is neither empty nor localhost"));

		const CharString path = CharString_createRefSizedConst(line.ptr + hostEnd, lineLength - hostEnd, false);

		gotoIfError3(clean, UriList_decodePath(path, alloc, &decoded, e_rr));

		if(CharString_length(decoded) < 2)
			retError(clean, Error_invalidParameter(0, 7, "UriList_parse()::file URI has an empty path"));

		if(CharString_findFirstSensitive(&decoded, '\0', 0, 0) != U64_MAX)
			retError(clean, Error_invalidParameter(0, 4, "UriList_parse()::path decodes to a NUL"));

		if(decoded.ptr[0] == '/' && decoded.ptr[1] == '/')
			retError(clean, Error_invalidParameter(0, 5, "UriList_parse()::path starts with '//'"));

		if(CharString_unicodeCodepoints(decoded) == U64_MAX)
			retError(clean, Error_invalidParameter(0, 6, "UriList_parse()::path is not valid UTF-8"));

		if(made.length == uriListMaxEntries)
			retError(clean, Error_invalidParameter(0, 2, "UriList_parse()::drop has more paths than the cap"));

		gotoIfError3(clean, ListCharString_pushBack(&made, decoded, alloc, e_rr));

		decoded = CharString_createNull();
	}

	*paths = made;

clean:

	if(!s_uccess) {
		ListCharString_freeUnderlying(&made, alloc);
		CharString_free(&decoded, alloc);
	}

	ListCharString_freeUnderlying(&lines, alloc);

	return s_uccess;
}
