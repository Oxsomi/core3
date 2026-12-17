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

//types/container/test/test_types_container_string_unicode.cpp
//No known length limit: the UTF-8 result grows geometrically, not once per code point.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/string_unicode.h"
}}

using namespace oxc::c;

namespace {

	struct CountAlloc {
		const Allocator *inner;
		U64 allocations;
	};

	Bool countAlloc(void *context, U64 length, Buffer *output, Error *e_rr) {
		CountAlloc *counter = (CountAlloc*) context;
		++counter->allocations;
		return counter->inner->alloc(counter->inner->ptr, length, output, e_rr);
	}

	void countFree(void *context, Buffer buffer) {
		CountAlloc *counter = (CountAlloc*) context;
		counter->inner->free(counter->inner->ptr, buffer);
	}

	Bool allA(const CharString str, const U64 units) {

		for(U64 i = 0; i < units; ++i)
			if(str.ptr[i] != 'a')
				return false;

		return true;
	}
}

extern "C" void Test_stringUnicode(Test *t) {

	Test_setModule(t, "StringUnicode no limit growth");

	const U64 units = 4096;
	U16 utf16[4097] = { 0 };
	U32 utf32[4097] = { 0 };

	for(U64 i = 0; i < units; ++i) {
		utf16[i] = 'a';
		utf32[i] = 'a';
	}

	CountAlloc counter = { t->alloc, 0 };
	const Allocator counting = { .ptr = &counter, .alloc = countAlloc, .free = countFree };

	//UTF16: 4096 'a' units plus a NUL, no known length limit.

	CharString result = CharString_createNull();
	Error e = Error_none();
	const Bool ok = CharString_createFromUTF16(utf16, U64_MAX, &counting, &result, &e);

	if(!Test_assert(t, "createFromUTF16 no limit succeeds", ok))
		return;

	Test_assert(t, "createFromUTF16 no limit length", CharString_length(result) == units);
	Test_assert(t, "createFromUTF16 no limit bytes", allA(result, units));
	Test_assert(t, "createFromUTF16 no limit NUL", result.ptr[units] == '\0');
	Test_assert(t, "createFromUTF16 no limit at most 20 allocations", counter.allocations <= 20);

	CharString_free(&result, &counting);

	//UTF32: 4096 'a' units plus a NUL, no known length limit; the error pointer stays NULL.

	counter.allocations = 0;
	const Bool ok32 = CharString_createFromUTF32(utf32, U64_MAX, &counting, &result, NULL);

	if(!Test_assert(t, "createFromUTF32 no limit succeeds", ok32))
		return;

	Test_assert(t, "createFromUTF32 no limit length", CharString_length(result) == units);
	Test_assert(t, "createFromUTF32 no limit bytes", allA(result, units));
	Test_assert(t, "createFromUTF32 no limit NUL", result.ptr[units] == '\0');
	Test_assert(t, "createFromUTF32 no limit at most 20 allocations", counter.allocations <= 20);

	CharString_free(&result, &counting);
}
