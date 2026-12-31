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

//formats/oiSH/test/test_oiSH_registers.c

#include "test_oiSH_shared.h"
#include "types/base/allocator.h"
#include "types/base/string_read_helper.h"
#include "types/container/buffer.h"
#include "types/container/list_basic_types.h"

static inline GfxBindings makeSPIRVBinding(U32 set, U32 binding) {
	GfxBindings b = GfxBindings_dummy();
	b.arr[EGfxBinaryType_SPIRV].space = set;
	b.arr[EGfxBinaryType_SPIRV].binding = binding;
	return b;
}

void Test_SHFileRegisterAddSampler(Test *t) {

	Test_setModule(t, "SHFile register: add sampler accepted");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	CharString name = CharString_createRefCStrConst("mySampler");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "add sampler",
		ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &name, NULL, b, t->alloc, &t->err)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "type is Sampler",
		(info.registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_Sampler
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterAddSamplerComparisonState(Test *t) {

	Test_setModule(t, "SHFile register: add SamplerComparisonState accepted");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Pixel, "psMain", false);
	CharString name = CharString_createRefCStrConst("myCmpSampler");
	GfxBindings b = makeSPIRVBinding(0, 1);

	Test_assert(t, "add cmp sampler",
		ListSHRegisterRuntime_addSampler(&info.registers, 0x1, true, &name, NULL, b, t->alloc, &t->err)
	);

	Test_assert(t, "type is SamplerComparisonState",
		(info.registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_SamplerComparisonState
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterDuplicateNameRejected(Test *t) {

	Test_setModule(t, "SHFile register: duplicate register name rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);

	CharString n1 = CharString_createRefCStrConst("myBuf");
	GfxBindings  b1 = makeSPIRVBinding(0, 0);
	CharString n2 = CharString_createRefCStrConst("myBuf");
	GfxBindings  b2 = makeSPIRVBinding(0, 1);    //different binding, same name

	Test_assert(t, "first ok",
		ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &n1, NULL, b1, t->alloc, NULL)
	);

	Test_assert(t, "duplicate name rejected",
		!ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &n2, NULL, b2, t->alloc, NULL)
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterDuplicateSPIRVBindingRejected(Test *t) {

	Test_setModule(t, "SHFile register: duplicate SPIRV set+binding rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);

	CharString n1 = CharString_createRefCStrConst("sampA");
	CharString n2 = CharString_createRefCStrConst("sampB");
	GfxBindings  b  = makeSPIRVBinding(0, 0);    //same set + binding for both

	Test_assert(t, "first ok",
		ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &n1, NULL, b, t->alloc, NULL)
	);

	Test_assert(t, "duplicate binding rejected",
		!ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &n2, NULL, b, t->alloc, NULL)
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterDxilRangeOverlapRejected(Test *t) {

	Test_setModule(t, "SHFile register: a DXIL register inside an array's range is rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);

	U32 dims[1] = { 4 };
	ListU32 arr = (ListU32) { 0 };
	Test_assert(t, "createRef", ListU32_createRefConst(dims, 1, &arr, &t->err));

	CharString arrayName = CharString_createRefCStrConst("texArray");
	CharString insideName = CharString_createRefCStrConst("inside");
	GfxBindings arrayB = makeDualBinding(0, 0, 0);
	GfxBindings insideB = makeDualBinding(0, 1, 2);

	Test_assert(t, "add tex[4]",
		ListSHRegisterRuntime_addTexture(
			&info.registers, ESHTextureType_Texture2D, false, false, 0x3,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&arrayName, &arr, arrayB, t->alloc, &t->err
		)
	);

	Test_assert(t, "t2 inside t0..t3 rejected",
		!ListSHRegisterRuntime_addTexture(
			&info.registers, ESHTextureType_Texture2D, false, false, 0x3,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&insideName, NULL, insideB, t->alloc, NULL
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterAddTexture(Test *t) {

	Test_setModule(t, "SHFile register: add Texture2D accepted, IsWrite not set");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Pixel, "psMain", false);
	CharString name = CharString_createRefCStrConst("myTex");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "add texture",
		ListSHRegisterRuntime_addTexture(
			&info.registers,
			ESHTextureType_Texture2D,
			false,    //not array
			false,    //not combined sampler
			0x1,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&name, NULL, b, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "is Texture2D",
		(info.registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_Texture2D
	);

	Test_assert(t, "not write",
		!(info.registers.ptr[0].reg.registerType & EGfxRegisterType_IsWrite)
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterAddRWTexture(Test *t) {

	Test_setModule(t, "SHFile register: add RWTexture2D accepted, IsWrite is set");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	CharString name = CharString_createRefCStrConst("myRWTex");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "add RW texture",
		ListSHRegisterRuntime_addRWTexture(
			&info.registers,
			ESHTextureType_Texture2D,
			false,
			0x1,
			EGfxTexturePrimitive_Count,    /* auto-detect from format */
			ETextureFormatId_RGBA8,
			&name, NULL, b, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "is write",
		info.registers.ptr[0].reg.registerType & EGfxRegisterType_IsWrite
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterArray(Test *t) {

	Test_setModule(t, "SHFile register: 1D array[4] accepted; >32 dimensions rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);

	//Valid: 1 dimension with count 4
	CharString n1 = CharString_createRefCStrConst("arrSamp");
	GfxBindings b1 = makeSPIRVBinding(0, 0);
	U32 dim4 = 4;
	ListU32 arr4 = (ListU32) { 0 };
	Test_assert(t, "createRef", ListU32_createRefConst(&dim4, 1, &arr4, &t->err));
	Test_assert(t, "array[4] accepted",
		ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &n1, &arr4, b1, t->alloc, &t->err)
	);

	//Invalid: 33 dimensions (> 32)
	CharString n2 = CharString_createRefCStrConst("arrSamp2");
	GfxBindings b2 = makeSPIRVBinding(0, 10);
	U32 dims[33];

	for (U8 i = 0; i < 33; ++i) dims[i] = 1;
	ListU32 arr33 = (ListU32) { 0 };
	Test_assert(t, "createRef(1)", ListU32_createRefConst(dims, 33, &arr33, &t->err));
	Test_assert(t, "33 dims rejected",
		!ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &n2, &arr33, b2, t->alloc, NULL)
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterHashDedup(Test *t) {

	Test_setModule(t, "SHFile register: identical register hash is silently skipped");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	CharString n1 = CharString_createRefCStrConst("myTex");
	CharString n2 = CharString_createRefCStrConst("myTex");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "first ok",
		ListSHRegisterRuntime_addTexture(
			&info.registers, ESHTextureType_Texture2D, false, false, 0x1,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&n1, NULL, b, t->alloc, &t->err
		)
	);

	//Exact same name + binding + type -> same hash -> silent skip (not an error)
	Test_assert(t, "identical silently skipped",
		ListSHRegisterRuntime_addTexture(
			&info.registers, ESHTextureType_Texture2D, false, false, 0x1,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&n2, NULL, b, t->alloc, &t->err
		)
	);

	Test_assert(t, "still only 1 register", info.registers.length == 1);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterSubpassInput(Test *t) {

	Test_setModule(t, "SHFile register: subpass input id 0..7 accepted, id >= 8 rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Pixel, "psMain", false);

	CharString n1 = CharString_createRefCStrConst("subpass0");
	GfxBindings b1 = makeSPIRVBinding(0, 0);
	Test_assert(t, "id = 0 accepted",
		ListSHRegisterRuntime_addSubpassInput(&info.registers, 0x1, &n1, b1, 0, t->alloc, &t->err)
	);

	CharString n2 = CharString_createRefCStrConst("subpass7");
	GfxBindings b2 = makeSPIRVBinding(0, 1);
	Test_assert(t, "id = 7 accepted",
		ListSHRegisterRuntime_addSubpassInput(&info.registers, 0x1, &n2, b2, 7, t->alloc, &t->err)
	);

	CharString n3 = CharString_createRefCStrConst("subpass8");
	GfxBindings b3 = makeSPIRVBinding(0, 2);
	Test_assert(t, "id = 8 rejected",
		!ListSHRegisterRuntime_addSubpassInput(&info.registers, 0x1, &n3, b3, 8, t->alloc, NULL)
	);

	Test_assert(t, "exactly 2 registered", info.registers.length == 2);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterStoredInBinary(Test *t) {

	Test_setModule(t, "SHFile register: registers attached to SHBinaryInfo are stored after addBinary");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);

	CharString sampName = CharString_createRefCStrConst("gSampler");
	GfxBindings sampB = makeSPIRVBinding(0, 0);
	Test_assert(t, "add sampler to info",
		ListSHRegisterRuntime_addSampler(&info.registers, 0x1, false, &sampName, NULL, sampB, t->alloc, &t->err)
	);

	CharString texName = CharString_createRefCStrConst("gTexture");
	GfxBindings texB = makeSPIRVBinding(0, 1);
	Test_assert(t, "add texture to info",
		ListSHRegisterRuntime_addTexture(
			&info.registers, ESHTextureType_Texture2D, false, false, 0x1,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&texName, NULL, texB, t->alloc, &t->err
		)
	);

	Test_assert(t, "addBinary ok", SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	Test_assert(t, "1 binary",     sh.binaries.length == 1);
	Test_assert(t, "2 registers",  sh.binaries.ptr[0].registers.length == 2);

	SHFile_free(&sh, t->alloc);
}

static SBFile makeCBufferSBFile(Test *t) {

	SBFile sb = { 0 };

	if (!SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &sb, &t->err)) {
		Test_assert(t, "makeCBufferSBFile: create", false);
		return sb;
	}

	CharString nameA = CharString_createRefCStrConst("time");
	CharString nameB = CharString_createRefCStrConst("pad");

	if (
		!SBFile_addVariableAsType(&sb, &nameA, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err) ||
		!SBFile_addVariableAsType(&sb, &nameB, 4, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err)
	) {
		Test_assert(t, "makeCBufferSBFile: addVar", false);
		SBFile_free(&sb, t->alloc);
		return (SBFile) { 0 };
	}

	return sb;
}

static SBFile makeTightSBFile(Test *t) {

	SBFile sb = { 0 };

	if (!SBFile_create(ESBSettingsFlags_IsTightlyPacked, 8, t->alloc, &sb, &t->err)) {
		Test_assert(t, "makeTightSBFile: create", false);
		return sb;
	}

	CharString nameA = CharString_createRefCStrConst("x");
	CharString nameB = CharString_createRefCStrConst("y");

	if (
		!SBFile_addVariableAsType(&sb, &nameA, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err) ||
		!SBFile_addVariableAsType(&sb, &nameB, 4, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err)
	) {
		Test_assert(t, "makeTightSBFile: addVar", false);
		SBFile_free(&sb, t->alloc);
		return (SBFile) { 0 };
	}

	return sb;
}

static SBFile makeCBufferSBFileOfSize(U32 size, Test *t) {

	SBFile sb = { 0 };

	if (!SBFile_create(ESBSettingsFlags_None, size, t->alloc, &sb, &t->err)) {
		Test_assert(t, "makeCBufferSBFileOfSize: create", false);
		return sb;
	}

	CharString name = CharString_createRefCStrConst("data");
	if (!SBFile_addVariableAsType(&sb, &name, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err)) {
		Test_assert(t, "makeCBufferSBFileOfSize: addVar", false);
		SBFile_free(&sb, t->alloc);
		return (SBFile) { 0 };
	}

	return sb;
}
void Test_SHFileRegisterAddConstantBuffer(Test *t) {

	Test_setModule(t, "SHFile register: add ConstantBuffer accepted, type and write flag correct");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	SBFile cbSB = makeCBufferSBFile(t);
	CharString name = CharString_createRefCStrConst("MyCB");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "add CB",
		ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_ConstantBuffer, false, 0x1,
			&name, NULL, &cbSB, b, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "type is ConstantBuffer",
		(info.registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_ConstantBuffer
	);

	Test_assert(t, "not write",
		!(info.registers.ptr[0].reg.registerType & EGfxRegisterType_IsWrite)
	);

	SBFile_free(&cbSB, t->alloc);
	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterAddByteAddressBuffer(Test *t) {

	Test_setModule(t, "SHFile register: add ByteAddressBuffer (read and write variants)");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	CharString n1 = CharString_createRefCStrConst("myBAB");
	GfxBindings b1 = makeSPIRVBinding(0, 0);

	Test_assert(t, "add BAB read",
		ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_ByteAddressBuffer, false, 0x1,
			&n1, NULL, NULL, b1, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "BAB not write",
		!(info.registers.ptr[0].reg.registerType & EGfxRegisterType_IsWrite)
	);

	CharString n2 = CharString_createRefCStrConst("myRWBAB");
	GfxBindings b2 = makeSPIRVBinding(0, 1);
	Test_assert(t, "add BAB write",
		ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_ByteAddressBuffer, true, 0x1,
			&n2, NULL, NULL, b2, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 2", info.registers.length == 2);
	Test_assert(t, "RW BAB write flag set",
		info.registers.ptr[1].reg.registerType & EGfxRegisterType_IsWrite
	);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterAddStructuredBuffer(Test *t) {

	Test_setModule(t, "SHFile register: add StructuredBuffer and RWStructuredBuffer accepted");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	SBFile sbRead = makeTightSBFile(t);
	CharString n1 = CharString_createRefCStrConst("mySB");
	GfxBindings b1 = makeSPIRVBinding(0, 0);

	Test_assert(t, "add SB read",
		ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_StructuredBuffer, false, 0x1,
			&n1, NULL, &sbRead, b1, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "SB type",
		(info.registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_StructuredBuffer
	);

	SBFile sbWrite = makeTightSBFile(t);
	CharString n2 = CharString_createRefCStrConst("myRWSB");
	GfxBindings b2 = makeSPIRVBinding(0, 1);
	Test_assert(t, "add RW SB",
		ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_StructuredBuffer, true, 0x1,
			&n2, NULL, &sbWrite, b2, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 2", info.registers.length == 2);
	Test_assert(t, "RW SB write flag set",
		info.registers.ptr[1].reg.registerType & EGfxRegisterType_IsWrite
	);

	SBFile_free(&sbRead,  t->alloc);
	SBFile_free(&sbWrite, t->alloc);
	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterAddAccelerationStructure(Test *t) {

	Test_setModule(t, "SHFile register: add AccelerationStructure accepted; write flag rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	CharString n1 = CharString_createRefCStrConst("myTLAS");
	GfxBindings b1 = makeSPIRVBinding(0, 0);

	Test_assert(t, "AS read accepted",
		ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_AccelerationStructure, false, 0x1,
			&n1, NULL, NULL, b1, t->alloc, &t->err
		)
	);

	Test_assert(t, "count 1", info.registers.length == 1);
	Test_assert(t, "AS type",
		(info.registers.ptr[0].reg.registerType & EGfxRegisterType_TypeMask) == EGfxRegisterType_AccelerationStructure
	);

	CharString n2 = CharString_createRefCStrConst("myRWTLAS");
	GfxBindings b2 = makeSPIRVBinding(0, 1);

	Test_assert(t, "AS write rejected",
		!ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_AccelerationStructure, true, 0x1,
			&n2, NULL, NULL, b2, t->alloc, NULL
		)
	);

	Test_assert(t, "still count 1", info.registers.length == 1);

	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterBufferWriteFlagRejections(Test *t) {

	Test_setModule(t, "SHFile register: ConstantBuffer and PushConstants reject isWrite");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	SBFile cbSB = makeCBufferSBFile(t);
	CharString name = CharString_createRefCStrConst("badCB");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "CB + write rejected",
		!ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_ConstantBuffer, true, 0x1,
			&name, NULL, &cbSB, b, t->alloc, NULL
		)
	);

	Test_assert(t, "count still 0", info.registers.length == 0);

	SBFile_free(&cbSB, t->alloc);
	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

void Test_SHFileRegisterConstantBufferSizeLimit(Test *t) {

	Test_setModule(t, "SHFile register: ConstantBuffer exceeding 64 KiB rejected");

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	SBFile bigCB = makeCBufferSBFileOfSize(64 * 1024 + 4, t);
	CharString name = CharString_createRefCStrConst("tooBig");
	GfxBindings b = makeSPIRVBinding(0, 0);

	Test_assert(t, "oversized CB rejected",
		!ListSHRegisterRuntime_addBuffer(
			&info.registers, ESHBufferType_ConstantBuffer, false, 0x1,
			&name, NULL, &bigCB, b, t->alloc, NULL
		)
	);

	Test_assert(t, "count still 0", info.registers.length == 0);
	SBFile_free(&bigCB, t->alloc);
	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
}

//fnv1a's step (state ^ word) * prime is a bijection in the word, so the array dimensions landing a register on
// any chosen hash are solved for, not searched for.

static U64 SHTest_modInverse(U64 v) {

	U64 x = v;        //Correct to 3 bits for odd v, and Newton doubles that every step

	for(U8 i = 0; i < 5; ++i)
		x *= 2 - v * x;

	return x;
}

static Bool SHTest_setArrays(ListU32 *arrays, U32 a, U32 b, Test *t) {
	ListU32_free(arrays, t->alloc);
	return
		ListU32_pushBack(arrays, a, t->alloc, &t->err) &&
		ListU32_pushBack(arrays, b, t->alloc, &t->err);
}

typedef struct SHRegFailAlloc { const Allocator *inner; U64 failAt, calls, frees, live; } SHRegFailAlloc;

static Bool SHRegFailAlloc_alloc(void *ptr, U64 length, Buffer *output, Error *e_rr) {

	SHRegFailAlloc *s = (SHRegFailAlloc*) ptr;

	if(++s->calls == s->failAt) { if(e_rr) *e_rr = Error_outOfMemory(0, "injected OOM"); return false; }
	if(!s->inner->alloc(s->inner->ptr, length, output, e_rr)) return false;
	++s->live;
	return true;
}

static void SHRegFailAlloc_free(void *ptr, Buffer buf) {
	SHRegFailAlloc *s = (SHRegFailAlloc*) ptr;
	s->inner->free(s->inner->ptr, buf);
	++s->frees; if(s->live) --s->live;
}

static void Test_SHFileRegisterCopyOomAndPrint(Test *t) {

	U32 dim = 4;
	ListU32 arrays = (ListU32) { 0 };
	SBFile sb = (SBFile) { 0 }, dstSb = (SBFile) { 0 };
	SHRegFailAlloc st = { t->alloc, 2, 0, 0, 0 };
	Allocator fa = { &st, SHRegFailAlloc_alloc, SHRegFailAlloc_free };
	SHRegisterRuntime dst = (SHRegisterRuntime) { 0 };
	Error err = Error_none();

	Bool ok = ListU32_createRefConst(&dim, 1, &arrays, &t->err) &&
		SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &sb, &t->err) &&
		SBFile_create(ESBSettingsFlags_CreateNoReserve, 16, t->alloc, &dstSb, &t->err);
	SHRegisterRuntime src = (SHRegisterRuntime) { .name = CharString_createRefCStrConst("copyReg"),
		.arrays = arrays, .shaderBuffer = sb, .hash = 0x1234ULL, .nameHash = 0x5678ULL };
	SHRegisterRuntime occ = (SHRegisterRuntime) { .shaderBuffer = dstSb };
	Bool oomOk = ok && !SHRegisterRuntime_createCopy(&src, &fa, &dst, &err) &&
		err.genericError == EGenericError_OutOfMemory && !st.live && st.frees == 1 && !dst.name.ptr && !dst.hash;
	Bool filledOk = ok && !SHRegisterRuntime_createCopy(&src, t->alloc, &occ, NULL) && SBFile_isFilled(&occ.shaderBuffer);
	SHRegister bad = (SHRegister) { .registerType = EGfxRegisterType_Texture2D | EGfxRegisterType_IsWrite,
		.texture = { .primitive = 0xFF, .formatId = 0xFF } };
	SHRegister sub = (SHRegister) { .registerType = EGfxRegisterType_SubpassInput, .inputAttachmentId = U16_MAX };

	Test_assert(t, "createCopy OOM rollback and filled SBFile", oomOk && filledOk);
	SHRegister_print(&bad, 0, false, t->alloc); SHRegister_print(&sub, 0, false, t->alloc);
	SBFile_free(&dstSb, t->alloc); SBFile_free(&sb, t->alloc);
}

void Test_SHFileRegisterHashCollisionKeepsBoth(Test *t) {

	Test_setModule(t, "SHFile register: a constructed hash collision is not a duplicate");

	SHBinaryInfo probe = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	SHBinaryInfo info  = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);

	ListU32 arrays = (ListU32) { 0 };
	CharString name = CharString_createNull();

	Bool ok = SHTest_setArrays(&arrays, 2, 3, t);
	name = CharString_createRefCStrConst("first");

	ok &= ListSHRegisterRuntime_addSampler(
		&info.registers, 0x1, false, &name, &arrays, makeSPIRVBinding(0, 0), t->alloc, &t->err
	);

	Test_assert(t, "first register added", ok && info.registers.length == 1);

	const U64 target = info.registers.ptr[0].hash;

	//A zeroed dimension pair exposes the state the last step folds into: state * prime.

	ok &= SHTest_setArrays(&arrays, 0, 0, t);
	name = CharString_createRefCStrConst("second");

	ok &= ListSHRegisterRuntime_addSampler(
		&probe.registers, 0x1, false, &name, &arrays, makeSPIRVBinding(0, 1), t->alloc, &t->err
	);

	Test_assert(t, "probe register added", ok && probe.registers.length == 1);

	//Solve the last step: (state ^ word) * prime == target, so word = (zeroed ^ target) * prime inverse.

	const U64 inverse = SHTest_modInverse(Buffer_fnv1a64Prime);
	const U64 solved  = (probe.registers.ptr[0].hash * inverse) ^ (target * inverse);

	ok &= SHTest_setArrays(&arrays, (U32) solved, (U32) (solved >> 32), t);
	name = CharString_createRefCStrConst("second");

	ok &= ListSHRegisterRuntime_addSampler(
		&info.registers, 0x1, false, &name, &arrays, makeSPIRVBinding(0, 1), t->alloc, &t->err
	);

	Test_assert(t, "second register added", ok);

	Test_assert(t, "the colliding register is kept rather than swallowed", info.registers.length == 2);

	Test_assert(t, "the two registers really do hash the same",
		info.registers.length == 2 && info.registers.ptr[1].hash == target
	);

	Test_assert(t, "and it is a different register",
		!SHRegisterRuntime_equals(&info.registers.ptr[0], &info.registers.ptr[1])
	);

	CharString firstName  = CharString_createRefCStrConst("first");
	CharString secondName = CharString_createRefCStrConst("second");

	Test_assert(t, "each keeps its own name and binding", (
		CharString_equalsStringSensitive(&info.registers.ptr[0].name, &firstName) &&
		CharString_equalsStringSensitive(&info.registers.ptr[1].name, &secondName) &&
		info.registers.ptr[0].reg.bindings.arr[EGfxBinaryType_SPIRV].binding == 0 &&
		info.registers.ptr[1].reg.bindings.arr[EGfxBinaryType_SPIRV].binding == 1
	));

	ok = SHTest_setArrays(&arrays, 2, 3, t);
	name = CharString_createRefCStrConst("first");

	ok &= ListSHRegisterRuntime_addSampler(
		&info.registers, 0x1, false, &name, &arrays, makeSPIRVBinding(0, 0), t->alloc, &t->err
	);

	Test_assert(t, "an actually identical register is still deduplicated", ok && info.registers.length == 2);

	ListU32_free(&arrays, t->alloc);
	ListSHRegisterRuntime_freeUnderlying(&info.registers, t->alloc);
	ListSHRegisterRuntime_freeUnderlying(&probe.registers, t->alloc);
	Test_SHFileRegisterCopyOomAndPrint(t);
}
