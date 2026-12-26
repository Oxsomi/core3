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

//formats/dds/test/test_dds_hpp.cpp

#include "formats/dds.hpp"

namespace oxc { namespace c {
	#include "test_dds_shared.h"
}}

using namespace oxc::c;

//The file functions need a platform, which this suite doesn't have. This is never called and checks that they compile

inline Bool copyFile(
	const oxc::StringView &from, const oxc::StringView &to, const oxc::file::Types &types, const Allocator *alloc
) {
	DDSInfo info{};
	oxc::dds::SubResources images;
	return
		oxc::dds::readFile(from, types, info, images, alloc) &&
		oxc::dds::writeFile(to, images.handle(), info, types, alloc);
}

extern "C" void Test_DDSHpp(Test *t) {

	Test_setModule(t, "DDS/hpp");

	//4x4 RGBA8 with a 2x2 mip behind it

	U8 source[80];

	for(U8 i = 0; i < 80; ++i)
		source[i] = i;

	const oxc::MemoryStreamType types(t->alloc);
	MemoryStreamRef *raw = NULL;

	if(!Test_assert(t, "createSource", MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(source, sizeof(source)), 0, 0, EMemoryStreamFlags_None, &types.type, &raw, &t->err
	)))
		return;

	const oxc::RefPtr<MemoryStream> stream = oxc::RefPtr<MemoryStream>::adopt(raw);

	SubResourceData entries[2] = {};
	entries[0].stream = entries[1].stream = stream.handle();
	entries[0].streamLen = 64;
	entries[1].streamOff = 64;
	entries[1].streamLen = 16;
	entries[1].mipId = 1;

	ListSubResourceData list{};
	const Bool createdList = ListSubResourceData_createRef(entries, 2, &list, &t->err);
	Test_assert(t, "createList", createdList);

	DDSInfo info{};
	info.w = info.h = 4;
	info.l = info.layers = 1;
	info.mips = 2;
	info.type = ETextureType_2D;
	info.textureFormatId = ETextureFormatId_RGBA8;

	oxc::Buffer file(*t->alloc);
	const Bool written = oxc::dds::write(file, list, info, types, t->alloc, &t->err);
	Test_assert(t, "write", written);

	DDSInfo readInfo{};
	oxc::dds::SubResources images;
	const Bool read = oxc::dds::read(file.handle(), types, readInfo, images, t->alloc, &t->err);

	if(Test_assert(t, "read", read) && Test_assert(t, "readCount", images.length() == 2)) {

		Test_assert(t, "readSize", readInfo.w == 4 && readInfo.h == 4 && readInfo.mips == 2);
		Test_assert(t, "readFormat", readInfo.textureFormatId == ETextureFormatId_RGBA8);

		const oxc::dds::SubResources moved = std::move(images);
		Test_assert(t, "move", moved.length() == 2 && !images.length());

		oxc::Buffer pixels(*t->alloc);
		const Bool copied = moved.pixels(1, pixels, &t->err);
		Test_assert(t, "pixels", copied && Buffer_eq(pixels.handle(), Buffer_createRefConst(source + 64, 16)));

		Error err = Error_none();
		const Bool outOfBounds = moved.pixels(2, pixels, &err);
		Test_assert(t, "pixelsOutOfBounds", !outOfBounds && err.genericError == EGenericError_OutOfBounds);
		Test_assert(t, "pixelsEmpty", !Buffer_length(pixels.handle()));
	}

	const Bool readAgain = oxc::dds::read(file.handle(), types, readInfo, images, t->alloc, &t->err);
	Test_assert(t, "readAgain", readAgain);

	info.mips = 3;
	Error err = Error_none();
	const Bool missingMip = oxc::dds::write(file, list, info, types, t->alloc, &err);
	Test_assert(t, "writeMissingMip", !missingMip);
	Test_assert(t, "writeFailedEmpty", !Buffer_length(file.handle()));

	const Buffer notDDS = Buffer_createRefConst(source, sizeof(source));
	const Bool readSource = oxc::dds::read(notDDS, types, readInfo, images, t->alloc, &err);
	Test_assert(t, "readNotDDS", !readSource);
	Test_assert(t, "readFailedEmpty", !images.length());
}
