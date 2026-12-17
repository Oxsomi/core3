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

//types/mesh/test/test_mesh_tangents.cpp

//MeshFlat_computeTangents over a unit square: the uv derivative weighted by uv area, orthogonalized against
// the vertex normal, with the bitangent's sign in w; expected values come from a double precision model.

#include <cstddef>
#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/mesh/mesh.h"
	#include "types/math/pack.h"
	#include "types/base/error.h"
}}

using namespace oxc::c;

//F32x4_normalize3 runs on the fast reciprocal square root, so a component may land a few thousandths off the
// model's; anything tighter would test the reciprocal, not the pass.

static const F32 TANGENT_EPSILON = 2e-3f;
static const U32 TANGENT_VERTICES = 4;
static const U32 TANGENT_TRIANGLES = 2;

static const F32 tangentPositions[TANGENT_VERTICES * 3] = { 0, 0, 0,   1, 0, 0,   1, 1, 0,   0, 1, 0 };
static const U32 tangentIndices[TANGENT_TRIANGLES * 3] = { 0, 1, 2,   0, 2, 3 };
static const U16 tangentIndicesNarrow[TANGENT_TRIANGLES * 3] = { 0, 1, 2,   0, 2, 3 };

static const F32 tangentNormalsUp[TANGENT_VERTICES][3] = {
	{ 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }
};

static const F32 tangentUvsBasic[TANGENT_VERTICES][2] = {
	{ 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }
};

static const F32 tangentNormalsTilted[TANGENT_VERTICES][3] = {
	{ 0.6f, 0, 0.8f }, { 0.6f, 0, 0.8f }, { 0.6f, 0, 0.8f }, { 0.6f, 0, 0.8f }
};

static const F32 tangentUvsMirror[TANGENT_VERTICES][2] = {
	{ 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 }
};

static const F32 tangentUvsZero[TANGENT_VERTICES][2] = {
	{ 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }
};

struct TangentMesh {
	F32 positions[TANGENT_VERTICES * 3];
	U32 indices[TANGENT_TRIANGLES * 3];
	U16 narrowIndices[TANGENT_TRIANGLES * 3];
	U8 attributes[TANGENT_VERTICES * 28];
	U8 snapshot[TANGENT_VERTICES * 28];
	MeshInfo info;
};

//The layout every row shares: an Oct normal, an RG32f uv and a raw four channel tangent, 4 + 8 + 16 bytes.

static MeshAttributeLayout TangentLayout(ETextureFormatId tangentFormat) {

	const MeshAttributeEntry entries[3] = {
		{
			.attribute = EMeshAttribute_Normal,
			.encoding = EMeshAttributeEncoding_Oct,
			.format = ETextureFormatId_R32u
		},
		{
			.attribute = EMeshAttribute_Uv0,
			.encoding = EMeshAttributeEncoding_Raw,
			.format = ETextureFormatId_RG32f
		},
		{
			.attribute = EMeshAttribute_Tangent,
			.encoding = EMeshAttributeEncoding_Raw,
			.format = (U8) tangentFormat
		}
	};

	return MeshAttributeLayout_create(entries, 3);
}

//The shared square with one attribute dropped and its tangent re-encoded, for the refusal rows.

static MeshAttributeLayout TangentLayoutVariant(EMeshAttribute drop, EMeshAttributeEncoding tangentEncoding) {

	const MeshAttributeLayout base = TangentLayout(ETextureFormatId_RGBA32f);
	MeshAttributeEntry entries[MeshAttributeLayout_maxEntries];
	U8 count = 0;

	for(U8 i = 0; i < base.entryCount; ++i) {

		if(base.entries[i].attribute == (U8) drop)
			continue;

		entries[count] = base.entries[i];

		if(entries[count].attribute == (U8) EMeshAttribute_Tangent)
			entries[count].encoding = (U8) tangentEncoding;

		++count;
	}

	return MeshAttributeLayout_create(entries, count);
}

//The square as a finished MeshFlat: the layout above, or whatever the row hands in, and the records the row
// filled. The caller owns the bytes; the mesh only references them.

static Bool TangentMesh_flat(TangentMesh *m, MeshAttributeLayout layout, MeshFlat *flat, Test *t) {

	if(!MeshFlat_fromInfo(
		&m->info, EMeshFlags_None,
		Buffer_createRef(m->positions, sizeof(m->positions)),
		Buffer_createRef(m->indices, sizeof(m->indices)),
		Buffer_createRef(m->attributes, sizeof(m->attributes)),
		Buffer_createNull(),
		flat, &t->err
	))
		return false;

	flat->attributeLayout = layout;
	return true;
}

//Fills the square: positions and indices from the unit square, then the records, normals through the normal
// entry and uvs through the uv0 entry; a layout missing either entry is refused before any record is read.

static void TangentMesh_fill(TangentMesh *m, MeshAttributeLayout layout, const F32 (*normals)[3], const F32 (*uvs)[2]) {

	const MeshAttributeEntry *normal = MeshAttributeLayout_find(&layout, EMeshAttribute_Normal);
	const MeshAttributeEntry *uv0 = MeshAttributeLayout_find(&layout, EMeshAttribute_Uv0);

	Buffer_memcpy(
		Buffer_createRef(m->positions, sizeof(m->positions)),
		Buffer_createRefConst(tangentPositions, sizeof(tangentPositions))
	);

	Buffer_memcpy(
		Buffer_createRef(m->indices, sizeof(m->indices)),
		Buffer_createRefConst(tangentIndices, sizeof(tangentIndices))
	);

	for(U8 v = 0; v < TANGENT_VERTICES; ++v) {

		U8 *record = m->attributes + (U64) v * layout.stride;

		if(normal && normal->encoding == EMeshAttributeEncoding_Oct) {
			const U32 packed = U32_packOct32(F32x4_load3(normals[v]));
			Buffer_memcpy(
				Buffer_createRef(record + normal->offset, sizeof(packed)),
				Buffer_createRefConst(&packed, sizeof(packed))
			);
		}
		else if(normal)
			ETextureFormatId_encode(record + normal->offset, (ETextureFormatId) normal->format, normals[v], 3);

		if(uv0)
			ETextureFormatId_encode(record + uv0->offset, (ETextureFormatId) uv0->format, uvs[v], 2);
	}

	m->info = MeshInfo {
		.vertexCount = TANGENT_VERTICES,
		.indexCount = TANGENT_TRIANGLES * 3,
		.hasNormals = true,
		.hasUvs = true,
		.allNormals = true,
		.allUvs = true,
		.aabbMin = F32x4_create3(0, 0, 0),
		.aabbMax = F32x4_create3(1, 1, 0)
	};
}

//---------------------------------------------------------------- Value rows

//Compares one vertex's written tangent with the expected tuple, within the model's slack.

static Bool Tangent_assertTuple(
	Test *t,
	const C8 *section,
	const MeshFlat *flat,
	const MeshAttributeEntry *tangent,
	U64 vertex,
	F32 x,
	F32 y,
	F32 z,
	F32 w
) {

	F32 got[4] = { 0, 0, 0, 0 };
	ETextureFormatId_decode(
		flat->attributes.ptr + vertex * flat->attributeLayout.stride + tangent->offset,
		(ETextureFormatId) tangent->format, got, 4
	);

	return Test_assert(t, section,
		F32_abs(got[0] - x) <= TANGENT_EPSILON && F32_abs(got[1] - y) <= TANGENT_EPSILON &&
		F32_abs(got[2] - z) <= TANGENT_EPSILON && F32_abs(got[3] - w) <= TANGENT_EPSILON
	);
}

//One value row: fill the square the row's way, run the pass, compare every vertex's tangent with the expected
// tuple. Rows differ only in what goes into the mesh and what comes back out.

static void TangentValueRow(
	Test *t,
	ETextureFormatId tangentFormat,
	const F32 (*normals)[3],
	const F32 (*uvs)[2],
	const F32 (*expected)[4],
	Bool narrowIndices
) {

	TangentMesh m;
	MeshFlat flat;
	const MeshAttributeLayout layout = TangentLayout(tangentFormat);

	TangentMesh_fill(&m, layout, normals, uvs);

	if(narrowIndices)
		Buffer_memcpy(
			Buffer_createRef(m.narrowIndices, sizeof(m.narrowIndices)),
			Buffer_createRefConst(tangentIndicesNarrow, sizeof(tangentIndicesNarrow))
		);

	if(!Test_assert(t, "flat", TangentMesh_flat(&m, layout, &flat, t)))
		return;

	if(narrowIndices) {
		flat.narrowIndices = true;
		flat.indices = Buffer_createRef(m.narrowIndices, sizeof(m.narrowIndices));
	}

	if(!Test_assert(t, "computeTangents", MeshFlat_computeTangents(&flat, t->alloc, &t->err)))
		return;

	const MeshAttributeEntry *tangent = MeshAttributeLayout_find(&flat.attributeLayout, EMeshAttribute_Tangent);

	for(U8 v = 0; v < TANGENT_VERTICES; ++v) {

		const Bool near = Tangent_assertTuple(
			t, "tangent tuple", &flat, tangent, v,
			expected[v][0], expected[v][1], expected[v][2], expected[v][3]
		);

		if(!near)
			return;
	}
}

//The weightedSum row's square: a tetrahedron fan, uv (0.5, 1) on the fourth corner so the second triangle's
// uv area is non zero and its weighting lands.

static const F32 tangentPositionsWeighted[TANGENT_VERTICES * 3] = { 0, 0, 0,   1, 0, 0,   0, 1, 0,   0, 0, 1 };

static const F32 tangentUvsWeighted[TANGENT_VERTICES][2] = {
	{ 0, 0 }, { 1, 0 }, { 0, 1 }, { 0.5f, 1 }
};

static void TangentRows_value(Test *t) {

	const F32 up[TANGENT_VERTICES][4] = {
		{ 1, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }
	};

	const F32 mirrored[TANGENT_VERTICES][4] = {
		{ -1, 0, 0, -1 }, { -1, 0, 0, -1 }, { -1, 0, 0, -1 }, { -1, 0, 0, -1 }
	};

	const F32 tilted[TANGENT_VERTICES][4] = {
		{ 0.8f, 0, -0.6f, 1 }, { 0.8f, 0, -0.6f, 1 }, { 0.8f, 0, -0.6f, 1 }, { 0.8f, 0, -0.6f, 1 }
	};

	const F32 fallbackUp[TANGENT_VERTICES][4] = {
		{ -1, 0, 0, 1 }, { -1, 0, 0, 1 }, { -1, 0, 0, 1 }, { -1, 0, 0, 1 }
	};

	TangentValueRow(t, ETextureFormatId_RGBA32f, tangentNormalsUp, tangentUvsBasic, up, false);
	TangentValueRow(t, ETextureFormatId_RGBA32f, tangentNormalsUp, tangentUvsMirror, mirrored, false);
	TangentValueRow(t, ETextureFormatId_RGBA32f, tangentNormalsTilted, tangentUvsBasic, tilted, false);
	TangentValueRow(t, ETextureFormatId_RGBA32f, tangentNormalsUp, tangentUvsZero, up, false);

	const F32 normalsY[TANGENT_VERTICES][3] = {
		{ 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }
	};

	TangentValueRow(t, ETextureFormatId_RGBA32f, normalsY, tangentUvsZero, fallbackUp, false);

	TangentValueRow(t, ETextureFormatId_RGBA32f, tangentNormalsUp, tangentUvsBasic, up, true);
}

//weightedSum needs its own positions, so it runs as a row of its own rather than through the shared runner.

static void TangentRow_weightedPositions(Test *t) {

	const F32 weighted[TANGENT_VERTICES][4] = {
		{ 0.447214f, -0.894427f, 0, 1 },
		{ 1, 0, 0, 1 },
		{ 0.447214f, -0.894427f, 0, 1 },
		{ 0, -1, 0, 1 }
	};

	TangentMesh m;
	MeshFlat flat;
	const MeshAttributeLayout layout = TangentLayout(ETextureFormatId_RGBA32f);

	TangentMesh_fill(&m, layout, tangentNormalsUp, tangentUvsWeighted);
	Buffer_memcpy(
		Buffer_createRef(m.positions, sizeof(m.positions)),
		Buffer_createRefConst(tangentPositionsWeighted, sizeof(tangentPositionsWeighted))
	);

	if(!Test_assert(t, "flat", TangentMesh_flat(&m, layout, &flat, t)))
		return;

	if(!Test_assert(t, "computeTangents", MeshFlat_computeTangents(&flat, t->alloc, &t->err)))
		return;

	const MeshAttributeEntry *tangent = MeshAttributeLayout_find(&flat.attributeLayout, EMeshAttribute_Tangent);

	for(U8 v = 0; v < TANGENT_VERTICES; ++v) {

		const Bool near = Tangent_assertTuple(
			t, "tangent tuple", &flat, tangent, v,
			weighted[v][0], weighted[v][1], weighted[v][2], weighted[v][3]
		);

		if(!near)
			return;
	}
}

//The pass replaces only the tangent entry: the normal words and the uv bytes of a record must still hold
// what they held before the call.

static void TangentRow_keepsOthers(Test *t) {

	TangentMesh m;
	MeshFlat flat;
	const MeshAttributeLayout layout = TangentLayout(ETextureFormatId_RGBA32f);

	TangentMesh_fill(&m, layout, tangentNormalsUp, tangentUvsBasic);
	Buffer_memcpy(
		Buffer_createRef(m.snapshot, sizeof(m.snapshot)),
		Buffer_createRefConst(m.attributes, sizeof(m.attributes))
	);

	if(!Test_assert(t, "flat", TangentMesh_flat(&m, layout, &flat, t)))
		return;

	if(!Test_assert(t, "computeTangents", MeshFlat_computeTangents(&flat, t->alloc, &t->err)))
		return;

	const MeshAttributeEntry *normal = MeshAttributeLayout_find(&flat.attributeLayout, EMeshAttribute_Normal);
	const MeshAttributeEntry *uv0 = MeshAttributeLayout_find(&flat.attributeLayout, EMeshAttribute_Uv0);

	U32 failures = 0;

	for(U8 v = 0; v < TANGENT_VERTICES; ++v) {

		const U64 base = (U64) v * flat.attributeLayout.stride;

		failures += !Buffer_eq(
			Buffer_createRefConst(m.snapshot + base + normal->offset, 4),
			Buffer_createRef(m.attributes + base + normal->offset, 4)
		);

		failures += !Buffer_eq(
			Buffer_createRefConst(m.snapshot + base + uv0->offset, 8),
			Buffer_createRef(m.attributes + base + uv0->offset, 8)
		);
	}

	Test_assert(t, "normal and uv kept", failures == 0);
}

//A signed eight bit tangent clamps into its own range: +1 is 0x7F, 0 is 0x00, so the row's tangent reads back
// as those bytes however the sign was decided.

static void TangentRow_snorm8(Test *t) {

	TangentMesh m;
	MeshFlat flat;
	const MeshAttributeLayout layout = TangentLayout(ETextureFormatId_RGBA8s);

	TangentMesh_fill(&m, layout, tangentNormalsUp, tangentUvsBasic);

	if(!Test_assert(t, "flat", TangentMesh_flat(&m, layout, &flat, t)))
		return;

	if(!Test_assert(t, "computeTangents", MeshFlat_computeTangents(&flat, t->alloc, &t->err)))
		return;

	const MeshAttributeEntry *tangent = MeshAttributeLayout_find(&flat.attributeLayout, EMeshAttribute_Tangent);
	static const U8 expected[4] = { 0x7F, 0x00, 0x00, 0x7F };

	U32 failures = 0;

	for(U8 v = 0; v < TANGENT_VERTICES; ++v) {

		const U8 *record = flat.attributes.ptr + (U64) v * flat.attributeLayout.stride + tangent->offset;

		failures += !Buffer_eq(
			Buffer_createRefConst(expected, sizeof(expected)),
			Buffer_createRefConst(record, sizeof(expected))
		);
	}

	Test_assert(t, "tangent bytes", failures == 0);
}

//A null Error is allowed: the pass reports what it can and carries on.

static void TangentRow_eRrNull(Test *t) {

	TangentMesh m;
	MeshFlat flat;
	const MeshAttributeLayout layout = TangentLayout(ETextureFormatId_RGBA32f);

	TangentMesh_fill(&m, layout, tangentNormalsUp, tangentUvsBasic);

	if(!Test_assert(t, "flat", TangentMesh_flat(&m, layout, &flat, t)))
		return;

	Test_assert(t, "null Error is fine", MeshFlat_computeTangents(&flat, t->alloc, nullptr));
}

//---------------------------------------------------------------- Refusals

struct TangentRefusalRow {
	const C8 *name;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
};

//One refusal row: build the mesh the row names, call once, and check the record bytes were left alone.
//The record is filled before the call so "unchanged" means the pass did not write a single byte.

static void TangentRefusal(
	Test *t,
	const TangentRefusalRow *row,
	MeshAttributeLayout layout,
	U64 attributeBytes,
	Bool constAttributes
) {

	TangentMesh m;
	MeshFlat flat;

	TangentMesh_fill(&m, layout, tangentNormalsUp, tangentUvsBasic);
	Buffer_memcpy(
		Buffer_createRef(m.snapshot, sizeof(m.snapshot)),
		Buffer_createRefConst(m.attributes, sizeof(m.attributes))
	);

	if(!Test_assert(t, "flat", TangentMesh_flat(&m, layout, &flat, t)))
		return;

	if(attributeBytes)
		flat.attributes = Buffer_createRef(m.attributes, attributeBytes);

	if(constAttributes)
		flat.attributes = Buffer_createRefConst(m.attributes, sizeof(m.attributes));

	Error err = Error_none();

	const Bool refused = !MeshFlat_computeTangents(&flat, t->alloc, &err);

	Test_assert(t, row->name, refused);
	Test_assert(t, "genericError", err.genericError == row->genericError);
	Test_assert(t, "paramId", err.paramId == row->paramId);
	Test_assert(t, "errorSubId", err.errorSubId == row->errorSubId);

	Test_assert(t, "records untouched", Buffer_eq(
		Buffer_createRefConst(m.snapshot, sizeof(m.snapshot)),
		Buffer_createRef(m.attributes, sizeof(m.attributes))
	));
}

//The refusal table: one row per refusal the pass makes, each checked for its generic error, its paramId and
// its sub id, and each checked to have left the records alone.

static void TangentRows_refusal(Test *t) {

	const MeshAttributeLayout full = TangentLayout(ETextureFormatId_RGBA32f);

	//No tangent entry: the layout the flags default to carries a normal and a uv but no tangent.
	const MeshAttributeLayout noTangent = TangentLayoutVariant(EMeshAttribute_Tangent, EMeshAttributeEncoding_Raw);

	//No uv entry: a normal and a tangent, and nothing for the derivative to run against.
	const MeshAttributeLayout noUv = TangentLayoutVariant(EMeshAttribute_Uv0, EMeshAttributeEncoding_Raw);

	//A tangent in the wrong encoding, and one of the wrong width: both are refused before anything is written.
	const MeshAttributeLayout tangentOct = TangentLayoutVariant(EMeshAttribute_Count, EMeshAttributeEncoding_Oct);
	const MeshAttributeLayout tangentRgb = TangentLayout(ETextureFormatId_RGB32f);

	const TangentRefusalRow rows[6] = {
		{ "noTangent", EGenericError_InvalidState, 0, 2 },
		{ "noUv", EGenericError_InvalidState, 0, 1 },
		{ "tangentOct", EGenericError_InvalidParameter, 0, 1 },
		{ "tangentRgb", EGenericError_InvalidParameter, 0, 1 },
		{ "shortAttributes", EGenericError_OutOfBounds, 0, 0 },
		{ "constAttributes", EGenericError_ConstData, 0, 0 }
	};

	TangentRefusal(t, &rows[0], noTangent, 0, false);
	TangentRefusal(t, &rows[1], noUv, 0, false);
	TangentRefusal(t, &rows[2], tangentOct, 0, false);
	TangentRefusal(t, &rows[3], tangentRgb, 0, false);
	TangentRefusal(t, &rows[4], full, 27, false);
	TangentRefusal(t, &rows[5], full, 0, true);

	//A null mesh is refused before anything else, and there are no records to check.
	{
		Error err = Error_none();
		Test_assert(t, "nullMesh", !MeshFlat_computeTangents(nullptr, t->alloc, &err));
		Test_assert(t, "nullMesh genericError", err.genericError == EGenericError_NullPointer);
		Test_assert(t, "nullMesh paramId", err.paramId == 0);
		Test_assert(t, "nullMesh errorSubId", err.errorSubId == 0);
	}
}

//---------------------------------------------------------------- Entry

extern "C" void Test_meshTangents(oxc::c::Test *t) {

	Test_setModule(t, "mesh/derive tangents");

	TangentRows_value(t);
	TangentRow_weightedPositions(t);
	TangentRow_keepsOthers(t);
	TangentRow_snorm8(t);
	TangentRow_eRrNull(t);
	TangentRows_refusal(t);
}
