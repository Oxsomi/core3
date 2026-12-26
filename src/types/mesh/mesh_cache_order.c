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

//types/mesh/mesh_cache_order.c
//The passes that reorder a finished flat mesh: cache order, fetch renumbering, and the cache simulation.

#include "mesh_internal.h"
#include "types/container/buffer.h"
#include "types/container/list_basic_types.h"
#include "types/base/allocator.h"
#include "types/base/error.h"

static const U32 MeshCacheOrder_defaultCacheSize = 16;
static const U32 MeshCacheOrder_candidateLimit = 16;

static Bool MeshCacheOrder_checkTriangles(const MeshFlat *mesh, Error *e_rr) {

	Bool s_uccess = true;

	const U64 triangleBytes = (U64) mesh->triangleCount * sizeof(U32);

	if(Buffer_length(mesh->triangles) && (Buffer_length(mesh->triangles) < triangleBytes || !mesh->triangles.ptr))
		retError(clean, Error_outOfBounds(
			0, triangleBytes, Buffer_length(mesh->triangles), "MeshCacheOrder_checkTriangles()::triangles"
		));

clean:
	return s_uccess;
}

static U32 MeshCacheOrder_word(const MeshFlat *mesh, U64 at) {
	return Buffer_readU32(mesh->triangles, at * sizeof(U32), NULL, NULL);
}

//---------------------------------------------------------------- Cache order

typedef struct MeshCacheOrder {

	ListU32 listStart;
	ListU32 triList;
	ListU32 next;
	ListF32 cacheScore;
	ListU32 remaining;
	ListU32 lru;
	ListU32 lruPos;               //LRU position of each vertex, U32_MAX when it is not in the cache
	ListU32 inv;

	U32 cacheSize;
	U32 lruCount;

} MeshCacheOrder;

static void MeshCacheOrder_free(MeshCacheOrder *o, const Allocator *alloc) {

	ListU32_free(&o->listStart, alloc);
	ListU32_free(&o->triList, alloc);
	ListU32_free(&o->next, alloc);
	ListF32_free(&o->cacheScore, alloc);
	ListU32_free(&o->remaining, alloc);
	ListU32_free(&o->lru, alloc);
	ListU32_free(&o->lruPos, alloc);
	ListU32_free(&o->inv, alloc);
}

static inline Bool MeshCacheOrder_fetch(ListU32 *stamp, U32 *fetchCounter, U32 cacheSize, U32 v) {

	if(stamp->ptr[v] && *fetchCounter - stamp->ptr[v] < cacheSize)
		return false;

	stamp->ptrNonConst[v] = ++*fetchCounter;
	return true;
}

static F32 MeshCacheOrder_vertexScore(const MeshCacheOrder *o, U32 v) {

	if(!o->remaining.ptr[v])
		return -1;

	F32 score = 2.0f / F32_sqrt((F32) o->remaining.ptr[v]);
	const U32 pos = o->lruPos.ptr[v];

	if(pos < o->cacheSize)
		score += o->cacheScore.ptr[pos];

	return score;
}

//One entry, so a corner that is already in the cache keeps one slot.

static void MeshCacheOrder_promote(MeshCacheOrder *o, U32 v) {

	const U32 pos = o->lruPos.ptr[v];

	const U32 shift = pos == U32_MAX ? o->lruCount : pos;

	if(pos == U32_MAX)
		++o->lruCount;

	for(U32 p = shift; p > 0; --p) {
		const U32 moved = o->lru.ptr[p - 1];
		o->lru.ptrNonConst[p] = moved;
		o->lruPos.ptrNonConst[moved] = p;
	}

	o->lru.ptrNonConst[0] = v;
	o->lruPos.ptrNonConst[v] = 0;
}

static Bool MeshCacheOrder_create(
	const MeshFlat *mesh,
	U32 cacheSize,
	const Allocator *alloc,
	MeshCacheOrder *o,
	Error *e_rr
) {

	Bool s_uccess = true;

	*o = (MeshCacheOrder) { 0 };

	o->cacheSize = cacheSize < mesh->vertexCount ? cacheSize : mesh->vertexCount;

	const U64 cornerCount = (U64) mesh->triangleCount * 3;

	gotoIfError3(clean, ListU32_createRepeated((U64) mesh->vertexCount + 1, 0, alloc, &o->listStart, e_rr));
	gotoIfError3(clean, ListU32_createRepeated(mesh->vertexCount, 0, alloc, &o->remaining, e_rr));
	gotoIfError3(clean, ListU32_createRepeated(mesh->vertexCount, U32_MAX, alloc, &o->lruPos, e_rr));
	gotoIfError3(clean, ListF32_createUninitialized(o->cacheSize, alloc, &o->cacheScore, e_rr));
	gotoIfError3(clean, ListU32_createUninitialized(mesh->vertexCount, alloc, &o->next, e_rr));
	gotoIfError3(clean, ListU32_createUninitialized(cornerCount, alloc, &o->triList, e_rr));
	gotoIfError3(clean, ListU32_createUninitialized((U64) o->cacheSize + 3, alloc, &o->lru, e_rr));
	gotoIfError3(clean, ListU32_createRepeated(mesh->triangleCount, U32_MAX, alloc, &o->inv, e_rr));

	for(U64 i = 0; i < cornerCount; ++i) {
		const U32 v = MeshFlat_index(mesh, i);
		++o->listStart.ptrNonConst[v];
		++o->remaining.ptrNonConst[v];
	}

	for(U32 v = 1; v < mesh->vertexCount; ++v)
		o->listStart.ptrNonConst[v] += o->listStart.ptrNonConst[v - 1];

	o->listStart.ptrNonConst[mesh->vertexCount] = (U32) cornerCount;

	for(U64 i = cornerCount; i > 0; --i) {
		const U32 v = MeshFlat_index(mesh, i - 1);
		o->triList.ptrNonConst[--o->listStart.ptrNonConst[v]] = (U32) ((i - 1) / 3);
	}

	Buffer_memcpy(
		Buffer_createRef(o->next.ptrNonConst, (U64) mesh->vertexCount * sizeof(U32)),
		Buffer_createRefConst(o->listStart.ptr, (U64) mesh->vertexCount * sizeof(U32))
	);

	for(U32 p = 0; p < o->cacheSize; ++p) {

		F32 term = 0.75f;

		if(p >= 3u && o->cacheSize > 3u)
			term = F32_pow(1.0f - (F32) (p - 3u) / (F32) (o->cacheSize - 3u), 1.5f);

		o->cacheScore.ptrNonConst[p] = term;
	}

clean:

	return s_uccess;
}

//Scan a bounded prefix per cached vertex. Advancing next visits each emitted corner only once.

static void MeshCacheOrder_run(const MeshFlat *mesh, MeshCacheOrder *o, U64 runStart, U64 runEnd) {

	U64 cursor = runStart;

	for(U64 out = runStart; out < runEnd; ++out) {

		U64 best = runEnd;
		F32 bestScore = 0;

		for(U32 i = 0; i < o->lruCount; ++i) {

			const U32 v = o->lru.ptr[i];
			const U32 start = o->next.ptr[v];
			const U32 end = o->listStart.ptr[v + 1];

			for(U32 p = start; p < end && p - start < MeshCacheOrder_candidateLimit; ++p) {

				const U32 t = o->triList.ptr[p];

				if(t >= runEnd)
					break;

				if(o->inv.ptr[t] != U32_MAX)
					continue;

				F32 score = 0;

				for(U8 c = 0; c < 3; ++c)
					score += MeshCacheOrder_vertexScore(o, MeshFlat_index(mesh, (U64) t * 3 + c));

				if(score > bestScore || (score == bestScore && (U64) t < best)) {
					bestScore = score;
					best = t;
				}
			}
		}

		if(best == runEnd) {
			while(o->inv.ptr[cursor] != U32_MAX)
				++cursor;
			best = cursor;
		}

		o->inv.ptrNonConst[best] = (U32) out;

		for(U32 c = 3; c > 0; --c)
			MeshCacheOrder_promote(o, MeshFlat_index(mesh, best * 3 + (c - 1)));

		while(o->lruCount > o->cacheSize) {
			--o->lruCount;
			o->lruPos.ptrNonConst[o->lru.ptr[o->lruCount]] = U32_MAX;
		}

		for(U8 c = 0; c < 3; ++c) {

			const U32 v = MeshFlat_index(mesh, best * 3 + c);

			--o->remaining.ptrNonConst[v];

			U32 p = o->next.ptr[v];
			const U32 end = o->listStart.ptr[v + 1];

			while(p < end && o->inv.ptr[o->triList.ptr[p]] != U32_MAX)
				++p;

			o->next.ptrNonConst[v] = p;
		}
	}
}

//Both streams scatter to their new slots; a second stream of length 0 is no stream at all.

static Bool MeshCacheOrder_scatter(
	Buffer first,
	U64 firstRecord,
	Buffer second,
	U64 secondRecord,
	const ListU32 *dest,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	Buffer firstCopy = (Buffer) { 0 };
	Buffer secondCopy = (Buffer) { 0 };

	const U64 count = dest->length;
	Buffer_setLength(&first, count * firstRecord);
	if(Buffer_length(second))
		Buffer_setLength(&second, count * secondRecord);

	gotoIfError3(clean, Buffer_createCopy(first, alloc, &firstCopy, e_rr));

	if(Buffer_length(second))
		gotoIfError3(clean, Buffer_createCopy(second, alloc, &secondCopy, e_rr));

	for(U64 i = 0; i < count; ++i)
		Buffer_memcpy(
			Buffer_createRef(first.ptrNonConst + (U64) dest->ptr[i] * firstRecord, firstRecord),
			Buffer_createRefConst(firstCopy.ptr + i * firstRecord, firstRecord)
		);

	if(!Buffer_length(second))
		goto clean;

	for(U64 i = 0; i < count; ++i)
		Buffer_memcpy(
			Buffer_createRef(second.ptrNonConst + (U64) dest->ptr[i] * secondRecord, secondRecord),
			Buffer_createRefConst(secondCopy.ptr + i * secondRecord, secondRecord)
		);

clean:
	Buffer_free(&firstCopy, alloc);
	Buffer_free(&secondCopy, alloc);
	return s_uccess;
}

Bool MeshFlat_optimizeVertexCache(const MeshFlat *mesh, U32 cacheSize, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	MeshCacheOrder o = (MeshCacheOrder) { 0 };

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_optimizeVertexCache()::mesh is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(2, "MeshFlat_optimizeVertexCache()::alloc is required"));

	if((U64) mesh->triangleCount * 3 > U32_MAX)
		retError(clean, Error_outOfBounds(
			0, (U64) mesh->triangleCount * 3, U32_MAX, "MeshFlat_optimizeVertexCache()::triangleCount is too large"
		));

	if(mesh->vertexCount == U32_MAX)
		retError(clean, Error_outOfBounds(
			0, mesh->vertexCount, U32_MAX - 1, "MeshFlat_optimizeVertexCache()::vertexCount is too large"
		));

	gotoIfError3(clean, MeshFlat_checkGeometry(mesh, e_rr));

	gotoIfError3(clean, MeshCacheOrder_checkTriangles(mesh, e_rr));

	if(mesh->triangleCount == 0)
		goto clean;

	if(Buffer_isConstRef(mesh->indices))
		retError(clean, Error_constData(0, 0, "MeshFlat_optimizeVertexCache()::mesh indices are read only"));

	if(Buffer_length(mesh->triangles) && Buffer_isConstRef(mesh->triangles))
		retError(clean, Error_constData(0, 2, "MeshFlat_optimizeVertexCache()::mesh triangles are read only"));

	if(cacheSize == 0)
		cacheSize = MeshCacheOrder_defaultCacheSize;

	gotoIfError3(clean, MeshCacheOrder_create(mesh, cacheSize, alloc, &o, e_rr));

	U64 runStart = 0;

	while(runStart < mesh->triangleCount) {

		U64 runEnd = runStart + 1;

		if(Buffer_length(mesh->triangles)) {

			const U32 material = MeshTriangle_material(MeshCacheOrder_word(mesh, runStart));

			while(runEnd < mesh->triangleCount) {
				if(MeshTriangle_material(MeshCacheOrder_word(mesh, runEnd)) != material)
					break;
				++runEnd;
			}
		}

		else runEnd = mesh->triangleCount;

		MeshCacheOrder_run(mesh, &o, runStart, runEnd);
		runStart = runEnd;
	}

	const U64 triangleRecord = (mesh->narrowIndices ? sizeof(U16) : sizeof(U32)) * 3;

	gotoIfError3(clean, MeshCacheOrder_scatter(
		mesh->indices,
		triangleRecord,
		mesh->triangles,
		sizeof(U32),
		&o.inv,
		alloc,
		e_rr
	));

clean:
	MeshCacheOrder_free(&o, alloc);
	return s_uccess;
}

//---------------------------------------------------------------- Vertex fetch

static Bool MeshCacheOrder_checkAttributes(const MeshFlat *mesh, Error *e_rr) {

	Bool s_uccess = true;

	if(mesh->attributeLayout.entryCount > MeshAttributeLayout_maxEntries)
		retError(clean, Error_invalidParameter(0, 0, "MeshCacheOrder_checkAttributes()::attributeLayout is invalid"));

	if(!Buffer_length(mesh->attributes))
		goto clean;

	if(!mesh->attributeLayout.stride || !mesh->attributeLayout.entryCount)
		retError(clean, Error_invalidParameter(0, 1, "MeshCacheOrder_checkAttributes()::attributes need a layout"));

	const MeshAttributeLayout *layout = &mesh->attributeLayout;

	for(U8 i = 0; i < layout->entryCount; ++i) {

		const MeshAttributeEntry *entry = layout->entries + i;

		if (
			entry->attribute >= EMeshAttribute_Count || entry->encoding >= EMeshAttributeEncoding_Count ||
			!ETextureFormatId_canCodec((ETextureFormatId) entry->format)
		)
			retError(clean, Error_invalidParameter(0, 2, "MeshCacheOrder_checkAttributes()::entry is invalid"));

		const U8 bytes = entry->encoding == EMeshAttributeEncoding_Oct ? 4 : ETextureFormatId_texelBytes(entry->format);

		if(entry->offset > layout->stride || bytes > layout->stride - entry->offset)
			retError(clean, Error_invalidParameter(0, 3, "MeshCacheOrder_checkAttributes()::entry exceeds stride"));
	}

	const U64 attributeBytes = (U64) mesh->vertexCount * mesh->attributeLayout.stride;

	if(Buffer_length(mesh->attributes) < attributeBytes || !mesh->attributes.ptr)
		retError(clean, Error_outOfBounds(
			0, attributeBytes, Buffer_length(mesh->attributes), "MeshCacheOrder_checkAttributes()::attributes"
		));

clean:
	return s_uccess;
}

Bool MeshFlat_optimizeVertexFetch(const MeshFlat *mesh, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	ListU32 newId = (ListU32) { 0 };

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_optimizeVertexFetch()::mesh is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(1, "MeshFlat_optimizeVertexFetch()::alloc is required"));

	gotoIfError3(clean, MeshFlat_checkGeometry(mesh, e_rr));
	gotoIfError3(clean, MeshCacheOrder_checkAttributes(mesh, e_rr));

	if(mesh->triangleCount == 0)
		goto clean;

	if(Buffer_isConstRef(mesh->positions))
		retError(clean, Error_constData(0, 1, "MeshFlat_optimizeVertexFetch()::mesh positions are read only"));

	if(Buffer_isConstRef(mesh->indices))
		retError(clean, Error_constData(0, 0, "MeshFlat_optimizeVertexFetch()::mesh indices are read only"));

	const U64 attributeRecord = mesh->attributeLayout.stride;
	const Bool hasAttributes = Buffer_length(mesh->attributes) != 0;

	if(hasAttributes && Buffer_isConstRef(mesh->attributes))
		retError(clean, Error_constData(0, 3, "MeshFlat_optimizeVertexFetch()::mesh attributes are read only"));

	gotoIfError3(clean, ListU32_createRepeated(mesh->vertexCount, U32_MAX, alloc, &newId, e_rr));

	U32 used = 0;

	for(U64 i = 0; i < (U64) mesh->triangleCount * 3; ++i) {
		const U32 v = MeshFlat_index(mesh, i);

		if(newId.ptr[v] == U32_MAX)
			newId.ptrNonConst[v] = used++;
	}

	for(U32 v = 0; v < mesh->vertexCount; ++v)
		if(newId.ptr[v] == U32_MAX)
			newId.ptrNonConst[v] = used++;

	gotoIfError3(clean, MeshCacheOrder_scatter(
		mesh->positions,
		ETextureFormatId_texelBytes((ETextureFormatId) mesh->positionFormat),
		hasAttributes ? mesh->attributes : Buffer_createNull(),
		hasAttributes ? attributeRecord : 0,
		&newId,
		alloc,
		e_rr
	));

	const U8 indexBytes = mesh->narrowIndices ? 2 : 4;

	for(U64 i = 0; i < (U64) mesh->triangleCount * 3; ++i) {

		const U32 next = newId.ptr[MeshFlat_index(mesh, i)];

		Buffer_memcpy(
			Buffer_createRef(mesh->indices.ptrNonConst + i * indexBytes, indexBytes),
			Buffer_createRefConst(&next, indexBytes)
		);
	}

clean:
	ListU32_free(&newId, alloc);
	return s_uccess;
}

//---------------------------------------------------------------- Simulation

Bool MeshFlat_simulateCache(
	const MeshFlat *mesh,
	U32 cacheSize,
	const Allocator *alloc,
	F32 *acmr,
	Error *e_rr
) {

	Bool s_uccess = true;
	ListU32 stamp = (ListU32) { 0 };

	if(!mesh)
		retError(clean, Error_nullPointer(0, "MeshFlat_simulateCache()::mesh is required"));

	if(!alloc)
		retError(clean, Error_nullPointer(2, "MeshFlat_simulateCache()::alloc is required"));

	if(!acmr)
		retError(clean, Error_nullPointer(3, "MeshFlat_simulateCache()::acmr is required"));

	if((U64) mesh->triangleCount * 3 > U32_MAX)
		retError(clean, Error_outOfBounds(
			0, (U64) mesh->triangleCount * 3, U32_MAX, "MeshFlat_simulateCache()::triangleCount is too large"
		));

	if(mesh->vertexCount == U32_MAX)
		retError(clean, Error_outOfBounds(
			0, mesh->vertexCount, U32_MAX - 1, "MeshFlat_simulateCache()::vertexCount is too large"
		));

	gotoIfError3(clean, MeshFlat_checkGeometry(mesh, e_rr));

	if(mesh->triangleCount == 0) {
		*acmr = 0;
		goto clean;
	}

	if(cacheSize == 0)
		cacheSize = MeshCacheOrder_defaultCacheSize;

	gotoIfError3(clean, ListU32_createRepeated(mesh->vertexCount, 0, alloc, &stamp, e_rr));

	U32 fetchCounter = 0;
	U64 misses = 0;

	for(U64 i = 0; i < (U64) mesh->triangleCount * 3; ++i)
		misses += MeshCacheOrder_fetch(&stamp, &fetchCounter, cacheSize, MeshFlat_index(mesh, i));

	*acmr = (F32) misses / (F32) mesh->triangleCount;

clean:
	ListU32_free(&stamp, alloc);
	return s_uccess;
}
