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

//formats/oiSH/test/test_oiSH_binary.c

#include "test_oiSH_shared.h"
#include "types/container/list_basic_types.h"
#include "types/base/guard_alloc.h"
#include "types/container/memory_stream.h"

void Test_SHFileAddBinNullGuards(Test *t) {

	Test_setModule(t, "SHFile addBinary: null guards");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	Test_assert(t, "null shFile",    !SHFile_addBinary(NULL, &info, t->alloc, NULL));
	Test_assert(t, "null binaries",  !SHFile_addBinary(&sh,  NULL,  t->alloc, NULL));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinNoBinaryData(Test *t) {

	Test_setModule(t, "SHFile addBinary: at least one binary buffer required");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("main"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
		//binaries[] all empty
	};

	Test_assert(t, "no binary data rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinZeroVendorMask(Test *t) {

	Test_setModule(t, "SHFile addBinary: zero vendorMask rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHBinaryInfo info  = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.vendorMask    = 0;
	Test_assert(t, "vendorMask = 0 rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinVendorMaskNormalized(Test *t) {

	Test_setModule(t, "SHFile addBinary: U16_MAX vendorMask normalized to all-vendors bitmask");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.vendorMask   = U16_MAX;
	Test_assert(t, "U16_MAX accepted", SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

//One identifier can hold a binary per vendor set: the identifier and the vendorMask together tell binaries apart.

void Test_SHFileAddBinPerVendor(Test *t) {

	Test_setModule(t, "SHFile addBinary: one identifier takes a binary per vendorMask");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	const U16 masks[4] = { 1 << ESHVendor_AMD, 1 << ESHVendor_NV, (U16) ((1u << ESHVendor_Count) - 1), 1 << ESHVendor_AMD };

	for(U8 i = 0; i < 4; ++i) {

		SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
		info.vendorMask = masks[i];

		const Bool added = SHFile_addBinary(&sh, &info, t->alloc, NULL);

		if(i < 3)
			Test_assert(t, "new vendorMask accepted", added);

		else Test_assert(t, "same identifier and vendorMask rejected", !added);
	}

	Test_assert(t, "three binaries", sh.binaries.length == 3);
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinVendorMaskOutOfBounds(Test *t) {

	Test_setModule(t, "SHFile addBinary: vendorMask with bits beyond ESHVendor_Count rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);

	//Set a bit beyond the valid vendor range but not the U16_MAX special case
	info.vendorMask = (U16) (1u << ESHVendor_Count);
	Test_assert(t, "oob vendorMask rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

//A file written before a vendor existed spells "any vendor" with fewer bits than we do now.
//Reading it has to restate that as today's everything, or the binary silently stops being offered to the
// vendors added since, which is a shader that runs everywhere quietly refusing to run somewhere.

void Test_SHVendorMaskWidening(Test *t) {

	Test_setModule(t, "ESHVendor: an older all-vendors mask widens to the current one");

	const U16 nowAll = ESHVendor_allMask(ESHVendor_Count);

	//Two vendors fewer, which is exactly the step that adding GOGL and MESA represented

	const U16 olderCount = (U16) (ESHVendor_Count - 2);
	const U16 olderAll = ESHVendor_allMask(olderCount);

	Test_assert(t, "older all differs from current all", olderAll != nowAll);
	Test_assert(t, "older all widens", ESHVendor_widenMask(olderAll, olderCount) == nowAll);
	Test_assert(t, "current all is left alone", ESHVendor_widenMask(nowAll, ESHVendor_Count) == nowAll);

	//A mask naming specific vendors never claimed to cover the new ones, so it must survive untouched

	const U16 justNV = (U16) (1u << ESHVendor_NV);
	const U16 nvAndAmd = (U16) ((1u << ESHVendor_NV) | (1u << ESHVendor_AMD));

	Test_assert(t, "single vendor untouched", ESHVendor_widenMask(justNV, olderCount) == justNV);
	Test_assert(t, "vendor pair untouched", ESHVendor_widenMask(nvAndAmd, olderCount) == nvAndAmd);
	Test_assert(t, "empty mask untouched", ESHVendor_widenMask(0, olderCount) == 0);

	//The count is capped by vendorMask being 16 bits wide

	Test_assert(t, "16 saturates", ESHVendor_allMask(16) == (U16) 0xFFFF);
	Test_assert(t, "count fits the mask", ESHVendor_Count <= 16);
}

void Test_SHFileAddBinInvalidExtensions(Test *t) {

	Test_setModule(t, "SHFile addBinary: extension bits beyond Count rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.identifier.extensions = (ESHExtension)(1u << ESHExtension_Count);
	Test_assert(t, "bad extensions rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));

	info.identifier.extensions = ESHExtension_None;
	info.identifier.extensions2 = (ESHExtension2)(1u << ESHExtension2_Count);
	Test_assert(t, "bad extensions2 rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinInvalidStageType(Test *t) {

	Test_setModule(t, "SHFile addBinary: stageType >= Count rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.identifier.stageType = EGfxPipelineStage_Count;
	Test_assert(t, "bad stageType rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinShaderVersionOutOfRange(Test *t) {

	Test_setModule(t, "SHFile addBinary: shaderVersion outside [MIN, MAX] rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo low  = makeBinaryInfo(EGfxPipelineStage_Compute, "lo", false);
	SHBinaryInfo high = makeBinaryInfo(EGfxPipelineStage_Compute, "hi", false);
	low.identifier.shaderVersion  = OISH_SHADER_MODEL(5, 0);    //below MIN
	high.identifier.shaderVersion = OISH_SHADER_MODEL(7, 0);    //above MAX

	Test_assert(t, "below MIN rejected", !SHFile_addBinary(&sh, &low,  t->alloc, NULL));
	Test_assert(t, "above MAX rejected", !SHFile_addBinary(&sh, &high, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinShaderVersionAtBoundaries(Test *t) {

	Test_setModule(t, "SHFile addBinary: shaderVersion at MIN and MAX accepted");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo mn = makeBinaryInfo(EGfxPipelineStage_Compute, "mainMin", false);
	SHBinaryInfo mx = makeBinaryInfo(EGfxPipelineStage_Pixel,   "mainMax", false);
	mn.identifier.shaderVersion = OISH_SHADER_MODEL_MIN;
	mx.identifier.shaderVersion = OISH_SHADER_MODEL_MAX;

	Test_assert(t, "MIN accepted", SHFile_addBinary(&sh, &mn, t->alloc, &t->err));
	Test_assert(t, "MAX accepted", SHFile_addBinary(&sh, &mx, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinSPIRVMisaligned(Test *t) {

	Test_setModule(t, "SHFile addBinary: SPIRV buffer not multiple-of-4 rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	static const U8 oddSPIRV[5] = { 0x03, 0x02, 0x23, 0x07, 0x00 };
	SHBinaryInfo info = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("main"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};

	info.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(oddSPIRV, 5);
	Test_assert(t, "misaligned SPIRV rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

static void makeSpirvHeader(U8 header[20], U8 major, U8 minor) {
	Buffer_memcpy(Buffer_createRef(header, 20), Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV)));
	header[5] = minor;
	header[6] = major;
}

//Adds one SPIR-V binary to a file of its own, so no case can be refused as a duplicate of another.

static U8 addSpirv(Test *t, const U8 *spirv, U64 length, U8 spirvVersion) {

	SHFile sh = (SHFile) { 0 };

	if(!Test_SHFileCreate(t, &sh))
		return 0xFF;

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(spirv, length);
	info.spirvVersion = spirvVersion;

	U8 stored = 0xFF;

	if(SHFile_addBinary(&sh, &info, t->alloc, NULL) && sh.binaries.length == 1)
		stored = sh.binaries.ptr[0].spirvVersion;

	SHFile_free(&sh, t->alloc);
	return stored;
}

void Test_SHFileAddBinSPIRVVersion(Test *t) {

	Test_setModule(t, "SHFile addBinary: spirvVersion comes from the SPIR-V header");

	U8 header[20];

	Test_assert(t, "derived 1.3", addSpirv(t, kDummySPIRV, sizeof(kDummySPIRV), 0) == OISH_SPIRV_VERSION(1, 3));

	makeSpirvHeader(header, 1, 6);
	Test_assert(t, "derived 1.6", addSpirv(t, header, sizeof(header), 0) == OISH_SPIRV_VERSION(1, 6));
	Test_assert(t, "matching 1.6", addSpirv(t, header, sizeof(header), OISH_SPIRV_VERSION(1, 6)) == OISH_SPIRV_VERSION(1, 6));
	Test_assert(t, "mismatch refused", addSpirv(t, header, sizeof(header), OISH_SPIRV_VERSION(1, 4)) == 0xFF);

	makeSpirvHeader(header, 1, 0);
	Test_assert(t, "1.0 accepted", addSpirv(t, header, sizeof(header), 0) == OISH_SPIRV_VERSION(1, 0));

	makeSpirvHeader(header, 1, 7);
	Test_assert(t, "1.7 refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	makeSpirvHeader(header, 2, 0);
	Test_assert(t, "2.0 refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	makeSpirvHeader(header, 0, 9);
	Test_assert(t, "0.9 refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	makeSpirvHeader(header, 1, 0x13);
	Test_assert(t, "minor past a nibble refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	makeSpirvHeader(header, 1, 3);
	header[7] = 1;
	Test_assert(t, "reserved high byte refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	makeSpirvHeader(header, 1, 3);
	header[4] = 1;
	Test_assert(t, "reserved low byte refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	makeSpirvHeader(header, 1, 3);
	Test_assert(t, "shorter than a header refused", addSpirv(t, header, 16, 0) == 0xFF);

	header[0] = 0;
	Test_assert(t, "no magic refused", addSpirv(t, header, sizeof(header), 0) == 0xFF);

	//A ref can start at any address, so the header can't be read as U32s in place

	U32 words[6];
	U8 *shifted = (U8*) words + 1;

	Buffer_memcpy(Buffer_createRef(shifted, sizeof(kDummySPIRV)), Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV)));
	Test_assert(t, "misaligned ref read", addSpirv(t, shifted, sizeof(kDummySPIRV), 0) == OISH_SPIRV_VERSION(1, 3));

	//The version belongs to the SPIR-V binary, so a binary without one can't carry it

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	static const U8 dxil[4] = { 'D', 'X', 'B', 'C' };
	SHBinaryInfo noSpirv = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	noSpirv.binaries[EGfxBinaryType_SPIRV] = Buffer_createNull();
	noSpirv.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dxil, sizeof(dxil));

	noSpirv.spirvVersion = OISH_SPIRV_VERSION(1, 3);
	Test_assert(t, "version without SPIR-V refused", !SHFile_addBinary(&sh, &noSpirv, t->alloc, NULL));

	noSpirv.spirvVersion = 0;
	Test_assert(t, "no version without SPIR-V accepted", SHFile_addBinary(&sh, &noSpirv, t->alloc, &t->err));
	Test_assert(t, "stored as none", sh.binaries.length == 1 && !sh.binaries.ptr[0].spirvVersion);

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileSPIRVVersionRoundtrip(Test *t) {

	Test_setModule(t, "SHFile write/read: spirvVersion survives the roundtrip");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);

	SHFile sh = (SHFile) { 0 }, readBack = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 off = 0, readOff = 0;
	U8 header[20];

	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	makeSpirvHeader(header, 1, 6);
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(header, sizeof(header));
	Test_assert(t, "binary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	const U16 zero = 0;
	SHEntry e = (SHEntry) {
		.name = CharString_createRefCStrConst("main"),
		.stage = EGfxPipelineStage_Compute,
		.groupX = 1, .groupY = 1, .groupZ = 1
	};

	Test_assert(t, "binary ids", ListU16_createRefConst(&zero, 1, &e.binaryIds, &t->err));
	Test_assert(t, "entry", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &ms, &t->err));
	Test_assert(t, "write", SHFile_write((StreamRef*) ms, &off, &sh, t->alloc, &t->err));
	Test_assert(t, "read", SHFile_read((StreamRef*) ms, &readOff, false, t->alloc, &readBack, &t->err));

	Test_assert(
		t, "1.6 read back", readBack.binaries.length == 1 && readBack.binaries.ptr[0].spirvVersion == OISH_SPIRV_VERSION(1, 6)
	);

	SHFile_free(&readBack, t->alloc);
	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
}

//SHFile_write takes the version from the SPIR-V binary, so a binary altered after SHFile_addBinary still reads back.

void Test_SHFileWriteSPIRVVersionFromBinary(Test *t) {

	Test_setModule(t, "SHFile write: spirvVersion is the written SPIR-V binary's");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);

	SHFile sh = (SHFile) { 0 }, readBack = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 off = 0, readOff = 0;
	U8 header[20];

	static const U8 dxil[4] = { 'D', 'X', 'B', 'C' };

	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	makeSpirvHeader(header, 1, 6);
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(header, sizeof(header));
	info.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dxil, sizeof(dxil));
	Test_assert(t, "binary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	const U16 zero = 0;
	SHEntry e = (SHEntry) {
		.name = CharString_createRefCStrConst("main"),
		.stage = EGfxPipelineStage_Compute,
		.groupX = 1, .groupY = 1, .groupZ = 1
	};

	Test_assert(t, "binary ids", ListU16_createRefConst(&zero, 1, &e.binaryIds, &t->err));
	Test_assert(t, "entry", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	if (sh.binaries.length == 1) {

		SHBinaryInfo *bin = &sh.binaries.ptrNonConst[0];

		//The file's binaries are read only, and this damages the stored copy on purpose

		Buffer_protectDbg(bin->binaries[EGfxBinaryType_SPIRV], t->alloc, EGuardAccess_ReadWrite);

		bin->binaries[EGfxBinaryType_SPIRV].ptrNonConst[5] = 4;

		Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &ms, &t->err));
		Test_assert(t, "write changed", SHFile_write((StreamRef*) ms, &off, &sh, t->alloc, &t->err));
		Test_assert(t, "read changed", SHFile_read((StreamRef*) ms, &readOff, false, t->alloc, &readBack, &t->err));

		Test_assert(
			t, "changed binary reads back as 1.4",
			readBack.binaries.length == 1 && readBack.binaries.ptr[0].spirvVersion == OISH_SPIRV_VERSION(1, 4)
		);

		SHFile_free(&readBack, t->alloc);
		RefPtr_dec(&ms);

		bin->binaries[EGfxBinaryType_SPIRV].ptrNonConst[0] = 0;
		off = 0;

		Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &ms, &t->err));
		Test_assert(t, "non SPIR-V binary refused", !SHFile_write((StreamRef*) ms, &off, &sh, t->alloc, NULL));
		RefPtr_dec(&ms);

		Buffer_free(&bin->binaries[EGfxBinaryType_SPIRV], t->alloc);
		off = readOff = 0;

		Test_assert(t, "stream", MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &msType, &ms, &t->err));
		Test_assert(t, "write dropped", SHFile_write((StreamRef*) ms, &off, &sh, t->alloc, &t->err));
		Test_assert(t, "read dropped", SHFile_read((StreamRef*) ms, &readOff, false, t->alloc, &readBack, &t->err));

		Test_assert(
			t, "dropped binary reads back without a version",
			readBack.binaries.length == 1 && !readBack.binaries.ptr[0].spirvVersion
		);
	}

	SHFile_free(&readBack, t->alloc);
	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinEntrypointAnnotationMutuallyExclusive(Test *t) {

	Test_setModule(t, "SHFile addBinary: entrypoint and hasShaderAnnotation are mutually exclusive");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	//annotation = true but entrypoint non-empty -> reject
	SHBinaryInfo bad1 = makeBinaryInfo(EGfxPipelineStage_Compute, "main", true);
	Test_assert(t, "annotation+entrypoint rejected", !SHFile_addBinary(&sh, &bad1, t->alloc, NULL));

	//annotation = false but entrypoint empty -> reject
	SHBinaryInfo bad2 = makeBinaryInfo(EGfxPipelineStage_Compute, NULL, false);
	Test_assert(t, "no-annot+no-entry rejected",     !SHFile_addBinary(&sh, &bad2, t->alloc, NULL));

	//lib binary: annotation = true + empty entrypoint -> accept
	SHBinaryInfo lib = makeBinaryInfo(EGfxPipelineStage_Compute, NULL, true);
	Test_assert(t, "lib binary accepted",             SHFile_addBinary(&sh, &lib, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinOddDefinesRejected(Test *t) {

	Test_setModule(t, "SHFile addBinary: odd defines.length rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	CharString strs[3] = {
		CharString_createRefCStrConst("FOO"),
		CharString_createRefCStrConst("1"),
		CharString_createRefCStrConst("BAR")    //no value -> odd count
	};

	Test_assert(t, "createRef", ListCharString_createRefConst(strs, 3, &info.identifier.defines, &t->err));
	Test_assert(t, "odd defines rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinDuplicateDefineNameRejected(Test *t) {

	Test_setModule(t, "SHFile addBinary: duplicate define name in same binary rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	CharString strs[4] = {
		CharString_createRefCStrConst("FOO"), CharString_createRefCStrConst("1"),
		CharString_createRefCStrConst("FOO"), CharString_createRefCStrConst("2")
	};

	Test_assert(t, "createRef", ListCharString_createRefConst(strs, 4, &info.identifier.defines, &t->err));
	Test_assert(t, "duplicate define rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinValidDefines(Test *t) {

	Test_setModule(t, "SHFile addBinary: two distinct defines accepted");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	CharString strs[4] = {
		CharString_createRefCStrConst("FOO"), CharString_createRefCStrConst("1"),
		CharString_createRefCStrConst("BAR"), CharString_createRefCStrConst("2")
	};

	Test_assert(t, "createRef", ListCharString_createRefConst(strs, 4, &info.identifier.defines, &t->err));
	Test_assert(t, "two defines accepted", SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinUniformEmptyName(Test *t) {

	Test_setModule(t, "SHFile addBinary: uniform with empty name rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	SHUniformRuntime uni = { .name = CharString_createNull(), .typeIdShort = 0, .dataOffset = 0 };
	static U8 udata[4] = { 0 };
	Test_assert(t, "createRef", ListU8_createRefConst(udata, 4, &info.identifier.uniformData, &t->err));
	Test_assert(t, "createRef(1)", ListSHUniformRuntime_createRefConst(&uni, 1, &info.identifier.uniforms, &t->err));
	Test_assert(t, "empty uniform name rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinUniformDigitFirstChar(Test *t) {

	Test_setModule(t, "SHFile addBinary: uniform name starting with digit rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	SHUniformRuntime uni = { .name = CharString_createRefCStrConst("9bad"), .typeIdShort = 0, .dataOffset = 0 };
	static U8 udata[4] = { 0 };
	Test_assert(t, "createRef", ListU8_createRefConst(udata, 4, &info.identifier.uniformData, &t->err));
	Test_assert(t, "createRef(1)", ListSHUniformRuntime_createRefConst(&uni, 1, &info.identifier.uniforms, &t->err));
	Test_assert(t, "digit-first name rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinUniformUnderscoreStart(Test *t) {

	Test_setModule(t, "SHFile addBinary: uniform name starting with underscore accepted");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	SHUniformRuntime uni = { .name = CharString_createRefCStrConst("_myUni"), .typeIdShort = 0, .dataOffset = 0 };
	static U8 udata[4] = { 0 };
	Test_assert(t, "createRef", ListU8_createRefConst(udata, 4, &info.identifier.uniformData, &t->err));
	Test_assert(t, "createRef(1)", ListSHUniformRuntime_createRefConst(&uni, 1, &info.identifier.uniforms, &t->err));
	Test_assert(t, "underscore-start accepted", SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

//An underscore inside the name is what every UPPER_SNAKE uniform carries, so the body check has to take it.

void Test_SHFileAddBinUniformUnderscoreBody(Test *t) {

	Test_setModule(t, "SHFile addBinary: uniform name with an underscore inside accepted");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	SHUniformRuntime uni = { .name = CharString_createRefCStrConst("QUANT_TYPE"), .typeIdShort = 0, .dataOffset = 0 };
	static U8 udata[4] = { 0 };
	Test_assert(t, "createRef", ListU8_createRefConst(udata, 4, &info.identifier.uniformData, &t->err));
	Test_assert(t, "createRef(1)", ListSHUniformRuntime_createRefConst(&uni, 1, &info.identifier.uniforms, &t->err));
	Test_assert(t, "underscore-body accepted", SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinUniformInvalidBodyChar(Test *t) {

	Test_setModule(t, "SHFile addBinary: uniform name with invalid body character rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);

	//Space inside name is invalid
	SHUniformRuntime uni = { .name = CharString_createRefCStrConst("my Uni"), .typeIdShort = 0, .dataOffset = 0 };
	static U8 udata[4] = { 0 };

	Test_assert(t, "createRef", ListU8_createRefConst(udata, 4, &info.identifier.uniformData, &t->err));
	Test_assert(t, "createRef(1)", ListSHUniformRuntime_createRefConst(&uni, 1, &info.identifier.uniforms, &t->err));
	Test_assert(t, "space-in-name rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinUniformDuplicateName(Test *t) {

	Test_setModule(t, "SHFile addBinary: duplicate uniform name rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	SHUniformRuntime unis[2] = {
		{ .name = CharString_createRefCStrConst("myVal"), .typeIdShort = 0, .dataOffset = 0 },
		{ .name = CharString_createRefCStrConst("myVal"), .typeIdShort = 0, .dataOffset = 0 }
	};

	static U8 udata[4] = { 0 };
	Test_assert(t, "createRef", ListU8_createRefConst(udata, 4, &info.identifier.uniformData, &t->err));
	Test_assert(t, "createRef(1)", ListSHUniformRuntime_createRefConst(unis, 2, &info.identifier.uniforms, &t->err));
	Test_assert(t, "duplicate uniform rejected", !SHFile_addBinary(&sh, &info, t->alloc, NULL));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinValid(Test *t) {

	Test_setModule(t, "SHFile addBinary: minimal valid binary stored correctly");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	Test_assert(t, "addBinary ok",       SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	Test_assert(t, "binaries count = 1", sh.binaries.length == 1);
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinDuplicateIdentifierRejected(Test *t) {

	Test_setModule(t, "SHFile addBinary: duplicate binary identifier rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo i1 = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	SHBinaryInfo i2 = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	Test_assert(t, "first accepted",      SHFile_addBinary(&sh, &i1, t->alloc, &t->err));
	Test_assert(t, "duplicate rejected", !SHFile_addBinary(&sh, &i2, t->alloc, NULL));
	Test_assert(t, "still 1 binary",      sh.binaries.length == 1);

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinMultipleDistinct(Test *t) {

	Test_setModule(t, "SHFile addBinary: multiple binaries with distinct identifiers accepted");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	//Same entrypoint but different stages are distinct identifiers
	SHBinaryInfo cs = makeBinaryInfo(EGfxPipelineStage_Compute, "main",    false);
	SHBinaryInfo vs = makeBinaryInfo(EGfxPipelineStage_Vertex,  "vsMain",  false);
	SHBinaryInfo ps = makeBinaryInfo(EGfxPipelineStage_Pixel,   "psMain",  false);

	Test_assert(t, "compute accepted", SHFile_addBinary(&sh, &cs, t->alloc, &t->err));
	Test_assert(t, "vertex accepted",  SHFile_addBinary(&sh, &vs, t->alloc, &t->err));
	Test_assert(t, "pixel accepted",   SHFile_addBinary(&sh, &ps, t->alloc, &t->err));
	Test_assert(t, "count == 3",       sh.binaries.length == 3);

	SHFile_free(&sh, t->alloc);
}

//A binary the file owns is read only once added, whether copied from a ref or moved in, and still reads and frees

void Test_SHFileAddBinProtected(Test *t) {

	Test_setModule(t, "SHFile addBinary: stored binaries are read only");

	const Bool guarded = GuardAlloc_enabled();

	SHFile sh = (SHFile) { 0 };
	U8 header[20];

	static const U8 dxil[4] = { 'D', 'X', 'B', 'C' };

	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	makeSpirvHeader(header, 1, 6);

	SHBinaryInfo copied = makeBinaryInfo(EGfxPipelineStage_Compute, "copied", false);
	copied.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(header, sizeof(header));
	copied.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dxil, sizeof(dxil));

	SHBinaryInfo moved = makeBinaryInfo(EGfxPipelineStage_Vertex, "moved", false);
	Test_assert(t, "moved binary", Buffer_createCopy(
		Buffer_createRefConst(dxil, sizeof(dxil)), t->alloc, &moved.binaries[EGfxBinaryType_DXIL], &t->err
	));

	Test_assert(t, "add copied", SHFile_addBinary(&sh, &copied, t->alloc, &t->err));
	Test_assert(t, "add moved", SHFile_addBinary(&sh, &moved, t->alloc, &t->err));
	Test_assert(t, "two binaries", sh.binaries.length == 2);

	for(U64 i = 0; i < sh.binaries.length; ++i)
		for(U8 j = 0; j < EGfxBinaryType_Count; ++j) {

			const Buffer bin = sh.binaries.ptr[i].binaries[j];

			if(!Buffer_length(bin))
				continue;

			Test_assert(t, "binary first byte reads", !Test_readFaults(bin.ptr));
			Test_assert(t, "binary last byte reads", !Test_readFaults(bin.ptr + Buffer_length(bin) - 1));
			Test_assert(t, "binary first byte write", Test_writeFaults(bin.ptrNonConst) == guarded);
			Test_assert(t, "binary last byte write", Test_writeFaults(bin.ptrNonConst + Buffer_length(bin) - 1) == guarded);
		}

	Test_assert(t, "spirv contents kept", Buffer_eq(
		sh.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV], Buffer_createRefConst(header, sizeof(header))
	));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddBinExtensionFlagsStored(Test *t) {

	Test_setModule(t, "SHFile addBinary: valid extension flags stored correctly");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
	info.identifier.extensions = ESHExtension_F64 | ESHExtension_I64;
	Test_assert(t, "addBinary ok", SHFile_addBinary(&sh, &info, t->alloc, &t->err));
	Test_assert(t, "1 binary", sh.binaries.length == 1);

	if (sh.binaries.length == 1) {
		Test_assert(t, "F64 flag stored", (sh.binaries.ptr[0].identifier.extensions & ESHExtension_F64) != 0);
		Test_assert(t, "I64 flag stored", (sh.binaries.ptr[0].identifier.extensions & ESHExtension_I64) != 0);
	}

	SHFile_free(&sh, t->alloc);
}
