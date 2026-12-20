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

//formats/dds/test/test_dds_read_reasons.cpp
//Each DDS_read refusal has its own errorSubId

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "test_dds_shared.h"
	#include "formats/dds/dds_file.h"

	struct DDSRefusalRow { const C8 *name; U32 subId; Bool dxt10; U64 size; Bool unreadable; void (*patch)(DDSHeaderMax &d); };

	static const DDSRefusalRow rows[] = {
		{ "stream not readable", 1, false, 144, true, [](DDSHeaderMax &) {} },
		{ "magic zero", 2, false, 144, false, [](DDSHeaderMax &d) { d.header.magicNumber = 0; } },
		{ "header size 123", 3, false, 144, false, [](DDSHeaderMax &d) { d.header.size = 123; } },
		{ "pixel format size 31", 4, false, 144, false, [](DDSHeaderMax &d) { d.header.format.size = 31; } },
		{ "pixel flag YUV", 5, false, 144, false, [](DDSHeaderMax &d) {
			d.header.format.flags = (EDDSPixelFormatFlag) (d.header.format.flags | (1 << 9));
		}},
		{ "pitch and linearSize flags", 6, false, 144, false, [](DDSHeaderMax &d) {
			d.header.flags = (EDDSFlag) (d.header.flags | EDDSFlag_Pitch | EDDSFlag_LinearSize);
		}},
		{ "header flag bit 5", 7, false, 144, false, [](DDSHeaderMax &d) {
			d.header.flags = (EDDSFlag) (d.header.flags | (1 << 5));
		}},
		{ "caps flag1 bit 0", 8, false, 144, false, [](DDSHeaderMax &d) {
			d.header.caps.flag1 = (EDDSCapsFlags1) (d.header.caps.flag1 | 1);
		}},
		{ "caps flag2 bit 0", 9, false, 144, false, [](DDSHeaderMax &d) {
			d.header.caps.flag2 = (EDDSCapsFlags2) (d.header.caps.flag2 | 1);
		}},
		{ "width zero", 10, false, 144, false, [](DDSHeaderMax &d) { d.header.width = 0; } },
		{ "height zero", 10, false, 144, false, [](DDSHeaderMax &d) { d.header.height = 0; } },
		{ "depth flag with depth zero", 11, false, 144, false, [](DDSHeaderMax &d) {
			d.header.flags = (EDDSFlag) (d.header.flags | EDDSFlag_Depth);
			d.header.depth = 0;
		}},
		{ "mips exceeds available", 12, false, 144, false, [](DDSHeaderMax &d) { d.header.mips = 3; } },
		{ "DXT10 header truncated", 13, true, 147, false, [](DDSHeaderMax &) {} },
		{ "DX10 format 1", 14, true, 164, false, [](DDSHeaderMax &d) { d.header10.format = 1; } },
		{ "texture dim 1", 15, true, 164, false, [](DDSHeaderMax &d) { d.header10.dim = (EDX10Dim) 1; } },
		{ "arraySize zero", 16, true, 164, false, [](DDSHeaderMax &d) { d.header10.arraySize = 0; } },
		{ "3D arraySize 2", 16, true, 164, false, [](DDSHeaderMax &d) {
			d.header10.dim = EDX10Dim_3D;
			d.header10.arraySize = 2;
		}},
		{ "misc flag bit 0", 17, true, 164, false, [](DDSHeaderMax &d) { d.header10.miscFlag = (EDX10Misc) 1; } },
		{ "volume flag on 2D", 18, true, 164, false, [](DDSHeaderMax &d) { d.header.caps.flag2 = EDDSCapsFlags2_Volume; } },
		{ "IsCube without cubemap", 19, true, 164, false, [](DDSHeaderMax &d) { d.header10.miscFlag = EDX10Misc_IsCube; } },
		//0x2AAAAAAB is U32_MAX / 6 + 1
		{ "cube array too large", 20, true, 164, false, [](DDSHeaderMax &d) {
			d.header10.miscFlag = EDX10Misc_IsCube;
			d.header.caps.flag2 = EDDSCapsFlags2_Cubemap;
			d.header10.arraySize = 0x2AAAAAAB;
		}},
		{ "alpha mode count", 21, true, 164, false, [](DDSHeaderMax &d) { d.header10.miscFlags2 = EDX10AlphaMode_Count; } },
		{ "DX10 depth format", 22, true, 164, false, [](DDSHeaderMax &d) { d.header10.format = 40; } },
		{ "cubemap bits incomplete", 23, false, 144, false, [](DDSHeaderMax &d) {
			d.header.caps.flag2 = (EDDSCapsFlags2) 0x0200;
		}},
		{ "cubemap and volume bits", 24, false, 144, false, [](DDSHeaderMax &d) {
			d.header.caps.flag2 = (EDDSCapsFlags2) (EDDSCapsFlags2_Cubemap | EDDSCapsFlags2_Volume);
		}},
		{ "rgbBitCount 24", 25, false, 144, false, [](DDSHeaderMax &d) { d.header.format.rgbBitCount = 24; } },
		{ "format magic 7", 25, true, 164, false, [](DDSHeaderMax &d) { d.header.format.magicNumber = 7; } },
		{ "depth without volume", 26, false, 144, false, [](DDSHeaderMax &d) {
			d.header.flags = (EDDSFlag) (d.header.flags | EDDSFlag_Depth);
			d.header.depth = 5;
		}},
		{ "width and height 2^29", 27, false, 144, false, [](DDSHeaderMax &d) { d.header.width = d.header.height = 1 << 29; } },
		{ "mip bytes overflow", 29, true, 164, false, [](DDSHeaderMax &d) {
			d.header10.format = 2;
			d.header.width = d.header.height = 32768;
			d.header10.arraySize = 0x80000000;
		}},
		{ "pixel bytes truncated", 30, false, 143, false, [](DDSHeaderMax &) {} },
	};

	static void Test_DDSReadRefusal(Test *t, const DDSRefusalRow &row) {

		DDSHeaderMax d = makeHeader(2, 2, 1, (EDDSFlag) 0);

		if(row.dxt10)
			makeDX10(&d, ETextureFormatId_toDXFormat(ETextureFormatId_RGBA8), EDX10Dim_2D, 1, (EDX10Misc) 0);

		row.patch(d);

		U8 file[164]{};
		const U64 headerSize = row.dxt10 ? sizeof(DDSHeaderMax) : sizeof(DDSHeader);

		Buffer_memcpy(Buffer_createRef(file, headerSize), Buffer_createRefConst(&d, headerSize));

		MemoryStreamType types(t->alloc);
		oxc::Buffer bytesBuf(*t->alloc);

		if(!bytesBuf.createEmptyBytes(row.size)) {
			Test_assert(t, row.name, false);
			return;
		}

		Buffer_memcpy(Buffer_createRef(bytesBuf.handle().ptrNonConst, row.size), Buffer_createRefConst(file, row.size));

		oxc::MemoryStream stream;

		if(!oxc::MemoryStream::fromBufferRegion(bytesBuf, types, stream)) {
			Test_assert(t, row.name, false);
			return;
		}

		if(row.unreadable)
			stream.data()->parent.read = nullptr;

		Error err = Error_none();
		DDSInfo info{};
		ListSubResourceData res{};
		U64 off = 0;

		DDS_read(stream.handle(), &off, &info, t->alloc, &res, &err);

		Test_assert(t, row.name, err.genericError == EGenericError_InvalidParameter && err.paramId == 0 &&
			err.errorSubId == row.subId
		);
	}
}}

extern "C" void Test_DDSReadReasons(oxc::c::Test *t) {

	using namespace oxc::c;

	Test_setModule(t, "DDS/readReasons");

	for(const DDSRefusalRow &row : rows)
		Test_DDSReadRefusal(t, row);
}
