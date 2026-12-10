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

//types/mesh/test/test_mesh_derive.c

#include "test_mesh_shared.h"
#include "types/container/memory_stream.h"
#include "types/container/ref_ptr.h"
#include "types/math/pack.h"
#include "types/base/error.h"

//A unit square in z = 0 as two triangles, which is the smallest mesh where a gathered corner can be WRONG and
//still look plausible: the four vertices carry four different normals and four different uvs, so any corner a
//builder picks out of order shows up as a mismatched word rather than as the same value twice.

#define DERIVE_VERTICES 4
#define DERIVE_TRIANGLES 2

typedef struct DeriveMesh {
	F32 positions[DERIVE_VERTICES * 3];
	U32 indices[DERIVE_TRIANGLES * 3];
	MeshAttribute attributes[DERIVE_VERTICES];
	U32 words[DERIVE_TRIANGLES];
	MeshInfo info;
} DeriveMesh;

static const F32 deriveNormals[DERIVE_VERTICES][3] = {
	{ 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { -1, 0, 0 }
};

static const F32 deriveUvs[DERIVE_VERTICES][2] = {
	{ 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }
};

static void DeriveMesh_create(DeriveMesh *m) {

	const F32 positions[DERIVE_VERTICES * 3] = { 0, 0, 0,   1, 0, 0,   1, 1, 0,   0, 1, 0 };
	const U32 indices[DERIVE_TRIANGLES * 3] = { 0, 1, 2,   0, 2, 3 };

	*m = (DeriveMesh) { 0 };

	for(U8 i = 0; i < DERIVE_VERTICES * 3; ++i)
		m->positions[i] = positions[i];

	for(U8 i = 0; i < DERIVE_TRIANGLES * 3; ++i)
		m->indices[i] = indices[i];

	for(U8 v = 0; v < DERIVE_VERTICES; ++v) {

		F32 uv[2] = { deriveUvs[v][0], deriveUvs[v][1] };

		m->attributes[v].normal = U32_packOct32(F32x4_load3(deriveNormals[v]));
		ETextureFormatId_encode((U8*) &m->attributes[v].uv, ETextureFormatId_RG16f, uv, 2);
	}

	m->info = (MeshInfo) {
		.vertexCount = DERIVE_VERTICES,
		.indexCount = DERIVE_TRIANGLES * 3,
		.hasNormals = true,
		.hasUvs = true,
		.allNormals = true,
		.allUvs = true,
		.aabbMin = F32x4_create3(0, 0, 0),
		.aabbMax = F32x4_create3(1, 1, 0)
	};
}

static Bool DeriveMesh_flat(Test *t, DeriveMesh *m, MeshFlat *flat) {
	return MeshFlat_fromInfo(
		&m->info, EMeshFlags_None,
		Buffer_createRef(m->positions, sizeof(m->positions)),
		Buffer_createRef(m->indices, sizeof(m->indices)),
		Buffer_createRef(m->attributes, sizeof(m->attributes)),
		Buffer_createRef(m->words, sizeof(m->words)),
		flat, &t->err
	);
}

//---------------------------------------------------------------- Normals and words

static void Test_meshDeriveNormals(Test *t) {

	Test_setModule(t, "mesh/derive normals");

	DeriveMesh m;
	MeshFlat flat;

	DeriveMesh_create(&m);

	if(!Test_assert(t, "flat", DeriveMesh_flat(t, &m, &flat)))
		return;

	if(!Test_assert(t, "computeNormals", MeshFlat_computeNormals(&flat, t->alloc, &t->err)))
		return;

	//Both triangles face +z and every vertex is touched by at least one of them, so every normal REPLACED the
	// distinct one the mesh was built with. That is the difference from the reader's flag, which fills only
	// what a file left out.

	for(U8 v = 0; v < DERIVE_VERTICES; ++v)
		Test_assert(t, "normal is +z", Test_nearNormal(F32x4_unpackOct32(m.attributes[v].normal), 0, 0, 1));

	//The uv sits in the same record and is not the normal's to touch.

	for(U8 v = 0; v < DERIVE_VERTICES; ++v) {

		F32 uv[2];
		ETextureFormatId_decode((const U8*) &m.attributes[v].uv, ETextureFormatId_RG16f, uv, 2);

		Test_assert(t, "uv kept", Test_near(uv[0], deriveUvs[v][0]) && Test_near(uv[1], deriveUvs[v][1]));
	}
}

static void Test_meshDeriveWords(Test *t) {

	Test_setModule(t, "mesh/derive words");

	DeriveMesh m;
	MeshFlat flat;

	DeriveMesh_create(&m);

	if(!Test_assert(t, "flat", DeriveMesh_flat(t, &m, &flat)))
		return;

	if(!Test_assert(t, "computeWords", MeshFlat_computeWords(&flat, 5, &t->err)))
		return;

	for(U8 i = 0; i < DERIVE_TRIANGLES; ++i) {
		Test_assert(t, "word material", MeshTriangle_material(m.words[i]) == 5);
		Test_assert(t, "word normal is +z", Test_nearNormal(F32x4_unpackOct18(MeshTriangle_oct18(m.words[i])), 0, 0, 1));
	}

	//A material the word's 14 bits cannot hold is refused rather than wrapping into the normal.

	Error err = Error_none();
	Test_assert(t, "material past the word refused", !MeshFlat_computeWords(&flat, MeshTriangle_maxMaterials, &err));
}

//---------------------------------------------------------------- Compare

#define COMPARE_MATERIAL 5

//The caller-held side is the fixture's streams run through the same derive passes, so an agreeing row holds
// exactly what the mesh derives itself.

static Bool DeriveMesh_otherSide(Test *t, DeriveMesh *m, U32 material, MeshAttribute *attributes, U32 *words) {

	for(U8 v = 0; v < DERIVE_VERTICES; ++v)
		attributes[v] = m->attributes[v];

	for(U8 i = 0; i < DERIVE_TRIANGLES; ++i)
		words[i] = m->words[i];

	MeshFlat flat;

	if(!MeshFlat_fromInfo(
		&m->info, EMeshFlags_None,
		Buffer_createRef(m->positions, sizeof(m->positions)),
		Buffer_createRef(m->indices, sizeof(m->indices)),
		Buffer_createRef(attributes, sizeof(MeshAttribute) * DERIVE_VERTICES),
		Buffer_createRef(words, sizeof(U32) * DERIVE_TRIANGLES),
		&flat, &t->err
	))
		return false;

	return MeshFlat_computeNormals(&flat, t->alloc, &t->err) && MeshFlat_computeWords(&flat, material, &t->err);
}

//A record for the float layout below: two uv floats then three normal floats, which puts the normal at offset 8.

typedef struct DeriveCompareRecord {
	F32 uv[2];
	F32 normal[3];
} DeriveCompareRecord;

static const MeshAttributeEntry deriveCompareEntries[2] = {
	{
		.attribute = EMeshAttribute_Uv0,
		.encoding = EMeshAttributeEncoding_Raw,
		.format = (U8) ETextureFormatId_RG32f
	},
	{
		.attribute = EMeshAttribute_Normal,
		.encoding = EMeshAttributeEncoding_Raw,
		.format = (U8) ETextureFormatId_RGB32f
	}
};

//A flat over float records: fromInfo gives the oct layout, which this replaces, so the normal decodes as floats.

static Bool DeriveMesh_compareFlat(Test *t, DeriveMesh *m, DeriveCompareRecord *records, MeshFlat *flat) {

	if(!MeshFlat_fromInfo(
		&m->info, EMeshFlags_None,
		Buffer_createRef(m->positions, sizeof(m->positions)),
		Buffer_createRef(m->indices, sizeof(m->indices)),
		Buffer_createRef(records, sizeof(DeriveCompareRecord) * DERIVE_VERTICES),
		Buffer_createRef(m->words, sizeof(m->words)),
		flat, &t->err
	))
		return false;

	flat->attributeLayout = MeshAttributeLayout_create(deriveCompareEntries, 2);
	return true;
}

//Every record agrees with the derive passes: a uv and a normal of length two, which is +z once made unit.

static void DeriveMesh_compareRecords(DeriveCompareRecord *records) {

	for(U8 v = 0; v < DERIVE_VERTICES; ++v) {
		records[v].uv[0] = 1;
		records[v].uv[1] = 0;
		records[v].normal[0] = 0;
		records[v].normal[1] = 0;
		records[v].normal[2] = 2;
	}
}

typedef struct DeriveCompareRefusal {

	const C8 *name;
	const MeshFlat *mesh;
	Buffer attributes;
	Buffer words;
	U32 material;
	F32 maxAngle;
	MeshDeriveDiff *diff;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;

} DeriveCompareRefusal;

static void Test_meshDeriveCompareRefusal(Test *t, const DeriveCompareRefusal *row) {

	Error err = Error_none();
	const Bool refused = !MeshFlat_compareDerived(
		row->mesh, row->attributes, row->words, row->material, row->maxAngle, row->diff, t->alloc, &err
	);

	Test_assert(t, row->name, refused);
	Test_assert(t, "genericError", err.genericError == row->genericError);
	Test_assert(t, "paramId", err.paramId == row->paramId);
	Test_assert(t, "errorSubId", err.errorSubId == row->errorSubId);
}

static void Test_meshDeriveCompare(Test *t) {

	Test_setModule(t, "mesh/derive compare");

	DeriveMesh m;
	MeshFlat flat;

	DeriveMesh_create(&m);

	if(!Test_assert(t, "flat", DeriveMesh_flat(t, &m, &flat)))
		return;

	MeshAttribute otherAttrs[DERIVE_VERTICES + 1] = { 0 };
	U32 otherWords[DERIVE_TRIANGLES + 1] = { 0 };
	MeshDeriveDiff diff = { 0 };

	//The caller-held side agrees, even when its buffers run one element longer than the mesh's streams.

	if(!Test_assert(t, "agree side", DeriveMesh_otherSide(t, &m, COMPARE_MATERIAL, otherAttrs, otherWords)))
		return;

	Test_assert(t, "agree", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "agree: none", diff.normalMismatches == 0 && diff.wordMismatches == 0 && diff.skippedDegenerate == 0);
	Test_assert(t, "agree: no angle", diff.worstNormalAngle < 1e-3f && diff.worstWordAngle < 1e-3f);

	//A word whose material differs is a material mismatch, with the normal still agreeing.

	otherWords[0] = MeshTriangle_pack(MeshTriangle_oct18(otherWords[0]), COMPARE_MATERIAL + 1);

	Test_assert(t, "wrong material", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "material: one word and material", diff.wordMismatches == 1 && diff.materialMismatches == 1);
	Test_assert(t, "material: first triangle zero", diff.firstWordTriangle == 0);

	//A normal rotated ten degrees about x is one mismatch under the tolerance and none over it. The worst angle
	// is the one the written, oct32-quantised normal makes against the derived +z, not the ideal ten degrees.

	if(!Test_assert(t, "rotated side", DeriveMesh_otherSide(t, &m, COMPARE_MATERIAL, otherAttrs, otherWords)))
		return;

	const F32 rad10 = 10 * F32_PI / 180;
	const F32 rotated[3] = { 0, -F32_sin(rad10), F32_cos(rad10) };
	otherAttrs[1].normal = U32_packOct32(F32x4_load3(rotated));

	const F32x4 written = F32x4_unpackOct32(otherAttrs[1].normal);
	const F32 worstExpected = F32_acos(F32_clamp(F32x4_z(written) / F32x4_len3(written), -1, 1));

	Test_assert(t, "rotated under", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, rad10 / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "rotated: one at vertex one", diff.normalMismatches == 1 && diff.firstNormalVertex == 1);
	Test_assert(t, "rotated: worst is the written angle", Test_near(diff.worstNormalAngle, worstExpected));

	Test_assert(t, "rotated over", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, rad10 * 1.1f, &diff, t->alloc, &t->err
	));

	Test_assert(t, "rotated: none over tolerance", diff.normalMismatches == 0);

	//A float layout with the normal at offset 8 decodes without oct; a record whose normal is NaN has no
	// direction and is a mismatch at pi.

	DeriveCompareRecord meshRecords[DERIVE_VERTICES];
	DeriveCompareRecord otherRecords[DERIVE_VERTICES];
	DeriveMesh_compareRecords(meshRecords);
	DeriveMesh_compareRecords(otherRecords);
	otherRecords[0].normal[0] = F32_fromU32Bits(0x7FC00000);

	MeshFlat floatFlat;

	if(!Test_assert(t, "float flat", DeriveMesh_compareFlat(t, &m, meshRecords, &floatFlat)))
		return;

	Test_assert(t, "float layout", MeshFlat_compareDerived(
		&floatFlat, Buffer_createRef(otherRecords, sizeof(otherRecords)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "float: NaN is one at vertex zero", diff.normalMismatches == 1 && diff.firstNormalVertex == 0);
	Test_assert(t, "float: NaN is pi", Test_near(diff.worstNormalAngle, F32_PI));

	//The mesh's own streams come back untouched; the passes run over copies.

	Buffer attrsBefore = Buffer_createNull();
	Buffer wordsBefore = Buffer_createNull();

	Test_assert(t, "copy attrs", Buffer_createCopy(flat.attributes, t->alloc, &attrsBefore, &t->err));
	Test_assert(t, "copy words", Buffer_createCopy(flat.triangles, t->alloc, &wordsBefore, &t->err));

	Test_assert(t, "unchanged", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "attributes unchanged", Buffer_eq(attrsBefore, flat.attributes));
	Test_assert(t, "words unchanged", Buffer_eq(wordsBefore, flat.triangles));
	Buffer_free(&attrsBefore, t->alloc);
	Buffer_free(&wordsBefore, t->alloc);

	//A collapsed triangle leaves one vertex no face with area touched, which is skipped. This row mutates the
	// indices, so it runs last.

	const U32 collapsed[DERIVE_TRIANGLES * 3] = { 0, 1, 2,   2, 2, 3 };

	for(U8 i = 0; i < DERIVE_TRIANGLES * 3; ++i)
		m.indices[i] = collapsed[i];

	if(!Test_assert(t, "degenerate side", DeriveMesh_otherSide(t, &m, COMPARE_MATERIAL, otherAttrs, otherWords)))
		return;

	Test_assert(t, "degenerate", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "degenerate: skips one", diff.skippedDegenerate == 1);
	Test_assert(t, "degenerate: none", diff.normalMismatches == 0 && diff.wordMismatches == 0);

	//Every refusal is one compare call and three error-field asserts, through the table below.

	const Buffer attrs = Buffer_createRef(m.attributes, sizeof(m.attributes));
	const Buffer words = Buffer_createRef(m.words, sizeof(m.words));
	const Buffer attrsShort = Buffer_createRef(m.attributes, sizeof(m.attributes) - 1);
	const Buffer wordsShort = Buffer_createRef(m.words, sizeof(m.words) - 1);
	const F32 nan = F32_fromU32Bits(0x7FC00000);

	const DeriveCompareRefusal refusals[7] = {
		{ "null mesh", NULL, attrs, words, COMPARE_MATERIAL, F32_PI, &diff, EGenericError_NullPointer, 0, 0 },
		{ "null diff", &flat, attrs, words, COMPARE_MATERIAL, F32_PI, NULL, EGenericError_NullPointer, 5, 0 },
		{ "negative angle", &flat, attrs, words, COMPARE_MATERIAL, -F32_PI, &diff, EGenericError_InvalidParameter, 4, 0 },
		{ "NaN angle", &flat, attrs, words, COMPARE_MATERIAL, nan, &diff, EGenericError_InvalidParameter, 4, 1 },
		{ "material", &flat, attrs, words, MeshTriangle_maxMaterials, F32_PI, &diff, EGenericError_OutOfBounds, 3, 0 },
		{ "short attrs", &flat, attrsShort, words, COMPARE_MATERIAL, F32_PI, &diff, EGenericError_InvalidParameter, 1, 0 },
		{ "short words", &flat, attrs, wordsShort, COMPARE_MATERIAL, F32_PI, &diff, EGenericError_InvalidParameter, 2, 0 },
	};

	for(U8 i = 0; i < 7; ++i)
		Test_meshDeriveCompareRefusal(t, &refusals[i]);
}

void Test_meshDerive(Test *t) {
	Test_meshDeriveNormals(t);
	Test_meshDeriveWords(t);
	Test_meshDeriveCompare(t);

	DeriveMesh m;
	MeshFlat flat;

	DeriveMesh_create(&m);

	if(!Test_assert(t, "validation mesh", DeriveMesh_flat(t, &m, &flat)))
		return;

	flat.vertexCount = 1;

	Test_assert(t, "words reject index outside vertex count", !MeshFlat_computeWords(&flat, 0, NULL));
	Test_assert(t, "normals reject index outside vertex count", !MeshFlat_computeNormals(&flat, t->alloc, NULL));

	flat.vertexCount = DERIVE_VERTICES;
	flat.attributes = Buffer_createRef(m.attributes, 1);

	Test_assert(t, "normals reject short attribute stream", !MeshFlat_computeNormals(&flat, t->alloc, NULL));

	flat.attributes = Buffer_createNull();

	Test_assert(t, "normals reject missing attribute stream", !MeshFlat_computeNormals(&flat, t->alloc, NULL));
}
