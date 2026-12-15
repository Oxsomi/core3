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

//formats/obj/mtl_read.c

#include "mesh_internal.h"
#include "formats/obj/mtl_file.h"
#include "types/container/list_impl.h"
#include "types/container/hash_set_impl.h"
#include "types/container/buffer.h"
#include "types/container/string.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/base/c8.h"
#include "types/base/string_mut.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"
#include <stddef.h>

TListImpl(Material);

//A material name with the index of the material that last defined it, for Mtl_resolveIndices' lookup.

typedef struct MtlName {
	CharString name;
	U32 index;
} MtlName;

TList(MtlName);
THashSet(MtlName);
TListImpl(MtlName);

static const HashIndexInfo MtlName_indexInfo = {
	.hash = CharString_hashSeeded,
	.compare = GenericList_compareString,
	.stride = sizeof(MtlName),
	.keyOffset = offsetof(MtlName, name),
	.smallLimit = 4
};

THashSetImpl(MtlName, &MtlName_indexInfo);

//Every value line a material file states, with the number of floats it carries and where in a Material
// they land; a row that isn't kept parses the numbers and drops them. Every table ends on an empty keyword.

typedef struct MtlKeyword {
	const C8 *keyword;
	U8 count;
	Bool kept;
	U32 valueOffset;
	U32 hasOffset;
} MtlKeyword;

static const MtlKeyword FLOAT_KEYWORDS[] = {

	{"Ka", 3, false, 0, 0},
	{"Tr", 1, false, 0, 0},
	{"Kd", 3, true, offsetof(Material, kd), offsetof(Material, hasKd)},
	{"Ks", 3, true, offsetof(Material, ks), offsetof(Material, hasKs)},
	{"Ke", 3, true, offsetof(Material, ke), offsetof(Material, hasKe)},
	{"Ns", 1, true, offsetof(Material, ns), offsetof(Material, hasNs)},
	{"Ni", 1, true, offsetof(Material, ni), offsetof(Material, hasNi)},
	{"d", 1, true, offsetof(Material, d), offsetof(Material, hasD)},
	{"", 0, false, 0, 0},
};

//The map keywords, in the same shape: they carry no floats and their reference lands in valueOffset.

static const MtlKeyword MAP_KEYWORDS[] = {

	{"map_Kd", 0, true, offsetof(Material, mapKd), 0},
	{"map_Ks", 0, true, offsetof(Material, mapKs), 0},
	{"map_Bump", 0, true, offsetof(Material, mapBump), 0},
	{"map_bump", 0, true, offsetof(Material, mapBump), 0},
	{"map_d", 0, true, offsetof(Material, mapD), 0},
	{"bump", 0, true, offsetof(Material, bump), 0},
	{"", 0, false, 0, 0},
};

//The options a map line may carry and how many argument tokens each takes; the ones that take numbers
// stop at the first token that is not one, since an option may name fewer than its maximum.

typedef struct MtlMapOption {
	const C8 *keyword;
	U8 args;
	Bool numbers;
} MtlMapOption;

static const MtlMapOption MAP_OPTIONS[] = {

	{"-blendu", 1, false},
	{"-blendv", 1, false},
	{"-bm", 1, false},
	{"-boost", 1, false},
	{"-cc", 1, false},
	{"-clamp", 1, false},
	{"-imfchan", 1, false},
	{"-mm", 2, false},
	{"-o", 3, true},
	{"-s", 3, true},
	{"-t", 3, true},
	{"-texres", 1, false},
	{"-type", 1, false},
	{"", 0, false},
};

//The row of `rows` a line's keyword names, or NULL.

static const MtlKeyword *Mtl_keywordRow(const MtlKeyword *rows, CharString keyword) {

	for(U64 i = 0; rows[i].keyword[0]; ++i)
		if(CharString_equalsCStringSensitive(&keyword, rows[i].keyword))
			return &rows[i];

	return NULL;
}

//The map option a token names, or NULL.

static const MtlMapOption *Mtl_mapOption(CharString token) {

	for(U64 i = 0; MAP_OPTIONS[i].keyword[0]; ++i)
		if(CharString_equalsCStringSensitive(&token, MAP_OPTIONS[i].keyword))
			return &MAP_OPTIONS[i];

	return NULL;
}

//A control byte below a space, DEL included, is a broken file; a tab is the one a line may carry.

static Bool Mtl_lineHasControlByte(const CharString line) {

	for(U64 i = 0; i < CharString_length(line); ++i) {
		const U8 c = (U8) line.ptr[i];

		if((c < 0x20 && c != '\t') || c == 0x7F)
			return true;
	}

	return false;
}

//n floats off a line, exactly: fewer or more is a broken parameter line.

static Bool Mtl_parseFloats(CharString line, U64 *pos, F32 *out, U8 n, Error *e_rr) {

	Bool s_uccess = true;
	CharString token;

	for(U8 i = 0; i < n; ++i) {

		out[i] = 0;

		if(!CharString_nextToken(line, pos, &token))
			retError(clean, Error_invalidParameter(0, 5, "Mtl_read() a parameter line has too few components"));

		if(!CharString_parseFloat(token, out + i))
			retError(clean, Error_invalidParameter(0, 6, "Mtl_read() a parameter component doesn't parse"));
	}

	if(CharString_nextToken(line, pos, &token))
		retError(clean, Error_invalidParameter(0, 7, "Mtl_read() a parameter line has too many components"));

clean:
	return s_uccess;
}

//The reference a map line named: its options and their arguments are skipped, and what is left of the
// line is the reference, the same rule as a newmtl name.

static Bool Mtl_readMapPath(CharString line, U64 *pos, CharString *path, Error *e_rr) {

	Bool s_uccess = true;
	CharString token;
	U64 start = *pos;

	for(;;) {

		start = *pos;

		if(!CharString_nextToken(line, pos, &token))
			break;

		const MtlMapOption *option = Mtl_mapOption(token);

		if(!option)
			break;

		for(U8 i = 0; i < option->args; ++i) {

			const U64 before = *pos;

			if(!CharString_nextToken(line, pos, &token))
				break;

			F32 f = 0;

			if(option->numbers && !CharString_parseFloat(token, &f)) {
				*pos = before;        //An option may name fewer numbers than it may take, so this token is next
				break;
			}
		}
	}

	*path = CharString_trim(CharString_createRefSizedConst(line.ptr + start, CharString_length(line) - start, false));

	if(!CharString_length(*path))
		retError(clean, Error_invalidParameter(0, 11, "Mtl_read() a map line named no file"));

clean:
	return s_uccess;
}

Bool Mtl_read(StreamRef *stream, U64 *off, ListMaterial *out, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	MeshSource src = (MeshSource) { 0 };
	Buffer lineBuf = Buffer_createNull();
	U64 current = U64_MAX;         //Index into out of the material parameters apply to, or none yet

	if(!stream || !off || !out)
		retError(clean, Error_nullPointer(0, "Mtl_read()::stream, off and out are required"));

	if(out->length)
		retError(clean, Error_invalidOperation(0, "Mtl_read()::out is not empty"));

	gotoIfError3(clean, MeshSource_create(stream, *off, alloc, &src, e_rr));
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

		if(Mtl_lineHasControlByte(lineStr))
			retError(clean, Error_invalidParameter(0, 1, "Mtl_read() a line carries a control byte"));

		if(!CharString_nextToken(lineStr, &pos, &keyword) || keyword.ptr[0] == '#')
			continue;

		if(CharString_equalsCStringSensitive(&keyword, "newmtl")) {

			if(out->length >= MTL_MATERIAL_CAP)
				retError(clean, Error_invalidParameter(0, 12, "Mtl_read() more materials than the cap allows"));

			const CharString name = CharString_trim(CharString_createRefSizedConst(lineStr.ptr + pos, len - pos, false));

			if(!CharString_length(name))
				retError(clean, Error_invalidParameter(0, 2, "Mtl_read() a newmtl line named no material"));

			if(CharString_length(name) > MTL_NAME_CAP)
				retError(clean, Error_invalidParameter(0, 3, "Mtl_read() a material name is longer than 4096 bytes"));

			Material m = (Material) { 0 };
			gotoIfError3(clean, CharString_createCopy(name, alloc, &m.name, e_rr));

			if(!ListMaterial_pushBack(out, m, alloc, e_rr)) {
				CharString_free(&m.name, alloc);
				s_uccess = false;
				goto clean;
			}

			current = out->length - 1;
			continue;
		}

		const MtlKeyword *fk = Mtl_keywordRow(FLOAT_KEYWORDS, keyword);
		const MtlKeyword *mk = fk ? NULL : Mtl_keywordRow(MAP_KEYWORDS, keyword);
		const Bool isIllum = !fk && !mk && CharString_equalsCStringSensitive(&keyword, "illum");

		//An unknown keyword is skipped, the way a file newer than this reader expects.
		if(!fk && !mk && !isIllum)
			continue;

		if(current == U64_MAX)
			retError(clean, Error_invalidParameter(0, 10, "Mtl_read() a parameter before any newmtl"));

		Material *m = &out->ptrNonConst[current];

		if(fk) {

			F32 scratch[3];
			F32 *dst = fk->kept ? (F32*) ((U8*) m + fk->valueOffset) : scratch;

			gotoIfError3(clean, Mtl_parseFloats(lineStr, &pos, dst, fk->count, e_rr));

			if(fk->kept)
				*(Bool*) ((U8*) m + fk->hasOffset) = true;
		}

		else if(mk) {

			CharString path;
			gotoIfError3(clean, Mtl_readMapPath(lineStr, &pos, &path, e_rr));

			if(CharString_length(path) > MTL_NAME_CAP)
				retError(clean, Error_invalidParameter(0, 4, "Mtl_read() a texture reference is longer than 4096 bytes"));

			CharString *field = (CharString*) ((U8*) m + mk->valueOffset);

			//A map named twice in one material keeps the last reference.
			CharString_free(field, alloc);

			gotoIfError3(clean, CharString_createCopy(path, alloc, field, e_rr));
		}

		else {

			CharString token;

			if(!CharString_nextToken(lineStr, &pos, &token))
				retError(clean, Error_invalidParameter(0, 8, "Mtl_read() an illum line named no value"));

			I64 illum = 0;

			if(!CharString_parseDecSigned(token, &illum) || illum < 0 || illum > 10)
				retError(clean, Error_invalidParameter(0, 9, "Mtl_read() an illum outside 0 to 10"));

			if(CharString_nextToken(lineStr, &pos, &token))
				retError(clean, Error_invalidParameter(0, 7, "Mtl_read() a parameter line has too many components"));

			m->illum = (U32) illum;
			m->hasIllum = true;
		}
	}

	*off = MeshSource_offset(&src);

clean:

	Buffer_free(&lineBuf, alloc);
	MeshSource_free(&src);

	return s_uccess;
}

void Mtl_free(ListMaterial *materials, const Allocator *alloc) {

	if(!materials || !alloc)
		return;

	for(U64 i = 0; i < materials->length; ++i) {

		Material *m = &materials->ptrNonConst[i];

		CharString_free(&m->name, alloc);
		CharString_free(&m->mapKd, alloc);
		CharString_free(&m->mapKs, alloc);
		CharString_free(&m->mapBump, alloc);
		CharString_free(&m->mapD, alloc);
		CharString_free(&m->bump, alloc);
	}

	ListMaterial_free(materials, alloc);
}

Bool Mtl_resolveIndices(
	const ListMaterial *materials,
	const ListCharString *names,
	ListU32 *out,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	HashSetMtlName lookup = (HashSetMtlName) { 0 };

	if(!materials || !names || !out)
		retError(clean, Error_nullPointer(0, "Mtl_resolveIndices()::materials, names and out are required"));

	if(out->length)
		retError(clean, Error_invalidOperation(0, "Mtl_resolveIndices()::out is not empty"));

	//The last definition stands, so the lookup is built back to front: the first insert of a name is its last
	// definition in the file, and any insert onto a name already in the lookup changes nothing.

	for(U64 i = materials->length; i > 0; --i) {
		const Material *m = &materials->ptr[i - 1];
		const MtlName entry = (MtlName) { m->name, (U32) (i - 1) };
		gotoIfError3(clean, HashSetMtlName_insert(&lookup, entry, NULL, alloc, e_rr));
	}

	for(U64 i = 0; i < names->length; ++i) {

		const CharString name = names->ptr[i];
		const U64 found = HashSetMtlName_find(&lookup, &name);
		const U32 index = found == U64_MAX ? U32_MAX : lookup.list.ptr[found].index;

		gotoIfError3(clean, ListU32_pushBack(out, index, alloc, e_rr));
	}

clean:
	HashSetMtlName_free(&lookup, alloc);
	return s_uccess;
}
