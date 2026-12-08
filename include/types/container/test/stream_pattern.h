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

//types/container/test/stream_pattern.h

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Test Test;

//Byte patterns are formulas, not tables: P is the stream content, Q the pending write. The source buffers hold
// one period of each pattern, filled once with StreamPattern_fill before any patterned row.

extern U8 StreamPattern_sourceP[200];
extern U8 StreamPattern_sourceQ[100];

//Fills the source buffers from the formulas; call once per test entry, before any patterned row.
void StreamPattern_fill();

//One assertion for a whole range against the pattern formula at base, so a mismatch is reported once.
void StreamPattern_assertRange(Test *t, const C8 *section, const U8 *buf, Bool useQ, U64 base, U64 length);

#ifdef __cplusplus
	}
#endif
