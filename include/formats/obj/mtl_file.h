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

//formats/obj/mtl_file.h

#pragma once
#include "types/base/types.h"
#include "types/container/stream.h"
#include "types/container/list_basic_types.h"
#include "types/container/string.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

//The caps a read checks before it allocates, so a file that claims more is refused rather than loaded

static const U32 MTL_MATERIAL_CAP = 65536;    //The most materials one file may define
static const U32 MTL_NAME_CAP = 4096;         //The most bytes one material name or texture reference may take

//Wavefront MTL, the material library an OBJ file names with mtllib. One Material per newmtl line, in file
// order. Texture references come out as the strings the file gave them; Ka and Tr are read and checked but
// not kept. A newmtl name is everything after the keyword, so it may carry spaces, and an OBJ usemtl takes
// one token, so a name with a space matches no usemtl. The reader refuses rather than repairs; unknown
// keywords are skipped.

typedef struct Material {

	CharString name;              //Owned copy of what the newmtl line named; may hold spaces

	F32 kd[3];                    //Diffuse reflectance
	F32 ks[3];                    //Specular reflectance
	F32 ke[3];                    //Emitted color

	F32 ns;                       //Specular exponent
	F32 ni;                       //Optical density
	F32 d;                        //Dissolve, 1 opaque down to 0 fully transparent

	U32 illum;                    //Illumination model, 0 through 10

	CharString mapKd;             //Owned copies of the texture references,
	CharString mapKs;             //null strings where the file named none
	CharString mapBump;
	CharString mapD;
	CharString bump;

	Bool hasKd;                   //Whether the file stated the field
	Bool hasKs;
	Bool hasKe;
	Bool hasNs;
	Bool hasNi;
	Bool hasD;
	Bool hasIllum;

} Material;

TList(Material);

//Reads a .mtl file into out, one Material per newmtl line in file order. out must start empty: the
// materials append to it and Mtl_free releases them, strings and list alike. off is left after the last
// byte consumed and moves only on success, the way every reader here does. A file that defines no
// material reads as an empty list rather than an error; a parameter line before any newmtl is not.

Bool Mtl_read(StreamRef *stream, U64 *off, ListMaterial *out, const Allocator *alloc, Error *e_rr);

//Frees what Mtl_read produced: every material's name and texture references, then the list itself.

void Mtl_free(ListMaterial *materials, const Allocator *alloc);

//Resolves each of names against materials, appending one index per name: the position of the material
// that carries the name, or U32_MAX where the library defines none. A name the library defines twice
// resolves to its last definition, the way a later newmtl stands in for an earlier one. names is what
// an OBJ's usemtl lines gave in order of first use; out must start empty.

Bool Mtl_resolveIndices(
	const ListMaterial *materials,
	const ListCharString *names,
	ListU32 *out,
	const Allocator *alloc,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
