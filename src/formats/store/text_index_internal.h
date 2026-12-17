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

//formats/store/text_index_internal.h

#pragma once
#include "formats/store/text_index.h"
#include "types/base/error.h"
#include "types/base/unicode.h"

#ifdef __cplusplus
	extern "C" {
#endif

//The seams between text_index.c (add and build) and text_index_query.c (queries); the tests
// drive them directly, nobody outside the module does.

//Refuses a U64 that does not fit a U32 with Error_outOfBounds, so every count field of the
// index is filled through this one check.

Bool TextIndex_checkU32(U64 value, U32 *res, const C8 *who, Error *e_rr);

//Appends one code point's folded UTF-8 bytes to out; a code point that does not encode leaves
// out exactly as it was.

Bool TextIndex_appendFoldedCodePoint(CharString *out, UnicodeCodePoint c, const Allocator *alloc, Error *e_rr);

//One occurrence per token of text, positions starting at startPos; the folded bytes land in
// foldInto and an invalid UTF-8 byte separates.

Bool TextIndex_tokenize(const CharString *text, U64 docId, U64 startPos, CharString *foldInto,
	ListTextIndexOccurrence *into, const Allocator *alloc, Error *e_rr
);

#ifdef __cplusplus
	}
#endif
