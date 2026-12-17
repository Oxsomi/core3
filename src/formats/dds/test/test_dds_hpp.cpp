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
//Rows for the formats/dds.hpp C++ wrapper: memory write/read, SubResources ownership, errors and moves.

#include "formats/dds.hpp"

namespace oxc { namespace c {
	#include "test_dds_shared.h"
}}

//NEVER defined, and they do not need to be: an unevaluated operand does not odr-use what it names.
const oxc::StringView &ddsHppTypeCheckLoc();
const oxc::file::Types &ddsHppTypeCheckTypes();
const oxc::MemoryStreamType &ddsHppTypeCheckMemTypes();
const oxc::c::Buffer &ddsHppTypeCheckBytes();
oxc::Buffer &ddsHppTypeCheckResult();
oxc::c::DDSInfo &ddsHppTypeCheckInfo();
oxc::dds::SubResources &ddsHppTypeCheckSubResources();
const oxc::c::Allocator *ddsHppTypeCheckAlloc();
oxc::c::Error *ddsHppTypeCheckError();

//Never invoked: this is a compile time check, not a test module, and test_dds_main.c does not call it.
extern "C" void Test_DDSHppTypeCheck() {

	using namespace oxc;
	using namespace oxc::c;

	//The short form, leaning on the default e_rr arguments.

	static_assert(
		sizeof(dds::read(
			ddsHppTypeCheckBytes(), ddsHppTypeCheckMemTypes(), ddsHppTypeCheckInfo(),
			ddsHppTypeCheckSubResources(), ddsHppTypeCheckAlloc()
		)) == sizeof(Bool),
		"dds::read must stay callable without e_rr and must return c::Bool"
	);

	//And the long form, every argument spelled out.

	static_assert(
		sizeof(dds::readFile(
			ddsHppTypeCheckLoc(), ddsHppTypeCheckTypes(), ddsHppTypeCheckInfo(), ddsHppTypeCheckSubResources(),
			ddsHppTypeCheckAlloc(), ddsHppTypeCheckError()
		)) == sizeof(Bool),
		"dds::readFile must stay callable with every argument spelled out and must return c::Bool"
	);

	static_assert(
		sizeof(dds::write(
			ddsHppTypeCheckResult(), ddsHppTypeCheckSubResources().handle(), ddsHppTypeCheckInfo(),
			ddsHppTypeCheckMemTypes(), ddsHppTypeCheckAlloc()
		)) == sizeof(Bool),
		"dds::write must stay callable without e_rr and must return c::Bool"
	);

	static_assert(
		sizeof(dds::writeFile(
			ddsHppTypeCheckLoc(), ddsHppTypeCheckSubResources().handle(), ddsHppTypeCheckInfo(),
			ddsHppTypeCheckTypes(), ddsHppTypeCheckAlloc(), ddsHppTypeCheckError()
		)) == sizeof(Bool),
		"dds::writeFile must stay callable with every argument spelled out and must return c::Bool"
	);
}

extern "C" void Test_DDSHpp(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "DDS/hpp");

	const MemoryStreamType types(t->alloc);

	//byte i = i: level 0 is bytes 0..63 (4x4 RGBA8), level 1 is bytes 64..79 (2x2).

	oxc::Buffer bytes(*t->alloc);

	if(!bytes.createEmptyBytes(80)) {
		Test_assert(t, "fixture bytes", false);
		return;
	}

	for(U64 i = 0; i < 80; ++i)
		bytes.handle().ptrNonConst[i] = (U8) i;

	//The C++ MemoryStream, not the C struct of the same name in oxc::c: both namespaces are in scope.
	oxc::MemoryStream stream;

	if(!oxc::MemoryStream::fromBufferRegion(bytes, types, stream)) {
		Test_assert(t, "fixture stream", false);
		return;
	}

	DDSInfo info{};
	info.w = 4;
	info.h = 4;
	info.l = 1;
	info.mips = 2;
	info.layers = 1;
	info.type = ETextureType_2D;
	info.textureFormatId = ETextureFormatId_RGBA8;

	//The fixture entries own no reference: DDS_write only reads them, and the stream stays alive
	// through the wrapper below.

	ListSubResourceData subs{};
	Error err = Error_none();
	SubResourceData entry{};

	entry.stream = stream.handle();
	entry.streamOff = 0;
	entry.streamLen = 64;

	if(!ListSubResourceData_pushBack(&subs, entry, t->alloc, &err)) {
		Test_assert(t, "fixture entry 0", false);
		return;
	}

	entry.mipId = 1;
	entry.streamOff = 64;
	entry.streamLen = 16;

	if(!ListSubResourceData_pushBack(&subs, entry, t->alloc, &err)) {
		Test_assert(t, "fixture entry 1", false);
		ListSubResourceData_free(&subs, t->alloc);
		return;
	}

	oxc::Buffer file(*t->alloc);

	Test_assert(t, "writeSize", dds::write(file, subs, info, types, t->alloc, &err));
	Test_assert(t, "writeSize length", Buffer_length(file.handle()) == 208);

	const U8 magic[] = { 'D', 'D', 'S', ' ' };
	Test_assert(
		t, "writeMagic", Buffer_length(file.handle()) >= 4 &&
		Buffer_eq(
			Buffer_createRef(file.handle().ptrNonConst, 4), Buffer_createRefConst(magic, sizeof(magic))
		)
	);

	dds::SubResources result;
	DDSInfo readInfo{};

	Test_assert(t, "readInfo", dds::read(file.handle(), types, readInfo, result, t->alloc, &err));
	Test_assert(t, "readInfo fields", readInfo.w == 4 && readInfo.h == 4 && readInfo.l == 1 &&
		readInfo.mips == 2 && readInfo.layers == 1 && readInfo.textureFormatId == ETextureFormatId_RGBA8
	);

	Test_assert(t, "readEntries length", result.length() == 2);
	Test_assert(t, "readEntries mip 0", result.length() == 2 && result[0].mipId == 0 && result[0].streamLen == 64);
	Test_assert(t, "readEntries mip 1", result.length() == 2 && result[1].mipId == 1 && result[1].streamLen == 16);

	{

		const U8 level1[] = {
			64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79
		};

		oxc::Buffer pixels(*t->alloc);

		Test_assert(t, "pixelsLevel1", result.pixels(1, pixels, &err));
		Test_assert(
			t, "pixelsLevel1 bytes", Buffer_length(pixels.handle()) == 16 &&
			Buffer_eq(pixels.handle(), Buffer_createRefConst(level1, sizeof(level1)))
		);
	}

	{
		oxc::Buffer pixels(*t->alloc);
		const Bool refused = !result.pixels(2, pixels, &err);

		Test_assert(
			t, "pixelsOutOfRange", refused && err.genericError == EGenericError_OutOfBounds && err.paramId == 0 &&
			err.errorSubId ==
			Error_outOfBounds(0, 2, 2, "dds::SubResources::pixels()::i out of bounds").errorSubId &&
			Buffer_length(pixels.handle()) == 0
		);
	}

	{
		dds::SubResources moved = std::move(result);
		Test_assert(t, "moveTransfers", moved.length() == 2 && result.length() == 0);
	}

	{
		//A copy of the file with its first byte zeroed: DDS_read's magic refusal, errorSubId 2.

		oxc::Buffer bad(*t->alloc);

		if(!bad.createEmptyBytes(Buffer_length(file.handle()))) {
			Test_assert(t, "readBadMagic copy", false);
			return;
		}

		Buffer_memcpy(Buffer_createRef(bad.handle().ptrNonConst, Buffer_length(file.handle())), file.handle());

		bad.handle().ptrNonConst[0] = 0;

		dds::SubResources badResult;
		DDSInfo badInfo{};
		const Error none = Error_none();
		err = none;

		Test_assert(t, "readBadMagic", !dds::read(bad.handle(), types, badInfo, badResult, t->alloc, &err));
		Test_assert(
			t, "readBadMagic subId", err.genericError == EGenericError_InvalidParameter && err.paramId == 0 &&
			err.errorSubId == 2 && badResult.length() == 0
		);
	}

	{
		//Two entries cannot fill three mips: DDS_write refuses, and result stays empty.

		DDSInfo mismatch = info;
		mismatch.mips = 3;

		oxc::Buffer mismatchFile(*t->alloc);

		Test_assert(t, "writeMismatch", !dds::write(mismatchFile, subs, mismatch, types, t->alloc, &err));
		Test_assert(t, "writeMismatch empty", Buffer_length(mismatchFile.handle()) == 0);
	}

	{
		//BC7 needs the DXT10 header: 128 + 20 + 4 blocks of 16 bytes = 212.

		oxc::Buffer bc7Bytes(*t->alloc);

		if(!bc7Bytes.createEmptyBytes(64)) {
			Test_assert(t, "bc7Size bytes", false);
			return;
		}

		oxc::MemoryStream bc7Stream;

		if(!oxc::MemoryStream::fromBufferRegion(bc7Bytes, types, bc7Stream)) {
			Test_assert(t, "bc7Size stream", false);
			return;
		}

		DDSInfo bc7Info{};
		bc7Info.w = 8;
		bc7Info.h = 8;
		bc7Info.l = 1;
		bc7Info.mips = 1;
		bc7Info.layers = 1;
		bc7Info.type = ETextureType_2D;
		bc7Info.textureFormatId = ETextureFormatId_BC7;

		ListSubResourceData bc7Subs{};
		SubResourceData bc7Entry{};
		bc7Entry.stream = bc7Stream.handle();
		bc7Entry.streamOff = 0;
		bc7Entry.streamLen = 64;

		if(!ListSubResourceData_pushBack(&bc7Subs, bc7Entry, t->alloc, &err)) {
			Test_assert(t, "bc7Size entry", false);
			return;
		}

		oxc::Buffer bc7File(*t->alloc);

		Test_assert(t, "bc7Size", dds::write(bc7File, bc7Subs, bc7Info, types, t->alloc, &err));
		Test_assert(t, "bc7Size length", Buffer_length(bc7File.handle()) == 212);

		ListSubResourceData_free(&bc7Subs, t->alloc);
	}

	{
		//One success row with e_rr NULL, both directions.

		oxc::Buffer noErrFile(*t->alloc);

		Test_assert(t, "eRrNull write", dds::write(noErrFile, subs, info, types, t->alloc));
		Test_assert(t, "eRrNull write length", Buffer_length(noErrFile.handle()) == 208);

		dds::SubResources noErrResult;
		DDSInfo noErrInfo{};

		Test_assert(t, "eRrNull read", dds::read(noErrFile.handle(), types, noErrInfo, noErrResult, t->alloc));
		Test_assert(t, "eRrNull read length", noErrResult.length() == 2);
	}

	ListSubResourceData_free(&subs, t->alloc);
}
