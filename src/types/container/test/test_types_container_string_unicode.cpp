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
//No known length limit: the units are counted first and the result reserved once, not once per code point.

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

	//The creates are C functions with a CharString out-param and no oxc::String equivalent, so the raw
	// CharString goes through String::adopt: it owns the string and frees it with the counting allocator.

	oxc::String result(counting);
	CharString raw = CharString_createNull();

	//UTF16: 4096 'a' units plus a NUL, no known length limit.

	Error e = Error_none();
	const Bool ok = CharString_createFromUTF16(utf16, U64_MAX, &counting, &raw, &e);

	if(!Test_assert(t, "createFromUTF16 no limit succeeds", ok))
		return;

	result.adopt(raw);

	Test_assert(t, "createFromUTF16 no limit length", result.length() == units);
	Test_assert(t, "createFromUTF16 no limit bytes", allA(result.handle(), units));
	Test_assert(t, "createFromUTF16 no limit NUL", result.handle().ptr[units] == '\0');
	Test_assert(t, "createFromUTF16 no limit one allocation", counter.allocations == 1);

	//A high surrogate right before the NUL has no second unit to read.

	const U16 loneSurrogate[2] = { 0xD800, 0 };
	Error loneErr = Error_none();
	const Bool loneOk = CharString_createFromUTF16(loneSurrogate, U64_MAX, &counting, &raw, &loneErr);

	Test_assert(
		t, "createFromUTF16 lone high surrogate refused",
		!loneOk && loneErr.genericError == EGenericError_OutOfBounds && loneErr.paramId == 1
	);

	//UTF32: 4096 'a' units plus a NUL, no known length limit; the error pointer stays NULL.

	counter.allocations = 0;
	raw = CharString_createNull();
	const Bool ok32 = CharString_createFromUTF32(utf32, U64_MAX, &counting, &raw, NULL);

	if(!Test_assert(t, "createFromUTF32 no limit succeeds", ok32))
		return;

	result.adopt(raw);

	Test_assert(t, "createFromUTF32 no limit length", result.length() == units);
	Test_assert(t, "createFromUTF32 no limit bytes", allA(result.handle(), units));
	Test_assert(t, "createFromUTF32 no limit NUL", result.handle().ptr[units] == '\0');
	Test_assert(t, "createFromUTF32 no limit one allocation", counter.allocations == 1);
}
