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

//formats/obj/test/test_obj_mutation.cpp

#include "types/math/vec4f.hpp"
#include "types/container/buffer.hpp"
#include "types/container/string.hpp"

#include "types/mesh/test/mesh_mutation.hpp"

namespace oxc { namespace c {
	#include "formats/obj/obj_file.h"
	#include "types/base/error.h"
} }

using namespace oxc::c;

static const U64 objMutSafeSlack = 9;

static const U64 objMutAcceptFloor = 200;

typedef struct ObjMutCounts {
	U64 readRuns, readOk;
	U64 withheld;
	U64 exactFails, indexRefFails, vcountFails, indicesFails, posLenFails, nanFails;
	U64 workFails;
	U64 seedAccepted[8];
	Bool firstFailSeen;
} ObjMutCounts;

static const C8 *const triObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1 2 3\n";

static const C8 *const triCornerObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"vn 0 0 1\n"
	"vt 0 0\nvt 1 0\nvt 0 1\n"
	"f 1/1/1 2/2/1 3/3/1\n";

static const C8 *const quadObj =
	"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
	"f 1 2 3 4\n";

static const C8 *const quadCornerObj =
	"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
	"vn 0 0 1\n"
	"vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
	"f 1/1/1 2/2/1 3/3/1\n"
	"f 1/1/1 3/3/1 4/4/1\n";

static const C8 *const fixtureInterleavedObj =
	"# The same cube with three materials, each used twice and NOT contiguously.\n"
	"# This is the case that forces the decision: six runs in file order for three materials, so either the\n"
	"# reader reorders triangles to make three geometries, or the builder emits six geometries for three\n"
	"# materials and pays for the extra ones.\n"
	"\n"
	"v 0 0 0\n"
	"v 1 0 0\n"
	"v 1 1 0\n"
	"v 0 1 0\n"
	"v 0 0 1\n"
	"v 1 0 1\n"
	"v 1 1 1\n"
	"v 0 1 1\n"
	"\n"
	"usemtl red\n"
	"f 5 6 7 8\n"
	"usemtl green\n"
	"f 1 4 3 2\n"
	"usemtl blue\n"
	"f 2 3 7 6\n"
	"usemtl red\n"
	"f 1 5 8 4\n"
	"usemtl green\n"
	"f 4 8 7 3\n"
	"usemtl blue\n"
	"f 1 2 6 5\n";

static const C8 *const fixturePerFaceObj =
	"# Unit cube, one material per face, already grouped: six runs of two triangles.\n"
	"# Exercises the simple case, where grouping by material needs no reordering.\n"
	"# Winding is counter clockwise seen from outside, so every face's geometric normal points outward.\n"
	"\n"
	"v 0 0 0\n"
	"v 1 0 0\n"
	"v 1 1 0\n"
	"v 0 1 0\n"
	"v 0 0 1\n"
	"v 1 0 1\n"
	"v 1 1 1\n"
	"v 0 1 1\n"
	"\n"
	"usemtl front\n"
	"f 5 6 7 8\n"
	"usemtl back\n"
	"f 1 4 3 2\n"
	"usemtl right\n"
	"f 2 3 7 6\n"
	"usemtl left\n"
	"f 1 5 8 4\n"
	"usemtl top\n"
	"f 4 8 7 3\n"
	"usemtl bottom\n"
	"f 1 2 6 5\n";

static const C8 *const specNegativeObj =
	"# Hand written from the spec: negative indices count back from the end.\n"
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f -3 -2 -1\n";

static const C8 *const specCornerObj =
	"# Hand written from the spec: an object name and v//vn corners, the uv left unnamed.\n"
	"o spec\n"
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"vn 0 0 1\n"
	"f 1//1 2//1 3//1\n";

static const C8 *const hugeIndexObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1 2 99999999999\n";

static const C8 *const truncIndexObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1 2 4294967297\n";

static const C8 *const overflowIndexObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1 2 18446744073709551616\n";

static const C8 *const negTruncIndexObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1 2 -4294967297\n";

static const C8 *const undeclaredListIndexObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1/1 2/2 3/3\n";

static U64 Test_objMutResolveIndex(I64 raw, U64 count) {

	if(!raw)
		return 0;

	if(raw < 0) {

		const U64 back = (U64) (-(raw + 1)) + 1;

		if(back > count)
			return 0;

		return count - back + 1;
	}

	if((U64) raw > count)
		return 0;

	return (U64) raw;
}

static Bool Test_objMutPartSafe(I64 raw, U64 count) {
	if(raw <= 0)
		return true;
	return count != 0 && (U64) raw <= count + objMutSafeSlack;
}

static Bool Test_objMutCheckPart(const C8 *s, U64 partLen, U64 count, Bool *readSafe) {

	const CharString part = CharString_createRefSizedConst(s, partLen, false);
	I64 raw = 0;

	if(!CharString_parseDecSigned(part, &raw))
		return false;

	if(!Test_objMutPartSafe(raw, count))
		*readSafe = false;

	return Test_objMutResolveIndex(raw, count) != 0;
}

static Bool Test_objMutCheckCorner(const C8 *s, U64 len, U64 vCount, U64 vtCount, U64 vnCount, Bool *readSafe) {

	U64 slash[2] = { len, len };
	U8 slashes = 0;
	Bool broken = false;

	for(U64 k = 0; k < len; ++k)
		if(s[k] == '/') {

			if(slashes == 2) {
				broken = true;
				break;
			}

			slash[slashes++] = k;
		}

	if(broken)
		return false;

	if(!Test_objMutCheckPart(s, slash[0], vCount, readSafe))
		return false;

	if(slashes >= 1 && slash[1] > slash[0] + 1) {
		if(!Test_objMutCheckPart(s + slash[0] + 1, slash[1] - slash[0] - 1, vtCount, readSafe))
			return false;
	}

	if(slashes == 2 && len > slash[1] + 1) {
		if(!Test_objMutCheckPart(s + slash[1] + 1, len - slash[1] - 1, vnCount, readSafe))
			return false;
	}

	return true;
}

static Bool Test_objMutCheckIndices(const C8 *bytes, U64 len, U64 *cornerTokens, Bool *readSafe) {

	*cornerTokens = 0;
	*readSafe = true;

	Bool resolves = true;
	U64 vCount = 0, vtCount = 0, vnCount = 0;
	U64 i = 0;

	while(i < len) {

		const CharString line = Test_meshMutLine(bytes, len, &i);
		U64 pos = 0;
		CharString keyword;

		if(!CharString_nextToken(line, &pos, &keyword) || keyword.ptr[0] == '#')
			continue;

		if(CharString_equalsCStringSensitive(&keyword, "v")) { ++vCount; continue; }

		if(CharString_equalsCStringSensitive(&keyword, "vt")) { ++vtCount; continue; }

		if(CharString_equalsCStringSensitive(&keyword, "vn")) { ++vnCount; continue; }

		if(!CharString_equalsCStringSensitive(&keyword, "f"))
			continue;

		CharString corner;

		while(CharString_nextToken(line, &pos, &corner)) {
			++*cornerTokens;
			if(!Test_objMutCheckCorner(corner.ptr, CharString_length(corner), vCount, vtCount, vnCount, readSafe))
				resolves = false;
		}
	}

	return resolves;
}

static void Test_objMutRunOne(
	Test *t,
	const C8 *seedName,
	U64 iter,
	U64 rand,
	const oxc::Buffer &exact,
	Bool inputHasNaN,
	ObjMutCounts *counts
) {

	const U64 len = Buffer_length(exact.handle());
	const U8 *bytes = exact.handle().ptr;
	U64 cornerTokens = 0;
	Bool readSafe = false;
	const Bool indicesResolve = Test_objMutCheckIndices((const C8*) bytes, len, &cornerTokens, &readSafe);

	if(!readSafe) {
		++counts->withheld;
		return;
	}

	Error readErr = Error_none();

	++counts->readRuns;

	MeshResult r = Test_meshRead(t, Obj_read, bytes, len, EMeshFlags_None, true, false, &readErr);

	counts->readOk += (U64) r.ok;

	if(r.ok) {

		if(!indicesResolve)
			Test_meshMutFail(t, counts, &counts->indexRefFails, "indexRefs", seedName, iter, rand);

		if((U64) r.info.vertexCount > cornerTokens)
			Test_meshMutFail(t, counts, &counts->vcountFails, "vcount", seedName, iter, rand);

		if(!Test_meshMutIndicesWellFormed(&r))
			Test_meshMutFail(t, counts, &counts->indicesFails, "indices", seedName, iter, rand);

		if(Buffer_length(r.positions) != (U64) r.info.vertexCount * 12)
			Test_meshMutFail(t, counts, &counts->posLenFails, "poslen", seedName, iter, rand);

		if(!inputHasNaN && Test_meshMutPositionsHaveNaN(r.positions))
			Test_meshMutFail(t, counts, &counts->nanFails, "nan", seedName, iter, rand);
	}

	MeshResult_free(t, &r);
}

static void Test_objMutReadSeedOk(Test *t, const C8 *bytes, const C8 *name) {

	const U64 len = CharString_calcStrLen(bytes, U64_MAX);
	Error err = Error_none();
	MeshResult r = Test_meshRead(t, Obj_read, bytes, len, EMeshFlags_None, true, false, &err);
	Test_assert(t, name, r.ok);
	MeshResult_free(t, &r);
}

static void Test_objMutReadRowRefused(
	Test *t,
	const C8 *bytes,
	const C8 *name,
	EGenericError expected = EGenericError_OutOfBounds,
	U32 subId = 0
) {

	const U64 len = CharString_calcStrLen(bytes, U64_MAX);
	Error err = Error_none();
	MeshResult r = Test_meshRead(t, Obj_read, bytes, len, EMeshFlags_None, true, false, &err);

	Test_assert(t, name, !r.ok && err.genericError == expected && !err.paramId && err.errorSubId == subId);
	MeshResult_free(t, &r);
}

extern "C" void Test_objMutation(Test *t) {

	Test_setModule(t, "OBJ/mutation");

	const MeshMutSeed seeds[] = {
		{ "tri", triObj, Obj_write, true, 0 },
		{ "triCorner", triCornerObj, Obj_write, true, 0 },
		{ "quad", quadObj, Obj_write, true, 0 },
		{ "quadCorner", quadCornerObj, Obj_write, true, 0 },
		{ "fixtureA", fixtureInterleavedObj, nullptr, true, 0 },
		{ "fixtureB", fixturePerFaceObj, nullptr, true, 0 },
		{ "specNegative", specNegativeObj, nullptr, true, 0 },
		{ "specCorner", specCornerObj, nullptr, true, 0 }
	};

	ObjMutCounts counts = {};
	U64 randState = meshMutSeed;

	for(U64 s = 0; s < sizeof(seeds) / sizeof(*seeds); ++s) {

		const U64 readBefore = counts.readOk, withheldBefore = counts.withheld;

		Test_meshMutRun(t, seeds[s], Obj_read, nullptr, &randState, &counts, Test_objMutRunOne);

		counts.seedAccepted[s] = counts.readOk - readBefore;
		oxc::String seedLine(*t->alloc);

		if(seedLine.format(
			nullptr, "seed %s: %llu of %llu reads true, %llu withheld", seeds[s].name,
			(unsigned long long) counts.seedAccepted[s], (unsigned long long) meshMutIterations,
			(unsigned long long) (counts.withheld - withheldBefore)
		))
			Test_print(t, seedLine.data());
	}

	Test_assert(t, "objMutExact", counts.exactFails == 0);
	Test_assert(t, "objMutIndexRefs", counts.indexRefFails == 0);
	Test_assert(t, "objMutVertexCount", counts.vcountFails == 0);
	Test_assert(t, "objMutIndices", counts.indicesFails == 0);
	Test_assert(t, "objMutPosLen", counts.posLenFails == 0);
	Test_assert(t, "objMutNaN", counts.nanFails == 0);
	Test_assert(t, "objMutWork", counts.workFails == 0);

	Test_assert(t, "objMutAcceptTri", counts.seedAccepted[0] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptTriCorner", counts.seedAccepted[1] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptQuad", counts.seedAccepted[2] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptQuadCorner", counts.seedAccepted[3] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptFixtureA", counts.seedAccepted[4] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptFixtureB", counts.seedAccepted[5] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptSpecNegative", counts.seedAccepted[6] >= objMutAcceptFloor);
	Test_assert(t, "objMutAcceptSpecCorner", counts.seedAccepted[7] >= objMutAcceptFloor);

	oxc::String summary(*t->alloc);

	if(summary.format(
		nullptr,
		"OBJ mutation corpus: 8 seeds x %llu iterations, xorshift64 seed 0x%llx"
		"\nread: %llu runs, %llu true, %llu false, %llu withheld",
		(unsigned long long) meshMutIterations, (unsigned long long) meshMutSeed,
		(unsigned long long) counts.readRuns, (unsigned long long) counts.readOk,
		(unsigned long long) (counts.readRuns - counts.readOk), (unsigned long long) counts.withheld
	))
		Test_print(t, summary.data());

	Test_objMutReadSeedOk(t, fixtureInterleavedObj, "objSeedFixtureInterleaved");
	Test_objMutReadSeedOk(t, fixturePerFaceObj, "objSeedFixturePerFace");
	Test_objMutReadSeedOk(t, specNegativeObj, "objSeedSpecNegative");
	Test_objMutReadSeedOk(t, specCornerObj, "objSeedSpecCorner");

	Test_objMutReadRowRefused(t, hugeIndexObj, "objRowRefuseHugeIndex");
	Test_objMutReadRowRefused(t, truncIndexObj, "objRowRefuseTruncIndex");
	Test_objMutReadRowRefused(
		t, overflowIndexObj, "objRowRefuseOverflowIndex", EGenericError_InvalidParameter, 2
	);

	Test_objMutReadRowRefused(t, negTruncIndexObj, "objRowRefuseNegTruncIndex");
	Test_objMutReadRowRefused(t, undeclaredListIndexObj, "objRowRefuseUndeclaredListIndex");
}
