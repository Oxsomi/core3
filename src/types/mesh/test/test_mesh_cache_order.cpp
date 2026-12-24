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

//types/mesh/test/test_mesh_cache_order.cpp

#include "types/mesh.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/error.h"
	#include "types/container/buffer.h"
	#include "types/container/list_basic_types.h"
	#include "types/mesh/mesh.h"
}}

using namespace oxc::c;

static const U32 CacheOrder_gridSide = 16;
static const U32 CacheOrder_gridVertices = (CacheOrder_gridSide + 1) * (CacheOrder_gridSide + 1);
static const U32 CacheOrder_gridTriangles = CacheOrder_gridSide * CacheOrder_gridSide * 2;
static const F32 CacheOrder_gridAcmr = 0.75f;

typedef struct CacheOrderGrid {
	F32 positions[CacheOrder_gridVertices * 3];
	U32 indices[CacheOrder_gridTriangles * 3];
	U32 words[CacheOrder_gridTriangles];
} CacheOrderGrid;

static void CacheOrder_shuffle(CacheOrderGrid *g, U64 lo, U64 hi, U32 seed) {

	U32 s = seed ? seed : 1;

	for(U64 i = hi; i > lo + 1; --i) {

		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		const U64 j = lo + (U64) (s % (i - lo));

		for(U8 c = 0; c < 3; ++c) {
			const U32 tmp = g->indices[(i - 1) * 3 + c];
			g->indices[(i - 1) * 3 + c] = g->indices[j * 3 + c];
			g->indices[j * 3 + c] = tmp;
		}
		const U32 tmp = g->words[i - 1];
		g->words[i - 1] = g->words[j];
		g->words[j] = tmp;
	}
}

static void CacheOrder_gridBuild(CacheOrderGrid *g) {

	const U32 stride = CacheOrder_gridSide + 1;
	const U32 offsets[2][3] = { { 0, 1, stride + 1 }, { 0, stride + 1, stride } };

	for(U32 v = 0; v < CacheOrder_gridVertices; ++v)
		g->positions[v * 3] = (F32) v;

	for(U32 tri = 0; tri < CacheOrder_gridTriangles; ++tri) {

		const U32 y = tri / (CacheOrder_gridSide * 2);
		const U32 x = (tri / 2) % CacheOrder_gridSide;

		for(U8 c = 0; c < 3; ++c)
			g->indices[tri * 3 + c] = y * stride + x + offsets[tri % 2][c];
		g->words[tri] = MeshTriangle_pack(tri, 0);
	}
}

static void CacheOrder_flat(void *positions, void *indices, U32 *words, U32 vertexCount, U32 triangleCount, MeshFlat *flat) {

	*flat = MeshFlat{};
	flat->vertexCount = vertexCount;
	flat->triangleCount = triangleCount;
	flat->positionFormat = (U8) ETextureFormatId_RGB32f;
	flat->positions = Buffer_createRef(positions, (U64) vertexCount * 3 * sizeof(F32));
	flat->indices = Buffer_createRef(indices, (U64) triangleCount * 3 * sizeof(U32));
	flat->attributes = Buffer_createNull();
	flat->triangles = words ? Buffer_createRef(words, (U64) triangleCount * sizeof(U32)) : Buffer_createNull();
}

static U32 CacheOrder_indexAt(const MeshFlat *mesh, U64 at) {
	return mesh->narrowIndices ? ((const U16 *) mesh->indices.ptr)[at] : ((const U32 *) mesh->indices.ptr)[at];
}

static void CacheOrder_narrow(MeshFlat *mesh, void *indices, U64 length) {
	mesh->narrowIndices = true;
	mesh->indices = Buffer_createRef(indices, length);
}

static Bool CacheOrder_same(const void *actual, const void *expected, U64 size) {
	return Buffer_eq(Buffer_createRefConst(actual, size), Buffer_createRefConst(expected, size));
}

static const MeshAttributeEntry CacheOrder_colorEntry = {
	.attribute = (U8) EMeshAttribute_Color,
	.encoding = (U8) EMeshAttributeEncoding_Raw,
	.format = (U8) ETextureFormatId_R32f
};

static void CacheOrder_expectGridOrder(Test *t, U32 cacheSize, Bool words, const U32 *expect, const C8 *name) {

	CacheOrderGrid g{};
	CacheOrder_gridBuild(&g);
	CacheOrder_shuffle(&g, 0, CacheOrder_gridTriangles, 20251212);

	MeshFlat mesh{};
	CacheOrder_flat(g.positions, g.indices, words ? g.words : NULL, CacheOrder_gridVertices, CacheOrder_gridTriangles, &mesh);

	Test_assert(t, name, MeshFlat_optimizeVertexCache(&mesh, cacheSize, t->alloc, &t->err) && Buffer_eq(
		Buffer_createRefConst(g.indices, sizeof(g.indices)), Buffer_createRefConst(expect, sizeof(g.indices))
	));
}

static void Test_cacheOrder_gridRows(Test *t) {

	CacheOrderGrid g{};
	U32 original[CacheOrder_gridTriangles * 3];
	U32 ordered[CacheOrder_gridTriangles * 3];
	F32 before = 0;
	F32 after = 0;

	CacheOrder_gridBuild(&g);
	Buffer_memcpy(Buffer_createRef(original, sizeof(original)), Buffer_createRefConst(g.indices, sizeof(original)));
	CacheOrder_shuffle(&g, 0, CacheOrder_gridTriangles, 20251212);

	MeshFlat mesh{};
	CacheOrder_flat(g.positions, g.indices, g.words, CacheOrder_gridVertices, CacheOrder_gridTriangles, &mesh);

	const Bool ran = MeshFlat_simulateCache(&mesh, 16, t->alloc, &before, &t->err) &&
		MeshFlat_optimizeVertexCache(&mesh, 16, t->alloc, &t->err) &&
		MeshFlat_simulateCache(&mesh, 16, t->alloc, &after, &t->err);

	if(!Test_assert(t, "grid cache passes", ran))
		return;

	using namespace oxc;
	String result(*t->alloc);

	if(result.format(&t->err, "Grid misses per triangle %.4f -> %.4f", (F64) before, (F64) after))
		Test_print(t, result.data());

	Test_assert(t, "cache order improves shuffled grid", before > CacheOrder_gridAcmr && after < CacheOrder_gridAcmr);

	Buffer_memcpy(Buffer_createRef(ordered, sizeof(ordered)), Buffer_createRefConst(g.indices, sizeof(ordered)));
	Bool keeps = true;
	Bool seen[CacheOrder_gridTriangles]{};

	for(U64 slot = 0; slot < CacheOrder_gridTriangles && keeps; ++slot) {
		const U32 from = MeshTriangle_oct18(((const U32 *) mesh.triangles.ptr)[slot]);

		if(from >= CacheOrder_gridTriangles || seen[from]) {
			keeps = false;
			break;
		}

		seen[from] = true;

		for(U8 c = 0; c < 3 && keeps; ++c)
			keeps = keeps && CacheOrder_indexAt(&mesh, slot * 3 + c) == original[from * 3 + c];
	}

	Test_assert(t, "the shuffled grid keeps its triangles", keeps);

	Bool fetch = MeshFlat_optimizeVertexFetch(&mesh, t->alloc, &t->err);

	for(U64 i = 0; i < CacheOrder_gridTriangles * 3 && fetch; ++i) {
		const U32 v = CacheOrder_indexAt(&mesh, i);
		fetch = v < CacheOrder_gridVertices && g.positions[v * 3] == (F32) ordered[i];
	}

	Test_assert(t, "the shuffled grid still fetches the mesh it started from", fetch);

	CacheOrder_expectGridOrder(t, 16, false, ordered, "a grid without triangle words orders like the one with words");
	CacheOrder_expectGridOrder(t, 0, true, ordered, "a cache size of 0 orders like a cache size of 16");
}

//Two candidates score the same and the pass takes the one that came first in the input.

static void CacheOrder_expectTieOrder(Test *t, Bool narrow, const C8 *name) {

	const U32 expected[12] = { 0, 1, 2, 2, 6, 7, 0, 8, 9, 3, 4, 5 };
	const U32 expectedWords[4] = { 0, 2, 3, 1 };
	U32 wide[12] = { 0, 1, 2, 3, 4, 5, 2, 6, 7, 0, 8, 9 };
	U16 thin[12] = { 0, 1, 2, 3, 4, 5, 2, 6, 7, 0, 8, 9 };
	U32 words[4] = { MeshTriangle_pack(0, 0), MeshTriangle_pack(1, 0), MeshTriangle_pack(2, 0), MeshTriangle_pack(3, 0) };
	F32 positions[10 * 3]{};
	MeshFlat mesh{};

	CacheOrder_flat(positions, narrow ? NULL : wide, words, 10, 4, &mesh);

	if(narrow)
		CacheOrder_narrow(&mesh, thin, sizeof(thin));

	Bool order = MeshFlat_optimizeVertexCache(&mesh, 16, t->alloc, &t->err);

	for(U64 i = 0; i < 12u && order; ++i)
		order = order && CacheOrder_indexAt(&mesh, i) == expected[i];

	for(U64 slot = 0; slot < 4u && order; ++slot)
		order = order && MeshTriangle_oct18(words[slot]) == expectedWords[slot];

	Test_assert(t, name, order);
}

static void Test_cacheOrder_smallMeshes(Test *t) {

	U32 strip[64 * 3];
	F32 stripPositions[66 * 3]{};
	U32 fan[9] = { 0, 1, 2, 0, 3, 4, 0, 5, 6 };
	F32 fanPositions[7 * 3]{};
	F32 acmr = 1;
	MeshFlat empty{};
	MeshFlat stripMesh{};
	MeshFlat fanMesh{};

	for(U32 i = 0; i < 64u; ++i) {
		strip[i * 3] = i;
		strip[i * 3 + 1] = i + 1;
		strip[i * 3 + 2] = i + 2;
	}

	CacheOrder_flat(NULL, NULL, NULL, 0, 0, &empty);
	CacheOrder_flat(stripPositions, strip, NULL, 66, 64, &stripMesh);
	CacheOrder_flat(fanPositions, fan, NULL, 7, 3, &fanMesh);

	Test_assert(t, "an empty mesh takes the cache pass", MeshFlat_optimizeVertexCache(&empty, 16, t->alloc, NULL));
	Test_assert(t, "an empty mesh takes the fetch pass", MeshFlat_optimizeVertexFetch(&empty, t->alloc, &t->err));
	Test_assert(t, "an empty mesh simulates zero", MeshFlat_simulateCache(&empty, 16, t->alloc, &acmr, &t->err) && acmr == 0);
	Test_assert(t, "a strip of 64 triangles misses 66 of them at cache 3",
		MeshFlat_simulateCache(&stripMesh, 3, t->alloc, &acmr, &t->err) && acmr == 66.0f / 64.0f
	);

	Test_assert(t, "a fan at cache 3 refetches its hub",
		MeshFlat_simulateCache(&fanMesh, 3, t->alloc, &acmr, &t->err) && acmr == 8.0f / 3.0f
	);

	CacheOrder_expectTieOrder(t, false, "ties keep the earlier input triangle");
	CacheOrder_expectTieOrder(t, true, "the cache pass moves narrow triangle records with their words");
}

static void Test_cacheOrder_fan(Test *t) {

	static const U32 faces = 256;
	CacheOrderGrid g{};
	Bool seen[faces]{};
	MeshFlat mesh{};

	for(U32 i = 0; i < faces; ++i) {
		g.indices[3 * i + 1] = i + 1;
		g.indices[3 * i + 2] = i + 2;
		g.words[i] = MeshTriangle_pack(i, 0);
	}

	CacheOrder_shuffle(&g, 0, faces, 20251212);
	CacheOrder_flat(g.positions, g.indices, g.words, faces + 2, faces, &mesh);
	Bool ok = MeshFlat_optimizeVertexCache(&mesh, 16, t->alloc, &t->err);

	for(U32 slot = 0; slot < faces && ok; ++slot) {

		const U32 i = MeshTriangle_oct18(g.words[slot]);
		ok = i < faces && !seen[i] && !g.indices[3 * slot] &&
			g.indices[3 * slot + 1] == i + 1 && g.indices[3 * slot + 2] == i + 2;

		if(ok)
			seen[i] = true;
	}

	Test_assert(t, "a shuffled fan retains each oriented face once", ok);
}

static void Test_cacheOrder_materialRunsStayRuns(Test *t) {

	CacheOrderGrid g{};
	CacheOrder_gridBuild(&g);

	for(U32 tri = 0; tri < CacheOrder_gridTriangles; ++tri)
		g.words[tri] = MeshTriangle_pack(tri, tri < CacheOrder_gridTriangles / 2 ? 0 : 1);

	CacheOrder_shuffle(&g, 0, CacheOrder_gridTriangles / 2, 0x2545F491);
	CacheOrder_shuffle(&g, CacheOrder_gridTriangles / 2, CacheOrder_gridTriangles, 0x6C078965);

	MeshFlat mesh{};
	CacheOrder_flat(g.positions, g.indices, g.words, CacheOrder_gridVertices, CacheOrder_gridTriangles, &mesh);

	const Bool ran = MeshFlat_optimizeVertexCache(&mesh, 16, t->alloc, &t->err);
	Bool stays = ran;

	for(U64 slot = 0; slot < CacheOrder_gridTriangles && stays; ++slot)
		stays = stays && MeshTriangle_material(((const U32 *) mesh.triangles.ptr)[slot]) ==
			(slot < CacheOrder_gridTriangles / 2 ? 0u : 1u);

	Test_assert(t, "two material runs stay two runs", stays);
}

static void Test_cacheOrder_fetchRenumbersByFirstUse(Test *t) {

	const U32 expectedOld[6] = { 3, 1, 4, 5, 0, 2 };
	const U32 expectedIndices[6] = { 0, 1, 2, 1, 3, 0 };
	U32 positions[6 * 3];
	U32 expectedPositions[6 * 3];
	U32 indices[6] = { 3, 1, 4, 1, 5, 3 };
	U32 words[2] = { MeshTriangle_pack(0, 0), MeshTriangle_pack(0, 0) };
	U32 attributes[6] = { 0, 100, 200, 300, 400, 500 };

	for(U32 v = 0; v < 6u; ++v)
		for(U8 c = 0; c < 3; ++c) {
			positions[v * 3 + c] = 100 * v + c;
			expectedPositions[v * 3 + c] = 100 * expectedOld[v] + c;
		}

	MeshFlat mesh{};
	CacheOrder_flat(positions, indices, words, 6, 2, &mesh);
	mesh.attributes = Buffer_createRef(attributes, sizeof(attributes));
	mesh.attributeLayout = MeshAttributeLayout_create(&CacheOrder_colorEntry, 1);

	const Bool ok = MeshFlat_optimizeVertexFetch(&mesh, t->alloc, &t->err);
	Bool carried = ok;

	for(U32 v = 0; v < 6u; ++v)
		carried = carried && attributes[v] == 100 * expectedOld[v];

	Test_assert(t, "the fetch pass carries the attributes along", carried);
	Test_assert(t, "the fetch renumbers by first use", ok && CacheOrder_same(positions, expectedPositions, sizeof(positions)));
	Test_assert(t, "the fetch rewrites the indices with new ids", CacheOrder_same(indices, expectedIndices, sizeof(indices)));
}

static void CacheOrder_expectQuantizedFetch(Test *t, Bool narrow, const C8 *name) {

	const U8 expected[48] = {
		25, 26, 27, 28, 29, 30, 31, 32, 9, 10, 11, 12, 13, 14, 15, 16, 33, 34, 35, 36, 37, 38, 39, 40,
		41, 42, 43, 44, 45, 46, 47, 48, 1, 2, 3, 4, 5, 6, 7, 8, 17, 18, 19, 20, 21, 22, 23, 24
	};

	const U32 expectedIndices[6] = { 0, 1, 2, 1, 3, 0 };
	U8 positions[48];
	U32 wide[6] = { 3, 1, 4, 1, 5, 3 };
	U16 thin[6] = { 3, 1, 4, 1, 5, 3 };
	U32 words[2] = { MeshTriangle_pack(0, 0), MeshTriangle_pack(0, 0) };

	for(U32 v = 0; v < 6u; ++v)
		for(U8 b = 0; b < 8; ++b)
			positions[v * 8 + b] = (U8) (v * 8 + b + 1);

	MeshFlat mesh{};
	CacheOrder_flat(positions, narrow ? NULL : wide, words, 6, 2, &mesh);
	mesh.positionFormat = (U8) ETextureFormatId_RGBA16s;
	mesh.positions = Buffer_createRef(positions, sizeof(positions));

	if(narrow)
		CacheOrder_narrow(&mesh, thin, sizeof(thin));

	Bool moved = MeshFlat_optimizeVertexFetch(&mesh, t->alloc, &t->err) &&
		CacheOrder_same(positions, expected, sizeof(positions));

	for(U64 i = 0; i < 6u && moved; ++i)
		moved = moved && CacheOrder_indexAt(&mesh, i) == expectedIndices[i];

	Test_assert(t, name, moved);
}

typedef struct CacheOrderStreams {
	U32 positions[4 * 3];
	U32 indices[6];
	U32 words[2];
	U32 attributes[4];
} CacheOrderStreams;

enum CacheOrderCut {
	CacheOrder_cutNullMesh = 1,
	CacheOrder_cutNullAlloc = 2,
	CacheOrder_cutNullAcmr = 4,
	CacheOrder_cutIndexHigh = 8,
	CacheOrder_cutPositionsShort = 16,
	CacheOrder_cutAttributesShort = 32,
	CacheOrder_cutWordsShort = 64,
	CacheOrder_cutIndicesConst = 128,
	CacheOrder_cutPositionsConst = 256,
	CacheOrder_cutTrianglesConst = 512,
	CacheOrder_cutAttributesConst = 1024,
	CacheOrder_cutBadLayout = 2048,
	CacheOrder_cutZeroStride = 4096,
	CacheOrder_cutShortStride = 8192,
	CacheOrder_cutBadFormat = 16384,
	CacheOrder_cutTrianglesTooLarge = 32768,
	CacheOrder_cutVerticesTooLarge = 65536
};

typedef Bool (*CacheOrderPass)(const MeshFlat *mesh, U32 cacheSize, const Allocator *alloc, F32 *acmr, Error *e_rr);

static Bool CacheOrder_cachePass(const MeshFlat *m, U32 c, const Allocator *a, F32 *, Error *e) {
	return MeshFlat_optimizeVertexCache(m, c, a, e);
}

static Bool CacheOrder_fetchPass(const MeshFlat *m, U32, const Allocator *a, F32 *, Error *e) {
	return MeshFlat_optimizeVertexFetch(m, a, e);
}

typedef struct CacheOrderRefusal {
	const C8 *name;
	CacheOrderPass pass;
	U32 cut;
	EGenericError want;
	U32 wantId;
	U32 wantSub;
	U64 wantValue0 = 0;
	U64 wantValue1 = 0;
} CacheOrderRefusal;

static void CacheOrder_streams(CacheOrderStreams *s, MeshFlat *mesh) {
	CacheOrder_flat(s->positions, s->indices, s->words, 4, 2, mesh);
	mesh->attributes = Buffer_createRef(s->attributes, sizeof(s->attributes));
	mesh->attributeLayout = MeshAttributeLayout_create(&CacheOrder_colorEntry, 1);
}

static void CacheOrder_expectRefusal(Test *t, const CacheOrderRefusal *row) {

	CacheOrderStreams s = {{0, 0, 0, 1, 0, 0, 2, 0, 0, 3, 0, 0}, {0, 1, 2, 3, 2, 0}, {0x100000, 0x200000}, {0, 1, 2, 3}};
	MeshFlat mesh{};
	F32 acmr = -1;
	Error err = Error_none();

	CacheOrder_streams(&s, &mesh);

	if(row->cut & CacheOrder_cutIndexHigh)
		s.indices[3] = 9;
	if(row->cut & CacheOrder_cutPositionsShort)
		mesh.positions = Buffer_createRef(s.positions, 24);
	if(row->cut & CacheOrder_cutAttributesShort)
		mesh.attributes = Buffer_createRef(s.attributes, 8);
	if(row->cut & CacheOrder_cutWordsShort)
		mesh.triangles = Buffer_createRef(s.words, 4);
	if(row->cut & CacheOrder_cutBadLayout)
		mesh.attributeLayout.entryCount = MeshAttributeLayout_maxEntries + 1;
	if(row->cut & CacheOrder_cutIndicesConst)
		mesh.indices = Buffer_createRefConst(s.indices, sizeof(s.indices));
	if(row->cut & CacheOrder_cutPositionsConst)
		mesh.positions = Buffer_createRefConst(s.positions, sizeof(s.positions));
	if(row->cut & CacheOrder_cutTrianglesConst)
		mesh.triangles = Buffer_createRefConst(s.words, sizeof(s.words));
	if(row->cut & CacheOrder_cutAttributesConst)
		mesh.attributes = Buffer_createRefConst(s.attributes, sizeof(s.attributes));
	if(row->cut & CacheOrder_cutZeroStride)
		mesh.attributeLayout.stride = 0;
	if(row->cut & CacheOrder_cutShortStride)
		mesh.attributeLayout.stride = 3;
	if(row->cut & CacheOrder_cutBadFormat)
		mesh.attributeLayout.entries[0].format = U8_MAX;
	if(row->cut & CacheOrder_cutTrianglesTooLarge)
		mesh.triangleCount = U32_MAX;
	if(row->cut & CacheOrder_cutVerticesTooLarge)
		mesh.vertexCount = U32_MAX;

	const CacheOrderStreams before = s;

	const Bool refused = !row->pass(row->cut & CacheOrder_cutNullMesh ? NULL : &mesh, 16,
		row->cut & CacheOrder_cutNullAlloc ? NULL : t->alloc,
		row->cut & CacheOrder_cutNullAcmr ? NULL : &acmr, &err
	) && err.genericError == row->want && err.paramId == row->wantId && err.errorSubId == row->wantSub &&
		err.paramValue0 == row->wantValue0 && err.paramValue1 == row->wantValue1 && acmr == -1 &&
		Buffer_eq(Buffer_createRefConst(&before, sizeof(before)), Buffer_createRefConst(&s, sizeof(s)));

	Test_assert(t, row->name, refused);
}

static Bool CacheOrder_failAlloc(void *allocator, U64 length, Buffer *out, Error *e_rr) {

	(void) allocator;
	(void) length;
	(void) out;
	Bool s_uccess = true;
	retError(clean, Error_outOfMemory(0, "CacheOrder_failAlloc() allocation refused"));

clean:
	return s_uccess;
}

static void Test_cacheOrder_refusals(Test *t) {

	static const CacheOrderRefusal rows[] = {
		{ "null mesh refuses the cache pass", CacheOrder_cachePass, CacheOrder_cutNullMesh,
			EGenericError_NullPointer, 0, 0
		},
		{ "null alloc refuses the cache pass", CacheOrder_cachePass, CacheOrder_cutNullAlloc,
			EGenericError_NullPointer, 2, 0
		},
		{ "null mesh refuses the fetch pass", CacheOrder_fetchPass, CacheOrder_cutNullMesh,
			EGenericError_NullPointer, 0, 0
		},
		{ "null alloc refuses the fetch pass", CacheOrder_fetchPass, CacheOrder_cutNullAlloc,
			EGenericError_NullPointer, 1, 0
		},
		{ "null mesh refuses the simulation", MeshFlat_simulateCache, CacheOrder_cutNullMesh,
			EGenericError_NullPointer, 0, 0
		},
		{ "null alloc refuses the simulation", MeshFlat_simulateCache, CacheOrder_cutNullAlloc,
			EGenericError_NullPointer, 2, 0
		},
		{ "null ratio refuses the simulation", MeshFlat_simulateCache, CacheOrder_cutNullAcmr,
			EGenericError_NullPointer, 3, 0
		},
		{ "a high index refuses the cache pass", CacheOrder_cachePass, CacheOrder_cutIndexHigh,
			EGenericError_OutOfBounds, 0, 0, 9, 4
		},
		{ "short positions refuse the fetch pass", CacheOrder_fetchPass, CacheOrder_cutPositionsShort,
			EGenericError_OutOfBounds, 0, 0, 48, 24
		},
		{ "short attributes refuse the fetch pass", CacheOrder_fetchPass, CacheOrder_cutAttributesShort,
			EGenericError_OutOfBounds, 0, 0, 16, 8
		},
		{ "short words refuse the cache pass", CacheOrder_cachePass, CacheOrder_cutWordsShort,
			EGenericError_OutOfBounds, 0, 0, 8, 4
		},
		{ "an invalid attribute layout refuses the fetch pass", CacheOrder_fetchPass, CacheOrder_cutBadLayout,
			EGenericError_InvalidParameter, 0, 0
		},
		{ "zero stride refuses the fetch pass", CacheOrder_fetchPass, CacheOrder_cutZeroStride,
			EGenericError_InvalidParameter, 0, 1
		},
		{ "an invalid format refuses the fetch pass", CacheOrder_fetchPass, CacheOrder_cutBadFormat,
			EGenericError_InvalidParameter, 0, 2
		},
		{ "short stride refuses the fetch pass", CacheOrder_fetchPass, CacheOrder_cutShortStride,
			EGenericError_InvalidParameter, 0, 3
		},
		{ "const indices refuse the cache pass", CacheOrder_cachePass, CacheOrder_cutIndicesConst,
			EGenericError_ConstData, 0, 0
		},
		{ "const indices refuse the fetch pass", CacheOrder_fetchPass, CacheOrder_cutIndicesConst,
			EGenericError_ConstData, 0, 0
		},
		{ "const positions refuse the fetch pass", CacheOrder_fetchPass, CacheOrder_cutPositionsConst,
			EGenericError_ConstData, 0, 1
		},
		{ "const words refuse the cache pass", CacheOrder_cachePass, CacheOrder_cutTrianglesConst,
			EGenericError_ConstData, 0, 2
		},
		{ "const attributes refuse the fetch pass", CacheOrder_fetchPass, CacheOrder_cutAttributesConst,
			EGenericError_ConstData, 0, 3
		},
		{ "a huge triangle count refuses the cache pass", CacheOrder_cachePass, CacheOrder_cutTrianglesTooLarge,
			EGenericError_OutOfBounds, 0, 0, (U64) U32_MAX * 3, U32_MAX
		},
		{ "a max vertex count refuses the cache pass", CacheOrder_cachePass, CacheOrder_cutVerticesTooLarge,
			EGenericError_OutOfBounds, 0, 0, U32_MAX, U32_MAX - 1
		},
		{ "a huge triangle count refuses the simulation", MeshFlat_simulateCache, CacheOrder_cutTrianglesTooLarge,
			EGenericError_OutOfBounds, 0, 0, (U64) U32_MAX * 3, U32_MAX
		},
		{ "a max vertex count refuses the simulation", MeshFlat_simulateCache, CacheOrder_cutVerticesTooLarge,
			EGenericError_OutOfBounds, 0, 0, U32_MAX, U32_MAX - 1
		},
	};

	for(const CacheOrderRefusal &row : rows)
		CacheOrder_expectRefusal(t, &row);

	Allocator oom = *t->alloc;
	oom.alloc = CacheOrder_failAlloc;
	CacheOrderStreams streams{};
	MeshFlat mesh{};
	CacheOrder_streams(&streams, &mesh);
	Error err = Error_none();
	F32 ratio = -1;

	Test_assert(t, "cache order allocation fails",
		!MeshFlat_optimizeVertexCache(&mesh, 16, &oom, &err) && err.genericError == EGenericError_OutOfMemory
	);

	err = Error_none();
	Test_assert(t, "vertex fetch allocation fails",
		!MeshFlat_optimizeVertexFetch(&mesh, &oom, &err) && err.genericError == EGenericError_OutOfMemory
	);

	err = Error_none();
	Test_assert(t, "simulation allocation leaves ratio unchanged",
		!MeshFlat_simulateCache(&mesh, 16, &oom, &ratio, &err) && err.genericError == EGenericError_OutOfMemory && ratio == -1
	);
}

extern "C" void Test_meshCacheOrder(Test *t) {

	Test_setModule(t, "mesh/cache order");
	Test_cacheOrder_gridRows(t);
	Test_cacheOrder_smallMeshes(t);
	Test_cacheOrder_fan(t);
	Test_cacheOrder_materialRunsStayRuns(t);
	Test_cacheOrder_refusals(t);
	Test_cacheOrder_fetchRenumbersByFirstUse(t);
	CacheOrder_expectQuantizedFetch(t, false, "quantized records move whole");
	CacheOrder_expectQuantizedFetch(t, true, "quantized records move whole with narrow indices");
}
