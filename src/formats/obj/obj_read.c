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

//formats/obj/obj_read.c

#include "mesh_internal.h"
#include "formats/obj/obj_file.h"
#include "formats/obj/mtl_file.h"
#include "types/container/list_impl.h"
#include "types/container/hash_set_impl.h"
#include "types/container/buffer.h"
#include "types/container/string.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/base/c8.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"

//A corner is a position, uv and normal index, 1 based the way the file counts and 0 where the corner named none.
//The set holds each distinct corner once, appended on first sight, so its list is indexed by output vertex.

typedef struct ObjCorner {
	U32 v, vt, vn;
} ObjCorner;

TList(ObjCorner);
THashSet(ObjCorner);
TListImpl(ObjCorner);

static U64 ObjCorner_hash(const void *key, U64 seed, void *context) {

	(void) context;

	const ObjCorner *corner = (const ObjCorner*) key;
	const U64 hash = Buffer_fnv1a64Single(corner->v | ((U64) corner->vt << 32), seed ^ Buffer_fnv1a64Offset);

	return Buffer_fnv1a64Single(corner->vn, hash);
}

static ECompareResult ObjCorner_compare(const void *a, const void *b, void *context) {

	(void) context;

	const ObjCorner *x = (const ObjCorner*) a, *y = (const ObjCorner*) b;
	return x->v == y->v && x->vt == y->vt && x->vn == y->vn ? ECompareResult_Eq : ECompareResult_Lt;
}

static const HashIndexInfo ObjCorner_indexInfo = {
	.hash = ObjCorner_hash,
	.compare = ObjCorner_compare,
	.stride = sizeof(ObjCorner),
	.smallLimit = HASHINDEX_SMALL_LIMIT_WORD
};

THashSetImpl(ObjCorner, &ObjCorner_indexInfo);

THashSetNamed(ListCharString, ObjMaterialNames);

static const HashIndexInfo ObjMaterialNames_indexInfo = {
	.hash = CharString_hashSeeded,
	.compare = GenericList_compareString,
	.stride = sizeof(CharString),
	.smallLimit = 4
};

THashSetNamedImpl(ListCharString, ObjMaterialNames, &ObjMaterialNames_indexInfo);

//The materials a file names, in order of first use, so usemtl can be mapped back to an index a triangle word
// holds. Obj_readEx hands the names to a caller that asks for them; what a name means is the .mtl file's
// business and the caller's, and this reader opens none.

typedef struct ObjMaterials {
	ObjMaterialNames names;       //Owned copies
	U32 current;                  //What the faces since the last usemtl belong to
	Bool usedDefault;             //A face was emitted before any usemtl
	U8 padding[3];
} ObjMaterials;

static Bool ObjMaterials_use(ObjMaterials *m, CharString name, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	//Faces emitted before the first usemtl were on a material of their own, so it keeps index 0 under an empty
	// name and the first named material takes 1 rather than sharing with them.

	if(!m->names.list.length && m->usedDefault) {

		//A null string, not a copy of one: copying an empty source allocates nothing and returns exactly this,
		// so the entry is the placeholder itself. It is load bearing, since it is what index 0 names.

		gotoIfError3(clean, ObjMaterialNames_insert(&m->names, CharString_createNull(), NULL, alloc, e_rr));
	}

	const U64 found = ObjMaterialNames_find(&m->names, &name);

	if(found != U64_MAX) {
		m->current = (U32) found;
		goto clean;
	}

	if(m->names.list.length >= MeshTriangle_maxMaterials)
		retError(clean, Error_outOfBounds(
			0, m->names.list.length, MeshTriangle_maxMaterials, "Obj_read() more materials than the triangle word holds"
		));

	CharString copy = CharString_createNull();
	gotoIfError3(clean, CharString_createCopy(name, alloc, &copy, e_rr));

	if(!ObjMaterialNames_insert(&m->names, copy, NULL, alloc, e_rr)) {
		CharString_free(&copy, alloc);
		s_uccess = false;
		goto clean;
	}

	m->current = (U32) (m->names.list.length - 1);

clean:
	return s_uccess;
}

static void ObjMaterials_free(ObjMaterials *m, const Allocator *alloc) {
	ListCharString_freeUnderlying(&m->names.list, alloc);
	ObjMaterialNames_free(&m->names, alloc);
}

//A file index into an array with count entries, resolved to 1 based or refused.
//Negative counts back from the end, which is what a file written incrementally uses.

static Bool Obj_resolveIndex(I64 raw, U64 count, U32 *result, const C8 *what, Error *e_rr) {

	Bool s_uccess = true;

	if(!raw)
		retError(clean, Error_invalidParameter(0, 0, "Obj_read() a face index of 0 names nothing"));

	const I64 resolved = raw < 0 ? (I64) count + 1 + raw : raw;

	if(resolved < 1 || (U64) resolved > count)
		retError(clean, Error_outOfBounds(0, (U64) raw, count, what));

	*result = (U32) resolved;

clean:
	return s_uccess;
}

//v, v/vt, v//vn or v/vt/vn. Anything else is a broken corner.

static Bool Obj_parseCorner(
	CharString token, U64 vCount, U64 vtCount, U64 vnCount, U32 *v, U32 *vt, U32 *vn, Error *e_rr
) {

	Bool s_uccess = true;

	const C8 *s = token.ptr;
	const U64 len = CharString_length(token);

	U64 slash[2] = { len, len };
	U8 slashes = 0;

	for(U64 i = 0; i < len; ++i)
		if(s[i] == '/') {

			if(slashes == 2)
				retError(clean, Error_invalidParameter(0, 1, "Obj_read() a face corner has more than two slashes"));

			slash[slashes++] = i;
		}

	const CharString vStr = CharString_createRefSizedConst(s, slash[0], false);

	I64 raw = 0;

	if(!CharString_parseDecSigned(vStr, &raw))
		retError(clean, Error_invalidParameter(0, 2, "Obj_read() a face corner's position index doesn't parse"));

	gotoIfError3(clean, Obj_resolveIndex(raw, vCount, v, "Obj_read() a face names a position that doesn't exist", e_rr));

	*vt = *vn = 0;

	if(slashes >= 1 && slash[1] > slash[0] + 1) {

		const CharString vtStr = CharString_createRefSizedConst(s + slash[0] + 1, slash[1] - slash[0] - 1, false);

		if(!CharString_parseDecSigned(vtStr, &raw))
			retError(clean, Error_invalidParameter(0, 3, "Obj_read() a face corner's uv index doesn't parse"));

		gotoIfError3(clean, Obj_resolveIndex(raw, vtCount, vt, "Obj_read() a face names a uv that doesn't exist", e_rr));
	}

	if(slashes == 2 && len > slash[1] + 1) {

		const CharString vnStr = CharString_createRefSizedConst(s + slash[1] + 1, len - slash[1] - 1, false);

		if(!CharString_parseDecSigned(vnStr, &raw))
			retError(clean, Error_invalidParameter(0, 4, "Obj_read() a face corner's normal index doesn't parse"));

		gotoIfError3(clean, Obj_resolveIndex(raw, vnCount, vn, "Obj_read() a face names a normal that doesn't exist", e_rr));
	}

clean:
	return s_uccess;
}

//n floats off a line, refusing fewer than required. Extra tokens are ignored: v takes an optional w and vt an
// optional third.

static Bool Obj_parseFloats(CharString line, U64 *pos, F32 *out, U8 n, U8 required, Error *e_rr) {

	Bool s_uccess = true;
	CharString token;

	for(U8 i = 0; i < n; ++i) {

		out[i] = 0;

		if(!CharString_nextToken(line, pos, &token)) {

			if(i < required)
				retError(clean, Error_invalidParameter(0, 5, "Obj_read() a vertex line has too few components"));

			break;
		}

		if(!CharString_parseFloat(token, out + i))
			retError(clean, Error_invalidParameter(0, 6, "Obj_read() a vertex component doesn't parse"));
	}

clean:
	return s_uccess;
}

static Bool Obj_keywordIs(CharString keyword, const C8 *literal) {
	return CharString_equalsCStringSensitive(&keyword, literal);
}

//An mtllib name that climbs out of its directory, names another disk or carries a control byte.

static U32 Obj_mtllibNameIsRefused(const CharString name) {

	const U64 len = CharString_length(name);

	if(len > MTL_NAME_CAP)
		return 8;

	const C8 *p = name.ptr;

	if(p[0] == '/' || p[0] == '\\')
		return 9;

	if(len > 1 && p[1] == ':' && C8_isAlpha(p[0]))
		return 9;

	for(U64 i = 0; i < len; ++i) {

		const U8 c = (U8) p[i];

		if(c < 0x20 || c == 0x7F)
			return 12;

		//Only a whole .. component climbs out; a name like a..b.mtl holds none.
		if (
			c == '.' && i + 1 < len && p[i + 1] == '.' &&
			(i == 0 || p[i - 1] == '/' || p[i - 1] == '\\') &&
			(i + 2 == len || p[i + 2] == '/' || p[i + 2] == '\\')
		)
			return 9;
	}

	return 0;
}

Bool Obj_readEx(
	StreamRef *stream,
	U64 *off,
	EMeshFlags flags,
	MeshInfo *info,
	const MeshOutput *output,
	ListCharString *materialNames,
	ListCharString *mtllibNames,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	MeshSource src = (MeshSource) { 0 };
	MeshSink positionSink = (MeshSink) { 0 }, attributeSink = (MeshSink) { 0 };
	MeshSink indexSink = (MeshSink) { 0 }, wordSink = (MeshSink) { 0 };
	MeshPositions positions = (MeshPositions) { 0 };
	MeshTriangles triangles = (MeshTriangles) { 0 };
	MeshAttributes attrs = (MeshAttributes) { 0 };
	HashSetObjCorner corners = (HashSetObjCorner) { 0 };
	ObjMaterials materials = (ObjMaterials) { 0 };

	//The file's own arrays, which a face may name from anywhere and so have to be whole before it is resolved.

	ListF32 v = (ListF32) { 0 }, vt = (ListF32) { 0 }, vn = (ListF32) { 0 };
	ListU32 face = (ListU32) { 0 };

	Buffer lineBuf = Buffer_createNull();

	if(!stream || !off || !info || !output)
		retError(clean, Error_nullPointer(0, "Obj_read()::stream, off, info and output are required"));

	if(!output->positions || !output->indices)
		retError(clean, Error_nullPointer(4, "Obj_read()::output->positions and indices are required"));

	*info = (MeshInfo) { 0 };

	//Cleared by the first vertex that names none, so a file with no vn at all ends up false rather than vacuous.

	info->allNormals = true;
	info->allUvs = true;

	gotoIfError3(clean, MeshSource_create(stream, *off, alloc, &src, e_rr));
	gotoIfError3(clean, MeshSink_create(output->positions, output->positionOffset, alloc, &positionSink, e_rr));
	gotoIfError3(clean, MeshSink_create(output->attributes, output->attributeOffset, alloc, &attributeSink, e_rr));
	gotoIfError3(clean, MeshSink_create(output->indices, output->indexOffset, alloc, &indexSink, e_rr));
	gotoIfError3(clean, MeshSink_create(output->triangles, output->triangleOffset, alloc, &wordSink, e_rr));

	MeshPositions_create(flags, &positionSink, &positions);
	MeshTriangles_create(flags, &indexSink, &wordSink, &triangles);
	MeshAttributes_create(flags, &attributeSink, &attrs);

	gotoIfError3(clean, Buffer_createUninitializedBytes(MESH_LINE_CAP, alloc, &lineBuf, e_rr));
	C8 *line = (C8*) lineBuf.ptrNonConst;

	for(;;) {

		U64 len = 0;
		Bool got = false;

		gotoIfError3(clean, MeshSource_readLine(&src, line, MESH_LINE_CAP, &len, &got, e_rr));

		if(!got)
			break;

		const CharString lineStr = CharString_createRefSizedConst(line, len, false);
		U64 pos = 0;
		CharString keyword;

		if(!CharString_nextToken(lineStr, &pos, &keyword) || keyword.ptr[0] == '#')
			continue;

		if(Obj_keywordIs(keyword, "v")) {

			F32 p[3];
			gotoIfError3(clean, Obj_parseFloats(lineStr, &pos, p, 3, 3, e_rr));

			gotoIfError3(clean, Mesh_appendF32(&v, p, 3, alloc, e_rr));
		}

		else if(Obj_keywordIs(keyword, "vn")) {

			F32 n[3];
			gotoIfError3(clean, Obj_parseFloats(lineStr, &pos, n, 3, 3, e_rr));

			gotoIfError3(clean, Mesh_appendF32(&vn, n, 3, alloc, e_rr));
		}

		else if(Obj_keywordIs(keyword, "vt")) {

			F32 uv[2];
			gotoIfError3(clean, Obj_parseFloats(lineStr, &pos, uv, 2, 1, e_rr));

			gotoIfError3(clean, Mesh_appendF32(&vt, uv, 2, alloc, e_rr));
		}

		else if(Obj_keywordIs(keyword, "usemtl")) {

			CharString name;

			//A usemtl with no name is treated as naming the empty string rather than refused.

			if(!CharString_nextToken(lineStr, &pos, &name))
				name = CharString_createRefSizedConst("", 0, true);

			gotoIfError3(clean, ObjMaterials_use(&materials, name, alloc, e_rr));
		}

		else if(Obj_keywordIs(keyword, "f")) {

			gotoIfError3(clean, ListU32_clear(&face, e_rr));

			CharString corner;

			while(CharString_nextToken(lineStr, &pos, &corner)) {

				U32 iv, ivt, ivn;

				gotoIfError3(clean, Obj_parseCorner(
					corner, v.length / 3, vt.length / 2, vn.length / 3, &iv, &ivt, &ivn, e_rr
				));

				const ObjCorner key = (ObjCorner) { iv, ivt, ivn };
				U64 existing = U64_MAX;

				gotoIfError3(clean, HashSetObjCorner_insert(&corners, key, &existing, alloc, e_rr));

				const Bool isNew = existing == U64_MAX;
				const U32 vertex = (U32) (isNew ? corners.list.length - 1 : existing);

				if(isNew) {

					//Straight from the file's arrays into the sinks: the position as the file gave it, the
					// attributes as named or zero where the corner named none.

					gotoIfError3(clean, MeshPositions_push(&positions, v.ptr + (U64) (iv - 1) * 3, alloc, e_rr));

					const F32 none[3] = { 0, 0, 0 };
					const F32 *n = none, *uv = none;

					if(ivn) {
						n = vn.ptr + (U64) (ivn - 1) * 3;
						info->hasNormals = true;
					}

					else info->allNormals = false;

					if(ivt) {
						uv = vt.ptr + (U64) (ivt - 1) * 2;
						info->hasUvs = true;
					}

					else info->allUvs = false;

					gotoIfError3(clean, MeshAttributes_push(&attrs, n, uv, alloc, e_rr));
				}

				gotoIfError3(clean, ListU32_pushBack(&face, vertex, alloc, e_rr));
			}

			if(face.length < 3)
				retError(clean, Error_invalidParameter(0, 7, "Obj_read() a face has fewer than three corners"));

			if(face.length > 3)
				++info->fannedFaces;

			if(!materials.names.list.length)
				materials.usedDefault = true;

			//Fanned from the first corner, which is right for the convex polygons a modeler emits.

			for(U64 k = 1; k + 1 < face.length; ++k) {

				const U32 i0 = face.ptr[0], i1 = face.ptr[k], i2 = face.ptr[k + 1];

				const F32 *p0 = v.ptr + (U64) (corners.list.ptr[i0].v - 1) * 3;
				const F32 *p1 = v.ptr + (U64) (corners.list.ptr[i1].v - 1) * 3;
				const F32 *p2 = v.ptr + (U64) (corners.list.ptr[i2].v - 1) * 3;

				gotoIfError3(clean, MeshTriangles_emit(
					&triangles, i0, i1, i2, materials.current, p0, p1, p2, alloc, e_rr
				));
			}
		}

		else if(mtllibNames && Obj_keywordIs(keyword, "mtllib")) {

			CharString token;

			while(CharString_nextToken(lineStr, &pos, &token)) {

				const U32 refusal = Obj_mtllibNameIsRefused(token);

				if(refusal)
					retError(clean, Error_invalidParameter(0, refusal, "Obj_read() an mtllib name is refused"));

				CharString copy = CharString_createNull();
				gotoIfError3(clean, CharString_createCopy(token, alloc, &copy, e_rr));

				if(!ListCharString_pushBack(mtllibNames, copy, alloc, e_rr)) {
					CharString_free(&copy, alloc);
					s_uccess = false;
					goto clean;
				}
			}
		}

		//Everything else, groups, objects, smoothing, lines and points, is not geometry.
	}

	gotoIfError3(clean, MeshPositions_finish(&positions, info, e_rr));
	gotoIfError3(clean, MeshAttributes_finish(&attrs, &triangles, (U32) corners.list.length, e_rr));

	//A computed normal replaces every one the file named, so what the file covered stops deciding this and the
	// only placeholders left are the vertices no triangle with area touched.

	if(flags & EMeshFlags_ComputeNormals)
		info->allNormals = !attrs.placeholderNormal;

	info->maxUvError = attrs.maxUvError;

	gotoIfError3(clean, MeshSink_flush(&positionSink, e_rr));
	gotoIfError3(clean, MeshSink_flush(&attributeSink, e_rr));
	gotoIfError3(clean, MeshSink_flush(&indexSink, e_rr));
	gotoIfError3(clean, MeshSink_flush(&wordSink, e_rr));

	info->vertexCount = (U32) corners.list.length;
	info->indexCount = triangles.count * 3;
	info->materialCount = materials.names.list.length ? (U32) materials.names.list.length : 1;

	if(materialNames) {

		for(U64 i = 0; i < materials.names.list.length; ++i) {

			CharString copy = CharString_createNull();
			gotoIfError3(clean, CharString_createCopy(materials.names.list.ptr[i], alloc, &copy, e_rr));

			if(!ListCharString_pushBack(materialNames, copy, alloc, e_rr)) {
				CharString_free(&copy, alloc);
				s_uccess = false;
				goto clean;
			}
		}
	}

	*off = MeshSource_offset(&src);

clean:

	ListF32_free(&v, alloc);
	ListF32_free(&vt, alloc);
	ListF32_free(&vn, alloc);
	ListU32_free(&face, alloc);
	HashSetObjCorner_free(&corners, alloc);
	ObjMaterials_free(&materials, alloc);
	MeshAttributes_free(&attrs, alloc);
	MeshTriangles_free(&triangles, alloc);
	MeshPositions_free(&positions, alloc);
	MeshSink_free(&positionSink);
	MeshSink_free(&attributeSink);
	MeshSink_free(&indexSink);
	MeshSink_free(&wordSink);
	MeshSource_free(&src);
	Buffer_free(&lineBuf, alloc);

	return s_uccess;
}

//Obj_read is Obj_readEx with neither name list asked for.

Bool Obj_read(
	StreamRef *stream,
	U64 *off,
	EMeshFlags flags,
	MeshInfo *info,
	const MeshOutput *output,
	const Allocator *alloc,
	Error *e_rr
) {
	return Obj_readEx(stream, off, flags, info, output, NULL, NULL, alloc, e_rr);
}
