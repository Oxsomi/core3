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

//formats/hdr/test/test_hdr_hpp.cpp

#include "formats/hdr.hpp"
#include "../../test_read_transfer.hpp"

using namespace oxc::c;

extern "C" void Test_hdrTransfer(Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "HDR/read");

	static const C8 image[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n\x40\x20\x10\x80";
	const Buffer bytes = CharString_bufferConst(oxc::StringView(image, sizeof(image) - 1).handle());

	Test_readTransfer(t, 4, [&](const oxc::file::Types &types, oxc::Buffer &out, Error *err) {
		HDRInfo info{};
		return oxc::hdr::read(bytes, types, out, info, types.memStream.type.alloc, EHDRReadFlags_KeepRGBE, err);
	});
}
