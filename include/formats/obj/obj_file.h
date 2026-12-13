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

//formats/obj/obj_file.h

#pragma once
#include "types/mesh/mesh.h"
#include "types/container/string.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

//Wavefront OBJ, the text format every mesh archive ships alongside whatever else it has.
//
//What comes out is what a GPU takes: one vertex per DISTINCT position, normal and uv triple a face names,
// and a triangle list of U32 indices into those. The file itself indexes position, normal and uv separately,
// so a corner sharing a position with its neighbor but not a normal is two vertices here and one there.
//That deduplication is the whole job; the arithmetic of the format is trivial.
//
//Only the geometry is read. Groups, objects, smoothing groups and material assignments are skipped rather
// than refused, since a mesh is still a mesh without them, and a reader that stopped at a usemtl it could
// not resolve would refuse most files in the wild. Obj_readEx hands a caller the material names and the
// mtllib names as lists; Obj_read skips both. Lines, points and continuation backslashes are skipped or
// refused the same way.
//
//The input is pulled through a window rather than mapped whole, and vertices leave in chunks as faces first
// name them. What is held is the file's own position, normal and uv arrays and the dedup table over them,
// and that is inherent: a face may name any position in the file, first or last, so the arrays have to exist in
// full before the faces that use them can be resolved.
//
//Refused rather than repaired: an index past the arrays, a zero index, a face with fewer than three corners,
// a corner with more than two slashes and a number that does not parse. Each of those is a file that is broken,
// and a reader that guessed would hand the guess to a BLAS build.

Bool Obj_read(
	StreamRef *stream,
	U64 *off,                     //Left after the last byte consumed
	EMeshFlags flags,
	MeshInfo *info,
	const MeshOutput *output,
	const Allocator *alloc,
	Error *e_rr
);

//Obj_readEx is Obj_read with two name lists a caller can ask for: the material names in first-use order,
// which is the order the triangle word's material index counts in, and the mtllib file names in the order
// the file gave them. Both lists append to what the caller hands in and stay untouched at NULL, and a read
// that fails partway may leave either list holding what it gathered before the failure, which the caller
// frees. A file with no usemtl leaves materialNames empty while materialCount is 1. An mtllib name refuses
// when it climbs out of its directory with .., names another disk with an absolute path or a drive letter,
// carries a control byte or runs past 4096 bytes.

Bool Obj_readEx(
	StreamRef *stream,
	U64 *off,                     //Left after the last byte consumed
	EMeshFlags flags,
	MeshInfo *info,
	const MeshOutput *output,
	ListCharString *materialNames, //Appended to, or NULL to skip
	ListCharString *mtllibNames,   //Appended to, or NULL to skip
	const Allocator *alloc,
	Error *e_rr
);

//Writing the flat mesh form back out as an OBJ.
//What comes out is the form, not the file it was read from: one v per vertex and, where the info says they are
// meaningful, one vn and one vt beside it, so the three arrays are parallel and a corner names the same index
// three times. Materials, groups, smoothing and n-gons have no spelling here, since nothing survives a read.
//Positions are written at full F32 precision whether or not they were quantized on the way in.
//Written positions, normals and uvs must be finite.
//Text costs a format call per line, which is what OBJ is; PLY's binary form is the one for large meshes.

Bool Obj_write(
	const MeshInput *input,
	const MeshInfo *info,
	EMeshFlags layout,        //The flags the read used, which describe the input's layout
	StreamRef *stream,
	U64 *off,                     //Left after the last byte written
	const Allocator *alloc,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
