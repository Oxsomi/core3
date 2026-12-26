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

//formats/hdr/test/test_hdr_read_header.cpp

#include "types/container/memory_stream.hpp"
#include "types/container/buffer.hpp"
#include "types/container/texture_format.hpp"
#include "formats/hdr.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Rows are small hand written Radiance files; expected values come from the format spec and
// byte counts, never from the code under test; each row runs with a real Error and with NULL e_rr

struct HDRHeaderCase {
	const C8 *name;
	const void *bytes;
	U64 len;
	Bool expectOk;
	EHDRReadFlags flags;
	U64 inputOff;
	U32 w;
	U32 h;
	F32 exposure;
	U8 formatId;
	U64 expectOff;
	EGenericError expectError;
};

static const HDRHeaderCase hdrReadHeaderValidCases[] = {

	//name, bytes, len, expected success, flags, inputOff, w, h, exposure, format id, dataOffset
	//
	{ .name = "radiance magic", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 45, .expectOk = true,
		.flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1, .formatId = ETextureFormatId_RGBA32f,
		.expectOff = 45
	},
	{ .name = "rgbe magic", .bytes = "#?RGBE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 41, .expectOk = true,
		.flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1, .formatId = ETextureFormatId_RGBA32f,
		.expectOff = 41
	},
	{ .name = "keep rgbe plane", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 45, .expectOk = true,
		.flags = EHDRReadFlags_KeepRGBE, .inputOff = 0, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA8u,
		.expectOff = 45
	},
	{ .name = "exact fit 65536", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 65536 +X 65536\n", .len = 53,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 65536, .h = 65536, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 53
	},
	{ .name = "one texel", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n", .len = 45, .expectOk = true,
		.flags = EHDRReadFlags_None, .inputOff = 0, .w = 1, .h = 1, .exposure = 1, .formatId = ETextureFormatId_RGBA32f,
		.expectOff = 45
	},
	{ .name = "offset before pixels", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 3\n"
		"\x80@ \x81\x80@ \x81\x80@ \x81\x80@ \x81\x80@ \x81\x80@ \x81", .len = 69, .expectOk = true,
		.flags = EHDRReadFlags_None, .inputOff = 0, .w = 3, .h = 2, .exposure = 1, .formatId = ETextureFormatId_RGBA32f,
		.expectOff = 45
	},
	{ .name = "off as start offset", .bytes = "JUNKBYTES#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 54,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 9, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 54
	},
	{ .name = "line length 255",
		.bytes = "#?RADIANCEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
		"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
		"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 290,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 290
	},
	{ .name = "crlf line ends", .bytes = "#?RADIANCE\r\nFORMAT=32-bit_rle_rgbe\r\n\r\n-Y 2 +X 3\r\n", .len = 49,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 3, .h = 2, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 49
	},
};

static const HDRHeaderCase hdrReadHeaderExposureCases[] = {

	//name, bytes, len, expected success, flags, inputOff, w, h, exposure, format id, dataOffset
	//
	{ .name = "exposure 2", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=2\n\n-Y 4 +X 4\n", .len = 56,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 2,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 56
	},
	{ .name = "exposure cumulative", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=2\nEXPOSURE=3\n\n-Y 4 +X 4\n",
		.len = 67, .expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 6,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 67
	},
	{ .name = "exposure fraction", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=0.5\n\n-Y 4 +X 4\n", .len = 58,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 0.5,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 58
	},
	{ .name = "exposure zero ignored", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=0\n\n-Y 4 +X 4\n", .len = 56,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 56
	},
	{ .name = "exposure negative ignored", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=-1\n\n-Y 4 +X 4\n",
		.len = 57, .expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 57
	},
	{ .name = "exposure garbage ignored", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=abc\n\n-Y 4 +X 4\n",
		.len = 58, .expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 58
	},
	{ .name = "exposure empty ignored", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=\n\n-Y 4 +X 4\n", .len = 55,
		.expectOk = true, .flags = EHDRReadFlags_None, .inputOff = 0, .w = 4, .h = 4, .exposure = 1,
		.formatId = ETextureFormatId_RGBA32f, .expectOff = 55
	},
};

static const HDRHeaderCase hdrReadHeaderRefusedCases[] = {

	//name, bytes, len, expected success, expected error kind
	//
	{ .name = "no magic", .bytes = "GARBAGE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 42, .expectOk = false,
		.expectError = EGenericError_InvalidParameter
	},
	{ .name = "empty first line", .bytes = "\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 35, .expectOk = false,
		.expectError = EGenericError_InvalidParameter
	},
	{ .name = "empty file", .bytes = "", .len = 0, .expectOk = false, .expectError = EGenericError_OutOfBounds },
	{ .name = "no format", .bytes = "#?RADIANCE\n\n-Y 4 +X 4\n", .len = 22, .expectOk = false,
		.expectError = EGenericError_InvalidParameter
	},
	{ .name = "format xyze", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_xyze\n\n-Y 4 +X 4\n", .len = 45, .expectOk = false,
		.expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "format truncated", .bytes = "#?RADIANCE\nFORMAT=\n\n-Y 4 +X 4\n", .len = 30, .expectOk = false,
		.expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "no blank line", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n-Y 4 +X 4\n", .len = 44, .expectOk = false,
		.expectError = EGenericError_OutOfBounds
	},
	{ .name = "truncated after blank", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n", .len = 35, .expectOk = false,
		.expectError = EGenericError_OutOfBounds
	},
	{ .name = "no width", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4\n", .len = 40, .expectOk = false,
		.expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "no height", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y\n", .len = 38, .expectOk = false,
		.expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "empty resolution", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n\n", .len = 36, .expectOk = false,
		.expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "zero height", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 0 +X 4\n", .len = 45, .expectOk = false,
		.expectError = EGenericError_InvalidParameter
	},
	{ .name = "zero width", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 0\n", .len = 45, .expectOk = false,
		.expectError = EGenericError_InvalidParameter
	},
	{ .name = "height over limit", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 65537 +X 4\n", .len = 49,
		.expectOk = false, .expectError = EGenericError_OutOfBounds
	},
	{ .name = "width over limit", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 65537\n", .len = 49,
		.expectOk = false, .expectError = EGenericError_OutOfBounds
	},
	{ .name = "height u64 max digits", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 18446744073709551615 +X 4\n",
		.len = 64, .expectOk = false, .expectError = EGenericError_OutOfBounds
	},
	{ .name = "header line too long",
		.bytes = "#?RADIANCEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
		"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
		"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n", .len = 291,
		.expectOk = false, .expectError = EGenericError_OutOfBounds
	},
	{ .name = "orientation +y +x", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n+Y 3 +X 4\n", .len = 45,
		.expectOk = false, .expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "orientation -y -x", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 3 -X 4\n", .len = 45,
		.expectOk = false, .expectError = EGenericError_UnsupportedOperation
	},
	{ .name = "orientation +x +y", .bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n+X 4 +Y 3\n", .len = 45,
		.expectOk = false, .expectError = EGenericError_UnsupportedOperation
	},
};

//A refusal has to leave *off and *info exactly as it found them, so every run starts from a
// sentinel and a refusal asserts the sentinel is still there.

static HDRInfo headerInfoSentinel() {

	HDRInfo info = {};

	info.w = 0x1111;
	info.h = 0x2222;
	info.exposure = 7.25f;
	info.textureFormatId = 0xEE;
	return info;
}

static Bool headerInfoUntouched(const HDRInfo *info) {
	return info->w == 0x1111 && info->h == 0x2222 && info->exposure == 7.25f && info->textureFormatId == 0xEE;
}

//One row, run twice: once with a real Error, once with e_rr NULL. A refusal has to carry its
// documented kind, refuse silently without an Error, and leave the outputs untouched.

static void runHeaderCase(Test *t, const HDRHeaderCase *c) {

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	oxc::RefPtr<MemoryStream> src;
	MemoryStreamRef *raw = NULL;
	HDRInfo info = headerInfoSentinel();
	U64 off = c->inputOff;
	Error err = Error_none();
	Bool setup = false;

	if(c->len)
		setup = MemoryStream_createFromBufferRegion(
			Buffer_createRefConst(c->bytes, c->len), 0, c->len, EMemoryStreamFlags_None,
			&type, &raw, &t->err
		);

	else setup = MemoryStream_create(0, EMemoryStreamFlags_None, &type, &raw, &t->err);

	src = oxc::RefPtr<MemoryStream>::adopt(raw);

	if(!Test_assert(t, c->name, setup))
		return;

	const Bool ok = HDR_readHeader(src.handle(), &off, c->flags, &info, t->alloc, &err);

	Test_assert(t, c->name, ok == c->expectOk);

	if(ok) {

		Test_assert(t, c->name, err.genericError == EGenericError_None);
		Test_assert(t, c->name, info.w == c->w);
		Test_assert(t, c->name, info.h == c->h);
		Test_assert(t, c->name, info.exposure == c->exposure);
		Test_assert(t, c->name, info.textureFormatId == c->formatId);
		Test_assert(t, c->name, off == c->expectOff);
	}

	else {
		Test_assert(t, c->name, err.genericError == c->expectError);
		Test_assert(t, c->name, off == c->inputOff);
		Test_assert(t, c->name, headerInfoUntouched(&info));
	}

	off = c->inputOff;
	info = headerInfoSentinel();

	const Bool okNull = HDR_readHeader(src.handle(), &off, c->flags, &info, t->alloc, NULL);

	Test_assert(t, c->name, okNull == c->expectOk);

	if(!okNull) {
		Test_assert(t, c->name, off == c->inputOff);
		Test_assert(t, c->name, headerInfoUntouched(&info));
	}
}

extern "C" void Test_HDRReadHeaderValid(Test *t) {
	Test_setModule(t, "HDR_readHeader: headers from the Radiance spec");
	for(U64 i = 0; i < sizeof(hdrReadHeaderValidCases) / sizeof(hdrReadHeaderValidCases[0]); ++i)
		runHeaderCase(t, &hdrReadHeaderValidCases[i]);
}

extern "C" void Test_HDRReadHeaderExposure(Test *t) {
	Test_setModule(t, "HDR_readHeader: EXPOSURE lines multiply");
	for(U64 i = 0; i < sizeof(hdrReadHeaderExposureCases) / sizeof(hdrReadHeaderExposureCases[0]); ++i)
		runHeaderCase(t, &hdrReadHeaderExposureCases[i]);
}

extern "C" void Test_HDRReadHeaderRefused(Test *t) {
	Test_setModule(t, "HDR_readHeader: refusals carry the documented kind");
	for(U64 i = 0; i < sizeof(hdrReadHeaderRefusedCases) / sizeof(hdrReadHeaderRefusedCases[0]); ++i)
		runHeaderCase(t, &hdrReadHeaderRefusedCases[i]);
}

//Each NULL argument is refused with its parameter index, once with a real Error and once with
// none; the refusal happens before anything is read, so the outputs keep whatever they held

extern "C" void Test_HDRReadHeaderNullArguments(Test *t) {

	Test_setModule(t, "HDR_readHeader: NULL arguments are refused");

	static const C8 hdr[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n";
	const U64 len = sizeof(hdr) - 1;

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *raw = NULL;

	if(!Test_assert(t, "setup", MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(hdr, len), 0, len, EMemoryStreamFlags_None,
		&type, &raw, &t->err
	)))
		return;

	const oxc::RefPtr<MemoryStream> src = oxc::RefPtr<MemoryStream>::adopt(raw);

	HDRInfo info = headerInfoSentinel();
	U64 off = 0;
	Error err = Error_none();

	Test_assert(t, "stream NULL", !HDR_readHeader(NULL, &off, EHDRReadFlags_None, &info, t->alloc, &err));
	Test_assert(t, "stream NULL kind", err.genericError == EGenericError_NullPointer && err.paramId == 0);
	Test_assert(t, "stream NULL keeps off", off == 0);
	Test_assert(t, "stream NULL keeps info", headerInfoUntouched(&info));

	err = Error_none();
	Test_assert(t, "stream NULL no e_rr", !HDR_readHeader(NULL, &off, EHDRReadFlags_None, &info, t->alloc, NULL));
	Test_assert(t, "stream NULL no e_rr keeps off", off == 0);
	Test_assert(t, "stream NULL no e_rr keeps info", headerInfoUntouched(&info));

	err = Error_none();
	Test_assert(t, "off NULL", !HDR_readHeader(src.handle(), NULL, EHDRReadFlags_None, &info, t->alloc, &err));
	Test_assert(t, "off NULL kind", err.genericError == EGenericError_NullPointer && err.paramId == 1);
	Test_assert(t, "off NULL keeps info", headerInfoUntouched(&info));

	err = Error_none();
	Test_assert(t, "off NULL no e_rr", !HDR_readHeader(src.handle(), NULL, EHDRReadFlags_None, &info, t->alloc, NULL));
	Test_assert(t, "off NULL no e_rr keeps info", headerInfoUntouched(&info));

	err = Error_none();
	Test_assert(t, "info NULL", !HDR_readHeader(src.handle(), &off, EHDRReadFlags_None, NULL, t->alloc, &err));
	Test_assert(t, "info NULL kind", err.genericError == EGenericError_NullPointer && err.paramId == 3);
	Test_assert(t, "info NULL keeps off", off == 0);

	err = Error_none();
	Test_assert(t, "info NULL no e_rr", !HDR_readHeader(src.handle(), &off, EHDRReadFlags_None, NULL, t->alloc, NULL));
	Test_assert(t, "info NULL no e_rr keeps off", off == 0);

	err = Error_none();
	Test_assert(t, "all NULL", !HDR_readHeader(NULL, NULL, EHDRReadFlags_None, NULL, t->alloc, &err));
	Test_assert(t, "all NULL kind", err.genericError == EGenericError_NullPointer && err.paramId == 0);

	err = Error_none();
	Test_assert(t, "all NULL no e_rr", !HDR_readHeader(NULL, NULL, EHDRReadFlags_None, NULL, t->alloc, NULL));
}

//HDR_readHeader makes exactly one allocation before it reads anything, so an allocator that
// refuses everything must surface as the function's failure, not as a crash

extern "C" {

static Bool refusedAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;
	retError(clean, Error_outOfMemory(0, "refusedAlloc() refuses every allocation"));

clean:
	return s_uccess;
}

static void refusedFree(void *allocator, Buffer buf) {
	(void) allocator;
	(void) buf;
}

}

static const Allocator refusedAllocator = { .alloc = refusedAlloc, .free = refusedFree };

extern "C" void Test_HDRReadHeaderFailedAlloc(Test *t) {

	Test_setModule(t, "HDR_readHeader: the one allocation can fail");

	static const C8 hdr[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n";
	const U64 len = sizeof(hdr) - 1;

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *raw = NULL;

	if(!Test_assert(t, "setup", MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(hdr, len), 0, len, EMemoryStreamFlags_None,
		&type, &raw, &t->err
	)))
		return;

	const oxc::RefPtr<MemoryStream> src = oxc::RefPtr<MemoryStream>::adopt(raw);

	HDRInfo info = headerInfoSentinel();
	U64 off = 0;
	Error err = Error_none();

	Test_assert(t, "alloc refused", !HDR_readHeader(src.handle(), &off, EHDRReadFlags_None, &info, &refusedAllocator, &err));
	Test_assert(t, "alloc refused kind", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "alloc refused keeps off", off == 0);
	Test_assert(t, "alloc refused keeps info", headerInfoUntouched(&info));

	err = Error_none();
	Test_assert(t, "alloc refused no e_rr",
		!HDR_readHeader(src.handle(), &off, EHDRReadFlags_None, &info, &refusedAllocator, NULL)
	);

	Test_assert(t, "alloc refused no e_rr keeps off", off == 0);
	Test_assert(t, "alloc refused no e_rr keeps info", headerInfoUntouched(&info));
}
