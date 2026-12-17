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

//types/mesh/mesh_derive.c
//
//The passes that run OVER a finished flat mesh rather than inside a read: vertex normals, triangle words and
//per-triangle data. Each of them exists twice by design, here and on a GPU, because a big mesh wants the parallel
//one and a converter with no device wants this one. These are the reference: a GPU pass is checked against
//what this writes, which is why every value here is derived the same way a reader derives it.

#include "mesh_internal.h"
#include "types/container/buffer.h"
#include "types/container/ref_ptr.h"
#include "types/math/vec4f.h"
#include "types/math/pack.h"
#include "types/base/allocator.h"
#include "types/base/error.h"

//---------------------------------------------------------------- Reading the flat form back

static U32 MeshFlat_index(const MeshFlat *mesh, U64 at) {

	U32 index = 0;
	const U8 bytes = mesh->narrowIndices ? 2 : 4;

	Buffer_memcpy(Buffer_createRef(&index, bytes), Buffer_createRefConst(mesh->indices.ptr + at * bytes, bytes));
	return index;
}

static Bool MeshFlat_checkGeometry(const MeshFlat *mesh, Error *e_rr) {

	Bool s_uccess = true;

	if(!ETextureFormatId_canCodec((ETextureFormatId) mesh->positionFormat))
		retError(clean, Error_invalidParameter(0, 0, "MeshFlat_checkGeometry()::positionFormat is invalid"));

	const U64 positionBytes = (U64) mesh->vertexCount * ETextureFormatId_texelBytes((ETextureFormatId) mesh->positionFormat);
	const U64 indexCount = (U64) mesh->triangleCount * 3;
	const U64 indexBytes = indexCount * (mesh->narrowIndices ? 2 : 4);

	if(Buffer_length(mesh->positions) < positionBytes || (positionBytes && !mesh->positions.ptr))
		retError(clean, Error_outOfBounds(
			0, positionBytes, Buffer_length(mesh->positions), "MeshFlat_checkGeometry()::positions"
		));

	if(Buffer_length(mesh->indices) < indexBytes || (indexBytes && !mesh->indices.ptr))
		retError(clean, Error_outOfBounds(0, indexBytes, Buffer_length(mesh->indices), "MeshFlat_checkGeometry()::indices"));

	for(U64 i = 0; i < indexCount; ++i) {

		const U32 index = MeshFlat_index(mesh, i);

		if(index >= mesh->vertexCount)
			retError(clean, Error_outOfBounds(0, index, mesh->vertexCount, "MeshFlat_checkGeometry()::index"));
	}

clean:
	return s_uccess;
}

//A quantized position is the extent the bounds describe, so decoding one needs them; a float position is what
//was read. Both leave as three floats in the mesh's own space.

//As a VECTOR, because every caller wants one: the codec writes three floats, so handing those back made each
//caller load them again and hold an array it never read componentwise.

static F32x4 MeshFlat_position(const MeshFlat *mesh, U32 vertex) {

	const ETextureFormatId id = (ETextureFormatId) mesh->positionFormat;
	const U8 size = ETextureFormatId_texelBytes(id);

	F32 out[3] = { 0, 0, 0 };
	ETextureFormatId_decode(mesh->positions.ptr + (U64) vertex * size, id, out, 3);

	F32x4 position = F32x4_load3(out);

	//Quantized positions are the snorm extent of the bounds.
	//Keep these operations and their order: another pass compares the packed result, so the rounding must not change.

	if(MeshPositionFormat_isQuantized(id)) {
		const F32x4 half = F32x4_mul(F32x4_sub(mesh->aabbMax, mesh->aabbMin), F32x4_xxxx4(0.5f));
		const F32x4 center = F32x4_mul(F32x4_add(mesh->aabbMin, mesh->aabbMax), F32x4_xxxx4(0.5f));
		position = F32x4_add(center, F32x4_mul(position, half));
	}

	return position;
}

//Twice the area of the triangle, in the direction it faces. Unnormalized on purpose: its length is exactly the
//weight a smooth normal wants, so a sliver contributes as little as it deserves to.

static F32x4 MeshFlat_faceNormal(const MeshFlat *mesh, U64 triangle, U32 *corners) {

	F32x4 p[3];

	for(U8 c = 0; c < 3; ++c) {
		corners[c] = MeshFlat_index(mesh, triangle * 3 + c);
		p[c] = MeshFlat_position(mesh, corners[c]);
	}

	return F32x4_cross3(F32x4_sub(p[1], p[0]), F32x4_sub(p[2], p[0]));
}

//---------------------------------------------------------------- Description

Bool MeshFlat_fromInfo(
	const MeshInfo *info,
	EMeshFlags flags,
	Buffer positions,
	Buffer indices,
	Buffer attributes,
	Buffer triangles,
	MeshFlat *flat,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!info || !flat)
		retError(clean, Error_nullPointer(0, "MeshFlat_fromInfo()::info and flat are required"));

	*flat = (MeshFlat) {
		.positions = positions,
		.indices = indices,
		.attributes = attributes,
		.triangles = triangles,
		.attributeLayout = MeshAttributeLayout_fromFlags(flags),
		.positionFormat = (U8) MeshPositionFormat_fromFlags(flags),
		.narrowIndices = !!(flags & EMeshFlags_NarrowIndices),
		.vertexCount = info->vertexCount,
		.triangleCount = info->indexCount / 3,
		.aabbMin = info->aabbMin,
		.aabbMax = info->aabbMax
	};

	//Checked here so a pass that derives from this never reads past a stream that was shorter than its count.

	const U64 positionBytes = (U64) flat->vertexCount * ETextureFormatId_texelBytes((ETextureFormatId) flat->positionFormat);
	const U64 indexBytes = (U64) flat->triangleCount * 3 * (flat->narrowIndices ? sizeof(U16) : sizeof(U32));

	if(Buffer_length(positions) < positionBytes)
		retError(clean, Error_outOfBounds(
			2, Buffer_length(positions), positionBytes, "MeshFlat_fromInfo()::positions is shorter than vertexCount"
		));

	if(Buffer_length(indices) < indexBytes)
		retError(clean, Error_outOfBounds(
			3, Buffer_length(indices), indexBytes, "MeshFlat_fromInfo()::indices is shorter than indexCount"
		));

	if (
		Buffer_length(attributes) &&
		Buffer_length(attributes) < (U64) flat->vertexCount * flat->attributeLayout.stride
	)
		retError(clean, Error_outOfBounds(
			4, Buffer_length(attributes), (U64) flat->vertexCount * flat->attributeLayout.stride,
			"MeshFlat_fromInfo()::attributes is shorter than vertexCount"
		));

	if(Buffer_length(triangles) && Buffer_length(triangles) < (U64) flat->triangleCount * sizeof(U32))
		retError(clean, Error_outOfBounds(
			5, Buffer_length(triangles), (U64) flat->triangleCount * sizeof(U32),
			"MeshFlat_fromInfo()::triangles is shorter than the triangle count"
		));

clean:
	return s_uccess;
}

//---------------------------------------------------------------- Normals

Bool MeshFlat_computeNormals(const MeshFlat *mesh, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	ListF32 sums = (ListF32) { 0 };

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_computeNormals()::mesh is required"));

	gotoIfError3(clean, MeshFlat_checkGeometry(mesh, e_rr));

	if(mesh->attributeLayout.entryCount > MeshAttributeLayout_maxEntries)
		retError(clean, Error_invalidParameter(0, 0, "MeshFlat_computeNormals()::attributeLayout is invalid"));

	const MeshAttributeEntry *entry = MeshAttributeLayout_find(&mesh->attributeLayout, EMeshAttribute_Normal);

	if(!entry)
		retError(clean, Error_invalidState(0, "MeshFlat_computeNormals()::mesh has no normal attribute"));

	if(entry->encoding >= EMeshAttributeEncoding_Count || !ETextureFormatId_canCodec((ETextureFormatId) entry->format))
		retError(clean, Error_invalidParameter(0, 0, "MeshFlat_computeNormals()::normal encoding is invalid"));

	const U8 bytes = entry->encoding == EMeshAttributeEncoding_Oct ? 4 : ETextureFormatId_texelBytes(entry->format);

	if(entry->offset > mesh->attributeLayout.stride || bytes > mesh->attributeLayout.stride - entry->offset)
		retError(clean, Error_invalidParameter(0, 0, "MeshFlat_computeNormals()::normal exceeds the attribute stride"));

	const U64 attributeBytes = (U64) mesh->vertexCount * mesh->attributeLayout.stride;

	if(Buffer_length(mesh->attributes) < attributeBytes || (attributeBytes && !mesh->attributes.ptr))
		retError(clean, Error_outOfBounds(
			0, attributeBytes, Buffer_length(mesh->attributes), "MeshFlat_computeNormals()::attributes is too short"
		));

	if(Buffer_isConstRef(mesh->attributes))
		retError(clean, Error_constData(0, 0, "MeshFlat_computeNormals()::mesh attributes are read only"));

	gotoIfError3(clean, ListF32_resize(&sums, (U64) mesh->vertexCount * 3, alloc, e_rr));

	//A degenerate triangle has no direction to contribute and its cross is the zero vector, so it is skipped
	// rather than summed: adding zero is the same answer, and skipping keeps a mesh of them from deciding a
	// vertex is unreachable when it is not.

	for(U64 t = 0; t < mesh->triangleCount; ++t) {

		U32 corners[3];
		const F32x4 n = MeshFlat_faceNormal(mesh, t, corners);

		if(F32x4_sqLen3(n) <= 0)
			continue;

		for(U8 c = 0; c < 3; ++c) {

			F32 *sum = sums.ptrNonConst + (U64) corners[c] * 3;
			F32x4_store3(sum, F32x4_add(F32x4_load3(sum), n));
		}
	}

	//A vertex no triangle with area touched keeps the placeholder Mesh_packNormal gives the zero vector, which
	// is what a reader writes for the same vertex.

	for(U64 v = 0; v < mesh->vertexCount; ++v) {

		U8 *record = mesh->attributes.ptrNonConst + v * mesh->attributeLayout.stride + entry->offset;
		const F32 *sum = sums.ptr + v * 3;

		if(entry->encoding == EMeshAttributeEncoding_Oct) {
			const U32 packed = Mesh_packNormal(sum);
			Buffer_memcpy(Buffer_createRef(record, sizeof(packed)), Buffer_createRefConst(&packed, sizeof(packed)));
			continue;
		}

		F32 unit[3] = { 0, 0, 1 };

		if(F32x4_sqLen3(F32x4_load3(sum)) > 0)
			F32x4_store3(unit, F32x4_normalize3(F32x4_load3(sum)));

		ETextureFormatId_encode(record, (ETextureFormatId) entry->format, unit, 3);
	}

clean:
	ListF32_free(&sums, alloc);
	return s_uccess;
}

//---------------------------------------------------------------- Tangents

//The entry a tangent pass reads one attribute through, or NULL after reporting why it is not usable: it must
// exist, carry the encoding the pass decodes and hold the channel count the pass reads. Each caller names the
// attribute and the refusal in its own strings, because the three attributes refuse different shapes.

static const MeshAttributeEntry *MeshFlat_attributeEntry(
	const MeshAttributeLayout *layout,
	EMeshAttribute attribute,
	U8 encoding,
	U8 minChannels,
	U8 maxChannels,
	const C8 *missing,
	U32 missingSubId,
	const C8 *invalid,
	U32 invalidSubId,
	Error *e_rr
) {

	Bool s_uccess = true;
	const MeshAttributeEntry *entry = MeshAttributeLayout_find(layout, attribute);

	if(!entry)
		retError(clean, Error_invalidState(missingSubId, missing));

	if (
		entry->encoding != encoding || !ETextureFormatId_canCodec((ETextureFormatId) entry->format) ||
		ETextureFormat_getChannels(ETextureFormatId_unpack[entry->format]) < minChannels ||
		ETextureFormat_getChannels(ETextureFormatId_unpack[entry->format]) > maxChannels
	)
		retError(clean, Error_invalidParameter(0, invalidSubId, invalid));

clean:
	return s_uccess ? entry : NULL;
}

//An entry's bytes must sit inside the record's stride: the pass reads and writes through the entry alone, and
// an entry that crosses the stride would reach into the next vertex's record.

static Bool MeshFlat_entryInStride(const MeshAttributeEntry *entry, U8 stride, U8 bytes) {
	return entry->offset <= stride && bytes <= stride - entry->offset;
}

//A normal as three floats, however its entry stores it: Oct is one packed word, Raw is the format's texel.

static F32x4 MeshFlat_normalAt(const MeshFlat *mesh, const MeshAttributeEntry *entry, U64 vertex) {

	const U8 *record = mesh->attributes.ptr + vertex * mesh->attributeLayout.stride + entry->offset;

	if(entry->encoding == EMeshAttributeEncoding_Oct) {
		U32 packed = 0;
		Buffer_memcpy(Buffer_createRef(&packed, sizeof(packed)), Buffer_createRefConst(record, sizeof(packed)));
		return F32x4_unpackOct32(packed);
	}

	F32 out[3] = { 0, 0, 0 };
	ETextureFormatId_decode(record, (ETextureFormatId) entry->format, out, 3);

	return F32x4_load3(out);
}

//A uv as two floats, decoded from the uv0 entry's format.

static void MeshFlat_uvAt(const MeshFlat *mesh, const MeshAttributeEntry *entry, U64 vertex, F32 *uv) {

	ETextureFormatId_decode(
		mesh->attributes.ptr + vertex * mesh->attributeLayout.stride + entry->offset,
		(ETextureFormatId) entry->format, uv, 2
	);
}

Bool MeshFlat_computeTangents(const MeshFlat *mesh, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	ListF32 tan = (ListF32) { 0 };
	ListF32 bitan = (ListF32) { 0 };

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_computeTangents()::mesh is required"));

	gotoIfError3(clean, MeshFlat_checkGeometry(mesh, e_rr));

	if(mesh->attributeLayout.entryCount > MeshAttributeLayout_maxEntries)
		retError(clean, Error_invalidParameter(0, 0, "MeshFlat_computeTangents()::attributeLayout is invalid"));

	//The normal accepts either encoding: Oct is one packed word whatever the format says, Raw is the format's
	// own texel. The uv0 and tangent entries are raw only, so both go through the shared entry helper.

	const MeshAttributeEntry *normal = MeshAttributeLayout_find(&mesh->attributeLayout, EMeshAttribute_Normal);

	if(!normal)
		retError(clean, Error_invalidState(0, "MeshFlat_computeTangents()::mesh has no normal attribute"));

	if (
		normal->encoding >= EMeshAttributeEncoding_Count ||
		(normal->encoding == EMeshAttributeEncoding_Raw && !ETextureFormatId_canCodec((ETextureFormatId) normal->format))
	)
		retError(clean, Error_invalidParameter(0, 3, "MeshFlat_computeTangents()::normal encoding is invalid"));

	const MeshAttributeEntry *uv0 = MeshFlat_attributeEntry(
		&mesh->attributeLayout, EMeshAttribute_Uv0, EMeshAttributeEncoding_Raw, 2, 4,
		"MeshFlat_computeTangents()::mesh has no uv0 attribute", 1,
		"MeshFlat_computeTangents()::uv0 needs a raw two channel format", 2, e_rr
	);

	const MeshAttributeEntry *tangent = MeshFlat_attributeEntry(
		&mesh->attributeLayout, EMeshAttribute_Tangent, EMeshAttributeEncoding_Raw, 4, 4,
		"MeshFlat_computeTangents()::mesh has no tangent attribute", 2,
		"MeshFlat_computeTangents()::tangent needs a raw four channel format, w holds the bitangent sign", 1, e_rr
	);

	if(!uv0 || !tangent) {
		s_uccess = false;
		goto clean;
	}

	const U8 normalBytes =
		normal->encoding == EMeshAttributeEncoding_Oct ? 4 : ETextureFormatId_texelBytes((ETextureFormatId) normal->format);
	const U8 uv0Bytes = ETextureFormatId_texelBytes((ETextureFormatId) uv0->format);
	const U8 tangentBytes = ETextureFormatId_texelBytes((ETextureFormatId) tangent->format);

	if (
		!MeshFlat_entryInStride(normal, mesh->attributeLayout.stride, normalBytes) ||
		!MeshFlat_entryInStride(uv0, mesh->attributeLayout.stride, uv0Bytes) ||
		!MeshFlat_entryInStride(tangent, mesh->attributeLayout.stride, tangentBytes)
	)
		retError(clean, Error_invalidParameter(
			0, 4, "MeshFlat_computeTangents()::an attribute exceeds the attribute stride"
		));

	const U64 attributeBytes = (U64) mesh->vertexCount * mesh->attributeLayout.stride;

	if(Buffer_length(mesh->attributes) < attributeBytes || (attributeBytes && !mesh->attributes.ptr))
		retError(clean, Error_outOfBounds(
			0, attributeBytes, Buffer_length(mesh->attributes), "MeshFlat_computeTangents()::attributes is too short"
		));

	if(Buffer_isConstRef(mesh->attributes))
		retError(clean, Error_constData(0, 0, "MeshFlat_computeTangents()::mesh attributes are read only"));

	gotoIfError3(clean, ListF32_resize(&tan, (U64) mesh->vertexCount * 3, alloc, e_rr));
	gotoIfError3(clean, ListF32_resize(&bitan, (U64) mesh->vertexCount * 3, alloc, e_rr));

	//Per triangle: the position edges in uv space, and the two edge vectors that solve s and t against them.
	//Dividing by r is the weighting, so a triangle's contribution scales with its uv area; a triangle with no
	// uv area has nothing to contribute and is skipped rather than summed as a zero.

	for(U64 tri = 0; tri < mesh->triangleCount; ++tri) {

		U32 corners[3];
		F32x4 p[3];
		F32 uv[3][2];

		for(U8 c = 0; c < 3; ++c) {
			corners[c] = MeshFlat_index(mesh, tri * 3 + c);
			p[c] = MeshFlat_position(mesh, corners[c]);
			MeshFlat_uvAt(mesh, uv0, corners[c], uv[c]);
		}

		const F32x4 e1 = F32x4_sub(p[1], p[0]);
		const F32x4 e2 = F32x4_sub(p[2], p[0]);
		const F32 du1 = uv[1][0] - uv[0][0], dv1 = uv[1][1] - uv[0][1];
		const F32 du2 = uv[2][0] - uv[0][0], dv2 = uv[2][1] - uv[0][1];
		const F32 r = du1 * dv2 - du2 * dv1;

		if(r == 0)
			continue;

		const F32x4 s = F32x4_div(
			F32x4_sub(F32x4_mul(e1, F32x4_xxxx4(dv2)), F32x4_mul(e2, F32x4_xxxx4(dv1))), F32x4_xxxx4(r)
		);

		const F32x4 b = F32x4_div(
			F32x4_sub(F32x4_mul(e2, F32x4_xxxx4(du1)), F32x4_mul(e1, F32x4_xxxx4(du2))), F32x4_xxxx4(r)
		);

		for(U8 c = 0; c < 3; ++c) {

			F32 *tanSum = tan.ptrNonConst + (U64) corners[c] * 3;
			F32x4_store3(tanSum, F32x4_add(F32x4_load3(tanSum), s));

			F32 *bitanSum = bitan.ptrNonConst + (U64) corners[c] * 3;
			F32x4_store3(bitanSum, F32x4_add(F32x4_load3(bitanSum), b));
		}
	}

	//Per vertex: orthogonalize the summed tangent against the normal, then write it with the bitangent's sign
	// in w. The sign comes from the UN-orthogonalized sums, as in Lengyel: the handedness of the uv map does
	// not depend on the vertex normal.

	for(U64 v = 0; v < mesh->vertexCount; ++v) {

		const F32x4 n = MeshFlat_normalAt(mesh, normal, v);
		const F32x4 s = F32x4_load3(tan.ptr + v * 3);
		const F32x4 o = F32x4_sub(s, F32x4_mul(n, F32x4_xxxx4(F32x4_dot3(n, s))));

		F32x4 out = o;
		F32 w = 1;

		if(F32x4_sqLen3(o) > 0) {
			out = F32x4_normalize3(o);
			w = F32x4_dot3(F32x4_cross3(n, s), F32x4_load3(bitan.ptr + v * 3)) < 0 ? -1 : 1;
		}
		else {

			//No triangle with uv area touched this vertex, or its uv derivative is parallel to the normal:
			//any vector perpendicular to the normal will do, so take the cross with an axis that is not it.

			const F32x4 a = F32_abs(F32x4_y(n)) < 0.999f ? F32x4_create3(0, 1, 0) : F32x4_create3(0, 0, 1);
			out = F32x4_normalize3(F32x4_cross3(a, n));
		}

		const F32 xyzw[4] = { F32x4_x(out), F32x4_y(out), F32x4_z(out), w };

		ETextureFormatId_encode(
			mesh->attributes.ptrNonConst + v * mesh->attributeLayout.stride + tangent->offset,
			(ETextureFormatId) tangent->format, xyzw, 4
		);
	}

clean:
	ListF32_free(&tan, alloc);
	ListF32_free(&bitan, alloc);
	return s_uccess;
}

//---------------------------------------------------------------- Triangle words

Bool MeshFlat_computeWords(const MeshFlat *mesh, U32 material, Error *e_rr) {

	Bool s_uccess = true;

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_computeWords()::mesh is required"));

	gotoIfError3(clean, MeshFlat_checkGeometry(mesh, e_rr));

	if(material >= MeshTriangle_maxMaterials)
		retError(clean, Error_outOfBounds(
			1, material, MeshTriangle_maxMaterials, "MeshFlat_computeWords()::material past what a word holds"
		));

	if (
		Buffer_length(mesh->triangles) < (U64) mesh->triangleCount * sizeof(U32) ||
		(mesh->triangleCount && !mesh->triangles.ptr)
	)
		retError(clean, Error_outOfBounds(
			0, Buffer_length(mesh->triangles), (U64) mesh->triangleCount * sizeof(U32),
			"MeshFlat_computeWords()::mesh has no triangle stream to write"
		));

	if(Buffer_isConstRef(mesh->triangles))
		retError(clean, Error_constData(0, 0, "MeshFlat_computeWords()::mesh triangles are read only"));

	for(U64 t = 0; t < mesh->triangleCount; ++t) {

		U32 corners[3];
		const F32x4 n = MeshFlat_faceNormal(mesh, t, corners);
		const F32 len2 = F32x4_sqLen3(n);

		//A degenerate triangle uses the +z normal; material bits are independent of the normal encoding.

		const U32 oct = len2 > 0 ? U32_packOct18(F32x4_normalize3(n)) : U32_packOct18(F32x4_create3(0, 0, 1));
		const U32 word = MeshTriangle_pack(oct, material);

		Buffer_memcpy(
			Buffer_createRef(mesh->triangles.ptrNonConst + t * sizeof(word), sizeof(word)),
			Buffer_createRefConst(&word, sizeof(word))
		);
	}

clean:
	return s_uccess;
}
