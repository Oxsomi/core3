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

#include "formats/oiSH.hpp"
#include "types/math/vec4i.hpp"
#include <cstddef>

namespace oxc { namespace c {
	#include "formats/oiDL/dl_file.h"
	#include "formats/oiDL/dl_headers.h"
	#include "formats/oiSH/sh_headers.h"
	#include "types/container/list_basic_types.h"
	extern "C" {
		#include "test_oiSH_shared.h"
	}
} }

using namespace oxc::c;

enum ESHReasonFixture { ESHReasonFixture_compute, ESHReasonFixture_mesh, ESHReasonFixture_twoEntries, ESHReasonFixture_Count };

enum ESHAnchor { ESHAnchor_file, ESHAnchor_entry, ESHAnchor_sbFlags, ESHAnchor_end, ESHAnchor_Count };

static const U64 kHeader = sizeof(U32);

struct SHFileReadReason {
	const C8 *name;
	ESHReasonFixture fixture;
	ESHAnchor anchor;
	I32 delta;
	U8 value;
	U32 errorSubId;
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

struct SHReadFixture {
	U64 entryInfoOff;
	U64 sbFlagsOff;
};

static Bool buildFixture(Test *t, ESHReasonFixture kind, oxc::Buffer &file, SHReadFixture *fx) {

	const EGfxPipelineStage stage = kind == ESHReasonFixture_mesh ? EGfxPipelineStage_MeshExt :
		EGfxPipelineStage_Compute;
	const U64 count = kind == ESHReasonFixture_twoEntries ? 2 : 1;
	const C8 *names[2] = { "cs0", "cs1" };
	U16 ids[2] = { 0, 1 };

	oxc::MemoryStreamType types(t->alloc);
	oxc::SHFile sh(*t->alloc);
	Bool ok = Test_SHFileCreate(t, &sh.handle());

	for(U64 i = 0; ok && i < count; ++i) {

		SHBinaryInfo bin = makeBinaryInfo(stage, names[i], false);
		SHEntry e{};
		e.name = bin.identifier.entrypoint;
		e.stage = (SHPipelineStage) stage;
		e.groupX = stage == EGfxPipelineStage_Compute ? 17 : 1;
		e.groupY = 1;
		e.groupZ = 1;

		ok = ListU16_createRefConst(&ids[i], 1, &e.binaryIds, &t->err) &&
			SHFile_addBinary(&sh.handle(), &bin, t->alloc, &t->err) &&
			SHFile_addEntrypoint(&sh.handle(), &e, t->alloc, &t->err);
	}

	oxc::RefPtr<MemoryStream> stream;
	U64 off = 0;

	if(ok) {

		MemoryStreamRef *raw = NULL;
		ok = MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &raw, &t->err);
		stream = oxc::RefPtr<MemoryStream>::adopt(raw);

		ok = ok &&
			SHFile_write(stream.handle(), &off, &sh.handle(), t->alloc, &t->err) &&
			file.createUninitializedBytes(off, &t->err) &&
			Buffer_memcpy(file.handle(), Buffer_createRefConst(stream.data()->data.ptrNonConst, off));
	}

	if(ok) {

		const auto iv = oxc::I32x4::zero().handle();
		DLFile strings{};
		DLFile shaderBuffers{};
		U64 at = (sizeof(U32) + sizeof(SHHeader) + 15) & ~(U64) 15;

		ok = DLFile_read(stream.handle(), &at, NULL, iv, true, false, t->alloc, NULL, &strings, &t->err);

		if(ok) {
			at = (at + 15) & ~(U64) 15;
			fx->sbFlagsOff = at + offsetof(DLHeader, flags);
			ok = DLFile_read(stream.handle(), &at, NULL, iv, true, true, t->alloc, NULL, &shaderBuffers, &t->err);
			if(ok)
				fx->entryInfoOff = at + sh.handle().binaries.length * sizeof(BinaryInfoFixedSize);
		}

		DLFile_free(&strings, t->alloc);
		DLFile_free(&shaderBuffers, t->alloc);
	}

	return ok;
}

extern "C" void Test_SHFileReadReasons(Test *t) {

	Test_setModule(t, "SHFile read refusals");

	const oxc::MemoryStreamType types(t->alloc);
	const C8 *const names[] = { "compute file", "mesh file", "two entries" };

	for(U8 i = 0; i < ESHReasonFixture_Count; ++i) {

		oxc::Buffer file(*t->alloc);
		SHReadFixture fx{};
		oxc::MemoryStream stream;
		oxc::SHFile back(*t->alloc);
		U64 off = 0;

		if(!Test_assert(t, names[i],
			buildFixture(t, (ESHReasonFixture) i, file, &fx) &&
			oxc::MemoryStream::fromBufferRegion(file, types, stream, 0, 0, &t->err) &&
			back.read(stream, &off, false, &t->err)
		))
			return;

		const U64 size = Buffer_length(file.handle());
		const U64 bases[ESHAnchor_Count] = { 0, fx.entryInfoOff, fx.sbFlagsOff, size };

		for(const SHFileReadReason &row : kSHFileReadReasons) {

			if(row.fixture != i)
				continue;

			const U64 pos = bases[row.anchor] + row.delta;

			if(pos >= size) {
				Test_assert(t, row.name, false);
				continue;
			}

			U8 &byte = file.handle().ptrNonConst[pos];
			const U8 original = byte;
			byte = row.value;
			off = 0;
			Error err = Error_none();
			const Bool ok = back.read(stream, &off, false, &err);
			byte = original;

			Test_assert(t, row.name, !ok && err.genericError == EGenericError_InvalidParameter &&
				!err.paramId && err.errorSubId == row.errorSubId
			);
		}
	}
}
