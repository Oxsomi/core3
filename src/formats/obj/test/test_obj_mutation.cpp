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
//Deterministic mutation corpus for the OBJ reader: true or false, no crash, no leak, invariants on every true.

#include "types/math/vec4f.hpp"
#include "types/container/buffer.hpp"
#include "types/container/string.hpp"

//The C++ wrappers come first: C headers first included inside the namespace break macOS; mesh_test.h needs C linkage.
namespace oxc { namespace c {
	#include "types/test/test.h"
	extern "C" {
		#include "types/mesh/test/mesh_test.h"
	}
	#include "formats/obj/obj_file.h"
	#include "types/base/error.h"
} }

using namespace oxc::c;

//The corpus seed and the iterations per seed. Every mutation derives from this one value, and the first
//invariant failure prints it along with the iteration and rand, so a red run points at the exact input.

#define OBJ_MUT_SEED 0x9E3779B97F4A7C15ULL
#define OBJ_MUT_ITERATIONS 1500

//How far past the end of its list a positive face index may name and the corpus still hands the input to the reader.
#define OBJ_MUT_SAFE_SLACK 9

//The vacuity floor: the least number of accepted mutated inputs every seed must hand Obj_read.

#define OBJ_MUT_ACCEPT_FLOOR 200

typedef struct ObjMutSeed {

	const C8 *name;
	Buffer bytes;

} ObjMutSeed;

//One counter per invariant, the per-seed accepted counts, the withheld count and the first-failure latch.

typedef struct ObjMutCounts {

	U64 readRuns, readOk;
	U64 withheld;
	U64 exactFails, oracleFails, vcountFails, indicesFails, posLenFails, nanFails;
	U64 workFails;
	U64 seedAccepted[8];
	Bool firstFailSeen;

} ObjMutCounts;

//The plainest OBJ there is: three positions and one triangle.

static const C8 *const triObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f 1 2 3\n";

//The same triangle with a normal and a uv per corner, every corner form a face line can carry.

static const C8 *const triCornerObj =
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"vn 0 0 1\n"
	"vt 0 0\nvt 1 0\nvt 0 1\n"
	"f 1/1/1 2/2/1 3/3/1\n";

//A quad, which the reader fans into two triangles, positions only.

static const C8 *const quadObj =
	"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
	"f 1 2 3 4\n";

//The quad with a normal and a uv per corner, the same literal test_obj_write.c drives its round trips with.

static const C8 *const quadCornerObj =
	"v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
	"vn 0 0 1\n"
	"vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
	"f 1/1/1 2/2/1 3/3/1\n"
	"f 1/1/1 3/3/1 4/4/1\n";

//The two fixture .obj files the repo ships, embedded verbatim. This suite links no Platform, so File_read
//is unusable here and a literal is the only way the corpus can reach them.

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

//Hand written from the Wavefront specification: a negative index counts back from the end of its list, the
//form a file written incrementally uses.

static const C8 *const specNegativeObj =
	"# Hand written from the spec: negative indices count back from the end.\n"
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"f -3 -2 -1\n";

//Hand written from the Wavefront specification: an object name and corners that leave the uv unnamed, the
//v//vn form the reader names as one of the four corner shapes it accepts.

static const C8 *const specCornerObj =
	"# Hand written from the spec: an object name and v//vn corners, the uv left unnamed.\n"
	"o spec\n"
	"v 0 0 0\nv 1 0 0\nv 0 1 0\n"
	"vn 0 0 1\n"
	"f 1//1 2//1 3//1\n";

//Fixed refusal rows, not mutations: a valid three position file whose single face names one index the reader must refuse.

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

static U64 Test_objMutRand(U64 *state) {

	U64 x = *state;

	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;

	*state = x;
	return x;
}

static Bool Test_objMutTokenChar(C8 c) {
	return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E';
}

//One mutation per category, picked by the corpus rand; returns the new length.

static U64 Test_objMutApply(U64 *rand, U8 *bytes, U64 len, U64 cap) {

	if(!len)
		return len;

	switch(Test_objMutRand(rand) % 7) {

	case 0: {

		const U64 flips = 1 + Test_objMutRand(rand) % 3;

		for(U64 i = 0; i < flips; ++i)
			bytes[Test_objMutRand(rand) % len] ^= (U8) (1ULL << (Test_objMutRand(rand) % 8));

		break;
	}

	case 1: {

		static const U8 values[4] = { 0x00, 0xFF, 0x7F, 0x80 };

		bytes[Test_objMutRand(rand) % len] = values[Test_objMutRand(rand) % 4];
		break;
	}

	case 2:

		return Test_objMutRand(rand) % (len + 1);

	case 3: {

		const U64 start = Test_objMutRand(rand) % len;
		const U64 size = 1 + Test_objMutRand(rand) % (len - start);

		//Buffer_memmove copies the shorter of the two lengths, which here is exactly the tail past the
		//deleted range, and it memmoves, so the overlap of the shift is its business, not mine.
		Buffer_memmove(
			Buffer_createRef(bytes + start, len - start), Buffer_createRef(bytes + start + size, len - start - size)
		);

		return len - size;
	}

	case 4: {

		const U64 start = Test_objMutRand(rand) % len;
		const U64 size = 1 + Test_objMutRand(rand) % (len - start);

		if(len + size <= cap) {
			Buffer_memmove(
				Buffer_createRef(bytes + len, size), Buffer_createRef(bytes + start, size)
			);

			return len + size;
		}

		break;
	}

	case 5: {

		static const U32 values[3] = { 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF };

		if(len >= 4) {

			const U32 v = values[Test_objMutRand(rand) % 3];
			const U64 pos = Test_objMutRand(rand) % (len - 3);

			for(U8 i = 0; i < 4; ++i)
				bytes[pos + i] = (U8) (v >> (8 * i));
		}

		break;
	}

	default: {

		//An ASCII number token out with one of the four the corpus names. A maximal run of token characters
		//is one token, so a mutation lands inside one number and never across two lines.

		U64 starts[32];
		U64 count = 0;

		for(U64 i = 0; i < len && count < 32; ++i)
			if(Test_objMutTokenChar((C8) bytes[i]) && (!i || !Test_objMutTokenChar((C8) bytes[i - 1])))
				starts[count++] = i;

		if(count) {

			const U64 start = starts[Test_objMutRand(rand) % count];

			U64 end = start;

			while(end < len && Test_objMutTokenChar((C8) bytes[end]))
				++end;

			static const C8 *const tokens[4] = { "99999999999", "-1", "1e999", "nan" };

			const C8 *const token = tokens[Test_objMutRand(rand) % 4];
			const U64 tokenLen = CharString_calcStrLen(token, U64_MAX);

			if(len + tokenLen - (end - start) <= cap) {

				//Tail right by the difference, then the token into the gap the old token leaves. Both ride
				//Buffer_memmove: the first copies the shorter of the two, the tail, and the second the token.
				Buffer_memmove(
					Buffer_createRef(bytes + start + tokenLen, len - end),
					Buffer_createRefConst(bytes + end, len - end)
				);

				Buffer_memmove(
					Buffer_createRef(bytes + start, tokenLen), Buffer_createRefConst(token, tokenLen)
				);

				len = len + tokenLen - (end - start);
			}
		}

		break;
	}
	}

	return len;
}

//Whether the input carries a NaN already, as an F32 NaN pattern at any alignment or as the three letters
//"nan" in any case. The no-NaN invariant only holds for an input that never named one; an infinity parses
//to an infinity, not to a NaN, so it does not lift the invariant.

static Bool Test_objMutInputHasNaN(const U8 *bytes, U64 len) {

	for(U64 i = 0; i + 4 <= len; ++i) {

		const U32 w = (U32) bytes[i] | ((U32) bytes[i + 1] << 8) | ((U32) bytes[i + 2] << 16) |
			((U32) bytes[i + 3] << 24);

		if((w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu))
			return true;
	}

	for(U64 i = 0; i + 3 <= len; ++i)
		if (
			(C8) (bytes[i] | 0x20) == 'n' && (C8) (bytes[i + 1] | 0x20) == 'a' && (C8) (bytes[i + 2] | 0x20) == 'n'
		)
			return true;

	return false;
}

//Whether the positions buffer carries a NaN at any of its F32 slots.

static Bool Test_objMutPositionsHaveNaN(const Buffer positions) {

	const U64 len = Buffer_length(positions);

	for(U64 i = 0; i + 4 <= len; i += 4) {

		const U32 w = (U32) positions.ptr[i] | ((U32) positions.ptr[i + 1] << 8) |
			((U32) positions.ptr[i + 2] << 16) | ((U32) positions.ptr[i + 3] << 24);

		if((w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu))
			return true;
	}

	return false;
}

//Every index inside the vertex count the positions buffer holds, and indexCount a multiple of three.

static Bool Test_objMutIndicesWellFormed(const MeshResult *r) {

	if(r->info.indexCount % 3)
		return false;

	const U64 count = (U64) r->info.vertexCount;
	const U32 *const indices = (const U32*) r->indices.ptr;

	for(U64 i = 0; i < r->info.indexCount; ++i)
		if((U64) indices[i] >= count)
			return false;

	return true;
}

//Whether c is one of the four whitespace characters the format's tokenizer skips, the same set the reader's
//own tokenizer uses. A NUL byte is not whitespace here, it is an ordinary token character, so the oracle
//scans raw bytes and never leans on a C-string function.

//Resolve one file index the way the format does: positive counts from the start, negative counts back from the end.
//Returns the resolved 1 based index, or 0 when the index does not resolve inside the list.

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

//Whether one parsed face index part may reach the reader: non positive always, positive only within its list plus the slack.

static Bool Test_objMutPartSafe(I64 raw, U64 count) {

	if(raw <= 0)
		return true;

	return count != 0 && (U64) raw <= count + OBJ_MUT_SAFE_SLACK;
}

//One corner part checked the way the reader checks it: the same signed decimal parse, then the resolution rule.

static Bool Test_objMutCheckPart(const C8 *s, U64 partLen, U64 count, Bool *readSafe) {

	const CharString part = CharString_createRefSizedConst(s, partLen, false);
	I64 raw = 0;

	if(!CharString_parseDecSigned(part, &raw))
		return false;

	if(!Test_objMutPartSafe(raw, count))
		*readSafe = false;

	return Test_objMutResolveIndex(raw, count) != 0;
}

//One face corner: split on the slashes the way Obj_parseCorner does and check each part with Test_objMutCheckPart.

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

//The oracle over the mutated bytes: every face index has to resolve inside the v/vt/vn lines the input declared, and
//readSafe says whether the reader may be handed this input at all.

static Bool Test_objMutScanOracle(const C8 *bytes, U64 len, U64 *cornerTokens, Bool *readSafe) {

	*cornerTokens = 0;
	*readSafe = true;

	Bool resolves = true;
	U64 vCount = 0, vtCount = 0, vnCount = 0;
	U64 i = 0;

	while(i < len) {

		U64 lineEnd = i;

		while(lineEnd < len && bytes[lineEnd] != '\n')
			++lineEnd;

		U64 lineLen = lineEnd - i;

		if(lineLen && bytes[i + lineLen - 1] == '\r')
			--lineLen;

		const CharString line = CharString_createRefSizedConst(bytes + i, lineLen, false);

		i = lineEnd < len ? lineEnd + 1 : lineEnd;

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
}//Counts one invariant failure and bumps that invariant's counter. The first failure of any kind prints the
//seed, the iteration and the rand value, so a red run still names the exact input that produced it; every
//later failure only bumps the counter the post loop assert reports, which keeps the run to one assert per
//invariant however often an input breaks it.

static void Test_objMutFail(
	Test *t, ObjMutCounts *counts, U64 *field, const C8 *which, const C8 *seedName, U64 iter, U64 rand
) {

	++*field;

	if(!counts->firstFailSeen) {

		counts->firstFailSeen = true;
		CharString line = CharString_createNull();

		if(CharString_format(
			t->alloc, &line, NULL, "objMut failure %s: seed=%s iter=%llu rand=0x%llx", which, seedName,
			(unsigned long long) iter, (unsigned long long) rand
		)) {
			Test_print(t, line.ptr);
		}

		CharString_free(&line, t->alloc);
	}
}

//Reads one unmutated seed and asserts the reader takes it: the vacuity half of the fixed rows, so a corpus
//whose own inputs the reader no longer accepts fails here rather than only on the per-seed floors.

static void Test_objMutReadSeedOk(Test *t, const C8 *bytes, const C8 *name) {

	const U64 len = CharString_calcStrLen(bytes, U64_MAX);
	Error err = Error_none();
	MeshResult r = Test_meshRead(t, Obj_read, bytes, len, EMeshFlags_None, true, false, &err);
	Test_assert(t, name, r.ok);
	MeshResult_free(t, &r);
}

//Reads one fixed refusal row and asserts the reader refuses it: the index the row names is one a healthy
//reader turns down, and one a truncating or ungated parser would wrongly accept.

static void Test_objMutReadRowRefused(Test *t, const C8 *bytes, const C8 *name) {

	const U64 len = CharString_calcStrLen(bytes, U64_MAX);
	MeshResult r = Test_meshRead(t, Obj_read, bytes, len, EMeshFlags_None, true, false, NULL);
	Test_assert(t, name, !r.ok);
	MeshResult_free(t, &r);
}

extern "C" void Test_objMutation(oxc::c::Test *t) {

	Test_setModule(t, "OBJ/mutation");

	Buffer seedTri = Buffer_createNull(), seedTriCorner = Buffer_createNull(), seedQuad = Buffer_createNull(),
		seedQuadCorner = Buffer_createNull(), fixtureA = Buffer_createNull(), fixtureB = Buffer_createNull(),
		seedSpecNegative = Buffer_createNull(), seedSpecCorner = Buffer_createNull();

	//Seeds one to four: the literals below through the repo's own writer, so the corpus also mutates what
	//Obj_write emits.

	MeshResult tri = Test_meshRead(
		t, Obj_read, triObj, CharString_calcStrLen(triObj, U64_MAX), EMeshFlags_None, true, false, &t->err
	);

	const Bool triOk = Test_assert(t, "triSeed", tri.ok);

	if(triOk)
		seedTri = Test_meshWrite(t, Obj_write, &tri, EMeshFlags_None);

	MeshResult_free(t, &tri);

	MeshResult triCorner = Test_meshRead(
		t, Obj_read, triCornerObj, CharString_calcStrLen(triCornerObj, U64_MAX),
		EMeshFlags_None, true, false, &t->err
	);

	const Bool triCornerOk = Test_assert(t, "triCornerSeed", triCorner.ok);

	if(triCornerOk)
		seedTriCorner = Test_meshWrite(t, Obj_write, &triCorner, EMeshFlags_None);

	MeshResult_free(t, &triCorner);

	MeshResult quad = Test_meshRead(
		t, Obj_read, quadObj, CharString_calcStrLen(quadObj, U64_MAX), EMeshFlags_None, true, false, &t->err
	);

	const Bool quadOk = Test_assert(t, "quadSeed", quad.ok);

	if(quadOk)
		seedQuad = Test_meshWrite(t, Obj_write, &quad, EMeshFlags_None);

	MeshResult_free(t, &quad);

	MeshResult quadCorner = Test_meshRead(
		t, Obj_read, quadCornerObj, CharString_calcStrLen(quadCornerObj, U64_MAX),
		EMeshFlags_None, true, false, &t->err
	);

	const Bool quadCornerOk = Test_assert(t, "quadCornerSeed", quadCorner.ok);

	if(quadCornerOk)
		seedQuadCorner = Test_meshWrite(t, Obj_write, &quadCorner, EMeshFlags_None);

	MeshResult_free(t, &quadCorner);

	//Seeds five to eight, hand written: the two fixture literals the repo ships and two more from the
	//Wavefront specification, copied into owned buffers.

	Error copyErr = Error_none();

	const Bool copiesOk =
		Test_assert(t, "fixtureA", Buffer_createCopy(
			Buffer_createRefConst(fixtureInterleavedObj, CharString_calcStrLen(fixtureInterleavedObj, U64_MAX)),
			t->alloc, &fixtureA, &copyErr
		)) &&
		Test_assert(t, "fixtureB", Buffer_createCopy(
			Buffer_createRefConst(fixturePerFaceObj, CharString_calcStrLen(fixturePerFaceObj, U64_MAX)),
			t->alloc, &fixtureB, &copyErr
		)) &&
		Test_assert(t, "specNegativeSeed", Buffer_createCopy(
			Buffer_createRefConst(specNegativeObj, CharString_calcStrLen(specNegativeObj, U64_MAX)), t->alloc,
			&seedSpecNegative, &copyErr
		)) &&
		Test_assert(t, "specCornerSeed", Buffer_createCopy(
			Buffer_createRefConst(specCornerObj, CharString_calcStrLen(specCornerObj, U64_MAX)), t->alloc,
			&seedSpecCorner, &copyErr
		));

	if(Test_assert(t, "seedsWritten",
		triOk && triCornerOk && quadOk && quadCornerOk && copiesOk &&
		Buffer_length(seedTri) && Buffer_length(seedTriCorner) && Buffer_length(seedQuad) &&
		Buffer_length(seedQuadCorner) && Buffer_length(fixtureA) && Buffer_length(fixtureB) &&
		Buffer_length(seedSpecNegative) && Buffer_length(seedSpecCorner)
	)) {

		const ObjMutSeed seeds[8] = {
			{ "tri", seedTri }, { "triCorner", seedTriCorner }, { "quad", seedQuad },
			{ "quadCorner", seedQuadCorner }, { "fixtureA", fixtureA }, { "fixtureB", fixtureB },
			{ "specNegative", seedSpecNegative }, { "specCorner", seedSpecCorner }
		};

		ObjMutCounts counts = {};
		U64 randState = OBJ_MUT_SEED;

		for(U64 s = 0; s < 8; ++s) {

			const U64 cap = Buffer_length(seeds[s].bytes) * 2 + 64;
			Buffer work = {};
			const Bool workOk = Buffer_createUninitializedBytes(cap, t->alloc, &work, &t->err);

			//The work buffer is infrastructure, not an invariant: a seed whose buffer cannot be made is
			//counted and skipped, and the post loop assert reports the count instead of a per-seed one.

			if(!(workOk && Buffer_length(work) == cap)) {
				++counts.workFails;
				Buffer_free(&work, t->alloc);
				continue;
			}

			const U64 seedReadBefore = counts.readOk;
			U64 withheldThisSeed = 0;

			for(U64 i = 0; i < OBJ_MUT_ITERATIONS; ++i) {

				U64 len = Buffer_length(seeds[s].bytes);

				Buffer_memcpy(
					Buffer_createRef(work.ptrNonConst, len), Buffer_createRefConst(seeds[s].bytes.ptr, len)
				);

				const U64 randBefore = randState;

				len = Test_objMutApply(&randState, work.ptrNonConst, len, cap);

				//The reader sees an exactly sized heap buffer every call: a read past the input leaves the allocation.

				Buffer exact = Buffer_createNull();
				const Bool exactOk = Buffer_createUninitializedBytes(len, t->alloc, &exact, &t->err);

				if(!(exactOk && Buffer_length(exact) == len)) {
					Test_objMutFail(t, &counts, &counts.exactFails, "exact", seeds[s].name, i, randBefore);
					Buffer_free(&exact, t->alloc);
					continue;
				}

				Buffer_memcpy(
					Buffer_createRef(exact.ptrNonConst, len), Buffer_createRefConst(work.ptrNonConst, len)
				);

				const Bool inputHasNaN = Test_objMutInputHasNaN(exact.ptr, len);

				//The oracle over the raw bytes runs before the reader and says whether the input may be handed to it at all.

				U64 cornerTokens = 0;
				Bool readSafe = false;
				const Bool oracleOk = Test_objMutScanOracle((const C8 *) exact.ptr, len, &cornerTokens, &readSafe);

				//The safety gate: an input the oracle would not hand to the reader is counted withheld and
				//skipped, so a gone bound is never dereferenced pages out. Every input that does reach the
				//reader is checked against the five invariants below, each failure counted, not asserted.

				if(!readSafe) {
					++counts.withheld;
					++withheldThisSeed;
				} else {

					//Obj_read over the mutated bytes. The read's own error goes to a local slot, never to
					//t->err, so an expected refusal leaves the harness clean for the next assert.

					Error readErr = Error_none();

					++counts.readRuns;

					MeshResult r = Test_meshRead(
						t, Obj_read, exact.ptr, len, EMeshFlags_None, true, false, &readErr
					);

					counts.readOk += (U64) r.ok;

					if(r.ok) {
						if(!oracleOk)
							Test_objMutFail(t, &counts, &counts.oracleFails, "oracle", seeds[s].name, i, randBefore);
						if((U64) r.info.vertexCount > cornerTokens)
							Test_objMutFail(t, &counts, &counts.vcountFails, "vcount", seeds[s].name, i, randBefore);
						if(!Test_objMutIndicesWellFormed(&r))
							Test_objMutFail(t, &counts, &counts.indicesFails, "indices", seeds[s].name, i, randBefore);
						if(Buffer_length(r.positions) != (U64) r.info.vertexCount * 12)
							Test_objMutFail(t, &counts, &counts.posLenFails, "poslen", seeds[s].name, i, randBefore);
						if(!(inputHasNaN || !Test_objMutPositionsHaveNaN(r.positions)))
							Test_objMutFail(t, &counts, &counts.nanFails, "nan", seeds[s].name, i, randBefore);
					}

					MeshResult_free(t, &r);
				}

				Buffer_free(&exact, t->alloc);
			}

			//Per seed: how many of this seed's mutated inputs Obj_read accepted and how many the safety gate withheld.

			counts.seedAccepted[s] = counts.readOk - seedReadBefore;

			CharString seedLine = CharString_createNull();

			if(CharString_appendFormat(t->alloc, &seedLine, NULL,
				"seed %s: %llu of %llu reads true, %llu withheld", seeds[s].name,
				(unsigned long long) counts.seedAccepted[s], (unsigned long long) OBJ_MUT_ITERATIONS,
				(unsigned long long) withheldThisSeed
			))
				Test_print(t, seedLine.ptr);

			CharString_free(&seedLine, t->alloc);

			Buffer_free(&work, t->alloc);
		}

		//One assert per invariant, after the loops: every failure was counted inside them, and the first
		//failure already printed its seed, iteration and rand, so a red run says which invariant broke and
		//where, while a green run stays a handful of asserts instead of tens of thousands.

		Test_assert(t, "objMutExact", counts.exactFails == 0);
		Test_assert(t, "objMutOracle", counts.oracleFails == 0);
		Test_assert(t, "objMutVertexCount", counts.vcountFails == 0);
		Test_assert(t, "objMutIndices", counts.indicesFails == 0);
		Test_assert(t, "objMutPosLen", counts.posLenFails == 0);
		Test_assert(t, "objMutNaN", counts.nanFails == 0);
		Test_assert(t, "objMutWork", counts.workFails == 0);

		//The vacuity floors: every seed must hand Obj_read at least OBJ_MUT_ACCEPT_FLOOR accepted mutated inputs.

		Test_assert(t, "objMutAcceptTri", counts.seedAccepted[0] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptTriCorner", counts.seedAccepted[1] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptQuad", counts.seedAccepted[2] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptQuadCorner", counts.seedAccepted[3] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptFixtureA", counts.seedAccepted[4] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptFixtureB", counts.seedAccepted[5] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptSpecNegative", counts.seedAccepted[6] >= OBJ_MUT_ACCEPT_FLOOR);
		Test_assert(t, "objMutAcceptSpecCorner", counts.seedAccepted[7] >= OBJ_MUT_ACCEPT_FLOOR);

		//The runs and the true/false count, which is what the corpus reports. A failed append only drops
		//the report line, so the summary is logged, not asserted.

		CharString summary = CharString_createNull();

		if(CharString_appendFormat(t->alloc, &summary, NULL,
			"OBJ mutation corpus: 8 seeds x %llu iterations, xorshift64 seed 0x%llx",
			(unsigned long long) OBJ_MUT_ITERATIONS, (unsigned long long) OBJ_MUT_SEED
		)) {

			//OOM here would truncate the report, not corrupt anything, so the append rides unchecked.
			CharString_appendFormat(t->alloc, &summary, NULL,
				"\nread: %llu runs, %llu true, %llu false, %llu withheld by the safety gate",
				(unsigned long long) counts.readRuns, (unsigned long long) counts.readOk,
				(unsigned long long) (counts.readRuns - counts.readOk), (unsigned long long) counts.withheld
			);

			Test_print(t, summary.ptr);
		}

		CharString_free(&summary, t->alloc);
	}

	//Every unmutated seed must read. The four writer seeds are read while their seed buffers are built
	//(triSeed, triCornerSeed, quadSeed, quadCornerSeed), and the four hand written ones are read here, so a
	//corpus whose own inputs the reader no longer takes fails on its seeds instead of only on the floors.

	Test_objMutReadSeedOk(t, fixtureInterleavedObj, "objSeedFixtureInterleaved");
	Test_objMutReadSeedOk(t, fixturePerFaceObj, "objSeedFixturePerFace");
	Test_objMutReadSeedOk(t, specNegativeObj, "objSeedSpecNegative");
	Test_objMutReadSeedOk(t, specCornerObj, "objSeedSpecCorner");

	//The fixed refusal rows the safety gate cannot reach: each names one index Obj_read must turn down, so a
	//parser that truncated a huge index into range, or let a negative or an undeclared list through, fails
	//here even while the mutation corpus stays gated.

	Test_objMutReadRowRefused(t, hugeIndexObj, "objRowRefuseHugeIndex");
	Test_objMutReadRowRefused(t, truncIndexObj, "objRowRefuseTruncIndex");
	Test_objMutReadRowRefused(t, overflowIndexObj, "objRowRefuseOverflowIndex");
	Test_objMutReadRowRefused(t, negTruncIndexObj, "objRowRefuseNegTruncIndex");
	Test_objMutReadRowRefused(t, undeclaredListIndexObj, "objRowRefuseUndeclaredListIndex");

	Buffer_free(&seedTri, t->alloc);
	Buffer_free(&seedTriCorner, t->alloc);
	Buffer_free(&seedQuad, t->alloc);
	Buffer_free(&seedQuadCorner, t->alloc);
	Buffer_free(&fixtureA, t->alloc);
	Buffer_free(&fixtureB, t->alloc);
	Buffer_free(&seedSpecNegative, t->alloc);
	Buffer_free(&seedSpecCorner, t->alloc);
}
