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

//formats/oiSH/test/test_oiSH_combine.c

#include "test_oiSH_shared.h"
#include "types/container/list_basic_types.h"
#include "types/base/string_read_helper.h"

void Test_SHFileCombineNullGuards(Test *t) {

	Test_setModule(t, "SHFile combine: null guards");

	SHFile sh = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	Test_assert(t, "null a",   !SHFile_combine(NULL, &sh,  t->alloc, &out, NULL));
	Test_assert(t, "null b",   !SHFile_combine(&sh,  NULL, t->alloc, &out, NULL));
	Test_assert(t, "null out", !SHFile_combine(&sh,  &sh,  t->alloc, NULL, NULL));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileCombineFlagsMismatch(Test *t) {

	Test_setModule(t, "SHFile combine: mismatched ESHSettingsFlags rejected");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", SHFile_create(ESHSettingsFlags_HideMagicNumber, OXC3_VERSION, 0, t->alloc, &shB, &t->err));

	Test_assert(t, "flags mismatch rejected", !SHFile_combine(&shA, &shB, t->alloc, &out, NULL));

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
}

void Test_SHFileCombineCompilerVersionMismatch(Test *t) {

	Test_setModule(t, "SHFile combine: mismatched compilerVersion rejected");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0, t->alloc, &shA, &t->err));
	Test_assert(t, "create B", SHFile_create(ESHSettingsFlags_None, OXC3_VERSION + 1, 0, t->alloc, &shB, &t->err));

	Test_assert(t, "version mismatch rejected", !SHFile_combine(&shA, &shB, t->alloc, &out, NULL));

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
}

void Test_SHFileCombineSourceHashMismatch(Test *t) {

	Test_setModule(t, "SHFile combine: mismatched sourceHash rejected");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0x1111, t->alloc, &shA, &t->err));
	Test_assert(t, "create B", SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0x2222, t->alloc, &shB, &t->err));

	Test_assert(t, "hash mismatch rejected", !SHFile_combine(&shA, &shB, t->alloc, &out, NULL));

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
}

void Test_SHFileCombineEntryGroupMismatch(Test *t) {

	Test_setModule(t, "SHFile combine: same entry name but different group rejected");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	SHBinaryInfo csA = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	SHBinaryInfo csB = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "A addBin", SHFile_addBinary(&shA, &csA, t->alloc, &t->err));
	Test_assert(t, "B addBin", SHFile_addBinary(&shB, &csB, t->alloc, &t->err));

	U16 binId = 0;

	//Both have entry "cs" but with different group sizes
	Test_assert(t, "A addEntry 8x8", addComputeEntry(&shA, "cs",  8, 8, 1, t, false, &binId));
	Test_assert(t, "B addEntry 4x4", addComputeEntry(&shB, "cs",  4, 4, 1, t, false, &binId));

	Test_assert(t, "group mismatch rejected", !SHFile_combine(&shA, &shB, t->alloc, &out, NULL));

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
}

void Test_SHFileCombineMergesSPIRVAndDXIL(Test *t) {

	Test_setModule(t, "SHFile combine: SPIRV binary from A and DXIL binary from B merged into one");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	//A: SPIRV only

	SHBinaryInfo infoA = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("main"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};

	U16 binId = 0;

	infoA.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV));
	Test_assert(t, "A addBin",   SHFile_addBinary(&shA, &infoA, t->alloc, &t->err));
	Test_assert(t, "A addEntry", addComputeEntry(&shA, "main", 8, 8, 1, t, false, &binId));

	//B: DXIL only, same identifier (length mismatches spirv to check)

	static const U8 dxil[5] = { 0x44, 0x58, 0x42, 0x43, 0x00 };
	SHBinaryInfo infoB = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("main"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};
	infoB.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dxil, sizeof(dxil));

	Test_assert(t, "B addBin",   SHFile_addBinary(&shB, &infoB, t->alloc, &t->err));

	Test_assert(t, "B addEntry", addComputeEntry(&shB, "main", 8, 8, 1, t, false, &binId));

	Test_assert(t, "combine ok",      SHFile_combine(&shA, &shB, t->alloc, &out, &t->err));
	Test_assert(t, "1 merged binary", out.binaries.length == 1);
	Test_assert(t, "SPIRV present", Buffer_length(out.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV]) == sizeof(kDummySPIRV));
	Test_assert(t, "DXIL present", Buffer_length(out.binaries.ptr[0].binaries[EGfxBinaryType_DXIL]) == sizeof(dxil));

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
	SHFile_free(&out, t->alloc);
}

static inline Bool cmpstr(const C8 *a, const C8 *b) {
	const CharString str = CharString_createRefCStrConst(a);
	return CharString_equalsCStringSensitive(&str, b);
}

void Test_SHFileCombineEquivalentToSequential(Test *t) {

	Test_setModule(t, "SHFile combine: combine(A,B) has same binary/entry count and metadata as sequential file");

	//Sequential reference
	SHFile seq = (SHFile) { 0 };
	Test_assert(t, "create seq", Test_SHFileCreate(t, &seq));

	U16 binId = 0;
	SHBinaryInfo csSeq = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	SHBinaryInfo vsSeq = makeBinaryInfo(EGfxPipelineStage_Vertex,  "vsMain", false);
	Test_assert(t, "seq add cs", SHFile_addBinary(&seq, &csSeq, t->alloc, &t->err));
	Test_assert(t, "seq add vs", SHFile_addBinary(&seq, &vsSeq, t->alloc, &t->err));
	Test_assert(t, "seq entry cs", addComputeEntry(&seq, "csMain", 8, 8, 1, t, false, &binId));

	{
		SHEntry ev = (SHEntry) { 0 };
		ev.name  = CharString_createRefCStrConst("vsMain");
		ev.stage = EGfxPipelineStage_Vertex;
		U16 bid = 1;
		Test_assert(t, "createRef", ListU16_createRefConst(&bid, 1, &ev.binaryIds, &t->err));
		Test_assert(t, "seq entry vs", SHFile_addEntrypoint(&seq, &ev, t->alloc, &t->err));
	}

	//A (compute only) and B (vertex only)

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, combined = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	SHBinaryInfo csA = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	Test_assert(t, "A addBin",   SHFile_addBinary(&shA, &csA, t->alloc, &t->err));
	Test_assert(t, "A addEntry", addComputeEntry(&shA, "csMain", 8, 8, 1, t, false, &binId));

	SHBinaryInfo vsB = makeBinaryInfo(EGfxPipelineStage_Vertex, "vsMain", false);
	Test_assert(t, "B addBin", SHFile_addBinary(&shB, &vsB, t->alloc, &t->err));
	{
		SHEntry ev = (SHEntry) { 0 };
		ev.name  = CharString_createRefCStrConst("vsMain");
		ev.stage = EGfxPipelineStage_Vertex;
		U16 bid = 0;
		Test_assert(t, "createRef", ListU16_createRefConst(&bid, 1, &ev.binaryIds, &t->err));
		Test_assert(t, "B addEntry", SHFile_addEntrypoint(&shB, &ev, t->alloc, &t->err));
	}

	Test_assert(t, "combine ok", SHFile_combine(&shA, &shB, t->alloc, &combined, &t->err));

	Test_assert(t, "seq 2 binaries",      seq.binaries.length      == 2);
	Test_assert(t, "combined 2 binaries", combined.binaries.length == 2);
	Test_assert(t, "seq 2 entries",       seq.entries.length       == 2);
	Test_assert(t, "combined 2 entries",  combined.entries.length  == 2);
	Test_assert(t, "compilerVersion eq",  combined.compilerVersion == seq.compilerVersion);
	Test_assert(t, "sourceHash eq",       combined.sourceHash      == seq.sourceHash);

	//Validate binary order: seq[0]=cs, seq[1]=vs; combined must preserve that order

	if (seq.binaries.length == 2 && combined.binaries.length == 2) {

		Test_assert(t, "seq bin[0] stage cs", seq.binaries.ptr[0].identifier.stageType == EGfxPipelineStage_Compute);
		Test_assert(t, "combined bin[0] stage cs", combined.binaries.ptr[0].identifier.stageType == EGfxPipelineStage_Compute);

		Test_assert(t, "seq bin[1] stage vs", seq.binaries.ptr[1].identifier.stageType == EGfxPipelineStage_Vertex);
		Test_assert(t, "combined bin[1] stage vs", combined.binaries.ptr[1].identifier.stageType == EGfxPipelineStage_Vertex);

		Test_assert(t, "cs entrypoint eq",
			cmpstr(seq.binaries.ptr[0].identifier.entrypoint.ptr, "csMain") &&
			cmpstr(combined.binaries.ptr[0].identifier.entrypoint.ptr, "csMain")
		);

		Test_assert(t, "vs entrypoint eq",
			cmpstr(seq.binaries.ptr[1].identifier.entrypoint.ptr, "vsMain") &&
			cmpstr(combined.binaries.ptr[1].identifier.entrypoint.ptr, "vsMain")
		);

		Test_assert(t, "binary contents cs eq",  SHBinaryInfo_equalsExact(&combined.binaries.ptr[0], &seq.binaries.ptr[0]));
		Test_assert(t, "binary contents vs eq",  SHBinaryInfo_equalsExact(&combined.binaries.ptr[1], &seq.binaries.ptr[1]));
	}

	//Validate entry order: seq[0]=cs, seq[1]=vs

	if (seq.entries.length == 2 && combined.entries.length == 2) {

		Test_assert(t, "seq entry[0] stage cs", seq.entries.ptr[0].stage == EGfxPipelineStage_Compute);
		Test_assert(t, "combined entry[0] stage cs", combined.entries.ptr[0].stage == EGfxPipelineStage_Compute);

		Test_assert(t, "seq entry[1] stage vs", seq.entries.ptr[1].stage == EGfxPipelineStage_Vertex);
		Test_assert(t, "combined entry[1] stage vs", combined.entries.ptr[1].stage == EGfxPipelineStage_Vertex);

		Test_assert(t, "cs group eq",
			combined.entries.ptr[0].groupX == seq.entries.ptr[0].groupX &&
			combined.entries.ptr[0].groupY == seq.entries.ptr[0].groupY &&
			combined.entries.ptr[0].groupZ == seq.entries.ptr[0].groupZ
		);

		Test_assert(t, "combined entry[0] eq seq", SHEntry_equals(&combined.entries.ptr[0], &seq.entries.ptr[0]));
		Test_assert(t, "combined entry[1] eq seq", SHEntry_equals(&combined.entries.ptr[1], &seq.entries.ptr[1]));

		//binaryIds must resolve back to the right stage

		if (combined.entries.ptr[0].binaryIds.length == 1)
			Test_assert(t, "cs binaryId points to cs binary",
				combined.binaries.ptr[combined.entries.ptr[0].binaryIds.ptr[0]].identifier.stageType ==
				EGfxPipelineStage_Compute
			);

		if (combined.entries.ptr[1].binaryIds.length == 1)
			Test_assert(t, "vs binaryId points to vs binary",
				combined.binaries.ptr[combined.entries.ptr[1].binaryIds.ptr[0]].identifier.stageType ==
				EGfxPipelineStage_Vertex
			);
	}

	SHFile_free(&seq,      t->alloc);
	SHFile_free(&shA,      t->alloc);
	SHFile_free(&shB,      t->alloc);
	SHFile_free(&combined, t->alloc);
}

void Test_SHFileCombineIncludesMatchSequential(Test *t) {

	Test_setModule(t, "SHFile combine: combined includes count matches sequential file");

	U16 binId = 0;
	SHFile seq = (SHFile) { 0 };
	Test_assert(t, "create seq", Test_SHFileCreate(t, &seq));
	SHBinaryInfo seqBin = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "seq addBin",   SHFile_addBinary(&seq, &seqBin, t->alloc, &t->err));
	Test_assert(t, "seq addEntry", addComputeEntry(&seq, "cs", 4, 4, 1, t, false, &binId));
	SHInclude iA = { .relativePath = CharString_createRefCStrConst("a.hlsli"), .crc32c = 0x0001 };
	SHInclude iB = { .relativePath = CharString_createRefCStrConst("b.hlsli"), .crc32c = 0x0002 };
	Test_assert(t, "seq inc A", SHFile_addInclude(&seq, &iA, t->alloc, &t->err));
	Test_assert(t, "seq inc B", SHFile_addInclude(&seq, &iB, t->alloc, &t->err));

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, combined = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	SHBinaryInfo csA = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	SHBinaryInfo csB = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "A addBin",   SHFile_addBinary(&shA, &csA, t->alloc, &t->err));
	Test_assert(t, "A addEntry", addComputeEntry(&shA, "cs", 4, 4, 1, t, false, &binId));
	Test_assert(t, "B addBin",   SHFile_addBinary(&shB, &csB, t->alloc, &t->err));
	Test_assert(t, "B addEntry", addComputeEntry(&shB, "cs", 4, 4, 1, t, false, &binId));

	SHInclude incA = { .relativePath = CharString_createRefCStrConst("a.hlsli"), .crc32c = 0x0001 };
	SHInclude incB = { .relativePath = CharString_createRefCStrConst("b.hlsli"), .crc32c = 0x0002 };
	Test_assert(t, "A inc", SHFile_addInclude(&shA, &incA, t->alloc, &t->err));
	Test_assert(t, "B inc", SHFile_addInclude(&shB, &incB, t->alloc, &t->err));

	Test_assert(t, "combine ok", SHFile_combine(&shA, &shB, t->alloc, &combined, &t->err));

	Test_assert(t, "seq 2 includes",      seq.includes.length      == 2);
	Test_assert(t, "combined 2 includes", combined.includes.length == 2);

	//Validate include content and order: a.hlsli first, b.hlsli second in both files
	//Note: SHFile_addInclude inserts sorted, so order is determined by path, not insertion order.

	if (seq.includes.length == 2 && combined.includes.length == 2) {

		//Sorted alphabetically: a.hlsli < b.hlsli

		Test_assert(t, "seq inc[0] path",      cmpstr(seq.includes.ptr[0].relativePath.ptr, "a.hlsli"));
		Test_assert(t, "seq inc[1] path",      cmpstr(seq.includes.ptr[1].relativePath.ptr, "b.hlsli"));
		Test_assert(t, "combined inc[0] path", cmpstr(combined.includes.ptr[0].relativePath.ptr, "a.hlsli"));
		Test_assert(t, "combined inc[1] path", cmpstr(combined.includes.ptr[1].relativePath.ptr, "b.hlsli"));

		Test_assert(t, "seq inc[0] crc",      seq.includes.ptr[0].crc32c == 0x0001);
		Test_assert(t, "seq inc[1] crc",      seq.includes.ptr[1].crc32c == 0x0002);
		Test_assert(t, "combined inc[0] crc", combined.includes.ptr[0].crc32c == 0x0001);
		Test_assert(t, "combined inc[1] crc", combined.includes.ptr[1].crc32c == 0x0002);
	}

	SHFile_free(&seq,      t->alloc);
	SHFile_free(&shA,      t->alloc);
	SHFile_free(&shB,      t->alloc);
	SHFile_free(&combined, t->alloc);
}

void Test_SHFileCombineRegistersMerged(Test *t) {

	Test_setModule(t, "SHFile combine: registers merged correctly when binary identifiers match");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	//A: SPIRV binding for gSampler + gTexture

	SHBinaryInfo infoA = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("cs"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};

	infoA.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV));

	CharString sampNameA = CharString_createRefCStrConst("gSampler");
	GfxBindings sampBA    = (GfxBindings) { 0 };
	sampBA.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .binding = 0, .space = 0 };
	sampBA.arr[EGfxBinaryType_DXIL]  = (GfxBinding) { .binding = U32_MAX, .space = U32_MAX };
	Test_assert(t, "A add sampler",
		ListSHRegisterRuntime_addSampler(&infoA.registers, 0x1, false, &sampNameA, NULL, sampBA, t->alloc, &t->err)
	);

	CharString texNameA = CharString_createRefCStrConst("gTexture");
	GfxBindings texBA    = (GfxBindings) { 0 };
	texBA.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .binding = 1, .space = 0 };
	texBA.arr[EGfxBinaryType_DXIL]  = (GfxBinding) { .binding = U32_MAX, .space = U32_MAX };
	Test_assert(t, "A add texture",
		ListSHRegisterRuntime_addTexture(
			&infoA.registers, ESHTextureType_Texture2D, false, false, 0x1,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&texNameA, NULL, texBA, t->alloc, &t->err
		)
	);

	Test_assert(t, "A addBin",   SHFile_addBinary(&shA, &infoA, t->alloc, &t->err));

	U16 id = 0;
	Test_assert(t, "A addEntry", addComputeEntry(&shA, "cs", 8, 8, 1, t, false, &id));

	//B: DXIL binding for the same gSampler + gTexture

	SHBinaryInfo infoB = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("cs"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};

	static const U8 dxil[5] = { 0x44, 0x58, 0x42, 0x43, 0x00 };

	infoB.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dxil, sizeof(dxil));

	CharString sampNameB = CharString_createRefCStrConst("gSampler");
	GfxBindings sampBB    = (GfxBindings) { 0 };
	sampBB.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .binding = U32_MAX, .space = U32_MAX };
	sampBB.arr[EGfxBinaryType_DXIL]  = (GfxBinding) { .binding = 0, .space = 0 };
	Test_assert(t, "B add sampler",
		ListSHRegisterRuntime_addSampler(&infoB.registers, 0x2, false, &sampNameB, NULL, sampBB, t->alloc, &t->err)
	);

	CharString texNameB = CharString_createRefCStrConst("gTexture");
	GfxBindings texBB    = (GfxBindings) { 0 };
	texBB.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .binding = U32_MAX, .space = U32_MAX };
	texBB.arr[EGfxBinaryType_DXIL]  = (GfxBinding) { .binding = 0, .space = 0 };
	Test_assert(t, "B add texture",
		ListSHRegisterRuntime_addTexture(
			&infoB.registers, ESHTextureType_Texture2D, false, false, 0x2,
			EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4,
			&texNameB, NULL, texBB, t->alloc, &t->err
		)
	);

	Test_assert(t, "B addBin",   SHFile_addBinary(&shB, &infoB, t->alloc, &t->err));
	Test_assert(t, "B addEntry", addComputeEntry(&shB, "cs", 8, 8, 1, t, false, &id));

	Test_assert(t, "combine ok",      SHFile_combine(&shA, &shB, t->alloc, &out, &t->err));
	Test_assert(t, "1 merged binary", out.binaries.length == 1);

	if (out.binaries.length == 1) {

		ListSHRegisterRuntime regs = out.binaries.ptr[0].registers;
		Test_assert(t, "2 merged registers", regs.length == 2);

		if (regs.length == 2) {

			//Both SPIRV and DXIL bindings must be present in each merged register

			GfxBinding sampSPV = regs.ptr[0].reg.bindings.arr[EGfxBinaryType_SPIRV];
			GfxBinding sampDXL = regs.ptr[0].reg.bindings.arr[EGfxBinaryType_DXIL];
			Test_assert(t, "sampler SPIRV binding present", sampSPV.binding != U32_MAX);
			Test_assert(t, "sampler DXIL binding present",  sampDXL.binding != U32_MAX);

			GfxBinding texSPV = regs.ptr[1].reg.bindings.arr[EGfxBinaryType_SPIRV];
			GfxBinding texDXL = regs.ptr[1].reg.bindings.arr[EGfxBinaryType_DXIL];
			Test_assert(t, "texture SPIRV binding present", texSPV.binding != U32_MAX);
			Test_assert(t, "texture DXIL binding present",  texDXL.binding != U32_MAX);

			//isUsedFlag must be the union of both sides

			Test_assert(t, "sampler isUsedFlag merged", (regs.ptr[0].reg.isUsedFlag & 0x3) == 0x3);
			Test_assert(t, "texture isUsedFlag merged", (regs.ptr[1].reg.isUsedFlag & 0x3) == 0x3);
		}
	}

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
	SHFile_free(&out, t->alloc);
}

void Test_SHFileCombineBinaryIdRemapping(Test *t) {

	Test_setModule(t, "SHFile combine: binaryIds in entries are remapped correctly for B-only entries");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	//A has one compute shader

	SHBinaryInfo csA = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	Test_assert(t, "A addBin", SHFile_addBinary(&shA, &csA, t->alloc, &t->err));

	U16 id = 0;
	Test_assert(t, "A addEntry", addComputeEntry(&shA, "csMain", 8, 8, 1, t, false, &id));

	//B has two shaders: a pixel shader at index 0 and a vertex shader at index 1

	SHBinaryInfo psB = makeBinaryInfo(EGfxPipelineStage_Pixel,  "psMain", false);
	SHBinaryInfo vsB = makeBinaryInfo(EGfxPipelineStage_Vertex, "vsMain", false);
	Test_assert(t, "B addBin ps", SHFile_addBinary(&shB, &psB, t->alloc, &t->err));
	Test_assert(t, "B addBin vs", SHFile_addBinary(&shB, &vsB, t->alloc, &t->err));

	{
		SHEntry ep = (SHEntry) { 0 };
		ep.name  = CharString_createRefCStrConst("psMain");
		ep.stage = EGfxPipelineStage_Pixel;
		U16 bid = 0;
		Test_assert(t, "B createRef ps", ListU16_createRefConst(&bid, 1, &ep.binaryIds, &t->err));
		Test_assert(t, "B addEntry ps",  SHFile_addEntrypoint(&shB, &ep, t->alloc, &t->err));
	}

	{
		SHEntry ev = (SHEntry) { 0 };
		ev.name  = CharString_createRefCStrConst("vsMain");
		ev.stage = EGfxPipelineStage_Vertex;
		U16 bid = 1;
		Test_assert(t, "B createRef vs", ListU16_createRefConst(&bid, 1, &ev.binaryIds, &t->err));
		Test_assert(t, "B addEntry vs",  SHFile_addEntrypoint(&shB, &ev, t->alloc, &t->err));
	}

	Test_assert(t, "combine ok",      SHFile_combine(&shA, &shB, t->alloc, &out, &t->err));
	Test_assert(t, "3 binaries",      out.binaries.length == 3);
	Test_assert(t, "3 entries",       out.entries.length  == 3);

	if (out.binaries.length == 3 && out.entries.length == 3) {

		Test_assert(t, "entry[0] is cs", out.entries.ptr[0].stage == EGfxPipelineStage_Compute);
		Test_assert(t, "entry[1] is ps", out.entries.ptr[1].stage == EGfxPipelineStage_Pixel);
		Test_assert(t, "entry[2] is vs", out.entries.ptr[2].stage == EGfxPipelineStage_Vertex);

		Test_assert(t, "entry[0] binaryIds.length == 1", out.entries.ptr[0].binaryIds.length == 1);
		Test_assert(t, "entry[1] binaryIds.length == 1", out.entries.ptr[1].binaryIds.length == 1);
		Test_assert(t, "entry[2] binaryIds.length == 1", out.entries.ptr[2].binaryIds.length == 1);

		if (out.entries.ptr[0].binaryIds.length == 1) {
			U16 csBid = out.entries.ptr[0].binaryIds.ptr[0];
			Test_assert(t, "cs binary stage", out.binaries.ptr[csBid].identifier.stageType == EGfxPipelineStage_Compute);
		}

		if (out.entries.ptr[1].binaryIds.length == 1) {
			U16 psBid = out.entries.ptr[1].binaryIds.ptr[0];
			Test_assert(t, "ps binary stage", out.binaries.ptr[psBid].identifier.stageType == EGfxPipelineStage_Pixel);
		}

		if (out.entries.ptr[2].binaryIds.length == 1) {
			U16 vsBid = out.entries.ptr[2].binaryIds.ptr[0];
			Test_assert(t, "vs binary stage", out.binaries.ptr[vsBid].identifier.stageType == EGfxPipelineStage_Vertex);
		}
	}

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
	SHFile_free(&out, t->alloc);
}

void Test_SHFileCombineConflictingBinaryContents(Test *t) {

	Test_setModule(t, "SHFile combine: same identifier but different SPIRV content is rejected");

	SHFile shA = (SHFile) { 0 }, shB = (SHFile) { 0 }, out = (SHFile) { 0 };
	Test_assert(t, "create A", Test_SHFileCreate(t, &shA));
	Test_assert(t, "create B", Test_SHFileCreate(t, &shB));

	static const U8 spirvA[8] = { 0x03, 0x02, 0x23, 0x07, 0x01, 0x00, 0x00, 0x00 };
	static const U8 spirvB[8] = { 0x03, 0x02, 0x23, 0x07, 0xFF, 0xFF, 0xFF, 0xFF };

	SHBinaryInfo infoA = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("cs"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};

	infoA.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(spirvA, sizeof(spirvA));
	Test_assert(t, "A addBin",   SHFile_addBinary(&shA, &infoA, t->alloc, &t->err));

	U16 id = 0;
	Test_assert(t, "A addEntry", addComputeEntry(&shA, "cs", 8, 8, 1, t, false, &id));

	SHBinaryInfo infoB = (SHBinaryInfo) {
		.identifier = {
			.entrypoint    = CharString_createRefCStrConst("cs"),
			.shaderVersion = OISH_SHADER_MODEL_MIN,
			.stageType     = EGfxPipelineStage_Compute
		},
		.vendorMask = (U16) ((1u << ESHVendor_Count) - 1)
	};
	infoB.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(spirvB, sizeof(spirvB));
	Test_assert(t, "B addBin",   SHFile_addBinary(&shB, &infoB, t->alloc, &t->err));

	Test_assert(t, "B addEntry", addComputeEntry(&shB, "cs", 8, 8, 1, t, false, &id));

	Test_assert(t, "conflicting SPIRV rejected", !SHFile_combine(&shA, &shB, t->alloc, &out, NULL));
	Test_assert(t, "non-empty combined refused without clobbering",
		!SHFile_combine(&shA, &shB, t->alloc, &shA, NULL) && shA.binaries.length == 1
	);

	//Unbounded array [0] must not merge with scalar []; a matching first register exercises rollback cleanup

	SHFile shU = (SHFile) { 0 }, shS = (SHFile) { 0 }, outArr = (SHFile) { 0 };
	Test_assert(t, "create U/S", Test_SHFileCreate(t, &shU) && Test_SHFileCreate(t, &shS));
	SHBinaryInfo bU = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	SHBinaryInfo bS = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	static const U8 dx[5] = { 0x44, 0x58, 0x42, 0x43, 0x00 };
	bS.binaries[EGfxBinaryType_SPIRV] = Buffer_createNull();
	bS.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dx, sizeof(dx));

	U32 zeroDim = 0;
	ListU32 unbounded = (ListU32) { 0 };
	CharString preU = CharString_createRefCStrConst("gPre"), preS = CharString_createRefCStrConst("gPre");
	CharString tnU = CharString_createRefCStrConst("gTex"), tnS = CharString_createRefCStrConst("gTex");
	GfxBindings bdU = GfxBindings_dummy(), bdS = GfxBindings_dummy();
	GfxBindings pbU = GfxBindings_dummy(), pbS = GfxBindings_dummy();
	pbU.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .binding = 0, .space = 0 };
	pbS.arr[EGfxBinaryType_DXIL] = (GfxBinding) { .binding = 0, .space = 0 };
	bdU.arr[EGfxBinaryType_SPIRV] = (GfxBinding) { .binding = 1, .space = 0 };
	bdS.arr[EGfxBinaryType_DXIL] = (GfxBinding) { .binding = 1, .space = 0 };

	const U8 texPrim = EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4;

	Test_assert(t, "add unbounded/scalar tex",
		ListU32_createRefConst(&zeroDim, 1, &unbounded, &t->err) &&
		ListSHRegisterRuntime_addSampler(&bU.registers, 1, false, &preU, NULL, pbU, t->alloc, &t->err) &&
		ListSHRegisterRuntime_addSampler(&bS.registers, 2, false, &preS, NULL, pbS, t->alloc, &t->err) &&
		ListSHRegisterRuntime_addTexture(
			&bU.registers, ESHTextureType_Texture2D, false, false, 1, texPrim, &tnU, &unbounded, bdU, t->alloc, &t->err
		) &&
		ListSHRegisterRuntime_addTexture(
			&bS.registers, ESHTextureType_Texture2D, false, false, 2, texPrim, &tnS, NULL, bdS, t->alloc, &t->err
		) &&
		SHFile_addBinary(&shU, &bU, t->alloc, &t->err) &&
		SHFile_addBinary(&shS, &bS, t->alloc, &t->err)
	);

	Test_assert(t, "unbounded [0] vs scalar [] rejected", !SHFile_combine(&shU, &shS, t->alloc, &outArr, NULL));
	Test_assert(t, "scalar [] vs unbounded [0] rejected", !SHFile_combine(&shS, &shU, t->alloc, &outArr, NULL));

	SHFile_free(&outArr, t->alloc);
	SHFile_free(&shU, t->alloc);
	SHFile_free(&shS, t->alloc);

	SHFile_free(&shA, t->alloc);
	SHFile_free(&shB, t->alloc);
}
