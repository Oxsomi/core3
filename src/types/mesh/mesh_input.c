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

//types/mesh/mesh_input.c

#include "mesh_input.h"
#include "types/container/buffer.h"
#include "types/container/container_types.h"
#include "types/container/ref_ptr.h"
#include "types/math/vec4f.h"
#include "types/math/pack.h"
#include "types/math/flp.h"
#include "types/base/allocator.h"
#include "types/base/error.h"

//A cursor per stream, since the three are walked in parallel and one cache would thrash between them.

static Bool MeshInputReader_open(
	StreamRef *stream, U64 base, U64 needed, U8 which, const Allocator *alloc, StreamCursor *cursor, Error *e_rr
) {

	Bool s_uccess = true;

	if(!stream)
		retError(clean, Error_nullPointer(which, "MeshInputReader_create()::input stream is required"));

	if(!stream->refPtrType || stream->refPtrType->typeId != (TypeId) EContainerTypeId_Stream)
		retError(clean, Error_invalidParameter(which, 0, "MeshInputReader_create()::input stream must be a StreamRef"));

	const OxStream *s = RefPtr_data(stream, OxStream);

	if(!s->read)
		retError(clean, Error_unsupportedOperation(which, "MeshInputReader_create()::input stream is not readable"));

	if(base > s->size || s->size - base < needed)
		retError(clean, Error_outOfBounds(
			which, base + needed, s->size, "MeshInputReader_create()::input stream is shorter than MeshInfo names"
		));

	gotoIfError3(clean, StreamCursor_create(stream, 0, false, alloc, cursor, e_rr));

clean:
	return s_uccess;
}

Bool MeshInputReader_create(
	const MeshInput *input,
	const MeshInfo *info,
	EMeshFlags layout,
	const Allocator *alloc,
	MeshInputReader *reader,
	Error *e_rr
) {

	Bool s_uccess = true;
	MeshInputReader local = (MeshInputReader) { 0 };

	if(!input || !info || !reader)
		retError(clean, Error_nullPointer(0, "MeshInputReader_create()::input, info and reader are required"));

	if(info->indexCount % 3)
		retError(clean, Error_invalidParameter(1, 0, "MeshInputReader_create()::info->indexCount must be a multiple of 3"));

	local = (MeshInputReader) {

		.alloc = alloc,

		.positionBase = input->positionOffset,
		.attributeBase = input->attributeOffset,
		.indexBase = input->indexOffset,

		.vertexCount = info->vertexCount,
		.indexCount = info->indexCount,

		.attributeLayout = MeshAttributeLayout_fromFlags(layout),
		.hasAttributes = input->attributes != NULL,
		.quantized = !!(layout & EMeshFlags_QuantizePositions)
	};

	local.positionStride = local.quantized ? (U8) (sizeof(I16) * 4) : (U8) (sizeof(F32) * 3);
	local.attributeStride = local.attributeLayout.stride;
	local.indexStride = (layout & EMeshFlags_NarrowIndices) ? (U8) sizeof(U16) : (U8) sizeof(U32);

	//The bounds are the space a quantized position lives in, so they are decoded once here rather than per vertex;
	// halving each endpoint first avoids overflowing aabbMax - aabbMin on wide finite bounds.

	const F32x4 half = F32x4_xxxx4(0.5f);
	const F32x4 halfMin = F32x4_mul(info->aabbMin, half);
	const F32x4 halfMax = F32x4_mul(info->aabbMax, half);
	local.halfExtent = F32x4_sub(halfMax, halfMin);
	local.center = F32x4_add(halfMax, halfMin);

	gotoIfError3(clean, MeshInputReader_open(
		input->positions, local.positionBase, (U64) info->vertexCount * local.positionStride, 0, alloc,
		&local.positions, e_rr
	));

	gotoIfError3(clean, MeshInputReader_open(
		input->indices, local.indexBase, (U64) info->indexCount * local.indexStride, 2, alloc,
		&local.indices, e_rr
	));

	if(local.hasAttributes)
		gotoIfError3(clean, MeshInputReader_open(
			input->attributes, local.attributeBase, (U64) info->vertexCount * local.attributeStride, 1, alloc,
			&local.attributes, e_rr
		));

	*reader = local;

clean:

	if(!s_uccess)
		MeshInputReader_free(&local);

	return s_uccess;
}

void MeshInputReader_free(MeshInputReader *reader) {

	if(!reader)
		return;

	StreamCursor_close(&reader->positions, reader->alloc);
	StreamCursor_close(&reader->attributes, reader->alloc);
	StreamCursor_close(&reader->indices, reader->alloc);

	*reader = (MeshInputReader) { 0 };
}

Bool MeshInputReader_vertex(MeshInputReader *reader, U32 i, F32 position[3], F32 normal[3], F32 uv[2], Error *e_rr) {

	Bool s_uccess = true;

	if(!reader || !position)
		retError(clean, Error_nullPointer(0, "MeshInputReader_vertex()::reader and position are required"));

	if(i >= reader->vertexCount)
		retError(clean, Error_outOfBounds(1, i, reader->vertexCount, "MeshInputReader_vertex()::i out of bounds"));

	if(reader->quantized) {

		I16 q[4] = { 0, 0, 0, 0 };

		gotoIfError3(clean, StreamCursor_read(
			&reader->positions, Buffer_createRef(q, sizeof(q)),
			reader->positionBase + (U64) i * reader->positionStride, 0, sizeof(q), false, reader->alloc, e_rr
		));

		const F32x4 snorm = F32x4_max(
			F32x4_div(F32x4_create3((F32) q[0], (F32) q[1], (F32) q[2]), F32x4_xxxx4(32767.f)),
			F32x4_negOne()
		);

		F32x4_store3(position, F32x4_add(reader->center, F32x4_mul(snorm, reader->halfExtent)));
	}

	else gotoIfError3(clean, StreamCursor_read(
		&reader->positions, Buffer_createRef(position, sizeof(F32) * 3),
		reader->positionBase + (U64) i * reader->positionStride, 0, sizeof(F32) * 3, false, reader->alloc, e_rr
	));

	if(!reader->hasAttributes)
		goto clean;

	//The record comes in as bytes and the layout says what is where, so no struct is reinterpreted as another
	//and an attribute the layout does not name simply never gets read.

	U8 record[MeshAttributeLayout_maxEntries * 8] = { 0 };

	gotoIfError3(clean, StreamCursor_read(
		&reader->attributes, Buffer_createRef(record, reader->attributeStride),
		reader->attributeBase + (U64) i * reader->attributeStride, 0, reader->attributeStride, false,
		reader->alloc, e_rr
	));

	if(normal) {

		const MeshAttributeEntry *ch = MeshAttributeLayout_find(&reader->attributeLayout, EMeshAttribute_Normal);

		normal[0] = normal[1] = normal[2] = 0;

		if(ch && ch->encoding == EMeshAttributeEncoding_Oct) {

			U32 packed = 0;

			Buffer_memcpy(
				Buffer_createRef(&packed, sizeof(packed)),
				Buffer_createRefConst(record + ch->offset, sizeof(packed))
			);

			F32x4_store3(normal, F32x4_unpackOct32(packed));
		}

		else if(ch) ETextureFormatId_decode(record + ch->offset, ch->format, normal, 3);
	}

	if(uv) {

		const MeshAttributeEntry *ch = MeshAttributeLayout_find(&reader->attributeLayout, EMeshAttribute_Uv0);

		uv[0] = uv[1] = 0;

		if(ch)
			ETextureFormatId_decode(record + ch->offset, ch->format, uv, 2);
	}

clean:
	return s_uccess;
}

Bool MeshInputReader_triangle(MeshInputReader *reader, U32 t, U32 indices[3], Error *e_rr) {

	Bool s_uccess = true;

	if(!reader || !indices)
		retError(clean, Error_nullPointer(0, "MeshInputReader_triangle()::reader and indices are required"));

	if((U64) t * 3 + 3 > reader->indexCount)
		retError(clean, Error_outOfBounds(1, t, reader->indexCount / 3, "MeshInputReader_triangle()::t out of bounds"));

	const U64 off = reader->indexBase + (U64) t * 3 * reader->indexStride;

	if(reader->indexStride == sizeof(U16)) {

		U16 narrow[3] = { 0, 0, 0 };

		gotoIfError3(clean, StreamCursor_read(
			&reader->indices, Buffer_createRef(narrow, sizeof(narrow)), off, 0, sizeof(narrow), false,
			reader->alloc, e_rr
		));

		for(U8 c = 0; c < 3; ++c)
			indices[c] = narrow[c];
	}

	else gotoIfError3(clean, StreamCursor_read(
		&reader->indices, Buffer_createRef(indices, sizeof(U32) * 3), off, 0, sizeof(U32) * 3, false,
		reader->alloc, e_rr
	));

	for(U8 c = 0; c < 3; ++c)
		if(indices[c] >= reader->vertexCount)
			retError(clean, Error_outOfBounds(
				1, indices[c], reader->vertexCount, "MeshInputReader_triangle() an index names no vertex"
			));

clean:
	return s_uccess;
}
