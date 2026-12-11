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

//types/mesh/mesh_compare.c
//Runs the derive passes over copies of the mesh's streams and reports where the results a caller holds differ.

#include "mesh_internal.h"
#include "types/container/buffer.h"
#include "types/math/vec4f.h"
#include "types/math/pack.h"
#include "types/base/allocator.h"
#include "types/base/error.h"

//One vertex normal decoded the way the mesh's own layout says, which is what makes the two streams comparable.

static F32x4 MeshDerive_readNormal(const MeshFlat *mesh, const MeshAttributeEntry *entry, Buffer attributes, U32 vertex) {

	const U8 *record = attributes.ptr + (U64) vertex * mesh->attributeLayout.stride + entry->offset;

	if(entry->encoding == EMeshAttributeEncoding_Oct) {
		U32 packed = 0;
		Buffer_memcpy(Buffer_createRef(&packed, sizeof(packed)), Buffer_createRefConst(record, sizeof(packed)));
		return F32x4_unpackOct32(packed);
	}

	F32 unit[3] = { 0, 0, 0 };
	ETextureFormatId_decode(record, (ETextureFormatId) entry->format, unit, 3);

	return F32x4_load3(unit);
}

//One triangle word out of a word stream, read the way MeshFlat_computeWords writes it.

static U32 MeshDerive_readWord(Buffer words, U64 triangle) {

	U32 word = 0;

	Buffer_memcpy(
		Buffer_createRef(&word, sizeof(word)), Buffer_createRefConst(words.ptr + triangle * sizeof(word), sizeof(word))
	);

	return word;
}

//The angle between two unit vectors through their dot product, clamped because acos just past 1 is NaN.

static F32 MeshDerive_angle(F32x4 a, F32x4 b) {
	const F32 dot = F32_clamp(F32x4_dot3(a, b), -1, 1);
	return F32_acos(dot);
}

//The angle between a unit derived normal and the caller's normal made unit; a zero-length or non-finite vector is pi.

static F32 MeshDerive_angleUnit(F32x4 unit, F32x4 other) {

	const F32 len = F32x4_len3(other);

	if(!(len > 0) || !F32_isValid(len))
		return F32_PI;

	return MeshDerive_angle(unit, F32x4_div(other, F32x4_xxxx4(len)));
}

Bool MeshFlat_compareDerived(
	const MeshFlat *mesh, Buffer otherAttributes, Buffer otherWords, U32 material, F32 maxAngleRadians,
	MeshDeriveDiff *diff, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	MeshFlat work = (MeshFlat) { 0 };
	Buffer touched = Buffer_createNull();

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_compareDerived()::mesh is required"));

	if(!diff)
		retError(clean, Error_nullPointer(5, "MeshFlat_compareDerived()::diff is required"));

	*diff = (MeshDeriveDiff) { 0 };

	//The passes run over copies; the mesh's own buffers are referenced, not owned, and must come back untouched.

	work = *mesh;
	work.attributes = Buffer_createNull();
	work.triangles = Buffer_createNull();

	if(F32_isNaN(maxAngleRadians))
		retError(clean, Error_invalidParameter(4, 1, "MeshFlat_compareDerived()::maxAngleRadians must not be NaN"));

	if(maxAngleRadians < 0)
		retError(clean, Error_invalidParameter(4, 0, "MeshFlat_compareDerived()::maxAngleRadians must not be negative"));

	if(material >= MeshTriangle_maxMaterials)
		retError(clean, Error_outOfBounds(
			3, material, MeshTriangle_maxMaterials, "MeshFlat_compareDerived()::material too large for a word"
		));

	const U64 attributeBytes = (U64) mesh->vertexCount * mesh->attributeLayout.stride;
	const U64 wordBytes = (U64) mesh->triangleCount * sizeof(U32);

	if(Buffer_length(otherAttributes) < attributeBytes)
		retError(clean, Error_invalidParameter(
			1, 0,
			"MeshFlat_compareDerived()::otherAttributes is shorter than the mesh's vertices"
		));

	if(Buffer_length(otherWords) < wordBytes)
		retError(clean, Error_invalidParameter(
			2, 0,
			"MeshFlat_compareDerived()::otherWords is shorter than the mesh's triangles"
		));

	gotoIfError3(clean, Buffer_createCopy(mesh->attributes, alloc, &work.attributes, e_rr));
	gotoIfError3(clean, Buffer_createCopy(mesh->triangles, alloc, &work.triangles, e_rr));

	gotoIfError3(clean, MeshFlat_computeNormals(&work, alloc, e_rr));
	gotoIfError3(clean, MeshFlat_computeWords(&work, material, e_rr));

	//A vertex touched by no face with area has no defined normal, so it is skipped rather than comparing placeholders.

	if(mesh->vertexCount)
		gotoIfError3(clean, Buffer_createEmptyBytes(mesh->vertexCount, alloc, &touched, e_rr));

	for(U64 t = 0; t < mesh->triangleCount; ++t) {

		U32 corners[3];
		const F32x4 n = MeshFlat_faceNormal(mesh, t, corners);

		if(F32x4_sqLen3(n) <= 0)
			continue;

		for(U8 c = 0; c < 3; ++c)
			touched.ptrNonConst[corners[c]] = 1;
	}

	//The layout carries a normal or MeshFlat_computeNormals has just failed, so this always finds it.

	const MeshAttributeEntry *entry = MeshAttributeLayout_find(&mesh->attributeLayout, EMeshAttribute_Normal);

	for(U64 v = 0; v < mesh->vertexCount; ++v) {

		if(!touched.ptr[v]) {
			++diff->skippedDegenerate;
			continue;
		}

		const F32x4 derived = MeshDerive_readNormal(&work, entry, work.attributes, (U32) v);
		const F32x4 other = MeshDerive_readNormal(mesh, entry, otherAttributes, (U32) v);
		const F32 angle = MeshDerive_angleUnit(derived, other);

		if(angle > diff->worstNormalAngle)
			diff->worstNormalAngle = angle;

		if(!(angle <= maxAngleRadians)) {
			if(!diff->normalMismatches)
				diff->firstNormalVertex = (U32) v;
			++diff->normalMismatches;
		}
	}

	for(U64 t = 0; t < mesh->triangleCount; ++t) {

		const U32 derived = MeshDerive_readWord(work.triangles, t);
		const U32 other = MeshDerive_readWord(otherWords, t);
		const F32x4 derivedN = F32x4_unpackOct18(MeshTriangle_oct18(derived));
		const F32x4 otherN = F32x4_unpackOct18(MeshTriangle_oct18(other));
		const F32 angle = MeshDerive_angle(derivedN, otherN);
		const Bool materialDiffers = MeshTriangle_material(derived) != MeshTriangle_material(other);
		const Bool normalDiffers = !(angle <= maxAngleRadians);

		if(angle > diff->worstWordAngle)
			diff->worstWordAngle = angle;

		if(materialDiffers || normalDiffers) {
			if(!diff->wordMismatches)
				diff->firstWordTriangle = (U32) t;

			++diff->wordMismatches;

			if(materialDiffers)
				++diff->materialMismatches;
		}
	}

clean:
	Buffer_free(&work.attributes, alloc);
	Buffer_free(&work.triangles, alloc);
	Buffer_free(&touched, alloc);
	return s_uccess;
}
