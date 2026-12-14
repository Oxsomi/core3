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

//platforms/generic/uri_list_internal.h
//What the file-drop sources and the tests share and nothing else needs; it lives beside the parser, not in include/.

#pragma once
#include "types/container/string.h"
#include "types/base/error.h"

static const U64 uriListMaxEntries = 4096;
static const U64 uriListMaxTextBytes = 1024 * 1024;    //1 MiB of text

#ifdef __cplusplus
	extern "C" {
#endif

//Parses a text/uri-list into decoded absolute paths; a drop that breaks a rule or a cap is refused whole and
// leaves the outputs alone.

Bool UriList_parse(CharString text, const Allocator *alloc, ListCharString *paths, Error *e_rr);

#ifdef __cplusplus
	}
#endif
