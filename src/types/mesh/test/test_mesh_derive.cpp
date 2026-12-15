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

//types/mesh/test/test_mesh_derive.cpp

#include "types/container/buffer.hpp"
#include "types/math/vec4f.hpp"

namespace oxc { namespace c {
	#include "test_mesh_shared.h"
	#include "types/math/pack.h"
	#include "types/base/error.h"
}}

using namespace oxc::c;

static const U32 COMPARE_MATERIAL = 5;

//The caller-held side is the fixture's streams run through the same derive passes, so an agreeing row holds
// exactly what the mesh derives itself.

static Bool DeriveMesh_otherSide(Test *t, DeriveMesh *m, U32 material, MeshAttribute *attributes, U32 *words) {

	for(U8 v = 0; v < DeriveMesh_vertices; ++v)
		attributes[v] = m->attributes[v];

	for(U8 i = 0; i < DeriveMesh_triangles; ++i)
		words[i] = m->words[i];

	MeshFlat flat;

	if(!MeshFlat_fromInfo(
		&m->info, EMeshFlags_None,
		Buffer_createRef(m->positions, sizeof(m->positions)),
		Buffer_createRef(m->indices, sizeof(m->indices)),
		Buffer_createRef(attributes, sizeof(MeshAttribute) * DeriveMesh_vertices),
		Buffer_createRef(words, sizeof(U32) * DeriveMesh_triangles),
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
		Buffer_createRef(records, sizeof(DeriveCompareRecord) * DeriveMesh_vertices),
		Buffer_createRef(m->words, sizeof(m->words)),
		flat, &t->err
	))
		return false;

	flat->attributeLayout = MeshAttributeLayout_create(deriveCompareEntries, 2);
	return true;
}

//Every record agrees with the derive passes: a uv and a normal of length two, which is +z once made unit.

static void DeriveMesh_compareRecords(DeriveCompareRecord *records) {

	for(U8 v = 0; v < DeriveMesh_vertices; ++v) {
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

	MeshDeriveDiff sentinel{ 11, 12, 13, 14, 1.25f, 2.5f, 17, 18 };

	if(row->diff)
		*row->diff = sentinel;

	Error err = Error_none();
	const Bool refused = !MeshFlat_compareDerived(
		row->mesh, row->attributes, row->words, row->material, row->maxAngle, row->diff, t->alloc, &err
	);

	Test_assert(t, row->name, refused);
	Test_assert(t, "genericError", err.genericError == row->genericError);
	Test_assert(t, "paramId", err.paramId == row->paramId);
	Test_assert(t, "errorSubId", err.errorSubId == row->errorSubId);

	if(row->diff) {

		const MeshDeriveDiff *d = row->diff;

		Test_assert(
			t, "diff kept",
			d->normalMismatches == sentinel.normalMismatches && d->wordMismatches == sentinel.wordMismatches &&
			d->firstNormalVertex == sentinel.firstNormalVertex && d->firstWordTriangle == sentinel.firstWordTriangle &&
			d->worstNormalAngle == sentinel.worstNormalAngle && d->worstWordAngle == sentinel.worstWordAngle &&
			d->materialMismatches == sentinel.materialMismatches && d->skippedDegenerate == sentinel.skippedDegenerate
		);
	}
}

extern "C" void Test_meshDeriveCompare(Test *t) {

	Test_setModule(t, "mesh/derive compare");

	DeriveMesh m;
	MeshFlat flat;

	DeriveMesh_create(&m);

	if(!Test_assert(t, "flat", DeriveMesh_flat(t, &m, &flat)))
		return;

	MeshAttribute otherAttrs[DeriveMesh_vertices + 1]{};
	U32 otherWords[DeriveMesh_triangles + 1]{};
	MeshDeriveDiff diff{};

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

	//A word whose normal is flipped to -z with its material agreeing is a word mismatch, not a material one.

	otherWords[0] = MeshTriangle_pack(MeshTriangle_oct18(otherWords[0]), COMPARE_MATERIAL);
	otherWords[1] = MeshTriangle_pack(U32_packOct18(oxc::F32x4(0, 0, -1).handle()), COMPARE_MATERIAL);

	Test_assert(t, "flipped word", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "flipped: one word, no material", diff.wordMismatches == 1 && diff.materialMismatches == 0);
	Test_assert(t, "flipped: triangle one", diff.firstWordTriangle == 1);
	Test_assert(t, "flipped: past the tolerance", diff.worstWordAngle > F32_PI / 2);

	//A normal rotated ten degrees about x is one mismatch under the tolerance and none over it. The worst angle
	// is the one the written, oct32-quantised normal makes against the derived +z, not the ideal ten degrees.

	if(!Test_assert(t, "rotated side", DeriveMesh_otherSide(t, &m, COMPARE_MATERIAL, otherAttrs, otherWords)))
		return;

	const F32 rad10 = 10 * F32_PI / 180;
	const oxc::F32x4 rotated(0, -F32_sin(rad10), F32_cos(rad10));
	otherAttrs[1].normal = U32_packOct32(rotated.handle());

	const oxc::F32x4 written = F32x4_unpackOct32(otherAttrs[1].normal);
	const F32 worstExpected = F32_acos(F32_clamp(written.z() / written.len3(), -1, 1));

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

	DeriveCompareRecord meshRecords[DeriveMesh_vertices];
	DeriveCompareRecord otherRecords[DeriveMesh_vertices];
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

	const U32 collapsed[DeriveMesh_triangles * 3] = { 0, 1, 2,   2, 2, 3 };

	for(U8 i = 0; i < DeriveMesh_triangles * 3; ++i)
		m.indices[i] = collapsed[i];

	if(!Test_assert(t, "degenerate side", DeriveMesh_otherSide(t, &m, COMPARE_MATERIAL, otherAttrs, otherWords)))
		return;

	Test_assert(t, "degenerate", MeshFlat_compareDerived(
		&flat, Buffer_createRef(otherAttrs, sizeof(otherAttrs)), Buffer_createRef(otherWords, sizeof(otherWords)),
		COMPARE_MATERIAL, F32_PI / 2, &diff, t->alloc, &t->err
	));

	Test_assert(t, "degenerate: skips one", diff.skippedDegenerate == 1);
	Test_assert(t, "degenerate: none", diff.normalMismatches == 0 && diff.wordMismatches == 0);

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
