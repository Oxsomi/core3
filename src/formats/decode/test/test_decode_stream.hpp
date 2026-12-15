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

//formats/decode/test/test_decode_stream.hpp

#pragma once

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "test_decode_shared.h"
}}

namespace {

	using namespace oxc::c;

	bool bytesStream(
		Test *t,
		const oxc::MemoryStreamType &type,
		const void *bytes,
		U64 length,
		oxc::RefPtr<MemoryStream> &out
	) {

		out.release();
		MemoryStreamRef *raw = nullptr;

		if(!Test_assert(t, "stream", MemoryStream_create(length, EMemoryStreamFlags_IsWritable, &type.type, &raw, &t->err)))
			return false;

		out = oxc::RefPtr<MemoryStream>::adopt(raw);

		return !length || Test_assert(
			t, "fill", Stream_write(&out->parent, 0, length, Buffer_createRefConst(bytes, length), t->alloc, &t->err)
		);
	}
}
