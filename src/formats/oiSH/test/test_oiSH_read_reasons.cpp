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

//One table of SHFile read refusals; each row asserts its errorSubId.

#include "formats/oiSH.hpp"
#include "types/math/vec4i.hpp"
#include <cstddef>

namespace oxc { namespace c {
	#include "formats/oiDL/dl_file.h"
	#include "formats/oiDL/dl_headers.h"
	#include "formats/oiSH/sh_headers.h"
	#include "types/container/list_basic_types.h"
	#include "types/test/test.h"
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

//One written .sh file and the offsets the rows above patch.
struct SHReadFixture {
	const U8 *bytes;
	U64 size;
	U64 entryInfoOff;
	U64 sbFlagsOff;
};

//Writes one tiny valid .sh file and records the offsets the rows above patch,
// walking the same section order as SHFile_read: header, strings, shader buffers, binary infos, entry infos.
static Bool buildFixture(Test *t, ESHReasonFixture kind, oxc::Buffer &file, SHReadFixture *fx) {

	static const U8 kSPIRV[4] = { 0x03, 0x02, 0x23, 0x07 };
	const EGfxPipelineStage stage = kind == ESHReasonFixture_mesh ? EGfxPipelineStage_MeshExt :
		EGfxPipelineStage_Compute;
	const U64 count = kind == ESHReasonFixture_twoEntries ? 2 : 1;
	const C8 *names[2] = { "cs0", "cs1" };
	U16 ids[2] = { 0, 1 };

	oxc::MemoryStreamType types(t->alloc);
	oxc::SHFile sh(*t->alloc);
	Bool ok = SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0xCAFE, t->alloc, &sh.handle(), &t->err);

	for(U64 i = 0; ok && i < count; ++i) {

		SHBinaryInfo bin{};
		bin.identifier.entrypoint = oxc::StringView(names[i]).handle();
		bin.identifier.shaderVersion = OISH_SHADER_MODEL_MIN;
		bin.identifier.stageType = (U16) stage;
		bin.vendorMask = (U16) ((1u << ESHVendor_Count) - 1);
		bin.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefConst(kSPIRV, sizeof(kSPIRV));

		SHEntry e{};
		e.name = oxc::StringView(names[i]).handle();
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

		fx->size = off;
		fx->bytes = file.handle().ptrNonConst;
		const I32x4 iv = oxc::I32x4::zero().handle();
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

//Copies the fixture, patches the row's one byte, reads it back and checks the refusal.
static void checkReadReason(
	Test *t,
	const SHFileReadReason &row,
	const SHReadFixture &fx,
	const oxc::MemoryStreamType &types
) {

	oxc::Buffer copy(*t->alloc);

	if (
		!copy.createUninitializedBytes(fx.size, &t->err) ||
		!Buffer_memcpy(copy.handle(), Buffer_createRefConst(fx.bytes, fx.size))
	) {
		Test_assert(t, row.name, false);
		return;
	}

	const U64 bases[ESHAnchor_Count] = { 0, fx.entryInfoOff, fx.sbFlagsOff, fx.size };
	copy.handle().ptrNonConst[bases[row.anchor] + row.delta] = row.value;

	oxc::MemoryStream stream;

	if(!oxc::MemoryStream::fromBufferRegion(copy, types, stream)) {
		Test_assert(t, row.name, false);
		return;
	}

	Error err = Error_none();
	U64 off = 0;
	oxc::SHFile back(*t->alloc);
	const Bool read = back.read(stream, &off, false, &err);
	const Bool refused = !read && err.genericError == EGenericError_InvalidParameter && err.paramId == 0;

	Test_assert(t, row.name, refused && err.errorSubId == row.errorSubId);
}

extern "C" void Test_SHFileReadReasons(Test *t) {

	Test_setModule(t, "SHFile read: refusals each carry their own reason");

	const oxc::MemoryStreamType types(t->alloc);
	oxc::Buffer files[ESHReasonFixture_Count] = { oxc::Buffer(*t->alloc), oxc::Buffer(*t->alloc), oxc::Buffer(*t->alloc) };
	SHReadFixture fixtures[ESHReasonFixture_Count]{};

	if(!Test_assert(t, "fixtures build",
		buildFixture(t, ESHReasonFixture_compute, files[0], &fixtures[0]) &&
		buildFixture(t, ESHReasonFixture_mesh, files[1], &fixtures[1]) &&
		buildFixture(t, ESHReasonFixture_twoEntries, files[2], &fixtures[2])
	))
		return;

	oxc::MemoryStream untouchedStream;
	oxc::SHFile untouched(*t->alloc);
	U64 off = 0;

	Test_assert(t, "untouched file reads",
		oxc::MemoryStream::fromBufferRegion(files[0], types, untouchedStream) && untouched.read(untouchedStream, &off)
	);

	for(const SHFileReadReason &row : kSHFileReadReasons)
		checkReadReason(t, row, fixtures[row.fixture], types);
}
