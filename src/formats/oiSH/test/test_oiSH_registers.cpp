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

//formats/oiSH/test/test_oiSH_registers.cpp

//One table of addRegister refusals; each row asserts genericError, paramId and errorSubId.

#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "formats/oiSH/sh_registers.h"
	#include "types/base/allocator.h"
	#include "types/base/constants.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

struct SHRegisterRefusalRow {
	const C8 *name;
	SHRegister reg;
	ListU32 *arrays;
	SBFile *sbFile;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
};

static SBFile makeSBFile(Test *t, ESBSettingsFlags flags, U32 size) {
	SBFile sb{};
	Test_assert(t, "sbFile create", SBFile_create(flags, size, t->alloc, &sb, &t->err));
	return sb;
}

static SHRegister shReg(U8 registerType, GfxBindings bindings = GfxBindings_dummy()) {
	return SHRegister{ .bindings = bindings, .registerType = registerType, .isUsedFlag = 0x1 };
}

static void assertRefusal(Test *t, const SHRegisterRefusalRow &row, ListSHRegisterRuntime *registers) {
	Error err = Error_none();
	CharString name = CharString_createRefCStrConst(row.name);
	Bool ok = ListSHRegisterRuntime_addRegister(
		registers, &name, row.arrays, row.reg, row.sbFile, t->alloc, &err
	);

	Test_assert(t, row.name,
		!ok && err.genericError == row.genericError &&
		err.paramId == row.paramId && err.errorSubId == row.errorSubId
	);
}

static void Test_SHFileRegisterCopyOomAndPrint(Test *t);

extern "C" void Test_SHFileRegisterRefusalTable(Test *t) {

	Test_setModule(t, "SHFile register: addRegister refusals each carry their own reason");

	ListSHRegisterRuntime registers{};

	SBFile cbufSB = makeSBFile(t, ESBSettingsFlags_None, 16);
	SBFile tightSB = makeSBFile(t, ESBSettingsFlags_IsTightlyPacked, 8);
	SBFile bigSB = makeSBFile(t, ESBSettingsFlags_None, (U32) (64 * KIBI + 4));

	//The duplicate rows collide with this sampler.
	GfxBindings preB = GfxBindings_dummy();
	preB.arr[EGfxBinaryType_SPIRV].space = 0;
	preB.arr[EGfxBinaryType_SPIRV].binding = 30;
	preB.arr[EGfxBinaryType_DXIL].space = 0;
	preB.arr[EGfxBinaryType_DXIL].binding = 30;

	CharString preName = CharString_createRefCStrConst("preSampler");
	Test_assert(t, "preload sampler", ListSHRegisterRuntime_addRegister(
		&registers, &preName, NULL, shReg((U8) EGfxRegisterType_Sampler, preB),
		NULL, t->alloc, &t->err
	));

	GfxBindings dupNameB = GfxBindings_dummy();
	dupNameB.arr[EGfxBinaryType_SPIRV].space = 0;
	dupNameB.arr[EGfxBinaryType_SPIRV].binding = 31;

	GfxBindings dupSpvB = GfxBindings_dummy();
	dupSpvB.arr[EGfxBinaryType_SPIRV].space = 0;
	dupSpvB.arr[EGfxBinaryType_SPIRV].binding = 30;

	GfxBindings dupDxilB = GfxBindings_dummy();
	dupDxilB.arr[EGfxBinaryType_DXIL].space = 0;
	dupDxilB.arr[EGfxBinaryType_DXIL].binding = 30;

	U32 dim = 1;
	ListU32 arrays{};
	Test_assert(t, "arrays ref", ListU32_createRefConst(&dim, 1, &arrays, &t->err));

	SHRegisterRefusalRow rows[] = {

		//addRegister refusals

		{ "rwTexCombinedSampler",
			shReg((U8) (EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite | EGfxRegisterType_IsCombinedSampler)),
			NULL, NULL, EGenericError_InvalidParameter, 2, 1
		},

		{ "subpassArrays", shReg((U8) EGfxRegisterType_SubpassInput), &arrays, NULL, EGenericError_InvalidParameter, 2, 2 },

		{ "subpassSbFile", shReg((U8) EGfxRegisterType_SubpassInput), NULL, &cbufSB, EGenericError_InvalidParameter, 2, 3 },

		{ "bufferMask",
			shReg((U8) (EGfxRegisterType_ConstantBuffer | EGfxRegisterType_IsArray)),
			NULL, NULL, EGenericError_InvalidParameter, 2, 4
		},

		{ "samplerPadding", { .bindings = GfxBindings_dummy(), .registerType = (U8) EGfxRegisterType_Sampler,
			.isUsedFlag = 0x1, .padding = 1 }, NULL, NULL, EGenericError_InvalidParameter, 2, 5
		},

		{ "subpassArrayBit",
			shReg((U8) (EGfxRegisterType_SubpassInput | EGfxRegisterType_IsArray)),
			NULL, NULL, EGenericError_InvalidParameter, 2, 6
		},

		{ "samplerSbFile", shReg((U8) EGfxRegisterType_Sampler), NULL, &cbufSB, EGenericError_InvalidParameter, 2, 7 },

		{ "textureSbFile", shReg((U8) EGfxRegisterType_Texture2D), NULL, &cbufSB, EGenericError_InvalidParameter, 2, 8 },

		{ "readonlyFormatId", { .bindings = GfxBindings_dummy(), .registerType = (U8) EGfxRegisterType_Texture2D,
			.isUsedFlag = 0x1, .texture = { .formatId = (U8) ETextureFormatId_R8 } },
			NULL, NULL, EGenericError_InvalidParameter, 3, 5
		},

		{ "asWithSbFile", shReg((U8) EGfxRegisterType_AccelerationStructure),
			NULL, &cbufSB, EGenericError_InvalidState, 0, 0
		},

		{ "cbWithoutSbFile", shReg((U8) EGfxRegisterType_ConstantBuffer), NULL, NULL, EGenericError_InvalidState, 0, 1 },

		{ "cbTightPackedSbFile", shReg((U8) EGfxRegisterType_ConstantBuffer),
			NULL, &tightSB, EGenericError_InvalidState, 0, 2
		},

		{ "cbOver64KiBSbFile", shReg((U8) EGfxRegisterType_ConstantBuffer), NULL, &bigSB, EGenericError_InvalidState, 0, 3 },

		{ "atomicWithoutWrite", shReg((U8) EGfxRegisterType_StructuredBufferAtomic),
			NULL, &tightSB, EGenericError_InvalidState, 0, 4
		},

		{ "cbWithWriteFlag", shReg((U8) (EGfxRegisterType_ConstantBuffer | EGfxRegisterType_IsWrite)),
			NULL, &cbufSB, EGenericError_InvalidState, 0, 5
		},

		//addRWTexture refusals

		{ "rwTexCompressed", { .bindings = GfxBindings_dummy(),
			.registerType = (U8) (EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite),
			.isUsedFlag = 0x1, .texture = { .primitive = (U8) EGfxTexturePrimitive_Count,
				.formatId = (U8) ETextureFormatId_BC4 } },
			NULL, NULL, EGenericError_InvalidState, 0, 0
		},

		{ "rwTexTemplateMismatch", { .bindings = GfxBindings_dummy(),
			.registerType = (U8) (EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite),
			.isUsedFlag = 0x1, .texture = { .primitive = (U8) EGfxTexturePrimitive_Float,
				.formatId = (U8) ETextureFormatId_R8 } },
			NULL, NULL, EGenericError_InvalidState, 0, 2
		},

		//detectDuplicate refusals

		{ "noValidBindings", shReg((U8) EGfxRegisterType_Sampler), NULL, NULL, EGenericError_InvalidState, 0, 0 },

		{ "preSampler", shReg((U8) EGfxRegisterType_Sampler, dupNameB), NULL, NULL, EGenericError_InvalidState, 0, 1 },

		{ "dupSpvSamp", shReg((U8) EGfxRegisterType_Sampler, dupSpvB), NULL, NULL, EGenericError_InvalidState, 0, 2 },

		{ "dupDxilSamp", shReg((U8) EGfxRegisterType_Sampler, dupDxilB), NULL, NULL, EGenericError_InvalidState, 0, 3 }
	};

	for(U64 i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
		assertRefusal(t, rows[i], &registers);

	Test_assert(t, "only the preloaded sampler registered", registers.length == 1);

	SBFile_free(&bigSB, t->alloc);
	SBFile_free(&tightSB, t->alloc);
	SBFile_free(&cbufSB, t->alloc);

	ListSHRegisterRuntime_freeUnderlying(&registers, t->alloc);
	Test_SHFileRegisterCopyOomAndPrint(t);
}

struct SHRegFailAlloc {
	const Allocator *inner;
	U64 failAt, calls, frees, live;
};

static Bool SHRegFailAlloc_alloc(void *ptr, U64 length, Buffer *output, Error *e_rr) {

	SHRegFailAlloc *s = (SHRegFailAlloc*) ptr;

	if(++s->calls == s->failAt) {
		if(e_rr)
			*e_rr = Error_outOfMemory(0, "injected OOM");

		return false;
	}

	if(!s->inner->alloc(s->inner->ptr, length, output, e_rr))
		return false;

	++s->live;
	return true;
}

static void SHRegFailAlloc_free(void *ptr, Buffer buf) {
	SHRegFailAlloc *s = (SHRegFailAlloc*) ptr;
	s->inner->free(s->inner->ptr, buf);
	++s->frees;

	if(s->live)
		--s->live;
}

static void Test_SHFileRegisterCopyOomAndPrint(Test *t) {

	U32 dim = 4;
	ListU32 arrays{};
	SBFile sb{}, dstSb{};
	SHRegFailAlloc st{ t->alloc, 2, 0, 0, 0 };
	Allocator fa{ &st, SHRegFailAlloc_alloc, SHRegFailAlloc_free };
	SHRegisterRuntime dst{};
	Error err = Error_none();

	Bool ok =
		ListU32_createRefConst(&dim, 1, &arrays, &t->err) &&
		SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &sb, &t->err) &&
		SBFile_create(ESBSettingsFlags_CreateNoReserve, 16, t->alloc, &dstSb, &t->err);

	SHRegisterRuntime src{};
	src.name = CharString_createRefCStrConst("copyReg");
	src.arrays = arrays;
	src.shaderBuffer = sb;
	src.hash = 0x1234ULL;
	src.nameHash = 0x5678ULL;

	SHRegisterRuntime occ{};
	occ.shaderBuffer = dstSb;

	Bool oomOk =
		ok && !SHRegisterRuntime_createCopy(&src, &fa, &dst, &err) &&
		err.genericError == EGenericError_OutOfMemory && !st.live && st.frees == 1 && !dst.name.ptr && !dst.hash;

	Bool filledOk =
		ok && !SHRegisterRuntime_createCopy(&src, t->alloc, &occ, NULL) && SBFile_isFilled(&occ.shaderBuffer);

	SHRegister bad{};
	bad.registerType = (U8) (EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite);
	bad.texture.primitive = 0xFF;
	bad.texture.formatId = 0xFF;

	SHRegister sub{};
	sub.registerType = (U8) EGfxRegisterType_SubpassInput;
	sub.inputAttachmentId = U16_MAX;

	Test_assert(t, "createCopy OOM rollback and filled SBFile", oomOk && filledOk);

	SHRegister_print(&bad, 0, false, t->alloc);
	SHRegister_print(&sub, 0, false, t->alloc);

	SBFile_free(&dstSb, t->alloc);
	SBFile_free(&sb, t->alloc);
}
