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

//formats/test_read_transfer.hpp

#pragma once
#include "platforms/file.hpp"

namespace oxc::c {
	#include "types/test/test.h"
}

namespace {

	struct TransferAlloc {
		const oxc::c::Allocator *base;
		oxc::c::U64 size;
		oxc::c::U64 matches;
		oxc::c::U64 reject;
		oxc::c::U64 live;
	};

	oxc::c::Bool Transfer_alloc(void *arg, oxc::c::U64 size, oxc::c::Buffer *out, oxc::c::Error *e_rr) {

		using namespace oxc::c;

		TransferAlloc &a = *(TransferAlloc*) arg;
		Bool s_uccess = true;

		if(size == a.size && ++a.matches == a.reject)
			retError(clean, Error_outOfMemory(1, "Transfer_alloc() failed to shrink"));

		gotoIfError3(clean, a.base->alloc(a.base->ptr, size, out, e_rr));
		++a.live;

	clean:
		return s_uccess;
	}

	void Transfer_free(void *arg, oxc::c::Buffer bytes) {
		TransferAlloc &a = *(TransferAlloc*) arg;
		a.base->free(a.base->ptr, bytes);
		--a.live;
	}

	template<typename Read>
	void Test_readTransfer(oxc::c::Test *t, oxc::c::U64 size, Read read, oxc::c::U64 indexSize = 0) {

		using namespace oxc;
		using namespace oxc::c;

		const auto check = [&](U64 shrinkSize, Bool later) {

			TransferAlloc a{ t->alloc, shrinkSize, 0, 0, 0 };
			const Allocator alloc{ &a, Transfer_alloc, Transfer_free };
			const file::Types types(&alloc);
			oxc::Buffer out(alloc);

			const Bool moved = read(types, out, nullptr) && Buffer_length(out.handle()) == size && a.live == 1;
			out.release();

			if(!Test_assert(t, later ? "indices transferred" : "transfer releases once", moved && a.matches && !a.live))
				return;

			//The final allocation of this size trims the sink to the written bytes.

			a.reject = a.matches;
			a.matches = 0;
			Error err = Error_none();

			const Bool failed = !read(types, out, &err);
			const U64 kept = Buffer_length(out.handle());
			out.release();

			Test_assert(
				t, later ? "failed indices shrink keeps positions" : "failed shrink releases sink",
				failed && err.genericError == EGenericError_OutOfMemory && !err.paramId &&
				err.errorSubId == 1 && kept == (later ? size : 0) && !a.live
			);
		};

		TransferAlloc owner{ t->alloc, 0, 0, 0, 0 };
		const Allocator alloc{ &owner, Transfer_alloc, Transfer_free };
		const file::Types types(&alloc);
		oxc::Buffer out(*t->alloc);

		if(!Test_assert(t, "read into a buffer with a different allocator", read(types, out, &t->err)))
			return;

		Test_assert(t, "one output allocation", owner.live == 1 && Buffer_length(out.handle()) == size);
		out.release();
		Test_assert(t, "release uses the source allocator", !owner.live);

		check(size, false);

		if(indexSize)
			check(indexSize, true);
	}
}
