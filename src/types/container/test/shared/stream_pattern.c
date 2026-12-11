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

//types/container/test/shared/stream_pattern.c

#include "types/container/test/stream_pattern.h"
#include "types/test/test.h"

//In C rather than C++: CMake compiles test/shared/*.c into the one OxC3_types_container_test_util static
// library that every container test TU links, so the pattern buffers stay C beside failing_stream.c.

static U8 StreamPattern_patternP(U64 i) { return (U8) ((i * 7 + 3) & 0xFF); }

static U8 StreamPattern_patternQ(U64 i) { return (U8) ((i * 13 + 165) & 0xFF); }

U8 StreamPattern_sourceP[200];
U8 StreamPattern_sourceQ[100];

void StreamPattern_fill() {

	for(U64 i = 0; i < 200; ++i)
		StreamPattern_sourceP[i] = StreamPattern_patternP(i);

	for(U64 i = 0; i < 100; ++i)
		StreamPattern_sourceQ[i] = StreamPattern_patternQ(i);
}

void StreamPattern_assertRange(Test *t, const C8 *section, const U8 *buf, Bool useQ, U64 base, U64 length) {

	Bool ok = length != 0;

	for(U64 i = 0; i < length; ++i)
		ok = ok && buf[i] == (useQ ? StreamPattern_patternQ(base + i) : StreamPattern_patternP(base + i));

	Test_assert(t, section, ok);
}
