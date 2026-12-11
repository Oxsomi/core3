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

//formats/oiSH/test/test_oiSH_read_reasons.cpp

//One table of SHFile_read refusals; each row asserts its errorSubId.

#include "formats/oiSH.hpp"
#include "types/math/vec4i.hpp"
#include <cstddef>

namespace oxc { namespace c {
	#include "formats/oiDL/dl_file.h"
	#include "formats/oiDL/dl_headers.h"
	#include "formats/oiSH/sh_headers.h"
	#include "types/container/buffer.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/memory_stream.h"
	#include "types/test/test.h"
} }

using namespace oxc::c;

enum ESHReasonFixture { ESHReasonFixture_compute, ESHReasonFixture_mesh, ESHReasonFixture_twoEntries };

enum ESHAnchor { ESHAnchor_file, ESHAnchor_entry, ESHAnchor_sbFlags, ESHAnchor_end };

static const U64 kHeader = sizeof(U32);

struct SHFileReadReason {
	const C8 *name;
	ESHReasonFixture fixture;
	ESHAnchor anchor;
	I32 delta;
	U8 value;
	U32 errorSubId;
};

struct SHReadFixture {
	const U8 *bytes;
	U64 size;
	U64 entryInfoOff;
	U64 sbFlagsOff;
};

static const SHFileReadReason kSHFileReadReasons[] = {
	{ "magic changed", ESHReasonFixture_compute, ESHAnchor_file, 0, 0x00, 0 },
	{ "version changed", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, version), 1, 1 },
	{ "flags invalid", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, flags), 0xFC, 2 },
	{ "extensionCount", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, extensionCount), 0, 3 },
	{ "extension2Count", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, extension2Count), 0, 4 },
	{ "vendorCount", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, vendorCount), 0, 5 },
	{ "stageCount", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, stageCount), 0, 6 },
	{ "semanticCount mismatch", ESHReasonFixture_compute, ESHAnchor_file, kHeader + offsetof(SHHeader, semanticCount), 100, 7 },
	{ "shaderBuffers not a data file", ESHReasonFixture_compute, ESHAnchor_sbFlags, 0, (U8) EDLFlags_IsString, 9 },
	{ "stage past the last one", ESHReasonFixture_compute, ESHAnchor_entry, 0, (U8) EGfxPipelineStage_Count, 10 },
	{ "entry without binaries", ESHReasonFixture_compute, ESHAnchor_entry, 1, 0, 11 },
	{ "vertex stage with input count", ESHReasonFixture_compute, ESHAnchor_entry, 0, (U8) EGfxPipelineStage_Vertex, 12 },
	{ "mesh with a wave size", ESHReasonFixture_mesh, ESHAnchor_end, -4, 4, 13 },
	{ "invalid wave size", ESHReasonFixture_compute, ESHAnchor_end, -4, 1, 14 },
	{ "binary of another entrypoint", ESHReasonFixture_twoEntries, ESHAnchor_end, -2, 0, 15 }
};

static SHBinaryInfo makeBinaryInfo(EGfxPipelineStage stage, const C8 *entrypoint) {

	static const U8 kDummySPIRV[4] = { 0x03, 0x02, 0x23, 0x07 };

	SHBinaryInfo info{};
	info.identifier.entrypoint = CharString_createRefCStrConst(entrypoint);
	info.identifier.extensions = ESHExtension_None;
	info.identifier.shaderVersion = OISH_SHADER_MODEL_MIN;
	info.identifier.stageType = (U16) stage;
	info.vendorMask = (U16) ((1u << ESHVendor_Count) - 1);
	info.hasShaderAnnotation = false;
	info.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV));
	return info;
}

static SHEntry makeEntry(const C8 *name, EGfxPipelineStage stage, const U16 *binaryId, Test *t) {

	SHEntry e{};
	e.name = CharString_createRefCStrConst(name);
	e.stage = (SHPipelineStage) stage;
	e.groupX = stage == EGfxPipelineStage_Compute ? 17 : 1;
	e.groupY = e.groupZ = 1;
	ListU16_createRefConst(binaryId, 1, &e.binaryIds, &t->err);
	return e;
}

static Bool buildFixture(Test *t, SHReadFixture *fx, ESHReasonFixture kind, MemoryStreamRef **ms, const RefPtrType *msType) {

	SHFile sh{};
	const EGfxPipelineStage stage = kind == ESHReasonFixture_mesh ? EGfxPipelineStage_MeshExt : EGfxPipelineStage_Compute;
	const U64 count = kind == ESHReasonFixture_twoEntries ? 2 : 1;
	const C8 *names[2] = { "cs0", "cs1" };
	const U16 ids[2] = { 0, 1 };
	Bool ok = SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0xCAFE, t->alloc, &sh, &t->err);

	for(U64 i = 0; ok && i < count; ++i) {
		SHBinaryInfo bin = makeBinaryInfo(stage, names[i]);
		SHEntry e = makeEntry(names[i], stage, &ids[i], t);
		ok = SHFile_addBinary(&sh, &bin, t->alloc, &t->err) && SHFile_addEntrypoint(&sh, &e, t->alloc, &t->err);
	}

	U64 off = 0;
	if(ok)
		ok = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, msType, ms, &t->err) &&
			SHFile_write((StreamRef*) *ms, &off, &sh, t->alloc, &t->err);

	if(ok) {
		fx->size = off;
		fx->bytes = RefPtr_data(*ms, MemoryStream)->data.ptrNonConst;
		U64 sbOff = (sizeof(U32) + sizeof(SHHeader) + 15) & ~(U64) 15;
		DLFile strings{};
		oxc::I32x4 iv;
		ok = DLFile_read((StreamRef*) *ms, &sbOff, NULL, iv.handle(), true, false, t->alloc, NULL, &strings, &t->err);
		if(ok)
			fx->sbFlagsOff = ((sbOff + 15) & ~(U64) 15) + offsetof(DLHeader, flags);
		DLFile_free(&strings, t->alloc);
	}

	if(ok && kind == ESHReasonFixture_compute) {
		BinaryInfoFixedSize expected{};
		expected.shaderModel = (U8) (((OISH_SHADER_MODEL_MIN >> 4) & 0xF0) | (OISH_SHADER_MODEL_MIN & 0xF));
		expected.entrypointType = (U8) EGfxPipelineStage_Compute;
		expected.vendorMask = (U16) ((1u << ESHVendor_Count) - 1);
		expected.binaryFlags = (U8) (1 << EGfxBinaryType_SPIRV);
		EntryInfoFixedSize entry{};
		entry.pipelineStage = (U8) EGfxPipelineStage_Compute;
		entry.binaryCount = 1;
		U8 pat[sizeof(BinaryInfoFixedSize) + sizeof(EntryInfoFixedSize)] {};
		U64 found = 0;
		Buffer_memcpy(Buffer_createRef(pat, sizeof(expected)), Buffer_createRefConst(&expected, sizeof(expected)));
		Buffer_memcpy(Buffer_createRef(pat + sizeof(expected), sizeof(entry)), Buffer_createRefConst(&entry, sizeof(entry)));
		for(U64 at = 0; at + sizeof(pat) <= fx->size; ++at)
			if(Buffer_eq(Buffer_createRefConst(fx->bytes + at, sizeof(pat)), Buffer_createRefConst(pat, sizeof(pat)))) {
				++found;
				fx->entryInfoOff = at + sizeof(BinaryInfoFixedSize);
			}
		ok = Test_assert(t, "entry record found once", found == 1);
	}

	SHFile_free(&sh, t->alloc);
	return ok;
}

static void checkReadReason(Test *t, const SHFileReadReason *row, const SHReadFixture *fx, const RefPtrType *msType) {
	MemoryStreamRef *ms = NULL;
	SHFile rt{};
	Error err = Error_none();
	Bool copied = MemoryStream_create(fx->size, EMemoryStreamFlags_WriteResize, msType, &ms, &t->err);

	if(copied) {
		U8 *data = RefPtr_data(ms, MemoryStream)->data.ptrNonConst;
		Buffer_memcpy(Buffer_createRef(data, fx->size), Buffer_createRefConst(fx->bytes, fx->size));
		U64 base = row->anchor == ESHAnchor_entry ? fx->entryInfoOff
			: row->anchor == ESHAnchor_sbFlags ? fx->sbFlagsOff
			: row->anchor == ESHAnchor_end ? fx->size : 0;
		data[base + row->delta] = row->value;
	}
	U64 readOff = 0;
	Bool read = copied && SHFile_read((StreamRef*) ms, &readOff, false, t->alloc, &rt, &err);
	Bool refused = !read && err.genericError == EGenericError_InvalidParameter && err.paramId == 0;

	Test_assert(t, row->name, refused && err.errorSubId == row->errorSubId);

	RefPtr_dec(&ms);
	SHFile_free(&rt, t->alloc);
}

extern "C" void Test_SHFileReadReasons(Test *t) {

	Test_setModule(t, "SHFile read: refusals each carry their own reason");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHReadFixture fixtures[3]{};
	MemoryStreamRef *streams[3] = { NULL, NULL, NULL };

	const Bool computeOk = buildFixture(t, &fixtures[0], ESHReasonFixture_compute, &streams[0], &msType);
	const Bool meshOk = buildFixture(t, &fixtures[1], ESHReasonFixture_mesh, &streams[1], &msType);
	const Bool twoOk = buildFixture(t, &fixtures[2], ESHReasonFixture_twoEntries, &streams[2], &msType);

	Test_assert(t, "fixtures build", computeOk && meshOk && twoOk);

	if(computeOk && meshOk && twoOk) {
		SHFile rt{};
		Error err = Error_none();
		U64 off = 0;
		const Bool read = SHFile_read((StreamRef*) streams[0], &off, false, t->alloc, &rt, &err);
		Test_assert(t, "untouched file reads", read && err.genericError == EGenericError_None);
		SHFile_free(&rt, t->alloc);

		for(U64 i = 0; i < sizeof(kSHFileReadReasons) / sizeof(kSHFileReadReasons[0]); ++i)
			checkReadReason(t, &kSHFileReadReasons[i], &fixtures[kSHFileReadReasons[i].fixture], &msType);
	}

	for(U64 i = 0; i < 3; ++i)
		RefPtr_dec(&streams[i]);
}
