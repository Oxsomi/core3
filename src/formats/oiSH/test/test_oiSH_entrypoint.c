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

//formats/oiSH/test/test_oiSH_entrypoint.c

#include "test_oiSH_shared.h"
#include "types/container/list_basic_types.h"

void Test_SHFileAddEntryNullGuards(Test *t) {

	Test_setModule(t, "SHFile addEntry: null guards");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHEntry e = (SHEntry) { 0 };
	e.name   = CharString_createRefCStrConst("main");
	e.stage  = EGfxPipelineStage_Compute;
	e.groupX = e.groupY = e.groupZ = 4;

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "null shFile", !SHFile_addEntrypoint(NULL, &e,   t->alloc, NULL));
	Test_assert(t, "null entry",  !SHFile_addEntrypoint(&sh,  NULL, t->alloc, NULL));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryEmptyName(Test *t) {

	Test_setModule(t, "SHFile addEntry: empty name rejected");

	U16 binId = 0;
	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	Test_assert(t, "empty name rejected", !addComputeEntry(&sh, "", 4, 4, 1, t, true, &binId));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryInvalidStage(Test *t) {

	Test_setModule(t, "SHFile addEntry: stage >= Count rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHEntry e = (SHEntry) { 0 };
	e.name  = CharString_createRefCStrConst("bad");
	e.stage = (SHPipelineStage)EGfxPipelineStage_Count;

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "out-of-range stage rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryComputeInvalidGroup(Test *t) {

	Test_setModule(t, "SHFile addEntry: compute zero group rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	//An annotated binary is shared by entries of any name; a named one only belongs to the entry of that name.

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, NULL, true);

	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	U16 binId = 0;

	Test_assert(t, "0x0x0 rejected",          !addComputeEntry(&sh, "main", 0,   0,   0, t, true, &binId));

	Test_assert(t, "32x32x1 = 1024 rejected", !addComputeEntry(&sh, "big",  32,  32,  1, t, true, &binId));
	Test_assert(t, "512x1x1 = 512  accepted",  addComputeEntry(&sh, "max", 512,   1,  1, t, false, &binId));
	Test_assert(t, "1x512x1      accepted",    addComputeEntry(&sh, "max2",  1, 512,  1, t, false, &binId));

	Test_assert(t, "groupZ = 64 accepted",     addComputeEntry(&sh,  "ok",   1,   1, 64, t, false, &binId));
	Test_assert(t, "groupZ = 65 rejected",    !addComputeEntry(&sh, "bad",   1,   1, 65, t, true, &binId));

	Test_assert(t, "8x8x1",                    addComputeEntry(&sh, "cs1",   8,   8,  1, t, false, &binId));
	Test_assert(t, "64x1x1",                   addComputeEntry(&sh, "cs2",  64,   1,  1, t, false, &binId));
	Test_assert(t, "1x1x64",                   addComputeEntry(&sh, "cs3",   1,   1, 64, t, false, &binId));

	Test_assert(t, "count 6", sh.entries.length == 6);

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryGraphicsCannotHaveGroup(Test *t) {

	Test_setModule(t, "SHFile addEntry: group size on pure-graphics stages rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	const EGfxPipelineStage gfx[] = {
		EGfxPipelineStage_Vertex, EGfxPipelineStage_Pixel,
		EGfxPipelineStage_GeometryExt, EGfxPipelineStage_Hull, EGfxPipelineStage_Domain
	};

	for (U8 i = 0; i < 5; ++i) {
		SHEntry e = (SHEntry) { 0 };
		e.name   = CharString_createRefCStrConst("g");
		e.stage  = gfx[i];
		e.groupX = 8;
		Test_assert(t, "group on gfx rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	}

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryMeshNeedsGroup(Test *t) {

	Test_setModule(t, "SHFile addEntry: mesh requires group size");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHEntry e = (SHEntry) { 0 };
	e.name  = CharString_createRefCStrConst("meshMain");
	e.stage = EGfxPipelineStage_MeshExt;

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_MeshExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "zero group rejected",  !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	e.groupX = 32; e.groupY = 1; e.groupZ = 1;
	Test_assert(t, "valid group accepted",  SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryTaskNeedsGroup(Test *t) {

	Test_setModule(t, "SHFile addEntry: task requires group size");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));
	SHEntry e = (SHEntry) { 0 };
	e.name  = CharString_createRefCStrConst("taskMain");
	e.stage = EGfxPipelineStage_TaskExt;

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_TaskExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "zero group rejected",  !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	e.groupX = 64; e.groupY = 1; e.groupZ = 1;
	Test_assert(t, "valid group accepted",  SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryWaveSizeOnNonCompute(Test *t) {

	Test_setModule(t, "SHFile addEntry: waveSize on non-compute rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHEntry e = (SHEntry) { 0 };
	e.name     = CharString_createRefCStrConst("vsMain");
	e.stage    = EGfxPipelineStage_Vertex;
	e.waveSize = 0x0003;

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Vertex, "vsMain", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "waveSize on vertex rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));

	e.waveSize = 0;
	Test_assert(t, "vertex without waveSize accepted", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryWaveSizeInvalidNibbles(Test *t) {

	Test_setModule(t, "SHFile addEntry: waveSize must be a required size or a range");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, NULL, true);

	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	//A code is log2 of the lanes plus one, so 3 is 4 lanes and 8 is 128: 1, 2 and 9 name sizes HLSL can't.
	//The rest mix the two forms, leave half a range or put the preferred size outside it.

	const U16 badWaves[] = {
		0x0009, 0x0090, 0x0900, 0x9000, 0x0001, 0x0020,
		0x0056, 0x0050, 0x0700, 0x0570, 0x8750, 0x6000
	};

	for (U8 i = 0; i < sizeof(badWaves) / sizeof(badWaves[0]); ++i) {

		SHEntry e = (SHEntry) { 0 };
		e.name     = CharString_createRefCStrConst("cs");
		e.stage    = EGfxPipelineStage_Compute;
		e.groupX   = 8; e.groupY = 8; e.groupZ = 1;
		e.waveSize = badWaves[i];

		U16 binId = 0;
		e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

		Test_assert(t, "invalid waveSize rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	}

	//4 and 32 lanes required, 16 to 64 lanes, and the same range preferring 32

	const U16 goodWaves[] = { 0x0003, 0x0006, 0x0750, 0x6750 };
	const C8 *goodNames[] = { "cs4", "cs32", "csRange", "csPreferred" };

	for (U8 i = 0; i < sizeof(goodWaves) / sizeof(goodWaves[0]); ++i) {

		SHEntry good = (SHEntry) { 0 };
		good.name     = CharString_createRefCStrConst(goodNames[i]);
		good.stage    = EGfxPipelineStage_Compute;
		good.groupX   = 8; good.groupY = 8; good.groupZ = 1;
		good.waveSize = goodWaves[i];

		U16 binId = 0;
		good.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

		Test_assert(t, "valid waveSize accepted", SHFile_addEntrypoint(&sh, &good, t->alloc, &t->err));
	}

	Test_assert(t, "4 lanes", SHEntry_waveSizeLanes(0x0003, ESHWaveSize_Required) == 4);
	Test_assert(t, "range min", SHEntry_waveSizeLanes(0x6750, ESHWaveSize_Min) == 16);
	Test_assert(t, "range max", SHEntry_waveSizeLanes(0x6750, ESHWaveSize_Max) == 64);
	Test_assert(t, "range preferred", SHEntry_waveSizeLanes(0x6750, ESHWaveSize_Preferred) == 32);
	Test_assert(t, "no required size in a range", !SHEntry_waveSizeLanes(0x6750, ESHWaveSize_Required));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryMissMustHavePayload(Test *t) {

	Test_setModule(t, "SHFile addEntry: miss payloadSize rules");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_MissExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	SHEntry e = (SHEntry) { 0 };
	e.name  = CharString_createRefCStrConst("missMain");
	e.stage = EGfxPipelineStage_MissExt;

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	//No upper bound beyond the U8 type itself:
	// payloadSize's 255 ceiling is the format's,
	// and a larger value cannot be represented to test. 200 was rejected when the cap was 128.

	Test_assert(t, "zero payload rejected",     !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	e.payloadSize = 200;
	Test_assert(t, "payload == 200 accepted",    SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryCallablePayload(Test *t) {

	Test_setModule(t, "SHFile addEntry: callable payloadSize rules");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_CallableExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	SHEntry e = (SHEntry) { 0 };
	e.name  = CharString_createRefCStrConst("callMain");
	e.stage = EGfxPipelineStage_CallableExt;

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "zero payload rejected",  !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	e.payloadSize = 16;
	Test_assert(t, "payload = 16 accepted",   SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryHitStageSizes(Test *t) {

	Test_setModule(t, "SHFile addEntry: closesthit/anyhit/intersection payload+intersection sizes");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_ClosestHitExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	const EGfxPipelineStage hitStages[] = {
		EGfxPipelineStage_ClosestHitExt,
		EGfxPipelineStage_AnyHitExt,
		EGfxPipelineStage_IntersectionExt
	};

	for (U8 i = 0; i < 3; ++i) {

		Bool isIntersection = hitStages[i] == EGfxPipelineStage_IntersectionExt;

		SHEntry e = (SHEntry) { 0 };
		e.name        = CharString_createRefCStrConst("hit");
		e.stage       = hitStages[i];

		//Intersection shaders never receive a ray payload (they only produce a hit attribute via ReportHit),
		// so payloadSize must be 0 there and non-zero is rejected.

		e.payloadSize = isIntersection ? 0 : 16;

		U16 binId = 0;
		e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

		if (isIntersection) {
			e.payloadSize = 16;
			Test_assert(t, "payloadSize on intersection rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
			e.payloadSize = 0;
		}

		//Missing intersectionSize (required for closesthit/anyhit, optional for intersection)
		if (!isIntersection)
			Test_assert(t, "no intersectionSize rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));

		//intersectionSize > 32
		e.intersectionSize = 64;
		Test_assert(t, "intersectionSize > 32 rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));

		//Valid boundary
		e.intersectionSize = 32;
		Test_assert(t, "intersectionSize == 32 accepted", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));
	}

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryIntersectionOnWrongStage(Test *t) {

	Test_setModule(t, "SHFile addEntry: intersectionSize on miss/callable rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_MissExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	const EGfxPipelineStage wrong[] = { EGfxPipelineStage_MissExt, EGfxPipelineStage_CallableExt };

	for (U8 i = 0; i < 2; ++i) {

		SHEntry e = (SHEntry) { 0 };
		e.name             = CharString_createRefCStrConst("rt");
		e.stage            = wrong[i];
		e.payloadSize      = 16;
		e.intersectionSize = 8;

		U16 binId = 0;
		e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

		Test_assert(t, "intersectionSize on wrong stage", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	}

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryRaygenNoPayload(Test *t) {

	Test_setModule(t, "SHFile addEntry: raygen accepts rejects payload");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_RaygenExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	SHEntry e = (SHEntry) { 0 };
	e.name  = CharString_createRefCStrConst("rgen");
	e.stage = EGfxPipelineStage_RaygenExt;

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "raygen accepted",             SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	SHEntry e2 = (SHEntry) { 0 };
	e2.name        = CharString_createRefCStrConst("rgen2");
	e2.stage       = EGfxPipelineStage_RaygenExt;
	e2.payloadSize = 16;
	e2.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "raygen + payload rejected",  !SHFile_addEntrypoint(&sh, &e2, t->alloc, NULL));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryNonRTPayloadRejected(Test *t) {

	Test_setModule(t, "SHFile addEntry: payloadSize on non-RT rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Vertex, "vs", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	info = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	//Vertex + payload
	SHEntry ev = (SHEntry) { 0 };
	ev.name = CharString_createRefCStrConst("vs"); ev.stage = EGfxPipelineStage_Vertex;
	ev.payloadSize = 16;

	U16 binId = 0;
	ev.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "vertex + payload rejected", !SHFile_addEntrypoint(&sh, &ev, t->alloc, NULL));

	ev.payloadSize = 0;
	Test_assert(t, "vertex without payload accepted", SHFile_addEntrypoint(&sh, &ev, t->alloc, &t->err));

	//Compute + payload
	SHEntry ec = (SHEntry) { 0 };
	ec.name = CharString_createRefCStrConst("cs"); ec.stage = EGfxPipelineStage_Compute;
	ec.groupX = ec.groupY = ec.groupZ = 4;
	ec.payloadSize = 16;

	U16 binId0 = 1;
	ec.binaryIds = (ListU16) { .ptr = &binId0, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "compute + payload rejected", !SHFile_addEntrypoint(&sh, &ec, t->alloc, NULL));

	ec.payloadSize = 0;
	Test_assert(t, "compute without payload accepted", SHFile_addEntrypoint(&sh, &ec, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryIOOnlyGraphics(Test *t) {

	Test_setModule(t, "SHFile addEntry: outputs/inputs only valid for graphics stages");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	info = makeBinaryInfo(EGfxPipelineStage_RaygenExt, NULL, true);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	//Compute with an output of a valid type, so only the stage refuses it
	SHEntry ec = (SHEntry) { 0 };
	ec.name = CharString_createRefCStrConst("cs"); ec.stage = EGfxPipelineStage_Compute;
	ec.groupX = ec.groupY = ec.groupZ = 4;
	ec.outputs[0] = ESBType_F32x4;

	U16 binId = 0;
	ec.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "outputs on compute rejected", !SHFile_addEntrypoint(&sh, &ec, t->alloc, NULL));

	ec.outputsU64[0] = 0;
	Test_assert(t, "compute without outputs accepted", SHFile_addEntrypoint(&sh, &ec, t->alloc, &t->err));

	//Raygen with an input of a valid type
	SHEntry er = (SHEntry) { 0 };
	er.name = CharString_createRefCStrConst("rgen"); er.stage = EGfxPipelineStage_RaygenExt;
	er.inputs[0] = ESBType_F32x4;

	U16 binId0 = 1;
	er.binaryIds = (ListU16) { .ptr = &binId0, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "inputs on raygen rejected", !SHFile_addEntrypoint(&sh, &er, t->alloc, NULL));

	er.inputsU64[0] = 0;
	Test_assert(t, "raygen without inputs accepted", SHFile_addEntrypoint(&sh, &er, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryUniqueInputSemanticsLimit(Test *t) {

	Test_setModule(t, "SHFile addEntry: uniqueInputSemantics >= 16 rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Vertex, "vsMain", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	//Sixteen distinct names, so the count is the only thing wrong at 16 and the most that fits is 15

	static const C8 *names[16] = {
		"S0", "S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8", "S9", "S10", "S11", "S12", "S13", "S14", "S15"
	};

	CharString semantics[16];

	for(U8 i = 0; i < 16; ++i)
		semantics[i] = CharString_createRefCStrConst(names[i]);

	SHEntry e = (SHEntry) { 0 };
	e.name                 = CharString_createRefCStrConst("vsMain");
	e.stage                = EGfxPipelineStage_Vertex;
	e.uniqueInputSemantics = 16;

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	Test_assert(t, "createRef semantics", ListCharString_createRefConst(semantics, 16, &e.semanticNames, NULL));
	Test_assert(t, "uniqueInputSemantics = 16 rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));

	e.uniqueInputSemantics = 15;
	e.semanticNames = (ListCharString) { 0 };

	Test_assert(t, "createRef 15 semantics", ListCharString_createRefConst(semantics, 15, &e.semanticNames, NULL));
	Test_assert(t, "uniqueInputSemantics = 15 accepted", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntrySemanticNamesLessThanUniqueInputs(Test *t) {

	Test_setModule(t, "SHFile addEntry: semanticNames.length < uniqueInputSemantics rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Vertex, "vsMain", false);
	Test_assert(t, "addBinary", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	SHEntry e = (SHEntry) { 0 };
	e.name                 = CharString_createRefCStrConst("vsMain");
	e.stage                = EGfxPipelineStage_Vertex;
	e.uniqueInputSemantics = 2;

	U16 binId = 0;
	e.binaryIds = (ListU16) { .ptr = &binId, .length = 1, .capacityAndRefInfo = U64_MAX };

	//Only 1 name but 2 unique inputs claimed
	CharString sem[2] = { CharString_createRefCStrConst("TEXCOORD"), CharString_createRefCStrConst("COLOR") };
	Test_assert(t, "createRef semantic", ListCharString_createRefConst(sem, 1, &e.semanticNames, NULL));
	Test_assert(t, "too-few semantic names rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));

	e.semanticNames = (ListCharString) { 0 };
	Test_assert(t, "createRef semantics", ListCharString_createRefConst(sem, 2, &e.semanticNames, NULL));
	Test_assert(t, "two semantic names accepted", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));

	SHFile_free(&sh, t->alloc);
}

void Test_SHFileAddEntryBinaryIdOutOfBounds(Test *t) {

	Test_setModule(t, "SHFile addEntry: binaryId referencing non-existent binary rejected");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	SHEntry e = (SHEntry) { 0 };
	e.name   = CharString_createRefCStrConst("cs");
	e.stage  = EGfxPipelineStage_Compute;
	e.groupX = e.groupY = e.groupZ = 4;

	//Point to binary index 0 even though no binaries exist

	U16 badId = 0;
	Test_assert(t, "createRef binaryIds", ListU16_createRefConst(&badId, 1, &e.binaryIds, NULL));

	Test_assert(t, "out-of-bounds binaryId rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	e.binaryIds = (ListU16) { 0 };
	Test_assert(t, "no binaryIds rejected", !SHFile_addEntrypoint(&sh, &e, t->alloc, NULL));
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileEntryAndBinaryLinked(Test *t) {

	Test_setModule(t, "SHFile: entry referencing a valid binary stored correctly");

	SHFile sh = (SHFile) { 0 };
	Test_assert(t, "create", Test_SHFileCreate(t, &sh));

	//Add binary first, then entry that references it at index 0
	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "csMain", false);
	Test_assert(t, "addBinary ok", SHFile_addBinary(&sh, &info, t->alloc, &t->err));

	SHEntry e = (SHEntry) { 0 };
	e.name = CharString_createRefCStrConst("csMain");
	e.stage = EGfxPipelineStage_Compute;
	e.groupX = 8; e.groupY = 8; e.groupZ = 1;
	U16 binaryId = 0;
	Test_assert(t, "createRef", ListU16_createRefConst(&binaryId, 1, &e.binaryIds, &t->err));
	Test_assert(t, "addEntrypoint ok", SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err));
	Test_assert(t, "1 entry", sh.entries.length == 1);
	Test_assert(t, "1 binary", sh.binaries.length == 1);
	Test_assert(
		t, "binaryId correct",
		sh.entries.length == 1 && sh.entries.ptr[0].binaryIds.length == 1 && sh.entries.ptr[0].binaryIds.ptr[0] == 0
	);

	SHFile_free(&sh, t->alloc);
}
