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

//formats/oiSH/test/test_oiSH_write_padding.cpp
//Alignment gaps in SHFile_write must be zero-filled so pre-existing destination bytes never leak into output or hash.

#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "test_oiSH_shared.h"
} }

using namespace oxc::c;

static Bool createWritableRegion(
	oxc::Buffer &buf, const oxc::MemoryStreamType &types, oxc::RefPtr<MemoryStream> &out, Error *e_rr
) {
	MemoryStreamRef *raw = nullptr;

	if(!MemoryStream_createFromBufferRegion(
		buf.handle(), 0, Buffer_length(buf.handle()), EMemoryStreamFlags_IsWritable, &types.type, &raw, e_rr
	))
		return false;

	out = oxc::RefPtr<MemoryStream>::adopt(raw);
	return true;
}

extern "C" void Test_oiSH_writePadding(Test *t) {

	Test_setModule(t, "SHFile write alignment padding");

	static const ESHSettingsFlags kFlags[] = { ESHSettingsFlags_None, ESHSettingsFlags_HideMagicNumber };
	static const U64 kBufSize = 4096;
	const oxc::MemoryStreamType types(t->alloc);

	for(U8 f = 0; f < 2; ++f) {

		const ESHSettingsFlags flags = kFlags[f];
		oxc::SHFile sh(*t->alloc);
		oxc::SHFile back(*t->alloc);
		oxc::Buffer buf0(*t->alloc);
		oxc::Buffer buf1(*t->alloc);
		oxc::RefPtr<MemoryStream> ms0;
		oxc::RefPtr<MemoryStream> ms1;
		U16 bid = 0;
		U64 end0 = 0, end1 = 0, readOff = 0;
		Bool w0 = false, w1 = false, r = false;

		Bool ok = SHFile_create(flags, OXC3_VERSION, 0xCAFE, t->alloc, &sh.handle(), &t->err);

		if(ok) {
			SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
			ok = SHFile_addBinary(&sh.handle(), &info, t->alloc, &t->err);
		}

		if(ok)
			ok = addComputeEntry(&sh.handle(), "main", 8, 8, 1, t, false, &bid);

		if(ok)
			ok = buf0.createEmptyBytes(kBufSize, &t->err) &&
				buf1.createEmptyBytes(kBufSize, &t->err) &&
				Buffer_setAllToU8(buf1.handle(), 0xAA, &t->err);

		if(ok)
			ok = createWritableRegion(buf0, types, ms0, &t->err) &&
				createWritableRegion(buf1, types, ms1, &t->err);

		Test_assert(t, "file built", ok);

		if(ok) {
			w0 = SHFile_write(ms0.handle(), &end0, &sh.handle(), t->alloc, &t->err);
			w1 = SHFile_write(ms1.handle(), &end1, &sh.handle(), t->alloc, &t->err);
		}

		Test_assert(t, "write zeroed buffer", w0);
		Test_assert(t, "write 0xAA buffer", w1);
		Test_assert(t, "equal end offsets", w0 && w1 && end0 == end1);

		Test_assert(t, "identical output", w0 && w1 && Buffer_eq(
			Buffer_createRefConst(buf0.handle().ptr, end0),
			Buffer_createRefConst(buf1.handle().ptr, end1)
		));

		if(w1) {

			ms1.release();
			oxc::MemoryStream rd;
			const Bool isSub = (flags & ESHSettingsFlags_HideMagicNumber) != 0;

			if(oxc::MemoryStream::fromBufferRegion(buf1, types, rd, 0, end1, &t->err))
				r = back.read(rd, &readOff, isSub, &t->err);
		}

		Test_assert(t, "read back", r && readOff == end1);
	}
}
